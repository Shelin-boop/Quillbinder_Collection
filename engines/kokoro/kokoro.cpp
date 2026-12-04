// libqbkokoro: Kokoro-82M through ONNX Runtime, behind the C interface of src/tools/QbKokoro.h (0.100.0, Read Aloud on computers that
// are too slow or have too little memory for Qwen3-TTS). Text -> phonemes (espeak-ng) -> tokens -> the model with the voice's style row
// and the speed -> PCM. No Qt in here: the program opens this library with QLibrary; Windows and Android build the same source (dlopen
// and LoadLibrary behind `OpenLib`, ONNX Runtime's and espeak-ng's C interfaces only).
#define QBKOKORO_BUILD 1
#include "tools/QbKokoro.h"

#include "npz.h"
#include "phonemize.h"
#include "vocab.h"

#include "third_party/onnxruntime/onnxruntime_c_api.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <exception>
#include <fstream>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#if defined(_WIN32)
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace {

thread_local std::string g_error;

void setError(const std::string &e) { g_error = e; }

// ---- the ONNX Runtime library, opened once per path and never closed (its threads may still wind down)
struct Runtime {
    void *handle = nullptr;
    const OrtApi *api = nullptr;
};

void *OpenLib(const char *path, std::string *why)
{
#if defined(_WIN32)
    // (Windows 0.100.0: the path is UTF-8; LoadLibraryA would read it in the system's code page)
    std::wstring w;
    const int n = MultiByteToWideChar(CP_UTF8, 0, path, -1, nullptr, 0);
    w.resize(size_t(n > 0 ? n - 1 : 0));
    if (n > 0)
        MultiByteToWideChar(CP_UTF8, 0, path, -1, &w[0], n);
    void *h = reinterpret_cast<void *>(LoadLibraryExW(w.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS));
    if (!h && why)
        *why = "LoadLibrary failed";
    return h;
#else
    void *h = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (!h && why) {
        const char *e = dlerror();
        *why = e ? e : "dlopen failed";
    }
    return h;
#endif
}

void *Symbol(void *h, const char *name)
{
#if defined(_WIN32)
    return reinterpret_cast<void *>(GetProcAddress(reinterpret_cast<HMODULE>(h), name));
#else
    return dlsym(h, name);
#endif
}

Runtime *openRuntime(const std::string &path)
{
    static std::mutex m;
    static std::unordered_map<std::string, std::unique_ptr<Runtime>> opened;
    std::lock_guard<std::mutex> g(m);
    auto it = opened.find(path);
    if (it != opened.end())
        return it->second.get();
    std::string why;
    void *h = OpenLib(path.c_str(), &why);
    if (!h) {
        setError("ONNX Runtime cannot be loaded from " + path + ": " + why);
        return nullptr;
    }
    using GetBase = const OrtApiBase *(ORT_API_CALL *)();
    auto getBase = reinterpret_cast<GetBase>(Symbol(h, "OrtGetApiBase"));
    const OrtApiBase *base = getBase ? getBase() : nullptr;
    const OrtApi *api = nullptr;
    for (int v = ORT_API_VERSION; base && !api && v >= 16; --v)   // the structure only grows
        api = base->GetApi(uint32_t(v));
    if (!api) {
        setError("the ONNX Runtime library does not offer the interface this engine needs");
        return nullptr;
    }
    auto r = std::make_unique<Runtime>();
    r->handle = h;
    r->api = api;
    Runtime *raw = r.get();
    opened[path] = std::move(r);
    return raw;
}

} // namespace

struct qbkokoro_model {
    Runtime *rt = nullptr;
    OrtEnv *env = nullptr;
    OrtSession *session = nullptr;
    OrtMemoryInfo *memory = nullptr;
    std::string tokensName, styleName, speedName, outputName;
    ONNXTensorElementDataType speedType = ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT;
    std::vector<qbkokoro::Voice> voices;
    std::string espeakData;
    int64_t bytes = 0;
    std::string error;

    bool check(OrtStatus *st)
    {
        if (!st)
            return true;
        error = rt->api->GetErrorMessage(st);
        rt->api->ReleaseStatus(st);
        return false;
    }
    ~qbkokoro_model()
    {
        if (!rt)
            return;
        if (session)
            rt->api->ReleaseSession(session);
        if (memory)
            rt->api->ReleaseMemoryInfo(memory);
        if (env)
            rt->api->ReleaseEnv(env);
    }
};

