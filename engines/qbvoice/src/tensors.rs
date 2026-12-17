//! Reading a safetensors file's tensors as numbers (Pocket TTS' voice states). Adapted from Kyutai's pocket-tts
//! (rust/src/weights.rs, MIT License, see LICENSE-pocket-tts.txt); the sizes the file claims are checked against its length.

use anyhow::{Context, Result, bail};
use std::collections::HashMap;
use std::io::{Read, Seek, SeekFrom};
use std::path::{Path, PathBuf};

struct Info {
    dtype: String,
    shape: Vec<usize>,
    start: u64,
    end: u64,
}

pub struct File {
    path: PathBuf,
    data_start: u64,
    tensors: HashMap<String, Info>,
}

/// More than any header of these files (they have a dozen tensors).
const MAX_HEADER: u64 = 16 * 1024 * 1024;

impl File {
    pub fn open(path: &Path) -> Result<Self> {
        let mut file = std::fs::File::open(path).with_context(|| format!("cannot open {}", path.display()))?;
        let length = file.metadata()?.len();
        let mut len = [0u8; 8];
        file.read_exact(&mut len)?;
        let len = u64::from_le_bytes(len);
        if len > MAX_HEADER || len + 8 > length {
            bail!("{} is not a safetensors file", path.display());
        }
        let mut header = vec![0u8; len as usize];
        file.read_exact(&mut header)?;
        let header: HashMap<String, serde_json::Value> =
            serde_json::from_slice(&header).with_context(|| format!("{} is not a safetensors file", path.display()))?;
        let mut tensors = HashMap::new();
        for (name, value) in header {
            if name == "__metadata__" {
                continue;
            }
            let info = (|| {
                let shape =
                    value.get("shape")?.as_array()?.iter().map(|d| d.as_u64().map(|d| d as usize)).collect::<Option<Vec<_>>>()?;
                let offsets = value.get("data_offsets")?.as_array()?;
                Some(Info {
                    dtype: value.get("dtype")?.as_str()?.to_string(),
                    shape,
                    start: offsets.first()?.as_u64()?,
                    end: offsets.get(1)?.as_u64()?,
                })
            })()
            .with_context(|| format!("bad entry {name} in {}", path.display()))?;
            if info.start > info.end || info.end > length - 8 - len {
                bail!("{} is damaged", path.display());
            }
            tensors.insert(name, info);
        }
        Ok(Self { path: path.to_path_buf(), data_start: 8 + len, tensors })
    }

    fn bytes(&self, name: &str) -> Result<(&Info, Vec<u8>)> {
        let info = self.tensors.get(name).with_context(|| format!("no tensor {name}"))?;
        let mut file = std::fs::File::open(&self.path)?;
        file.seek(SeekFrom::Start(self.data_start + info.start))?;
        let mut bytes = vec![0u8; (info.end - info.start) as usize];
        file.read_exact(&mut bytes)?;
        Ok((info, bytes))
    }

    /// A tensor of floats, with as many as its shape says.
    pub fn read_f32(&self, name: &str) -> Result<(Vec<f32>, Vec<usize>)> {
        let (info, bytes) = self.bytes(name)?;
        let values: Vec<f32> = match info.dtype.as_str() {
            "F32" => bytes.as_chunks::<4>().0.iter().map(|b| f32::from_le_bytes(*b)).collect(),
            "BF16" => bytes.as_chunks::<2>().0.iter().map(|b| half::bf16::from_le_bytes(*b).to_f32()).collect(),
            "F16" => bytes.as_chunks::<2>().0.iter().map(|b| half::f16::from_le_bytes(*b).to_f32()).collect(),
            other => bail!("tensor {name} has the type {other}, floats are expected"),
        };
        let wanted = info.shape.iter().try_fold(1usize, |n, d| n.checked_mul(*d));
        if wanted != Some(values.len()) {
            bail!("tensor {name} has another size than it says");
        }
        Ok((values, info.shape.clone()))
    }

    pub fn read_i64(&self, name: &str) -> Result<Vec<i64>> {
        let (info, bytes) = self.bytes(name)?;
        Ok(match info.dtype.as_str() {
            "I64" => bytes.as_chunks::<8>().0.iter().map(|b| i64::from_le_bytes(*b)).collect(),
            "I32" => bytes.as_chunks::<4>().0.iter().map(|b| i32::from_le_bytes(*b) as i64).collect(),
            other => bail!("tensor {name} has the type {other}, whole numbers are expected"),
        })
    }
}
