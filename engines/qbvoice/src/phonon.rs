//! Phonon (Gradium) through the crate ptts' own reader of a model folder.

use anyhow::{Context, Result, anyhow, bail};
use ptts::checkpoint::read_config;
use ptts::preprocess::Normalize;
use ptts::synth::{DeviceKind, Quant, SpeechOptions, Synth, SynthBuilder};
use std::path::Path;
use std::sync::atomic::{AtomicBool, Ordering};

// (what ptts' SynthBuilder takes when nothing is passed, ptts 0.8.4)
const DEFAULT_TEMPERATURE: f32 = 0.3;

pub struct Phonon {
    synth: Synth,
    voices: Vec<String>,
    normalize: Normalize,
}

impl Phonon {
    pub fn load(dir: &Path, language: &str) -> Result<Self> {
        let normalize = language.parse::<Normalize>().map_err(|e| anyhow!("{e}"))?;
        let config = read_config(dir.join("config.json")).context("config.json could not be read")?;
        let files = crate::voice_files(dir);
        if files.is_empty() {
            bail!("there are no voices in the model's folder");
        }
        let mut builder = SynthBuilder::new(config, dir.join("model.q8.gguf"), Normalize::OFF)
            .tokenizer_file(dir.join("tokenizer.json"))
            .device(DeviceKind::Cpu)
            .quant(Quant::Q80);
        let voices = files.iter().map(|(name, _)| name.clone()).collect();
        for (name, path) in files {
            builder = builder.add_voice(name, path);
        }
        Ok(Self { synth: builder.build()?, voices, normalize })
    }

    pub fn sample_rate(&self) -> usize {
        self.synth.sample_rate() as usize
    }

    pub fn voices(&self) -> Vec<String> {
        self.voices.clone()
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
        let voice = match voice {
            Some(v) if self.voices.iter().any(|n| n == v) => v.to_string(),
            Some(v) => bail!("no voice named {v}"),
            None => self.voices[0].clone(),
        };
        // 1 is the model's own temperature: then nothing is passed
        let temperature = ((liveliness - 1.0).abs() > 0.01).then(|| (DEFAULT_TEMPERATURE * liveliness).clamp(0.0, 1.5));
        let options = SpeechOptions { voice: Some(voice), temperature, seed: Some(seed), ..Default::default() };
        let text = self.normalize.apply(text);
        for pcm in self.synth.stream_with(&text, &options)? {
            let pcm = pcm?;
            // dropping the stream stops the making
            if stop.load(Ordering::Relaxed) || (!pcm.is_empty() && !sink(&pcm)) {
                stop.store(true, Ordering::Relaxed);
                break;
            }
        }
        Ok(())
    }
}
