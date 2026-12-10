//! Pocket TTS on ptts's streaming model. Adapted from Kyutai's pocket-tts (rust/src/model.rs and weights.rs, MIT License, see
//! LICENSE-pocket-tts.txt): the voice states the project publishes per language, the split into short pieces, and the decoding
//! on a second thread. Changed for Quillbinder: the model lies in a folder (nothing is downloaded), the settings of the seven
//! languages are in this file, 8-bit arithmetic is the only one, and a reading can be stopped.

use crate::text::{TextOptions, TextTokenizer, prepare_text_prompt, split_into_best_sentences};
use anyhow::{Context, Result, anyhow, bail};
use ptts::flow_lm::{FlowLMState, NormalRng, StepInput};
use ptts::transformer::{LayerAttentionState, StreamingMHAState, StreamingTransformerState};
use ptts::tts_model::{TTSModel, TTSState};
use std::collections::{BTreeMap, HashMap};
use std::path::{Path, PathBuf};
use std::sync::Arc;
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::mpsc::TryRecvError;
use xn::{BackendQ, Tensor, WithDTypeF};

/// 8-bit weights for the language model's linear layers, made while the model loads: less memory and faster than f32.
type Q = xn::quantized::Q80F32;
type T = <Q as BackendQ>::T;
type B = <Q as BackendQ>::B;

const TOKENS_PER_SECOND_ESTIMATE: f64 = 3.0;
const GEN_SECONDS_PADDING: f64 = 2.0;
/// The end of the speech is ignored on the first frames: the sign of some voices crosses the threshold before they begin.
const MIN_FRAMES_BEFORE_EOS: usize = 6;
const MAX_TOKENS_PER_CHUNK: usize = 50;
const EOS_THRESHOLD: f32 = -4.0;
const DEFAULT_TEMPERATURE: f32 = 0.3;
const SAMPLE_RATE: usize = 24000;
const FRAME_RATE: f64 = 12.5;
const NUM_LAYERS: usize = 6;
const NUM_HEADS: usize = 16;
const D_MODEL: usize = 1024;
const N_BINS: usize = 4000;
const SPEAKER_SINK: &str = "flow_lm.condition_provider.conditioners.speaker_wavs.sink";

/// What a language's model wants done to a text (the project's configuration files of 2026-10).
fn text_options(language: &str) -> Result<TextOptions> {
    let mut deleted = "\"\u{201c}\u{201d}\u{201e}\u{ab}\u{bb}()[]".to_string();
    let mut to_comma = "\u{2013}".to_string();
    let mut semicolons = false;
    match language {
        "en" => {
            deleted.clear();
            to_comma.clear();
        }
        "de" => {
            to_comma.push('\u{2014}');
            semicolons = true;
        }
        "fr" => {
            to_comma.push(':');
            semicolons = true;
        }
        "es" => deleted.push_str("\u{a1}\u{bf}"),
        "it" | "pt" | "nl" => {}
        other => bail!("Pocket TTS has no settings for the language {other}"),
    }
    let mut replace: BTreeMap<char, String> = BTreeMap::new();
    for c in deleted.chars() {
        replace.insert(c, String::new());
    }
    for c in to_comma.chars() {
        replace.insert(c, ",".into());
    }
    for c in ['\u{2019}', '\u{2018}'] {
        replace.insert(c, "'".into());
    }
    Ok(TextOptions {
        pad_with_spaces_for_short_inputs: false,
        remove_semicolons: semicolons,
        append_terminal_punctuation: true,
        capitalize_first_letter: true,
        replace_characters: replace,
    })
}

