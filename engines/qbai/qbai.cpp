// libqbai (0.99.0; interface version 4 since the Translation Helper's Hy-MT3): the C interface of the AI engine package
// (src/tools/QbAi.h) over ggml, whisper.cpp, qwentts.cpp (Qwen3-TTS), llama.cpp (language models: language.cpp) and Sonic. Built against the pack of tools/get-ai-engine.sh
// (engines/qbai/CMakeLists.txt); it lies beside those libraries in the package's engine/lib and finds them, and ggml's
// compute modules, in its own folder (RUNPATH $ORIGIN).
#define QBAI_BUILD 1
#include "tools/QbAi.h"
#include "language.h"
#include "output.h"
#include "qbai_parts.h"   // QBAI_PARTS: the versions of the pack's parts (engines/qbai/CMakeLists.txt)

#include <ggml-backend.h>
#include <ggml.h>
#include <llama.h>
#include <qwen.h>
#include <sonic.h>
#include <whisper.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <sys/stat.h>
#include <thread>
#include <vector>

#include <windows.h>

namespace {

// ------------------------------------------------------------------ errors and logs

thread_local std::string t_error;
thread_local std::string t_lastLog;   // the last error line a library logged on this thread (added to a failure's text)

int fail(int status, const std::string &text)
{
    t_error = text;
    if (!t_lastLog.empty() && t_error.find(t_lastLog) == std::string::npos)
        t_error += " (" + t_lastLog + ")";
    return status;
}

bool verbose()
{
    static const bool on = std::getenv("QBAI_LOG") && *std::getenv("QBAI_LOG") && std::strcmp(std::getenv("QBAI_LOG"), "0") != 0;
    return on;
}

void ggmlLog(enum ggml_log_level level, const char *text, void *)
{
    if (!text)
        return;
    if (level == GGML_LOG_LEVEL_ERROR) {
        std::string line(text);
        while (!line.empty() && (line.back() == '\n' || line.back() == ' '))
            line.pop_back();
        if (!line.empty())
            t_lastLog = line;
    }
    if (verbose() || level == GGML_LOG_LEVEL_ERROR)
        std::fputs(text, stderr);
}

void qwenLog(enum qt_log_level level, const char *msg, void *)
{
    if (!msg)
        return;
    if (level == QT_LOG_ERROR)
        t_lastLog = msg;
    if (verbose() || level == QT_LOG_ERROR)
        std::fprintf(stderr, "qwentts: %s\n", msg);
}

// ------------------------------------------------------------------ set-up: the compute modules, once

std::once_flag g_setup;
std::atomic<int> g_threads{0};

std::string ownFolder()
{
    // Windows 0.100.0: the folder of qbai.dll (UTF-8), where the compute modules lie; ggml's default search would look
    // beside quillbinder.exe instead
    HMODULE self = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(&ownFolder), &self))
        return std::string();
    std::wstring w(32768, L'\0');
    const DWORD n = GetModuleFileNameW(self, &w[0], DWORD(w.size()));
    if (n == 0 || n >= w.size())
        return std::string();
    w.resize(n);
    const size_t slash = w.find_last_of(L"\\/");
    if (slash == std::wstring::npos)
        return std::string();
    w.resize(slash);
    const int len = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), int(w.size()), nullptr, 0, nullptr, nullptr);
    std::string out(size_t(len > 0 ? len : 0), '\0');
    if (len > 0)
        WideCharToMultiByte(CP_UTF8, 0, w.c_str(), int(w.size()), &out[0], len, nullptr, nullptr);
    return out;
}

void setup()
{
    std::call_once(g_setup, [] {
        ggml_log_set(ggmlLog, nullptr);
        whisper_log_set(ggmlLog, nullptr);
        qt_log_set(qwenLog, nullptr);
        llama_log_set(ggmlLog, nullptr);
        const std::string dir = ownFolder();
        // the compute modules beside the libraries: the best CPU variant for this processor, Vulkan when it loads
        if (!dir.empty())
            ggml_backend_load_all_from_path(dir.c_str());
        else
            ggml_backend_load_all();
        if (g_threads.load() <= 0) {
            const int cores = int(std::thread::hardware_concurrency());   // (0.104.0, item 220: the program's rule)
            g_threads = cores <= 1 ? 1 : std::max(1, std::min(cores - 1, cores * 3 / 4));
        }
    });
}

// ------------------------------------------------------------------ devices

struct DeviceList {
    std::mutex lock;
    std::vector<qbai_device> list;
    std::vector<ggml_backend_dev_t> devs;   // [0] = the CPU
};
DeviceList g_devices;

void copyText(char *to, size_t size, const char *from)
{
    std::snprintf(to, size, "%s", from ? from : "");
}

