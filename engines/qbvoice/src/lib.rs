//! libqbvoice: the engine of Read Aloud's small voices (0.102.0, item 199). The C interface is src/tools/QbVoice.h of the
//! Quillbinder source, which this file repeats by hand: a change to one belongs into the other.

mod phonon;
mod pocket;
mod tensors;
mod text;

use std::cell::RefCell;
use std::ffi::{CStr, CString, c_char, c_int, c_void};
use std::panic::{AssertUnwindSafe, catch_unwind};
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicBool, Ordering};

const OK: c_int = 0;
const ERROR: c_int = -1;
const CANCELLED: c_int = -2;
const BAD_ARGS: c_int = -4;

pub enum Engine {
    Pocket(Box<pocket::Pocket>),
    Phonon(Box<phonon::Phonon>),
}

impl Engine {
    pub fn load(family: &str, dir: &Path, language: &str) -> anyhow::Result<Self> {
        match family {
            "pocket" => Ok(Self::Pocket(Box::new(pocket::Pocket::load(dir, language)?))),
            "phonon" => Ok(Self::Phonon(Box::new(phonon::Phonon::load(dir, language)?))),
            other => anyhow::bail!("unknown kind of model: {other}"),
        }
    }

    pub fn sample_rate(&self) -> usize {
        match self {
            Self::Pocket(m) => m.sample_rate(),
            Self::Phonon(m) => m.sample_rate(),
        }
    }

    pub fn voices(&self) -> Vec<String> {
        match self {
            Self::Pocket(m) => m.voices(),
            Self::Phonon(m) => m.voices(),
        }
    }

    pub fn synthesize(
        &mut self,
        text: &str,
        voice: Option<&str>,
        liveliness: f32,
        seed: u64,
        stop: &AtomicBool,
        sink: &mut (dyn FnMut(&[f32]) -> bool + Send),
    ) -> anyhow::Result<()> {
        match self {
            Self::Pocket(m) => m.synthesize(text, voice, liveliness, seed, stop, sink),
            Self::Phonon(m) => m.synthesize(text, voice, liveliness, seed, stop, sink),
        }
    }
}

/// The voices of a model's folder: voice-<name>.safetensors, sorted by name.
pub(crate) fn voice_files(dir: &Path) -> Vec<(String, PathBuf)> {
    let mut out: Vec<(String, PathBuf)> = std::fs::read_dir(dir)
        .into_iter()
        .flatten()
        .flatten()
        .filter_map(|e| {
            let file = e.file_name().into_string().ok()?;
            let name = file.strip_prefix("voice-")?.strip_suffix(".safetensors")?;
            Some((name.to_string(), e.path()))
        })
        .collect();
    out.sort();
    out
}

// ---- the C interface

pub struct Model {
    engine: Engine,
    names: Vec<CString>,
}

#[repr(C)]
pub struct LoadParams {
    size: c_int,
    family: *const c_char,
    dir: *const c_char,
    language: *const c_char,
    threads: c_int,
}

#[repr(C)]
pub struct ModelInfo {
    size: c_int,
    sample_rate: c_int,
    voices: c_int,
}

#[repr(C)]
pub struct Pcm {
    samples: *mut f32,
    count: i64,
    rate: c_int,
}

#[repr(C)]
pub struct SynthParams {
    size: c_int,
    text: *const c_char,
    voice: *const c_char,
    liveliness: f32,
    seed: i64,
    chunk: Option<unsafe extern "C" fn(*const f32, i64, *mut c_void) -> c_int>,
    cancel: Option<unsafe extern "C" fn(*mut c_void) -> c_int>,
    user: *mut c_void,
}

#[repr(C)]
pub struct Api {
    version: c_int,
    size: c_int,
    engine_version: unsafe extern "C" fn() -> *const c_char,
    last_error: unsafe extern "C" fn() -> *const c_char,
    load: unsafe extern "C" fn(*const LoadParams) -> *mut Model,
    unload: unsafe extern "C" fn(*mut Model),
    model_info: unsafe extern "C" fn(*mut Model, *mut ModelInfo) -> c_int,
    voice_name: unsafe extern "C" fn(*mut Model, c_int) -> *const c_char,
    synthesize: unsafe extern "C" fn(*mut Model, *const SynthParams, *mut Pcm) -> c_int,
    free_pcm: unsafe extern "C" fn(*mut Pcm),
}