fn model_config() -> Result<ptts::tts_model::TTSConfig> {
    let config = serde_json::json!({
        "flow_lm": {
            "d_model": D_MODEL, "num_heads": NUM_HEADS, "num_layers": NUM_LAYERS, "dim_feedforward": 4 * D_MODEL,
            "max_period": 10000.0, "n_bins": N_BINS, "lut_dim": 1024, "flow_dim": 512, "flow_depth": 6, "ldim": 32,
            "flow_type": "lsd", "z_dim": null, "attn_dim": null, "num_kv_heads": null, "lut_rank": null,
        },
        "mimi": {
            "channels": 1, "sample_rate": SAMPLE_RATE, "frame_rate": FRAME_RATE, "dimension": 512,
            "quantizer_dimension": 32, "quantizer_output_dimension": 512, "n_filters": 64, "n_residual_layers": 1,
            "ratios": [6, 5, 4], "kernel_size": 7, "last_kernel_size": 3, "residual_kernel_size": 3, "dilation_base": 2,
            "compress": 2, "transformer_d_model": 512, "transformer_num_heads": 8, "transformer_num_layers": 2,
            "transformer_layer_scale": 0.01, "transformer_context": 249, "transformer_max_period": 10000.0,
            "transformer_dim_feedforward": 2048, "downsample_channel_wise": false, "inner_dim": 32,
        },
        "lsd_decode_steps": 1,
        "eos_threshold": EOS_THRESHOLD,
        "model_id": null,
        "prefix_sinks": { "speaker_wavs": {} },
        "cfg_null_audio_empty": true,
    });
    Ok(serde_json::from_value(config)?)
}

pub struct Tok(tokenizers::Tokenizer);

impl TextTokenizer for Tok {
    fn encode(&self, text: &str) -> Result<Vec<u32>> {
        Ok(self.0.encode(text, true).map_err(|e| anyhow!("{e}"))?.get_ids().to_vec())
    }

    fn decode(&self, tokens: &[u32]) -> Result<String> {
        self.0.decode(tokens, true).map_err(|e| anyhow!("{e}"))
    }
}

struct Shared(Arc<Tok>);

impl ptts::Tokenizer for Shared {
    fn encode(&self, text: &str) -> xn::Result<Vec<u32>> {
        self.0.encode(text).map_err(|e| xn::Error::msg(format!("{e:#}")))
    }

    fn decode(&self, tokens: &[u32]) -> xn::Result<String> {
        self.0.decode(tokens).map_err(|e| xn::Error::msg(format!("{e:#}")))
    }
}

struct VoiceState {
    transformer_state: StreamingTransformerState<T, B>,
}

impl VoiceState {
    fn len(&self) -> usize {
        match self.transformer_state.layer_states.first() {
            Some(LayerAttentionState::FlowLm(state)) => state.current_end,
            _ => 0,
        }
    }
}

pub struct Pocket {
    model: TTSModel<Q>,
    tokenizer: Arc<Tok>,
    options: TextOptions,
    files: Vec<(String, PathBuf)>,
    /// The voice that read last: its state is a few megabytes, and a reading keeps its voice.
    voice: Option<(String, VoiceState)>,
}

/// pocket-tts' names of the weights to those of the crate ptts.
fn remap_key(name: &str) -> Option<String> {
    let name = ptts::loader::remap_key(name)?;
    // pocket-tts puts `bos_before_voice` in front of the voice, which the crate models as the sink of `speaker_wavs`
    if name == "flow_lm.bos_before_voice" {
        return Some(SPEAKER_SINK.to_string());
    }
    Some(name)
}

impl Pocket {
    pub fn load(dir: &Path, language: &str) -> Result<Self> {
        let options = text_options(language)?;
        let tokenizer = tokenizers::Tokenizer::from_file(dir.join("tokenizer.json")).map_err(|e| anyhow!("tokenizer.json: {e}"))?;
        let size = tokenizer.get_vocab_size(true);
        if size != N_BINS {
            bail!("tokenizer.json has {size} entries, {N_BINS} are expected");
        }
        let tokenizer = Arc::new(Tok(tokenizer));
        let weights = dir.join("model.safetensors");
        let vb = xn::nn::VB::load_with_key_map(&[weights], xn::CPU, remap_key).context("model.safetensors could not be read")?;
        let model = TTSModel::<Q>::load(&vb.root(), Box::new(Shared(tokenizer.clone())), &model_config()?, &HashMap::new())?;
        let files = crate::voice_files(dir);
        if files.is_empty() {
            bail!("there are no voices in the model's folder");
        }
        Ok(Self { model, tokenizer, options, files, voice: None })
    }

