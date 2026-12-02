// The style clips of Read Aloud (the jobs of .github/workflows/models-6.yml, 0.100.0).
//
// One program with two modes, both on the engine's public interface (qwen.h; the library is built by tools/get-ai-engine.sh
// at its pinned commit). It is a tool of the release, not part of the program.
//
//   style-clips synth <voicedesign talker.gguf> <tokenizer.gguf> <language> <list.tsv> <out dir>
//       <list.tsv>: one clip per line, four fields separated by a tab: the clip's name, the seed, the voice description with the
//       style description (the instruction), the text to speak. Each clip is written as <out dir>/<name>.wav (mono, 24 kHz,
//       16 bit) and "<name> <seconds>" is printed. The exit code is 0 when every clip was made.
//   style-clips embed <base talker.gguf> <tokenizer.gguf> <list.txt> <out.tsv>
//       <list.txt>: one WAV file (mono, 24 kHz, 16 bit) per line. The speaker embedding of each file (qt_extract_voice_ref: the
//       Base model has the speaker encoder, the VoiceDesign model has not) is written as "<path> TAB <dimension> TAB <values>".
#include "qwen.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

static void put32(std::string &s, uint32_t v) {
    for (int i = 0; i < 4; ++i)
        s.push_back(char((v >> (8 * i)) & 0xff));
}
static void put16(std::string &s, uint16_t v) {
    s.push_back(char(v & 0xff));
    s.push_back(char((v >> 8) & 0xff));
}

static bool writeWav(const std::string &path, const float *x, int n, int rate) {
    std::string h = "RIFF";
    put32(h, 36 + uint32_t(n) * 2);
    h += "WAVEfmt ";
    put32(h, 16);
    put16(h, 1);          // PCM
    put16(h, 1);          // mono
    put32(h, uint32_t(rate));
    put32(h, uint32_t(rate) * 2);
    put16(h, 2);
    put16(h, 16);
    h += "data";
    put32(h, uint32_t(n) * 2);
    std::string body;
    body.reserve(size_t(n) * 2);
    for (int i = 0; i < n; ++i) {
        float v = x[i] * 32767.0f;
        if (v > 32767.0f) v = 32767.0f;
        if (v < -32768.0f) v = -32768.0f;
        put16(body, uint16_t(int16_t(std::lrintf(v))));
    }
    std::ofstream f(path, std::ios::binary);
    f.write(h.data(), std::streamsize(h.size()));
    f.write(body.data(), std::streamsize(body.size()));
    return bool(f);
}

// reads a mono 16 bit WAV file (the files this tool and the job's own checks write): the samples as float in -1 to 1
static bool readWav(const std::string &path, std::vector<float> &out, int &rate) {
    std::ifstream f(path, std::ios::binary);
    if (!f)
        return false;
    std::string d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (d.size() < 44 || d.compare(0, 4, "RIFF") != 0 || d.compare(8, 4, "WAVE") != 0)
        return false;
    size_t pos = 12;
    int channels = 0, bits = 0;
    rate = 0;
    while (pos + 8 <= d.size()) {
        const std::string id = d.substr(pos, 4);
        uint32_t len = 0;
        std::memcpy(&len, d.data() + pos + 4, 4);   // little endian, as every machine this runs on
        const size_t body = pos + 8;
        if (id == "fmt " && body + 16 <= d.size()) {
            uint16_t ch = 0, bi = 0;
            uint32_t sr = 0;
            std::memcpy(&ch, d.data() + body + 2, 2);
            std::memcpy(&sr, d.data() + body + 4, 4);
            std::memcpy(&bi, d.data() + body + 14, 2);
            channels = ch;
            rate = int(sr);
            bits = bi;
        } else if (id == "data") {
            if (channels != 1 || bits != 16 || rate != 24000)
                return false;
            const size_t n = std::min<size_t>(len, d.size() - body) / 2;
            out.resize(n);
            for (size_t i = 0; i < n; ++i) {
                int16_t v = 0;
                std::memcpy(&v, d.data() + body + 2 * i, 2);
                out[i] = float(v) / 32768.0f;
            }
            return true;
        }
        pos = body + len + (len & 1);
    }
    return false;
}

static qt_context *load(const char *talker, const char *codec, const char *wantedType) {
    qt_init_params ip;
    qt_init_default_params(&ip);
    ip.talker_path = talker;
    ip.codec_path = codec;
    ip.device = "CPU";
    qt_context *q = qt_init(&ip);
    if (!q) {
        std::fprintf(stderr, "qt_init failed: %s\n", qt_last_error());
        return nullptr;
    }
    if (std::strcmp(qt_model_type(q), wantedType) != 0) {
        std::fprintf(stderr, "the model is of type %s, not %s\n", qt_model_type(q), wantedType);
        qt_free(q);
        return nullptr;
    }
    return q;
}