thread_local! {
    static LAST_ERROR: RefCell<CString> = RefCell::new(CString::default());
}

fn set_error(text: &str) {
    let text = CString::new(text.replace('\0', " ")).unwrap_or_default();
    LAST_ERROR.with(|e| *e.borrow_mut() = text);
}

/// Runs `f`; a panic becomes an error (one that left the library would end the program).
fn guarded<R>(f: impl FnOnce() -> anyhow::Result<R>) -> anyhow::Result<R> {
    catch_unwind(AssertUnwindSafe(f)).unwrap_or_else(|p| {
        let text = p.downcast_ref::<&str>().map(|s| s.to_string()).or_else(|| p.downcast_ref::<String>().cloned());
        Err(anyhow::anyhow!("internal error: {}", text.unwrap_or_else(|| "unknown".into())))
    })
}

unsafe fn text_of(p: *const c_char) -> Option<String> {
    if p.is_null() {
        return None;
    }
    Some(unsafe { CStr::from_ptr(p) }.to_string_lossy().into_owned())
}

#[cfg(unix)]
unsafe fn path_of(p: *const c_char) -> Option<PathBuf> {
    use std::os::unix::ffi::OsStrExt;
    if p.is_null() {
        return None;
    }
    Some(PathBuf::from(std::ffi::OsStr::from_bytes(unsafe { CStr::from_ptr(p) }.to_bytes())))
}

#[cfg(not(unix))]
unsafe fn path_of(p: *const c_char) -> Option<PathBuf> {
    unsafe { text_of(p) }.map(PathBuf::from)
}

unsafe extern "C" fn engine_version() -> *const c_char {
    concat!("qbvoice ", env!("CARGO_PKG_VERSION"), " (ptts 0.8.4)\0").as_ptr() as *const c_char
}

unsafe extern "C" fn last_error() -> *const c_char {
    LAST_ERROR.with(|e| e.borrow().as_ptr())
}

unsafe extern "C" fn load(params: *const LoadParams) -> *mut Model {
    if params.is_null() || unsafe { (*params).size } < size_of::<LoadParams>() as c_int {
        set_error("bad arguments");
        return std::ptr::null_mut();
    }
    let p = unsafe { &*params };
    let (family, dir, language) = unsafe { (text_of(p.family), path_of(p.dir), text_of(p.language)) };
    let threads = p.threads;
    let made = guarded(|| {
        let (Some(family), Some(dir), Some(language)) = (family, dir, language) else { anyhow::bail!("bad arguments") };
        if threads > 0 {
            // (only the first call of a process can set it: rayon has one pool)
            let _ = rayon::ThreadPoolBuilder::new().num_threads(threads.min(64) as usize).build_global();
        }
        let engine = Engine::load(&family, &dir, &language)?;
        let names = engine.voices().into_iter().map(|v| CString::new(v).unwrap_or_default()).collect();
        Ok(Model { engine, names })
    });
    match made {
        Ok(m) => Box::into_raw(Box::new(m)),
        Err(e) => {
            set_error(&format!("{e:#}"));
            std::ptr::null_mut()
        }
    }
}

unsafe extern "C" fn unload(model: *mut Model) {
    if !model.is_null() {
        let model = unsafe { Box::from_raw(model) };
        let _ = guarded(|| {
            drop(model);
            Ok(())
        });
    }
}

unsafe extern "C" fn model_info(model: *mut Model, out: *mut ModelInfo) -> c_int {
    if model.is_null() || out.is_null() || unsafe { (*out).size } < size_of::<ModelInfo>() as c_int {
        return BAD_ARGS;
    }
    let (m, o) = unsafe { (&*model, &mut *out) };
    o.sample_rate = m.engine.sample_rate() as c_int;
    o.voices = m.names.len() as c_int;
    OK
}

unsafe extern "C" fn voice_name(model: *mut Model, index: c_int) -> *const c_char {
    if model.is_null() || index < 0 {
        return std::ptr::null();
    }
    unsafe { &*model }.names.get(index as usize).map_or(std::ptr::null(), |n| n.as_ptr())
}