namespace {

bool inputInfo(qbkokoro_model *m, size_t index, std::string *name, ONNXTensorElementDataType *type)
{
    const OrtApi *a = m->rt->api;
    OrtAllocator *alloc = nullptr;
    if (!m->check(a->GetAllocatorWithDefaultOptions(&alloc)))
        return false;
    char *n = nullptr;
    if (!m->check(a->SessionGetInputName(m->session, index, alloc, &n)))
        return false;
    *name = n;
    alloc->Free(alloc, n);
    OrtTypeInfo *ti = nullptr;
    if (!m->check(a->SessionGetInputTypeInfo(m->session, index, &ti)))
        return false;
    const OrtTensorTypeAndShapeInfo *tsi = nullptr;
    const bool ok = m->check(a->CastTypeInfoToTensorInfo(ti, &tsi)) && tsi && m->check(a->GetTensorElementType(tsi, type));
    a->ReleaseTypeInfo(ti);
    return ok;
}

bool fileSize(const std::string &path, int64_t *size)
{
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f)
        return false;
    *size = int64_t(f.tellg());
    return true;
}

// ---- the C interface
const char *c_engine_version()
{
    static std::string v = "qbkokoro 1; espeak-ng " + qbkokoro::espeakVersion() + "; ONNX Runtime " + std::to_string(ORT_API_VERSION) + " (API)";
    return v.c_str();
}
const char *c_last_error() { return g_error.c_str(); }

// No exception leaves this library (the program calls it from a worker thread: an exception there ends the whole program).
int c_phonemize_impl(const char *data, const char *language, const char *text, char **out)
{
    g_error.clear();
    if (!data || !language || !text || !out)
        return QBKOKORO_BAD_ARGS;
    std::string ph, err;
    if (!qbkokoro::phonemize(data, language, text, &ph, &err)) {
        setError(err);
        return QBKOKORO_ERROR;
    }
    *out = static_cast<char *>(std::malloc(ph.size() + 1));
    if (!*out)
        return QBKOKORO_ERROR;
    std::memcpy(*out, ph.c_str(), ph.size() + 1);
    return QBKOKORO_OK;
}
int c_phonemize(const char *data, const char *language, const char *text, char **out)
{
    try {
        return c_phonemize_impl(data, language, text, out);
    } catch (const std::exception &e) {
        setError(std::string("phonemizing failed: ") + e.what());
    } catch (...) {
        setError("phonemizing failed");
    }
    return QBKOKORO_ERROR;
}
void c_free_text(char *t) { std::free(t); }