    pub fn sample_rate(&self) -> usize {
        SAMPLE_RATE
    }

    pub fn voices(&self) -> Vec<String> {
        self.files.iter().map(|(name, _)| name.clone()).collect()
    }

    /// Reads a voice: the state of the model's attention after it heard the voice.
    fn read_voice(&self, path: &Path) -> Result<VoiceState> {
        let file = crate::tensors::File::open(path)?;
        let head_dim = D_MODEL / NUM_HEADS;
        let mut layer_states = Vec::with_capacity(NUM_LAYERS);
        for i in 0..NUM_LAYERS {
            let cache_name = format!("transformer.layers.{i}.self_attn/cache");
            let (cache, shape) = file.read_f32(&cache_name).with_context(|| format!("{} is no voice of this model", path.display()))?;
            let [2, 1, capacity, h, d] = shape[..] else { bail!("the voice {} has an unknown form", path.display()) };
            if h != NUM_HEADS || d != head_dim {
                bail!("the voice {} belongs to another model", path.display());
            }
            let offset_name = format!("transformer.layers.{i}.self_attn/offset");
            let used = match file.read_i64(&offset_name) {
                Ok(v) => v.first().copied().unwrap_or(0).max(0) as usize,
                Err(_) => capacity,
            };
            if used > capacity {
                bail!("the voice {} is damaged", path.display());
            }
            let per_position = h * d;
            let plane = capacity * per_position;
            let take = |start: usize| -> Result<Tensor<T, B>> {
                let data = cache[start..start + used * per_position].iter().map(|&v| T::from_f32(v)).collect();
                Ok(Tensor::from_vec(data, (1, used, h, d), self.model.device())?)
            };
            layer_states.push(LayerAttentionState::FlowLm(StreamingMHAState { k_cache: take(0)?, v_cache: take(plane)?, current_end: used, ring: None }));
        }
        Ok(VoiceState { transformer_state: StreamingTransformerState { layer_states } })
    }

    pub fn synthesize(
        &mut self,
        text: &str,
        voice: Option<&str>,
        liveliness: f32,
        seed: u64,
        stop: &AtomicBool,
        sink: &mut (dyn FnMut(&[f32]) -> bool + Send),
    ) -> Result<()> {
        let (name, path) = match voice {
            Some(v) => self.files.iter().find(|(n, _)| n == v).with_context(|| format!("no voice named {v}"))?,
            None => &self.files[0],
        };
        if self.voice.as_ref().is_none_or(|(had, _)| had != name) {
            let state = self.read_voice(path)?;
            self.voice = Some((name.clone(), state));
        }
        let state = &self.voice.as_ref().expect("just read").1;
        let temperature = (DEFAULT_TEMPERATURE * liveliness).clamp(0.0, 1.0);
        let mut rng = NormalRng::new(temperature, seed)?;
        let chunks = split_into_best_sentences(self.tokenizer.as_ref(), text, MAX_TOKENS_PER_CHUNK, &self.options)?;
        for chunk in chunks {
            if stop.load(Ordering::Relaxed) {
                break;
            }
            let (text, guess) = prepare_text_prompt(&chunk, &self.options)?;
            self.one_piece(state, &text, guess + 2, &mut rng, stop, sink)?;
        }
        Ok(())
    }