void readDevices()
{
    std::lock_guard<std::mutex> g(g_devices.lock);
    g_devices.list.clear();
    g_devices.devs.clear();
    ggml_backend_dev_t cpu = ggml_backend_dev_by_type(GGML_BACKEND_DEVICE_TYPE_CPU);
    qbai_device c{};
    c.index = 0;
    c.type = QBAI_DEVICE_CPU;
    copyText(c.id, sizeof c.id, cpu ? ggml_backend_dev_name(cpu) : "CPU");
    copyText(c.name, sizeof c.name, cpu ? ggml_backend_dev_description(cpu) : "CPU");
    if (cpu) {
        size_t freeB = 0, totalB = 0;
        ggml_backend_dev_memory(cpu, &freeB, &totalB);
        c.memory_free = int64_t(freeB);
        c.memory_total = int64_t(totalB);
    }
    g_devices.list.push_back(c);
    g_devices.devs.push_back(cpu);
    for (size_t i = 0; i < ggml_backend_dev_count(); ++i) {
        ggml_backend_dev_t d = ggml_backend_dev_get(i);
        const enum ggml_backend_dev_type t = ggml_backend_dev_type(d);
        if (t != GGML_BACKEND_DEVICE_TYPE_GPU && t != GGML_BACKEND_DEVICE_TYPE_IGPU)
            continue;
        qbai_device g{};
        g.index = int(g_devices.list.size());
        g.type = t == GGML_BACKEND_DEVICE_TYPE_GPU ? QBAI_DEVICE_GPU : QBAI_DEVICE_IGPU;
        copyText(g.id, sizeof g.id, ggml_backend_dev_name(d));
        copyText(g.name, sizeof g.name, ggml_backend_dev_description(d));
        size_t freeB = 0, totalB = 0;
        ggml_backend_dev_memory(d, &freeB, &totalB);   // Vulkan: the budget of VK_EXT_memory_budget when the driver has it
        g.memory_free = int64_t(freeB);
        g.memory_total = int64_t(totalB);
        g_devices.list.push_back(g);
        g_devices.devs.push_back(d);
    }
}

int deviceCount(int refresh)
{
    setup();
    {
        std::lock_guard<std::mutex> g(g_devices.lock);
        if (!refresh && !g_devices.list.empty())
            return int(g_devices.list.size());
    }
    readDevices();
    std::lock_guard<std::mutex> g(g_devices.lock);
    return int(g_devices.list.size());
}

int deviceGet(int index, qbai_device *out)
{
    deviceCount(0);
    std::lock_guard<std::mutex> g(g_devices.lock);
    if (!out || index < 0 || index >= int(g_devices.list.size()))
        return fail(QBAI_BAD_ARGS, "no such device");
    *out = g_devices.list[size_t(index)];
    return QBAI_OK;
}

ggml_backend_dev_t deviceHandle(int index)
{
    deviceCount(0);
    std::lock_guard<std::mutex> g(g_devices.lock);
    if (index < 0 || index >= int(g_devices.devs.size()))
        return nullptr;
    return g_devices.devs[size_t(index)];
}

// the position of a card among ggml's GPU and IGPU devices (whisper.cpp's gpu_device counts them so)
int gpuOrdinal(int index) { return index - 1; }

void setThreads(int n)
{
    setup();
    g_threads = std::max(1, n);
}

int threads()
{
    setup();
    return std::max(1, g_threads.load());
}

// ------------------------------------------------------------------ models

int64_t fileSize(const char *path)
{
    if (!path || !*path)
        return 0;
    struct _stat64 st{};   // (Windows 0.100.0, audit WINwincode-10) MSVC's stat has a 32-bit size: a model over 2 GiB is 0
    if (_stat64(path, &st) != 0)
        return -1;
    return int64_t(st.st_size);
}

constexpr int64_t kMiB = 1024 * 1024;

// An estimate from the files: what whisper.cpp's own table says for its models (tiny 75 MB -> about 270 MB, small
// 466 MB -> about 850 MB, large 2.9 GB -> about 3.9 GB), for the speech models a margin for the KV cache and the codec's
// decoding. The catalog's figure (memoryMB) wins where it gives one.
int64_t modelMemory(int kind, const char *modelPath, const char *extraPath, int /*device*/)
{
    const int64_t a = fileSize(modelPath), b = fileSize(extraPath);
    if (a <= 0 || b < 0)
        return 0;
    switch (kind) {
    case QBAI_ASR_WHISPER:
        return a + a / 4 + 200 * kMiB;
    case QBAI_TTS_QWEN:
        return (a + b) + (a + b) / 4 + 1024 * kMiB;
    case QBAI_LANGUAGE:
        return a + a / 20 + 512 * kMiB;   // the weights, and room for a text of usual length
    default:
        return 0;
    }
}

} // namespace

// A reference clip as Qwen3-TTS hears it (its speaker and its codes), worked out once per clip and kept for the next sentences
struct QwenVoice {
    uint64_t key = 0;
    size_t samples = 0;
    qt_voice_ref ref{};
};