qbkokoro_model *c_load_impl(const qbkokoro_load_params *p)
{
    g_error.clear();
    if (!p || p->size < int(offsetof(qbkokoro_load_params, threads)) || !p->model_path || !p->voices_path || !p->espeak_data || !p->ort_library) {
        setError("load: missing arguments");
        return nullptr;
    }
    auto m = std::make_unique<qbkokoro_model>();
    m->rt = openRuntime(p->ort_library);
    if (!m->rt)
        return nullptr;
    std::string err;
    if (!qbkokoro::readVoices(p->voices_path, &m->voices, &err)) {
        setError(err);
        return nullptr;
    }
    m->espeakData = p->espeak_data;
    fileSize(p->model_path, &m->bytes);
    const OrtApi *a = m->rt->api;
    if (!m->check(a->CreateEnv(ORT_LOGGING_LEVEL_ERROR, "qbkokoro", &m->env))) {
        setError(m->error);
        return nullptr;
    }
    OrtSessionOptions *opts = nullptr;
    if (!m->check(a->CreateSessionOptions(&opts))) {
        setError(m->error);
        return nullptr;
    }
    int threads = p->size >= int(sizeof(qbkokoro_load_params)) ? p->threads : 0;
    if (threads <= 0)
        threads = int(std::min(4u, std::max(1u, std::thread::hardware_concurrency())));
    m->check(a->SetIntraOpNumThreads(opts, threads));
    m->check(a->SetInterOpNumThreads(opts, 1));
    m->check(a->SetSessionGraphOptimizationLevel(opts, ORT_ENABLE_ALL));
#if defined(_WIN32)
    std::wstring wpath;
    {
        const int n = MultiByteToWideChar(CP_UTF8, 0, p->model_path, -1, nullptr, 0);
        wpath.resize(size_t(n > 0 ? n - 1 : 0));
        MultiByteToWideChar(CP_UTF8, 0, p->model_path, -1, &wpath[0], n);
    }
    const bool ok = m->check(a->CreateSession(m->env, wpath.c_str(), opts, &m->session));
#else
    const bool ok = m->check(a->CreateSession(m->env, p->model_path, opts, &m->session));
#endif
    a->ReleaseSessionOptions(opts);
    if (!ok) {
        setError("the model cannot be loaded: " + m->error);
        return nullptr;
    }
    if (!m->check(a->CreateCpuMemoryInfo(OrtArenaAllocator, OrtMemTypeDefault, &m->memory))) {
        setError(m->error);
        return nullptr;
    }
    // the inputs by what they are: kokoro-onnx's file has "tokens", "style" and "speed", the ONNX Community's "input_ids", "style" and "speed"
    size_t nIn = 0;
    if (!m->check(a->SessionGetInputCount(m->session, &nIn)) || nIn != 3) {
        setError("the model does not have the three inputs of Kokoro (tokens, style, speed)");
        return nullptr;
    }
    for (size_t i = 0; i < nIn; ++i) {
        std::string name;
        ONNXTensorElementDataType type = ONNX_TENSOR_ELEMENT_DATA_TYPE_UNDEFINED;
        if (!inputInfo(m.get(), i, &name, &type)) {
            setError(m->error);
            return nullptr;
        }
        if (name == "style")
            m->styleName = name;
        else if (name == "speed") {
            m->speedName = name;
            m->speedType = type;
        } else
            m->tokensName = name;
    }
    if (m->tokensName.empty() || m->styleName.empty() || m->speedName.empty()) {
        setError("the model's inputs are not tokens, style and speed");
        return nullptr;
    }
    // the output by its name ("waveform": this project's export and the ONNX Community's file; "audio": kokoro-onnx's), or the only one;
    // it must be float32
    OrtAllocator *alloc = nullptr;
    size_t nOut = 0;
    if (!m->check(a->GetAllocatorWithDefaultOptions(&alloc)) || !m->check(a->SessionGetOutputCount(m->session, &nOut))) {
        setError(m->error);
        return nullptr;
    }
    size_t outIndex = nOut;
    for (size_t i = 0; i < nOut && i < 16; ++i) {
        char *outName = nullptr;
        if (!m->check(a->SessionGetOutputName(m->session, i, alloc, &outName))) {
            setError(m->error);
            return nullptr;
        }
        const std::string n = outName;
        alloc->Free(alloc, outName);
        if (n == "waveform" || n == "audio") {
            outIndex = i;
            m->outputName = n;
            break;
        }
    }
    if (outIndex == nOut && nOut == 1) {
        char *outName = nullptr;
        if (!m->check(a->SessionGetOutputName(m->session, 0, alloc, &outName))) {
            setError(m->error);
            return nullptr;
        }
        m->outputName = outName;
        alloc->Free(alloc, outName);
        outIndex = 0;
    }
    if (outIndex >= nOut) {
        setError("the model has no output named waveform or audio");
        return nullptr;
    }
    OrtTypeInfo *ti = nullptr;
    const OrtTensorTypeAndShapeInfo *tsi = nullptr;
    ONNXTensorElementDataType outType = ONNX_TENSOR_ELEMENT_DATA_TYPE_UNDEFINED;
    const bool typeOk = m->check(a->SessionGetOutputTypeInfo(m->session, outIndex, &ti)) &&
                        m->check(a->CastTypeInfoToTensorInfo(ti, &tsi)) && tsi && m->check(a->GetTensorElementType(tsi, &outType));
    if (ti)
        a->ReleaseTypeInfo(ti);
    if (!typeOk) {
        setError(m->error.empty() ? "the model's output is not a tensor" : m->error);
        return nullptr;
    }
    if (outType != ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT) {
        setError("the model's audio output is not float32");
        return nullptr;
    }
    return m.release();
}

qbkokoro_model *c_load(const qbkokoro_load_params *p)
{
    try {
        return c_load_impl(p);
    } catch (const std::exception &e) {
        setError(std::string("the model cannot be loaded: ") + e.what());
    } catch (...) {
        setError("the model cannot be loaded");
    }
    return nullptr;
}

void c_unload(qbkokoro_model *m) { delete m; }

