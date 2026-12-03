#!/usr/bin/env python3
"""Kokoro for Read Aloud (release models-7, .github/workflows/models-7.yml): the German voices as ONNX files, and the checks.

  kokoro-export.py export <name> <weights.pth> <voice.pt> <config.json> <out dir>
      loads Kokoro-82M's network (hexgrad's `kokoro` package, KModel with the config of Kokoro-82M) with the weights of a kikiri voice,
      exports it to ONNX (inputs input_ids, style, speed; output waveform; the way kokoro-onnx's export does it), quantizes it to int8
      (onnxruntime's dynamic quantization), turns the voice tensor into the format of the English voices (a NumPy .npz, entry
      <name>.npy, 510 x 1 x 256 float32, stored not compressed) and checks the result with check(). Writes
      <out>/kokoro-de-<name>.int8.onnx, <out>/voices-de-<name>.npz and <out>/check-de-<name>.json. Exit status 1 when a step or a check fails.
  kokoro-export.py check <model.onnx> <voices.npz> <voice> <language> <out.json>
      one synthesis of a fixed sentence (its phonemes are written here: espeak-ng's, mapped as engines/kokoro/phonemize.cpp does it,
      tokens from Kokoro-82M's vocabulary): the length, the loudness (RMS), the peak and the longest run of samples at full scale are
      logged and judged: 1 to 12 s, RMS above 0.01, peak below 0.999, no run of 10 samples at full scale.
  kokoro-export.py selftest      the checks on a made-up signal and the format of a voice file (no model, no torch)

The program's reader (engines/kokoro/npz.cpp) takes only stored entries, so the files are written with np.savez (not savez_compressed).
"""
import io
import json
import os
import sys
import zipfile

SAMPLE_RATE = 24000
STYLE_ROWS = 510
STYLE_DIM = 256

# What the checks speak: the phonemes of one sentence per language, as the program's phonemizer makes them from the text
# (tests/v0100i_tests.cpp keeps the phonemizer's output for these very sentences; the sentence is only a probe, not a test text of anybody's)
PROBES = {
    "en": ("Hello world, this is a test of the reading voice.", "həlˈO wˈɜɹld, ðɪs ɪz ə tˈɛst ʌvðə ɹˈidɪŋ vˈYs."),
    "de": ("Guten Tag, das ist ein Test.", "ɡˈuːtən tˈɑːk, das ɪst In tˈɛst."),
}


def vocab_from(config):
    with open(config, encoding="utf-8") as fh:
        return json.load(fh)["vocab"]


def tokens_of(phonemes, vocab):
    return [vocab[c] for c in phonemes if c in vocab]


def judge(samples):
    """The checks on a mono float signal; returns (values, failures)."""
    import numpy as np
    a = np.asarray(samples, dtype=np.float32)
    seconds = len(a) / SAMPLE_RATE
    rms = float(np.sqrt(np.mean(a ** 2))) if len(a) else 0.0
    peak = float(np.max(np.abs(a))) if len(a) else 0.0
    full = np.abs(a) >= 0.999
    longest = run = 0
    for x in full:
        run = run + 1 if x else 0
        longest = max(longest, run)
    values = {"seconds": round(seconds, 3), "rms": round(rms, 4), "peak": round(peak, 4), "longestFullScaleRun": longest}
    failures = []
    if not 1.0 <= seconds <= 12.0:
        failures.append("length %.2f s is outside 1 .. 12 s" % seconds)
    if rms <= 0.01:
        failures.append("RMS %.4f is not above 0.01 (silent)" % rms)
    if peak >= 0.999:
        failures.append("peak %.4f clips" % peak)
    if longest >= 10:
        failures.append("a run of %d samples at full scale" % longest)
    return values, failures


def read_voices(path):
    import numpy as np
    z = np.load(path)
    return {n: z[n] for n in z.files}


def write_voice_npz(path, name, tensor):
    """A voice file the program's reader takes: one stored <name>.npy of 510 x 1 x 256 float32."""
    import numpy as np
    a = np.asarray(tensor, dtype="<f4")
    if a.shape == (STYLE_ROWS, STYLE_DIM):
        a = a.reshape(STYLE_ROWS, 1, STYLE_DIM)
    if a.shape != (STYLE_ROWS, 1, STYLE_DIM):
        raise SystemExit("voice %s has the shape %s, not (510, 1, 256)" % (name, a.shape))
    buf = io.BytesIO()
    np.save(buf, a)
    with zipfile.ZipFile(path, "w", zipfile.ZIP_STORED) as z:
        z.writestr(name + ".npy", buf.getvalue())


def synthesize(model, voices, voice, tokens, speed=1.0):
    import numpy as np
    import onnxruntime as ort
    sess = ort.InferenceSession(model, providers=["CPUExecutionProvider"])
    names = {i.name: i for i in sess.get_inputs()}
    ids = [n for n in names if n not in ("style", "speed")][0]
    style = voices[voice][min(len(tokens), len(voices[voice]) - 1)].reshape(1, STYLE_DIM).astype(np.float32)
    speed_type = names["speed"].type
    sp = np.array([speed], dtype=np.int32 if "int32" in speed_type else np.int64 if "int64" in speed_type else np.float32)
    out = sess.run(None, {ids: np.array([[0] + tokens + [0]], dtype=np.int64), "style": style, "speed": sp})[0]
    return np.asarray(out).reshape(-1)