struct qbai_model {
    int kind = 0;
    int device = 0;
    int threads = 1;
    int64_t bytes = 0;
    whisper_context *whisper = nullptr;
    qt_context *qwen = nullptr;
    qbailang::Model *language = nullptr;
    std::string qwenType;
    std::vector<std::string> voices, languages;
    std::vector<QwenVoice> qwenVoices;   // the last few clips, the newest at the end
};

namespace {

void freeModel(qbai_model *m)
{
    if (!m)
        return;
    if (m->whisper)
        whisper_free(m->whisper);
    for (QwenVoice &v : m->qwenVoices)
        qt_voice_ref_free(&v.ref);
    if (m->qwen)
        qt_free(m->qwen);
    delete m->language;
    delete m;
}

// ISO 639-1 -> the names qwentts.cpp takes ("english"); "" when the model does not list it (then "auto")
std::string qwenLanguage(const qbai_model *m, const char *code)
{
    if (!code || !*code || std::strcmp(code, "auto") == 0)
        return std::string();
    static const char *const map[][2] = {{"en", "english"}, {"de", "german"}, {"fr", "french"}, {"es", "spanish"},
                                         {"it", "italian"}, {"pt", "portuguese"}, {"ru", "russian"}, {"ja", "japanese"},
                                         {"ko", "korean"}, {"zh", "chinese"}};
    std::string name = code;
    for (const auto &p : map)
        if (std::strcmp(code, p[0]) == 0)
            name = p[1];
    for (const std::string &l : m->languages)
        if (l == name)
            return name;
    return std::string();
}

qbai_model *loadWhisper(qbai_model *m, const qbai_load_params *p)
{
    whisper_context_params cp = whisper_context_default_params();
    cp.use_gpu = p->device > 0;
    cp.gpu_device = p->device > 0 ? gpuOrdinal(p->device) : 0;
    cp.flash_attn = p->device > 0;
    m->whisper = whisper_init_from_file_with_params(p->model_path, cp);
    if (!m->whisper) {
        fail(QBAI_ERROR, std::string("whisper.cpp could not load the model ") + p->model_path);
        freeModel(m);
        return nullptr;
    }
    for (int i = 0; i <= whisper_lang_max_id(); ++i)
        if (const char *code = whisper_lang_str(i))
            m->languages.emplace_back(code);
    return m;
}

qbai_model *loadQwen(qbai_model *m, const qbai_load_params *p)
{
    std::string devName = "CPU";
    if (p->device > 0) {
        qbai_device d{};
        if (deviceGet(p->device, &d) != QBAI_OK) {
            freeModel(m);
            return nullptr;
        }
        devName = d.id;
    }
    // 0.104.0 (item 220): qwentts.cpp takes its processor threads from QWENTTS_N_THREADS (the package's one change to its source,
    // tools/get-ai-engine.sh): the program's setting, not half the cores. Read once while the model loads.
    {
        const std::string n = std::to_string(std::max(1, m->threads));
        _putenv_s("QWENTTS_N_THREADS", n.c_str());
    }
    qt_init_params ip;
    qt_init_default_params(&ip);
    ip.talker_path = p->model_path;
    ip.codec_path = p->extra_path;
    ip.device = devName.c_str();
    ip.use_fa = p->device > 0;
    ip.max_batch = 1;   // (codec_chunk_sec is of no use: every sentence is decoded as a stream, see synthQwen)
    m->qwen = qt_init(&ip);
    if (!m->qwen) {
        fail(QBAI_ERROR, std::string("qwentts.cpp could not load the model: ") + qt_last_error());
        freeModel(m);
        return nullptr;
    }
    m->qwenType = qt_model_type(m->qwen) ? qt_model_type(m->qwen) : "";
    for (int i = 0; i < qt_n_speakers(m->qwen); ++i)
        if (const char *s = qt_speaker_name(m->qwen, i))
            m->voices.emplace_back(s);
    for (int i = 0; i < qt_n_languages(m->qwen); ++i)
        if (const char *l = qt_language_name(m->qwen, i))
            m->languages.emplace_back(l);
    return m;
}

qbai_model *loadLanguage(qbai_model *m, const qbai_load_params *p)
{
    ggml_backend_dev_t card = p->device > 0 ? deviceHandle(p->device) : nullptr;
    std::string error;
    m->language = new qbailang::Model;
    if (!m->language->load(p->model_path, card, &error)) {
        fail(QBAI_ERROR, error);
        freeModel(m);
        return nullptr;
    }
    return m;
}

qbai_model *load(const qbai_load_params *p)
{
    setup();
    t_error.clear();
    t_lastLog.clear();
    if (!p || p->size < int(sizeof(qbai_load_params)) || !p->model_path || !*p->model_path) {
        fail(QBAI_BAD_ARGS, "bad load parameters");
        return nullptr;
    }
    if (fileSize(p->model_path) <= 0 || (p->kind == QBAI_TTS_QWEN && fileSize(p->extra_path) <= 0)) {
        fail(QBAI_BAD_ARGS, "a model file is missing or empty");
        return nullptr;
    }
    if (p->device < 0 || p->device >= deviceCount(0)) {
        fail(QBAI_BAD_ARGS, "no such device");
        return nullptr;
    }
    auto *m = new qbai_model;
    m->kind = p->kind;
    m->device = p->device;
    m->threads = p->threads > 0 ? p->threads : threads();
    m->bytes = modelMemory(p->kind, p->model_path, p->extra_path, p->device);
    switch (p->kind) {
    case QBAI_ASR_WHISPER:
        return loadWhisper(m, p);
    case QBAI_TTS_QWEN:
        return loadQwen(m, p);
    case QBAI_LANGUAGE:
        return loadLanguage(m, p);
    default:
        delete m;
        fail(QBAI_BAD_ARGS, "unknown kind of model");
        return nullptr;
    }
}

void unload(qbai_model *m) { freeModel(m); }

int modelInfo(qbai_model *m, qbai_model_info *out)
{
    if (!m || !out || out->size < int(sizeof(qbai_model_info)))
        return fail(QBAI_BAD_ARGS, "bad arguments");
    const int size = out->size;
    std::memset(out, 0, sizeof(qbai_model_info));
    out->size = size;
    out->kind = m->kind;
    out->device = m->device;
    out->bytes = m->bytes;
    out->voices = int(m->voices.size());
    out->languages = int(m->languages.size());
    switch (m->kind) {
    case QBAI_ASR_WHISPER:
        out->sample_rate = WHISPER_SAMPLE_RATE;
        out->multilingual = whisper_is_multilingual(m->whisper);
        copyText(out->type, sizeof out->type, "whisper");
        break;
    case QBAI_TTS_QWEN:
        out->sample_rate = 24000;
        out->multilingual = 1;
        out->voice_clone = m->qwenType == "base" ? 1 : 0;
        copyText(out->type, sizeof out->type, m->qwenType.c_str());
        break;
    case QBAI_LANGUAGE:
        out->multilingual = 1;
        copyText(out->type, sizeof out->type, "language");
        break;
    }
    return QBAI_OK;
}

const char *voiceName(qbai_model *m, int i)
{
    return m && i >= 0 && i < int(m->voices.size()) ? m->voices[size_t(i)].c_str() : nullptr;
}

const char *languageName(qbai_model *m, int i)
{
    return m && i >= 0 && i < int(m->languages.size()) ? m->languages[size_t(i)].c_str() : nullptr;
}

// ------------------------------------------------------------------ ASR

struct WhisperCall {
    const qbai_transcribe_params *p = nullptr;
    int lastSegment = 0;
};

void whisperSegment(whisper_context *ctx, whisper_state *, int n_new, void *user)
{
    auto *c = static_cast<WhisperCall *>(user);
    if (!c->p->segment)
        return;
    const int n = whisper_full_n_segments(ctx);
    for (int i = std::max(0, n - n_new); i < n; ++i)
        c->p->segment(whisper_full_get_segment_text(ctx, i), whisper_full_get_segment_t0(ctx, i) * 10,
                      whisper_full_get_segment_t1(ctx, i) * 10, c->p->user);
}

void whisperProgress(whisper_context *, whisper_state *, int progress, void *user)
{
    auto *c = static_cast<WhisperCall *>(user);
    if (c->p->progress)
        c->p->progress(progress, c->p->user);
}

bool whisperAbort(void *user)
{
    auto *c = static_cast<WhisperCall *>(user);
    return c->p->cancel && c->p->cancel(c->p->user) != 0;
}

int transcribe(qbai_model *m, const float *pcm, int64_t samples, const qbai_transcribe_params *p, char **text)
{
    t_error.clear();
    t_lastLog.clear();
    if (text)
        *text = nullptr;
    if (!m || m->kind != QBAI_ASR_WHISPER || !pcm || samples <= 0 || !p || p->size < int(QBAI_TRANSCRIBE_V1_SIZE))
        return fail(QBAI_BAD_ARGS, "bad arguments");
    // the fields of version 2 count only when the caller's struct reaches them
    const bool v2 = p->size >= int(sizeof(qbai_transcribe_params));
    const int beam = v2 ? p->beam_size : 0;
    WhisperCall call;
    call.p = p;
    whisper_full_params wp = whisper_full_default_params(beam > 1 ? WHISPER_SAMPLING_BEAM_SEARCH : WHISPER_SAMPLING_GREEDY);
    if (beam > 1)
        wp.beam_search.beam_size = beam;
    if (v2) {
        wp.suppress_nst = p->suppress_nst != 0;
        wp.no_timestamps = p->no_timestamps != 0;
        wp.no_context = p->no_context != 0;
    }
    wp.n_threads = m->threads;
    wp.language = p->language && *p->language ? p->language : "auto";
    wp.translate = p->translate != 0;
    wp.initial_prompt = p->prompt;
    wp.print_progress = false;
    wp.print_realtime = false;
    wp.print_special = false;
    wp.print_timestamps = false;
    wp.new_segment_callback = whisperSegment;
    wp.new_segment_callback_user_data = &call;
    wp.progress_callback = whisperProgress;
    wp.progress_callback_user_data = &call;
    wp.abort_callback = whisperAbort;
    wp.abort_callback_user_data = &call;
    const int rc = whisper_full(m->whisper, wp, pcm, int(std::min<int64_t>(samples, INT32_MAX)));
    if (p->cancel && p->cancel(p->user) != 0)
        return fail(QBAI_CANCELLED, "cancelled");
    if (rc != 0)
        return fail(QBAI_ERROR, "whisper.cpp could not transcribe the audio (code " + std::to_string(rc) + ")");
    std::string all;
    const float noSpeechMax = v2 ? p->no_speech_max : 0.f;
    for (int i = 0; i < whisper_full_n_segments(m->whisper); ++i) {
        if (noSpeechMax > 0.f && whisper_full_get_segment_no_speech_prob(m->whisper, i) > noSpeechMax)
            continue;   // most likely no speech: whisper invents text for such stretches
        all += whisper_full_get_segment_text(m->whisper, i);
    }
    if (text) {
        *text = static_cast<char *>(std::malloc(all.size() + 1));
        if (!*text)
            return fail(QBAI_NO_MEMORY, "out of memory");
        std::memcpy(*text, all.c_str(), all.size() + 1);
    }
    return QBAI_OK;
}

void freeText(char *text) { std::free(text); }

int detectLanguage(qbai_model *m, const float *pcm, int64_t samples, const char *const *codes, int count, float *probs)
{
    t_error.clear();
    if (!m || m->kind != QBAI_ASR_WHISPER || !pcm || samples <= 0 || !codes || count <= 0 || !probs)
        return fail(QBAI_BAD_ARGS, "bad arguments");
    if (!whisper_is_multilingual(m->whisper))
        return fail(QBAI_UNSUPPORTED, "the model knows English only");
    if (whisper_pcm_to_mel(m->whisper, pcm, int(std::min<int64_t>(samples, INT32_MAX)), m->threads) != 0)
        return fail(QBAI_ERROR, "whisper.cpp could not read the audio");
    std::vector<float> all(size_t(whisper_lang_max_id()) + 1, 0.f);
    if (whisper_lang_auto_detect(m->whisper, 0, m->threads, all.data()) < 0)
        return fail(QBAI_ERROR, "whisper.cpp could not detect the language");
    for (int i = 0; i < count; ++i) {
        const int id = codes[i] ? whisper_lang_id(codes[i]) : -1;
        probs[i] = id >= 0 && size_t(id) < all.size() ? all[size_t(id)] : 0.f;
    }
    return QBAI_OK;
}

// ------------------------------------------------------------------ PCM helpers

bool putPcm(qbai_pcm *out, const float *data, int64_t n, int rate)
{
    out->samples = static_cast<float *>(std::malloc(size_t(std::max<int64_t>(n, 1)) * sizeof(float)));
    if (!out->samples)
        return false;
    if (n > 0)
        std::memcpy(out->samples, data, size_t(n) * sizeof(float));
    out->count = n;
    out->rate = rate;
    return true;
}

void freePcm(qbai_pcm *pcm)
{
    if (!pcm)
        return;
    std::free(pcm->samples);
    pcm->samples = nullptr;
    pcm->count = 0;
}

std::vector<float> resample(const float *in, int64_t n, int from, int to)
{
    std::vector<float> out;
    if (from == to || from <= 0 || to <= 0) {
        out.assign(in, in + n);
        return out;
    }
    // linear: good enough for a voice reference (the encoders look at the voice, not at the highest frequencies)
    const int64_t m = int64_t(double(n) * to / from);
    out.resize(size_t(std::max<int64_t>(m, 0)));
    for (int64_t i = 0; i < m; ++i) {
        const double x = double(i) * from / to;
        const int64_t a = int64_t(x);
        const double f = x - double(a);
        const float s0 = in[std::min(a, n - 1)], s1 = in[std::min(a + 1, n - 1)];
        out[size_t(i)] = float(s0 + (s1 - s0) * f);
    }
    return out;
}

// ------------------------------------------------------------------ TTS

struct QwenCall {
    const qbai_synth_params *p = nullptr;
    std::atomic<bool> stopped{false};
    std::vector<float> all;   // the pieces, when the caller wants the sentence whole
};

bool qwenCancel(void *user)
{
    auto *c = static_cast<QwenCall *>(user);
    if (c->p->cancel && c->p->cancel(c->p->user) != 0)
        c->stopped = true;
    return c->stopped.load();
}

bool qwenChunk(const float *samples, int n, void *user)
{
    auto *c = static_cast<QwenCall *>(user);
    if (qwenCancel(user))
        return false;
    if (!c->p->chunk) {
        c->all.insert(c->all.end(), samples, samples + n);
        return true;
    }
    if (c->p->chunk(samples, n, c->p->user) == 0) {
        c->stopped = true;
        return false;
    }
    return true;
}

// The clip's speaker and codes, from the last few clips or worked out now; null when that fails (then the clip itself is given).
// Working them out takes a second and more on a processor, and every sentence of a reading has the same clip.
const qt_voice_ref *qwenVoice(qbai_model *m, const std::vector<float> &clip)
{
    uint64_t key = 1469598103934665603ULL;   // FNV-1a over the samples
    const auto *b = reinterpret_cast<const unsigned char *>(clip.data());
    for (size_t i = 0; i < clip.size() * sizeof(float); ++i)
        key = (key ^ b[i]) * 1099511628211ULL;
    for (size_t i = 0; i < m->qwenVoices.size(); ++i)
        if (m->qwenVoices[i].key == key && m->qwenVoices[i].samples == clip.size()) {
            std::rotate(m->qwenVoices.begin() + long(i), m->qwenVoices.begin() + long(i) + 1, m->qwenVoices.end());
            return &m->qwenVoices.back().ref;
        }
    QwenVoice v;
    v.key = key;
    v.samples = clip.size();
    if (qt_extract_voice_ref(m->qwen, clip.data(), int(clip.size()), &v.ref) != QT_STATUS_OK)
        return nullptr;
    if (m->qwenVoices.size() >= 4) {
        qt_voice_ref_free(&m->qwenVoices.front().ref);
        m->qwenVoices.erase(m->qwenVoices.begin());
    }
    m->qwenVoices.push_back(v);
    return &m->qwenVoices.back().ref;
}

int synthQwen(qbai_model *m, const qbai_synth_params *p, qbai_pcm *out)
{
    const qbai_voice *v = p->voice && p->voice->size >= int(sizeof(qbai_voice)) ? p->voice : nullptr;
    qt_tts_params tp;
    qt_tts_default_params(&tp);
    tp.text = p->text;
    const std::string lang = qwenLanguage(m, p->language);
    tp.lang = lang.empty() ? nullptr : lang.c_str();
    tp.seed = p->seed;
    // version 3: the talker's temperature ("liveliness"); unset keeps the library's default
    if (p->size >= int(sizeof(qbai_synth_params)) && p->temperature > 0.0f)
        tp.temperature = p->temperature;
    std::vector<float> clip;
    if (v && v->clip && v->clip_samples > 0) {
        if (m->qwenType != "base")
            return fail(QBAI_UNSUPPORTED, "only a Qwen3-TTS Base model takes a reference clip");
        clip = resample(v->clip, v->clip_samples, v->clip_rate, 24000);
        tp.ref_text = v->clip_text && *v->clip_text ? v->clip_text : nullptr;
        if (const qt_voice_ref *ref = qwenVoice(m, clip)) {
            tp.ref_spk_emb = ref->ref_spk_emb;
            tp.ref_spk_dim = ref->ref_spk_dim;
            if (tp.ref_text) {
                tp.ref_codes = ref->ref_codes;
                tp.ref_T = ref->ref_T;
            }
        } else {
            tp.ref_audio_24k = clip.data();
            tp.ref_n_samples = int(clip.size());
        }
    }
    if (v && v->preset && *v->preset) {
        if (m->qwenType != "custom_voice")
            return fail(QBAI_UNSUPPORTED, "only a Qwen3-TTS CustomVoice model has named speakers");
        tp.speaker = v->preset;
    } else if (m->qwenType == "custom_voice" && !m->voices.empty()) {
        tp.speaker = m->voices.front().c_str();
    }
    if (v && v->instruct && *v->instruct && m->qwenType != "base")
        tp.instruct = v->instruct;
    QwenCall call;
    call.p = p;
    tp.cancel = qwenCancel;
    tp.cancel_user_data = &call;
    // Always as a stream (package version 1.2): the library's way of decoding a sentence whole starts each stretch of it again at the
    // reference clip's end, which is several times the work of the sentence itself and cannot be stopped; a stream decodes every
    // frame once, needs far less memory, and asks for a stop between its pieces.
    tp.on_chunk = qwenChunk;
    tp.on_chunk_user_data = &call;
    // no sentence takes longer than this: five seconds and a fifth of a second for each byte (about three times a slow reading)
    tp.max_new_tokens = std::min(tp.max_new_tokens, qt_duration_sec_to_tokens(m->qwen, 5.0f + 0.2f * float(std::strlen(p->text))));
    qt_audio a = {};
    const qt_status rc = qt_synthesize(m->qwen, &tp, &a);
    if (rc == QT_STATUS_CANCELLED || call.stopped) {
        qt_audio_free(&a);
        return fail(QBAI_CANCELLED, "cancelled");
    }
    if (rc != QT_STATUS_OK) {
        const std::string why = qt_last_error() ? qt_last_error() : "";
        qt_audio_free(&a);
        return fail(rc == QT_STATUS_OOM ? QBAI_NO_MEMORY : rc == QT_STATUS_MODE_INVALID ? QBAI_UNSUPPORTED : QBAI_ERROR,
                    "qwentts.cpp could not speak the text: " + why);
    }
    qt_audio_free(&a);   // (a stream leaves it empty)
    if (!p->chunk && !putPcm(out, call.all.data(), int64_t(call.all.size()), 24000))
        return fail(QBAI_NO_MEMORY, "out of memory");
    return QBAI_OK;
}

int synthesize(qbai_model *m, const qbai_synth_params *p, qbai_pcm *out)
{
    t_error.clear();
    t_lastLog.clear();
    if (out) {
        out->samples = nullptr;
        out->count = 0;
        out->rate = 0;
    }
    if (!m || !p || p->size < int(QBAI_SYNTH_V2_SIZE) || !p->text || !*p->text || (!p->chunk && !out))
        return fail(QBAI_BAD_ARGS, "bad arguments");
    if (m->kind == QBAI_TTS_QWEN)
        return synthQwen(m, p, out);
    return fail(QBAI_BAD_ARGS, "the model does not speak");
}

// ------------------------------------------------------------------ Sonic

} // namespace