int c_model_info(qbkokoro_model *m, qbkokoro_model_info *out)
{
    if (!m || !out || out->size < int(offsetof(qbkokoro_model_info, bytes)))
        return QBKOKORO_BAD_ARGS;
    out->sample_rate = 24000;
    out->voices = int(m->voices.size());
    if (out->size >= int(sizeof(qbkokoro_model_info)))
        out->bytes = m->bytes;
    return QBKOKORO_OK;
}

const char *c_voice_name(qbkokoro_model *m, int i) { return m && i >= 0 && i < int(m->voices.size()) ? m->voices[size_t(i)].name.c_str() : nullptr; }

// no piece of at most kMaxTokens tokens makes more than 60 s of sound
constexpr size_t kMaxPieceSamples = size_t(60) * 24000;

// one piece of at most kMaxTokens tokens: the model's PCM appended to *pcm
bool runPiece(qbkokoro_model *m, const std::vector<int> &tokens, const qbkokoro::Voice &voice, float speed, std::vector<float> *pcm)
{
    const OrtApi *a = m->rt->api;
    std::vector<int64_t> ids;
    ids.reserve(tokens.size() + 2);
    ids.push_back(qbkokoro::kPadToken);
    for (int t : tokens)
        ids.push_back(t);
    ids.push_back(qbkokoro::kPadToken);
    // the style row is chosen by the number of tokens (kokoro-onnx: voice[len(tokens)])
    const int row = std::min(int(tokens.size()), voice.count() - 1);
    std::vector<float> style(voice.rows.begin() + size_t(row) * 256, voice.rows.begin() + size_t(row + 1) * 256);
    int64_t idShape[2] = {1, int64_t(ids.size())};
    int64_t styleShape[2] = {1, 256};
    int64_t speedShape[1] = {1};
    float speedF = speed;
    int32_t speedI = int32_t(std::lround(speed));
    int64_t speedL = speedI;
    OrtValue *inputs[3] = {nullptr, nullptr, nullptr};
    bool ok = m->check(a->CreateTensorWithDataAsOrtValue(m->memory, ids.data(), ids.size() * sizeof(int64_t), idShape, 2, ONNX_TENSOR_ELEMENT_DATA_TYPE_INT64, &inputs[0]))
           && m->check(a->CreateTensorWithDataAsOrtValue(m->memory, style.data(), style.size() * sizeof(float), styleShape, 2, ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT, &inputs[1]));
    if (ok) {
        if (m->speedType == ONNX_TENSOR_ELEMENT_DATA_TYPE_INT32)
            ok = m->check(a->CreateTensorWithDataAsOrtValue(m->memory, &speedI, sizeof speedI, speedShape, 1, ONNX_TENSOR_ELEMENT_DATA_TYPE_INT32, &inputs[2]));
        else if (m->speedType == ONNX_TENSOR_ELEMENT_DATA_TYPE_INT64)
            ok = m->check(a->CreateTensorWithDataAsOrtValue(m->memory, &speedL, sizeof speedL, speedShape, 1, ONNX_TENSOR_ELEMENT_DATA_TYPE_INT64, &inputs[2]));
        else
            ok = m->check(a->CreateTensorWithDataAsOrtValue(m->memory, &speedF, sizeof speedF, speedShape, 1, ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT, &inputs[2]));
    }
    OrtValue *output = nullptr;
    if (ok) {
        const char *names[3] = {m->tokensName.c_str(), m->styleName.c_str(), m->speedName.c_str()};
        const char *outNames[1] = {m->outputName.c_str()};
        ok = m->check(a->Run(m->session, nullptr, names, inputs, 3, outNames, 1, &output));
    }
    for (OrtValue *v : inputs)
        if (v)
            a->ReleaseValue(v);
    if (!ok)
        return false;
    OrtTensorTypeAndShapeInfo *info = nullptr;
    size_t count = 0;
    float *data = nullptr;
    ONNXTensorElementDataType type = ONNX_TENSOR_ELEMENT_DATA_TYPE_UNDEFINED;
    ok = m->check(a->GetTensorTypeAndShape(output, &info));
    if (ok) {
        ok = m->check(a->GetTensorShapeElementCount(info, &count)) && m->check(a->GetTensorElementType(info, &type));
        a->ReleaseTensorTypeAndShapeInfo(info);
    }
    if (ok && type != ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT) {
        m->error = "the model's audio output is not float32";
        ok = false;
    }
    if (ok && count > kMaxPieceSamples) {
        m->error = "the model's audio output is too long";
        ok = false;
    }
    if (ok)
        ok = m->check(a->GetTensorMutableData(output, reinterpret_cast<void **>(&data)));
    if (ok)
        pcm->insert(pcm->end(), data, data + count);
    a->ReleaseValue(output);
    return ok;
}