static int synth(char **a) {
    qt_context *q = load(a[0], a[1], "voice_design");
    if (!q)
        return 1;
    std::ifstream list(a[3]);
    if (!list) {
        std::fprintf(stderr, "cannot read %s\n", a[3]);
        qt_free(q);
        return 1;
    }
    const std::string outDir = a[4];
    std::string line;
    int n = 0, failed = 0;
    while (std::getline(list, line)) {
        if (line.empty())
            continue;
        ++n;
        size_t t[3];
        t[0] = line.find('\t');
        t[1] = t[0] == std::string::npos ? t[0] : line.find('\t', t[0] + 1);
        t[2] = t[1] == std::string::npos ? t[1] : line.find('\t', t[1] + 1);
        if (t[2] == std::string::npos) {
            std::fprintf(stderr, "bad line %d\n", n);
            ++failed;
            continue;
        }
        const std::string name = line.substr(0, t[0]);
        const long long seed = std::atoll(line.substr(t[0] + 1, t[1] - t[0] - 1).c_str());
        const std::string instruct = line.substr(t[1] + 1, t[2] - t[1] - 1), text = line.substr(t[2] + 1);
        qt_tts_params p;
        qt_tts_default_params(&p);
        p.text = text.c_str();
        p.lang = a[2];
        p.instruct = instruct.c_str();
        p.seed = seed;
        p.max_new_tokens = 12 * 30;   // 30 s at 12 Hz: a clip never needs more, a runaway ends here
        qt_audio out{};
        const qt_status st = qt_synthesize(q, &p, &out);
        if (st != QT_STATUS_OK || !out.samples || out.n_samples <= 0 || out.sample_rate != 24000 || out.channels != 1) {
            std::fprintf(stderr, "%s: synthesis failed (%d): %s\n", name.c_str(), int(st), qt_last_error());
            qt_audio_free(&out);
            ++failed;
            continue;
        }
        if (!writeWav(outDir + "/" + name + ".wav", out.samples, out.n_samples, out.sample_rate)) {
            std::fprintf(stderr, "%s: cannot write\n", name.c_str());
            ++failed;
        } else {
            std::printf("%s %.2f s\n", name.c_str(), double(out.n_samples) / out.sample_rate);
            std::fflush(stdout);
        }
        qt_audio_free(&out);
    }
    qt_free(q);
    return failed ? 1 : 0;
}

static int embed(char **a) {
    qt_context *q = load(a[0], a[1], "base");
    if (!q)
        return 1;
    std::ifstream list(a[2]);
    if (!list) {
        std::fprintf(stderr, "cannot read %s\n", a[2]);
        qt_free(q);
        return 1;
    }
    std::ofstream out(a[3]);
    std::string path;
    int failed = 0;
    while (std::getline(list, path)) {
        if (path.empty())
            continue;
        std::vector<float> x;
        int rate = 0;
        if (!readWav(path, x, rate) || x.empty()) {
            std::fprintf(stderr, "%s: not a mono 24 kHz 16 bit WAV file\n", path.c_str());
            ++failed;
            continue;
        }
        qt_voice_ref ref{};
        const qt_status st = qt_extract_voice_ref(q, x.data(), int(x.size()), &ref);
        if (st != QT_STATUS_OK || !ref.ref_spk_emb || ref.ref_spk_dim <= 0) {
            std::fprintf(stderr, "%s: no speaker embedding (%d): %s\n", path.c_str(), int(st), qt_last_error());
            qt_voice_ref_free(&ref);
            ++failed;
            continue;
        }
        out << path << '\t' << ref.ref_spk_dim << '\t';
        char buf[32];
        for (int i = 0; i < ref.ref_spk_dim; ++i) {
            std::snprintf(buf, sizeof buf, i ? " %.8g" : "%.8g", double(ref.ref_spk_emb[i]));
            out << buf;
        }
        out << '\n';
        qt_voice_ref_free(&ref);
    }
    qt_free(q);
    return failed ? 1 : 0;
}

int main(int argc, char **argv) {
    if (argc == 7 && std::strcmp(argv[1], "synth") == 0)
        return synth(argv + 2);
    if (argc == 6 && std::strcmp(argv[1], "embed") == 0)
        return embed(argv + 2);
    std::fprintf(stderr,
                 "usage: %s synth <voicedesign talker.gguf> <tokenizer.gguf> <language> <list.tsv> <out dir>\n"
                 "       %s embed <base talker.gguf> <tokenizer.gguf> <list.txt> <out.tsv>\n", argv[0], argv[0]);
    return 2;
}