/// The caller's callbacks on the thread that decodes: the program's pointer is only handed back to it.
struct Calls {
    chunk: Option<unsafe extern "C" fn(*const f32, i64, *mut c_void) -> c_int>,
    cancel: Option<unsafe extern "C" fn(*mut c_void) -> c_int>,
    user: *mut c_void,
}
unsafe impl Send for Calls {}

unsafe extern "C" fn synthesize(model: *mut Model, params: *const SynthParams, out: *mut Pcm) -> c_int {
    if !out.is_null() {
        unsafe { out.write(Pcm { samples: std::ptr::null_mut(), count: 0, rate: 0 }) };
    }
    if model.is_null() || params.is_null() || unsafe { (*params).size } < size_of::<SynthParams>() as c_int {
        set_error("bad arguments");
        return BAD_ARGS;
    }
    let p = unsafe { &*params };
    let (Some(text), voice) = (unsafe { text_of(p.text) }, unsafe { text_of(p.voice) }) else {
        set_error("bad arguments");
        return BAD_ARGS;
    };
    if p.chunk.is_none() && out.is_null() {
        set_error("bad arguments");
        return BAD_ARGS;
    }
    let m = unsafe { &mut *model };
    let liveliness = if p.liveliness > 0.0 && p.liveliness.is_finite() { p.liveliness.clamp(0.1, 3.0) } else { 1.0 };
    let seed = if p.seed >= 0 { p.seed as u64 } else { random_seed() };
    let calls = Calls { chunk: p.chunk, cancel: p.cancel, user: p.user };
    let stop = AtomicBool::new(false);
    let mut pcm: Vec<f32> = Vec::new();
    let made = guarded(|| {
        let mut sink = |samples: &[f32]| -> bool {
            let calls = &calls;
            if calls.cancel.is_some_and(|c| unsafe { c(calls.user) } != 0) {
                return false;
            }
            match calls.chunk {
                Some(c) => (unsafe { c(samples.as_ptr(), samples.len() as i64, calls.user) }) != 0,
                None => {
                    pcm.extend_from_slice(samples);
                    true
                }
            }
        };
        let mut sink = SendSink(&mut sink);
        m.engine.synthesize(&text, voice.as_deref(), liveliness, seed, &stop, &mut |s: &[f32]| sink.call(s))
    });
    if let Err(e) = made {
        set_error(&format!("{e:#}"));
        return ERROR;
    }
    if stop.load(Ordering::Relaxed) {
        set_error("stopped");
        return CANCELLED;
    }
    if !out.is_null() && p.chunk.is_none() {
        let rate = m.engine.sample_rate() as c_int;
        let count = pcm.len() as i64;
        let samples = Box::into_raw(pcm.into_boxed_slice()) as *mut f32;
        unsafe { out.write(Pcm { samples, count, rate }) };
    }
    OK
}

/// The sink runs on the decoder's thread while the caller's thread makes the speech; it is called by one thread only, and the
/// caller's thread waits for that one before it goes on.
struct SendSink<'a>(&'a mut dyn FnMut(&[f32]) -> bool);
unsafe impl Send for SendSink<'_> {}
impl SendSink<'_> {
    fn call(&mut self, samples: &[f32]) -> bool {
        (self.0)(samples)
    }
}

fn random_seed() -> u64 {
    use std::hash::{BuildHasher, Hasher};
    std::collections::hash_map::RandomState::new().build_hasher().finish()
}

unsafe extern "C" fn free_pcm(pcm: *mut Pcm) {
    if pcm.is_null() {
        return;
    }
    let p = unsafe { &mut *pcm };
    if !p.samples.is_null() && p.count >= 0 {
        drop(unsafe { Box::from_raw(std::ptr::slice_from_raw_parts_mut(p.samples, p.count as usize)) });
    }
    p.samples = std::ptr::null_mut();
    p.count = 0;
}

static API: Api = Api {
    version: 1,
    size: size_of::<Api>() as c_int,
    engine_version,
    last_error,
    load,
    unload,
    model_info,
    voice_name,
    synthesize,
    free_pcm,
};

/// The table of version `version`, NULL for a version this library does not know.
#[unsafe(no_mangle)]
pub extern "C" fn qbvoice_get_api(version: c_int) -> *const Api {
    if version == 1 { &API } else { std::ptr::null() }
}
