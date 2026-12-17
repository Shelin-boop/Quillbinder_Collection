//! A try of a model folder: say <family> <dir> <language> <voice> <out.wav> <text>. Prints the seconds of work and of sound.
use std::sync::atomic::AtomicBool;

fn main() -> anyhow::Result<()> {
    let a: Vec<String> = std::env::args().collect();
    anyhow::ensure!(a.len() == 7, "say <family> <dir> <language> <voice> <out.wav> <text>");
    let t = std::time::Instant::now();
    let mut engine = qbvoice::Engine::load(&a[1], std::path::Path::new(&a[2]), &a[3])?;
    let loaded = t.elapsed().as_secs_f64();
    if a[4] == "?" {
        println!("{}", engine.voices().join(" "));
        return Ok(());
    }
    let t = std::time::Instant::now();
    let mut pcm: Vec<f32> = Vec::new();
    engine.synthesize(&a[6], Some(&a[4]), 1.0, 1, &AtomicBool::new(false), &mut |s| {
        pcm.extend_from_slice(s);
        true
    })?;
    let rate = engine.sample_rate() as u32;
    let mut wav = Vec::with_capacity(44 + pcm.len() * 2);
    let data = (pcm.len() * 2) as u32;
    wav.extend_from_slice(b"RIFF");
    wav.extend_from_slice(&(36 + data).to_le_bytes());
    wav.extend_from_slice(b"WAVEfmt ");
    wav.extend_from_slice(&16u32.to_le_bytes());
    wav.extend_from_slice(&1u16.to_le_bytes());
    wav.extend_from_slice(&1u16.to_le_bytes());
    wav.extend_from_slice(&rate.to_le_bytes());
    wav.extend_from_slice(&(rate * 2).to_le_bytes());
    wav.extend_from_slice(&2u16.to_le_bytes());
    wav.extend_from_slice(&16u16.to_le_bytes());
    wav.extend_from_slice(b"data");
    wav.extend_from_slice(&data.to_le_bytes());
    for s in &pcm {
        wav.extend_from_slice(&((s.clamp(-1.0, 1.0) * 32767.0) as i16).to_le_bytes());
    }
    std::fs::write(&a[5], wav)?;
    println!("load {loaded:.2} s, work {:.2} s, sound {:.2} s", t.elapsed().as_secs_f64(), pcm.len() as f64 / rate as f64);
    Ok(())
}