    fn one_piece(
        &self,
        voice: &VoiceState,
        text: &str,
        frames_after_eos: usize,
        rng: &mut NormalRng,
        stop: &AtomicBool,
        sink: &mut (dyn FnMut(&[f32]) -> bool + Send),
    ) -> Result<()> {
        let tokens = self.tokenizer.encode(text)?;
        let seconds = tokens.len() as f64 / TOKENS_PER_SECOND_ESTIMATE + GEN_SECONDS_PADDING;
        let max_len = (seconds * FRAME_RATE).ceil() as usize;
        let budget = voice.len() + tokens.len() + max_len;
        let mut state =
            TTSState { flow_lm_state: FlowLMState { transformer_state: voice.transformer_state.with_seq_budget(budget)?, conditions: None } };
        self.model.prompt_text(&mut state, &tokens)?;
        let (send, receive) = std::sync::mpsc::channel::<Option<Tensor<T, B>>>();
        let (made, decoded) = std::thread::scope(|s| {
            let decoder = s.spawn(move || self.decode(receive, stop, sink));
            let made = self.generate(&mut state, max_len, frames_after_eos, rng, &send, stop);
            let _ = send.send(None);   // the end, also after an error: the decoder finishes
            let decoded = decoder.join().unwrap_or_else(|_| Err(anyhow!("the decoder failed")));
            (made, decoded)
        });
        made?;
        decoded
    }

    fn generate(
        &self,
        state: &mut TTSState<Q>,
        max_len: usize,
        frames_after_eos: usize,
        rng: &mut NormalRng,
        send: &std::sync::mpsc::Sender<Option<Tensor<T, B>>>,
        stop: &AtomicBool,
    ) -> Result<()> {
        let mut previous: Option<Tensor<T, B>> = None;
        let mut end = None;
        for step in 0..max_len {
            if stop.load(Ordering::Relaxed) {
                break;
            }
            let input = match &previous {
                None => StepInput::Bos { batch: 1 },
                Some(latent) => StepInput::Latent(latent),
            };
            let (latent, is_end) = self.model.generate_step(state, input, rng)?;
            if is_end && end.is_none() && step >= MIN_FRAMES_BEFORE_EOS {
                end = Some(step);
            }
            if end.is_some_and(|end| step >= end + frames_after_eos) {
                break;
            }
            if send.send(Some(latent.clone())).is_err() {
                break;   // the decoder stopped on an error, which it reports
            }
            previous = Some(latent);
        }
        Ok(())
    }

    fn decode(
        &self,
        receive: std::sync::mpsc::Receiver<Option<Tensor<T, B>>>,
        stop: &AtomicBool,
        sink: &mut (dyn FnMut(&[f32]) -> bool + Send),
    ) -> Result<()> {
        let mut decoder = self.model.init_mimi_state(1)?;
        // a fresh decoder puts a small step into its first samples, heard as a click: the first 5 ms fade in
        let fade = SAMPLE_RATE / 200;
        let mut first = true;
        while let Ok(Some(latent)) = receive.recv() {
            let mut latents = vec![latent];
            let mut finished = false;
            loop {
                match receive.try_recv() {
                    Ok(Some(latent)) => latents.push(latent),
                    Ok(None) | Err(TryRecvError::Disconnected) => {
                        finished = true;
                        break;
                    }
                    Err(TryRecvError::Empty) => break,
                }
            }
            let refs: Vec<&Tensor<T, B>> = latents.iter().collect();
            let audio = self.model.decode_latent(&Tensor::cat(&refs, 1)?, &mut decoder)?;
            let mut pcm: Vec<f32> = audio.to_vec()?;
            if first {
                let n = fade.min(pcm.len());
                for (i, sample) in pcm[..n].iter_mut().enumerate() {
                    *sample *= i as f32 / (fade - 1) as f32;
                }
                first = false;
            }
            if !sink(&pcm) {
                stop.store(true, Ordering::Relaxed);
                break;
            }
            if finished {
                break;
            }
        }
        Ok(())
    }
}