int c_synthesize_impl(qbkokoro_model *m, const qbkokoro_synth_params *p, qbkokoro_pcm *out)
{
    g_error.clear();
    if (!m || !p || !out || !p->text || !p->voice || p->size < int(offsetof(qbkokoro_synth_params, user)))
        return QBKOKORO_BAD_ARGS;
    out->samples = nullptr;
    out->count = 0;
    out->rate = 24000;
    const qbkokoro::Voice *voice = nullptr;
    for (const qbkokoro::Voice &v : m->voices)
        if (v.name == p->voice)
            voice = &v;
    if (!voice) {
        setError(std::string("the model has no voice ") + p->voice);
        return QBKOKORO_BAD_ARGS;
    }
    std::string phonemes, err;
    if (!qbkokoro::phonemize(m->espeakData, p->language ? p->language : "en", p->text, &phonemes, &err)) {
        setError(err);
        return QBKOKORO_ERROR;
    }
    // pieces of at most kMaxTokens tokens, cut at the last blank before the limit
    std::vector<std::vector<int>> pieces;
    {
        const std::vector<unsigned> cps = qbkokoro::decodeUtf8(phonemes);
        std::vector<int> cur;
        int lastSpace = -1;
        std::unordered_map<unsigned, int> ids;
        for (const qbkokoro::VocabEntry &e : qbkokoro::kVocab)
            ids[e.codepoint] = e.id;
        for (unsigned cp : cps) {
            auto it = ids.find(cp);
            if (it == ids.end())
                continue;
            cur.push_back(it->second);
            if (cp == ' ')
                lastSpace = int(cur.size()) - 1;
            if (int(cur.size()) >= qbkokoro::kMaxTokens) {
                const int cut = lastSpace > 0 ? lastSpace : int(cur.size());
                pieces.emplace_back(cur.begin(), cur.begin() + cut);
                cur.erase(cur.begin(), cur.begin() + std::min(int(cur.size()), lastSpace > 0 ? cut + 1 : cut));
                lastSpace = -1;
            }
        }
        if (!cur.empty())
            pieces.push_back(cur);
    }
    const float speed = p->speed > 0 ? std::min(2.0f, std::max(0.5f, p->speed)) : 1.0f;
    std::vector<float> pcm;
    for (const std::vector<int> &piece : pieces) {
        if (p->cancel && p->cancel(p->user))
            return QBKOKORO_CANCELLED;
        if (!runPiece(m, piece, *voice, speed, &pcm)) {
            setError("the model failed: " + m->error);
            return QBKOKORO_ERROR;
        }
    }
    out->samples = static_cast<float *>(std::malloc(std::max<size_t>(1, pcm.size()) * sizeof(float)));
    if (!out->samples) {
        setError("out of memory");
        return QBKOKORO_ERROR;
    }
    std::memcpy(out->samples, pcm.data(), pcm.size() * sizeof(float));
    out->count = int64_t(pcm.size());
    return QBKOKORO_OK;
}

int c_synthesize(qbkokoro_model *m, const qbkokoro_synth_params *p, qbkokoro_pcm *out)
{
    try {
        return c_synthesize_impl(m, p, out);
    } catch (const std::exception &e) {
        setError(std::string("synthesis failed: ") + e.what());
    } catch (...) {
        setError("synthesis failed");
    }
    if (out) {
        out->samples = nullptr;
        out->count = 0;
    }
    return QBKOKORO_ERROR;
}

void c_free_pcm(qbkokoro_pcm *p)
{
    if (p && p->samples)
        std::free(p->samples);
    if (p) {
        p->samples = nullptr;
        p->count = 0;
    }
}

const qbkokoro_api kApi = {QBKOKORO_API_VERSION, int(sizeof(qbkokoro_api)), c_engine_version, c_last_error, c_phonemize, c_free_text,
                           c_load, c_unload, c_model_info, c_voice_name, c_synthesize, c_free_pcm};

} // namespace

extern "C" const qbkokoro_api *qbkokoro_get_api(int version)
{
    if (version < 1 || version > QBKOKORO_API_VERSION)
        return nullptr;
    return &kApi;
}