struct qbai_stretcher {
    sonicStream stream = nullptr;
    int rate = 0;
};

namespace {

bool readAll(sonicStream s, int rate, qbai_pcm *out)
{
    const int n = sonicSamplesAvailable(s);
    std::vector<float> buf(size_t(std::max(n, 0)));
    int got = n > 0 ? sonicReadFloatFromStream(s, buf.data(), n) : 0;
    return putPcm(out, buf.data(), std::max(got, 0), rate);
}

qbai_stretcher *stretchBeginPitch(int rate, float speed, float pitch)
{
    if (rate <= 0 || !(speed >= 0.5f && speed <= 4.0f)) {
        fail(QBAI_BAD_ARGS, "speed must be between 0.5 and 4.0");
        return nullptr;
    }
    if (!(pitch >= 0.5f && pitch <= 2.0f)) {
        fail(QBAI_BAD_ARGS, "pitch must be between 0.5 and 2.0");
        return nullptr;
    }
    auto *s = new qbai_stretcher;
    s->rate = rate;
    s->stream = sonicCreateStream(rate, 1);
    if (!s->stream) {
        delete s;
        fail(QBAI_NO_MEMORY, "out of memory");
        return nullptr;
    }
    sonicSetSpeed(s->stream, speed);
    sonicSetPitch(s->stream, pitch);
    sonicSetRate(s->stream, 1.0f);
    sonicSetQuality(s->stream, 1);
    return s;
}

qbai_stretcher *stretchBegin(int rate, float speed) { return stretchBeginPitch(rate, speed, 1.0f); }

int stretchFeed(qbai_stretcher *s, const float *pcm, int64_t samples, qbai_pcm *out)
{
    if (!s || !out || (samples > 0 && !pcm))
        return fail(QBAI_BAD_ARGS, "bad arguments");
    for (int64_t done = 0; done < samples;) {
        const int n = int(std::min<int64_t>(samples - done, 1 << 20));
        if (!sonicWriteFloatToStream(s->stream, pcm + done, n))
            return fail(QBAI_NO_MEMORY, "out of memory");
        done += n;
    }
    return readAll(s->stream, s->rate, out) ? QBAI_OK : fail(QBAI_NO_MEMORY, "out of memory");
}

int stretchEnd(qbai_stretcher *s, qbai_pcm *out)
{
    if (!s)
        return fail(QBAI_BAD_ARGS, "bad arguments");
    int rc = QBAI_OK;
    sonicFlushStream(s->stream);
    if (out && !readAll(s->stream, s->rate, out))
        rc = fail(QBAI_NO_MEMORY, "out of memory");
    sonicDestroyStream(s->stream);
    delete s;
    return rc;
}

int stretchPitch(const float *pcm, int64_t samples, int rate, float speed, float pitch, qbai_pcm *out)
{
    if (!out || (samples > 0 && !pcm))
        return fail(QBAI_BAD_ARGS, "bad arguments");
    qbai_stretcher *s = stretchBeginPitch(rate, speed, pitch);
    if (!s)
        return QBAI_BAD_ARGS;
    qbai_pcm first = {}, rest = {};
    int rc = stretchFeed(s, pcm, samples, &first);
    const int rc2 = stretchEnd(s, &rest);
    if (rc == QBAI_OK)
        rc = rc2;
    if (rc != QBAI_OK) {
        freePcm(&first);
        freePcm(&rest);
        return rc;
    }
    std::vector<float> all(first.samples, first.samples + first.count);
    all.insert(all.end(), rest.samples, rest.samples + rest.count);
    freePcm(&first);
    freePcm(&rest);
    return putPcm(out, all.data(), int64_t(all.size()), rate) ? QBAI_OK : fail(QBAI_NO_MEMORY, "out of memory");
}

int stretch(const float *pcm, int64_t samples, int rate, float speed, qbai_pcm *out)
{
    return stretchPitch(pcm, samples, rate, speed, 1.0f, out);
}

// ------------------------------------------------------------------ language models (language.cpp)

int answer(qbai_model *m, const qbai_answer_params *p)
{
    t_error.clear();
    t_lastLog.clear();
    if (!m || !p || p->size < int(sizeof(qbai_answer_params)) || !p->text)
        return fail(QBAI_BAD_ARGS, "bad arguments");
    if (!m->language)
        return fail(QBAI_UNSUPPORTED, "not a language model");
    std::string error;
    const int status = m->language->answer(*p, threads(), &error);
    return status == QBAI_OK || status == QBAI_CANCELLED ? status : fail(status, error);
}

// ------------------------------------------------------------------ the table

const char *engineVersion()
{
    static const std::string v = std::string("qbai 4; ") + QBAI_PARTS;
    return v.c_str();
}

// ------------------------------------------------------------------ the sound output (output.cpp: miniaudio)

qbai_output *outputOpen(int rate, int channels)
{
    std::string err;
    qbaiout::Output *o = qbaiout::open(rate, channels, &err);
    if (!o) {
        fail(QBAI_ERROR, err);
        return nullptr;
    }
    return reinterpret_cast<qbai_output *>(o);
}
int outputWrite(qbai_output *o, const float *pcm, int64_t frames)
{
    return qbaiout::write(reinterpret_cast<qbaiout::Output *>(o), pcm, frames) ? QBAI_OK : fail(QBAI_BAD_ARGS, "bad arguments");
}
int outputPause(qbai_output *o)
{
    if (!o)
        return fail(QBAI_BAD_ARGS, "bad arguments");
    qbaiout::pause(reinterpret_cast<qbaiout::Output *>(o));
    return QBAI_OK;
}
int outputResume(qbai_output *o)
{
    if (!o)
        return fail(QBAI_BAD_ARGS, "bad arguments");
    qbaiout::resume(reinterpret_cast<qbaiout::Output *>(o));
    return QBAI_OK;
}
int outputStop(qbai_output *o)
{
    if (!o)
        return fail(QBAI_BAD_ARGS, "bad arguments");
    qbaiout::stop(reinterpret_cast<qbaiout::Output *>(o));
    return QBAI_OK;
}
void outputClose(qbai_output *o) { qbaiout::close(reinterpret_cast<qbaiout::Output *>(o)); }
int64_t outputPlayed(qbai_output *o) { return qbaiout::played(reinterpret_cast<qbaiout::Output *>(o)); }

const char *lastError() { return t_error.c_str(); }

qbai_api makeApi(int version, int size)
{
    qbai_api a;
    std::memset(&a, 0, sizeof a);
    a.version = version;
    a.size = size;
    a.engine_version = engineVersion;
    a.last_error = lastError;
    a.device_count = deviceCount;
    a.device_get = deviceGet;
    a.set_threads = setThreads;
    a.threads = threads;
    a.model_memory = modelMemory;
    a.load = load;
    a.unload = unload;
    a.model_info = modelInfo;
    a.voice_name = voiceName;
    a.language_name = languageName;
    a.transcribe = transcribe;
    a.free_text = freeText;
    a.synthesize = synthesize;
    a.free_pcm = freePcm;
    a.stretch = stretch;
    a.stretch_begin = stretchBegin;
    a.stretch_feed = stretchFeed;
    a.stretch_end = stretchEnd;
    a.detect_language = detectLanguage;
    a.output_open = outputOpen;
    a.output_write = outputWrite;
    a.output_pause = outputPause;
    a.output_resume = outputResume;
    a.output_stop = outputStop;
    a.output_close = outputClose;
    a.output_played = outputPlayed;
    a.stretch_pitch = stretchPitch;
    a.answer = answer;
    return a;
}

// older callers get the table as they know it (the size says where it ends); version 4 the whole
const qbai_api kApi1 = makeApi(1, int(QBAI_API_V1_SIZE));
const qbai_api kApi2 = makeApi(2, int(QBAI_API_V2_SIZE));
const qbai_api kApi3 = makeApi(3, int(QBAI_API_V3_SIZE));
const qbai_api kApi4 = makeApi(4, int(sizeof(qbai_api)));

} // namespace

extern "C" const qbai_api *qbai_get_api(int version)
{
    if (version < 1 || version > QBAI_API_VERSION)
        return nullptr;
    return version == 1 ? &kApi1 : version == 2 ? &kApi2 : version == 3 ? &kApi3 : &kApi4;
}
