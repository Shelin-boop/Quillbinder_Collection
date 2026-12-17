// A stand-in for libqbvoice (tools/QbVoice.h) for the suites: no model, no computation. A model is a folder with a file
// model.safetensors or model.q8.gguf (one that begins with "FAIL" is refused as damaged) and voices voice-<name>.safetensors; a text
// makes 2400 samples (a tenth of a second) per word, all of the value 0.25. QBVOICE_FAKE_SLOW_MS: each text takes so long, and the
// caller's cancel is asked meanwhile. qbvoice_fake_last() tells what the last call got.
#define QBVOICE_BUILD
#include "tools/QbVoice.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#if defined(_WIN32)
#define EXPORT extern "C" __declspec(dllexport)
#else
#define EXPORT extern "C" __attribute__((visibility("default")))
#endif

struct qbvoice_model {
    std::string family, language;
    std::vector<std::string> voices;
};

namespace {

thread_local std::string g_error;
std::string g_last, g_lastText;

int fail(const std::string &why)
{
    g_error = why;
    return QBVOICE_ERROR;
}

const char *engineVersion() { return "qbvoice fake"; }
const char *lastError() { return g_error.c_str(); }

qbvoice_model *load(const qbvoice_load_params *p)
{
    namespace fs = std::filesystem;
    if (!p || p->size < int(sizeof *p) || !p->dir || !p->family || !p->language) {
        fail("bad arguments");
        return nullptr;
    }
    const fs::path dir = fs::u8path(p->dir);
    std::error_code ec;
    fs::path weights = dir / (std::string(p->family) == "phonon" ? "model.q8.gguf" : "model.safetensors");
    if (!fs::exists(weights, ec)) {
        fail("there are no weights in the model's folder");
        return nullptr;
    }
    char head[4] = {};
    std::ifstream(weights, std::ios::binary).read(head, 4);
    if (std::memcmp(head, "FAIL", 4) == 0) {
        fail("the weights are damaged (fake)");
        return nullptr;
    }
    auto *m = new qbvoice_model;
    m->family = p->family;
    m->language = p->language;
    for (const auto &e : fs::directory_iterator(dir, ec)) {
        const std::string n = e.path().filename().u8string();
        if (n.rfind("voice-", 0) == 0 && n.size() > 18 && n.compare(n.size() - 12, 12, ".safetensors") == 0)
            m->voices.push_back(n.substr(6, n.size() - 18));
    }
    std::sort(m->voices.begin(), m->voices.end());
    if (m->voices.empty()) {
        delete m;
        fail("there are no voices in the model's folder");
        return nullptr;
    }
    return m;
}

void unload(qbvoice_model *m) { delete m; }

int modelInfo(qbvoice_model *m, qbvoice_model_info *out)
{
    if (!m || !out)
        return QBVOICE_BAD_ARGS;
    out->sample_rate = 24000;
    out->voices = int(m->voices.size());
    return QBVOICE_OK;
}

const char *voiceName(qbvoice_model *m, int i) { return m && i >= 0 && i < int(m->voices.size()) ? m->voices[size_t(i)].c_str() : nullptr; }

int synthesize(qbvoice_model *m, const qbvoice_synth_params *p, qbvoice_pcm *out)
{
    if (out)
        *out = qbvoice_pcm{nullptr, 0, 0};
    if (!m || !p || p->size < int(sizeof *p) || !p->text || (!p->chunk && !out))
        return QBVOICE_BAD_ARGS;
    const std::string voice = p->voice ? p->voice : m->voices.front();
    if (std::find(m->voices.begin(), m->voices.end(), voice) == m->voices.end())
        return fail("no voice named " + voice);
    char line[256];
    std::snprintf(line, sizeof line, "%s|%s|%s|%.2f|%lld", m->family.c_str(), m->language.c_str(), voice.c_str(), double(p->liveliness), (long long)(p->seed));
    g_last = line;
    g_lastText = p->text;
    const char *slow = std::getenv("QBVOICE_FAKE_SLOW_MS");
    const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(slow ? std::atoi(slow) : 0);
    do {
        if (p->cancel && p->cancel(p->user))
            return QBVOICE_CANCELLED;
        if (std::chrono::steady_clock::now() < end)
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
    } while (std::chrono::steady_clock::now() < end);
    int64_t words = 0;
    bool in = false;
    for (const char *c = p->text; *c; ++c) {
        const bool blank = *c == ' ' || *c == '\n' || *c == '\t';
        if (!blank && !in)
            ++words;
        in = !blank;
    }
    // (rc8, item 221) QBVOICE_FAKE_SILENT=<n>: the next n texts come back as silence of their length, as a model that gave no
    // speech for a one-word sentence (Qwen3-TTS 0.6B "Sí.", Pocket TTS "Ja.")
    static int silentLeft = 0;
    static std::string silentSet;
    const char *n = std::getenv("QBVOICE_FAKE_SILENT");
    if (std::string(n ? n : "") != silentSet) { // (a new value counts anew)
        silentSet = n ? n : "";
        silentLeft = n ? std::atoi(n) : 0;
    }
    const bool silent = silentLeft > 0;
    if (silent)
        --silentLeft;
    std::vector<float> pcm(size_t(words * 2400), silent ? 0.0f : 0.25f);
    if (p->chunk)
        return p->chunk(pcm.data(), int64_t(pcm.size()), p->user) ? QBVOICE_OK : QBVOICE_CANCELLED;
    out->samples = static_cast<float *>(std::malloc(std::max<size_t>(1, pcm.size()) * sizeof(float)));
    std::copy(pcm.begin(), pcm.end(), out->samples);
    out->count = int64_t(pcm.size());
    out->rate = 24000;
    return QBVOICE_OK;
}

void freePcm(qbvoice_pcm *p)
{
    if (!p)
        return;
    std::free(p->samples);
    p->samples = nullptr;
    p->count = 0;
}

const qbvoice_api g_api = {1, int(sizeof(qbvoice_api)), engineVersion, lastError, load, unload, modelInfo, voiceName, synthesize, freePcm};

} // namespace

EXPORT const qbvoice_api *qbvoice_get_api(int version) { return version == 1 ? &g_api : nullptr; }
// "<family>|<language>|<voice>|<liveliness>|<seed>" of the last text, and the text
EXPORT const char *qbvoice_fake_last() { return g_last.c_str(); }
EXPORT const char *qbvoice_fake_last_text() { return g_lastText.c_str(); }