def check(model, voices_path, voice, language, out_json, config=None):
    here = os.path.dirname(os.path.abspath(__file__))
    config = config or os.path.join(here, "kokoro-config.json")
    vocab = vocab_from(config)
    text, phonemes = PROBES[language]
    tokens = tokens_of(phonemes, vocab)
    voices = read_voices(voices_path)
    if voice not in voices:
        print("FAIL voice %s is not in %s (has %s)" % (voice, voices_path, sorted(voices)[:5]))
        return 1
    audio = synthesize(model, voices, voice, tokens)
    values, failures = judge(audio)
    values.update({"voice": voice, "language": language, "tokens": len(tokens), "text": text})
    print("check %s/%s: %s" % (language, voice, json.dumps(values)))
    for f in failures:
        print("FAIL", f)
    with open(out_json, "w", encoding="utf-8") as fh:
        json.dump({"values": values, "failures": failures}, fh, indent=1)
    return 1 if failures else 0


def export(name, weights, voice_pt, config, out):
    import numpy as np
    import torch
    from kokoro.model import KModel, KModelForONNX
    from onnxruntime.quantization import QuantType, quantize_dynamic
    os.makedirs(out, exist_ok=True)
    fp32 = os.path.join(out, "kokoro-de-%s.fp32.onnx" % name)
    int8 = os.path.join(out, "kokoro-de-%s.int8.onnx" % name)
    with open(config, encoding="utf-8") as fh:
        cfg = json.load(fh)
    # hexgrad's network with the voice's weights; disable_complex: the export cannot take complex numbers
    kmodel = KModel(repo_id="hexgrad/Kokoro-82M", config=cfg, model=weights, disable_complex=True).eval()
    wrapper = KModelForONNX(kmodel).eval()
    ids = torch.LongTensor([[0] + [int(i) for i in torch.randint(1, 100, (48,))] + [0]])
    style = torch.randn(1, STYLE_DIM)
    speed = torch.tensor([1.0], dtype=torch.float32)
    with torch.no_grad():
        torch.onnx.export(wrapper, args=(ids, style, speed), f=fp32, export_params=True, input_names=["input_ids", "style", "speed"],
                          output_names=["waveform", "duration"], opset_version=20,
                          dynamic_axes={"input_ids": {1: "input_ids_len"}, "waveform": {0: "num_samples"}},
                          do_constant_folding=True, dynamo=False)
    print("exported", fp32, os.path.getsize(fp32), "bytes")
    try:   # the quantizer's advice: shape inference and optimization first (a model it cannot prepare is quantized as it is)
        from onnxruntime.quantization.shape_inference import quant_pre_process
        pre = fp32 + ".pre"
        quant_pre_process(fp32, pre, skip_symbolic_shape=True)
        os.replace(pre, fp32)
    except Exception as e:   # noqa: BLE001
        print("quant_pre_process skipped:", e)
    quantize_dynamic(fp32, int8, weight_type=QuantType.QInt8)
    print("quantized", int8, os.path.getsize(int8), "bytes")
    pack = torch.load(voice_pt, map_location="cpu", weights_only=True)
    voices_out = os.path.join(out, "voices-de-%s.npz" % name)
    write_voice_npz(voices_out, name, pack.numpy() if hasattr(pack, "numpy") else np.asarray(pack))
    # the fp32 file only for the comparison with the int8 file: the same sentence, the same voice
    vocab = cfg["vocab"]
    tokens = tokens_of(PROBES["de"][1], vocab)
    voices = read_voices(voices_out)
    a32 = synthesize(fp32, voices, name, tokens)
    a8 = synthesize(int8, voices, name, tokens)
    n = min(len(a32), len(a8))
    v32, _ = judge(a32)
    print("fp32:", json.dumps(v32), " int8 length differs by %d samples" % abs(len(a32) - len(a8)),
          " correlation %.3f" % float(np.corrcoef(a32[:n], a8[:n])[0, 1]) if n > 1 else "")
    os.remove(fp32)
    return check(int8, voices_out, name, "de", os.path.join(out, "check-de-%s.json" % name), config)


def selftest():
    import numpy as np
    t = np.arange(SAMPLE_RATE * 2) / SAMPLE_RATE
    good = 0.3 * np.sin(2 * np.pi * 220 * t)
    values, failures = judge(good)
    assert not failures, (values, failures)
    assert judge(np.zeros(SAMPLE_RATE * 2))[1], "silence passes"
    assert judge(np.clip(good * 10, -1, 1))[1], "clipping passes"
    assert judge(good[:1000])[1], "a very short signal passes"
    path = os.path.join(os.environ.get("TMPDIR", "/tmp"), "kokoro-selftest.npz")
    write_voice_npz(path, "x", np.zeros((STYLE_ROWS, STYLE_DIM)))
    with zipfile.ZipFile(path) as z:
        assert [(i.filename, i.compress_type) for i in z.infolist()] == [("x.npy", zipfile.ZIP_STORED)]
    assert read_voices(path)["x"].shape == (STYLE_ROWS, 1, STYLE_DIM)
    os.remove(path)
    print("selftest ok")
    return 0


def main(argv):
    if len(argv) >= 2 and argv[1] == "selftest":
        return selftest()
    if len(argv) == 7 and argv[1] == "export":
        return export(*argv[2:])
    if len(argv) in (7, 8) and argv[1] == "check":
        return check(*argv[2:])
    print(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
