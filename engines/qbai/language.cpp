// See language.h. The answers are greedy (the likeliest piece at every step): the same text gives the same answer.
#include "language.h"

#include <gguf.h>

#include <algorithm>
#include <climits>
#include <cstring>

namespace qbailang {

namespace {

constexpr int kMaxChoices = 8;          // answers worked on side by side (qbai_answer_params::choices)
constexpr int kStep = 1024;             // the context grows in steps of this many pieces of text ...
constexpr int kSmallest = 1024;         // ... from here (most sentences with their context need no more; 2048 take 130 MB more) ...
constexpr int kLargest = 8192;          // ... to here (about 1 GB of memory for a model of 7 billion weights)
constexpr int kBatch = 256;             // pieces of the prompt worked on at once

bool cancelled(void *user)
{
    const auto *p = static_cast<const qbai_answer_params *>(user);
    return p->cancel && p->cancel(p->user) != 0;
}

// a text cut at a number of pieces may end in the middle of a character: the rest of that character goes
void cutToCharacters(std::string *s)
{
    size_t i = s->size();
    int back = 0;
    while (i > 0 && back < 4 && (static_cast<unsigned char>((*s)[i - 1]) & 0xC0) == 0x80) {
        --i;
        ++back;
    }
    if (i == 0) {
        s->clear();
        return;
    }
    const unsigned char lead = static_cast<unsigned char>((*s)[i - 1]);
    const int wanted = lead < 0x80 ? 0 : lead >= 0xF0 ? 3 : lead >= 0xE0 ? 2 : lead >= 0xC0 ? 1 : 0;
    if (back != wanted)
        s->resize(i - 1);
}

// most of the file's weights have 1 to 3 bits: ggml works with these as they stand in the file, on every processor, while it
// rearranges the ones with 4 bits and more in memory of its own (ggml-cpu/repack.cpp)
bool staysAsItIs(const std::string &path)
{
    gguf_init_params ip{};
    ip.no_alloc = true;
    gguf_context *file = gguf_init_from_file(path.c_str(), ip);
    if (!file)
        return false;
    size_t asItIs = 0, all = 0;
    for (int64_t i = 0; i < gguf_get_n_tensors(file); ++i) {
        const size_t size = gguf_get_tensor_size(file, i);
        all += size;
        switch (gguf_get_tensor_type(file, i)) {
        case GGML_TYPE_Q3_K:
        case GGML_TYPE_IQ1_S:
        case GGML_TYPE_IQ1_M:
        case GGML_TYPE_IQ2_XXS:
        case GGML_TYPE_IQ2_XS:
        case GGML_TYPE_IQ2_S:
        case GGML_TYPE_IQ3_XXS:
        case GGML_TYPE_IQ3_S:
            asItIs += size;
            break;
        default:
            break;
        }
    }
    gguf_free(file);
    return asItIs > all / 2;
}

// where the text's line number `lines` ends (empty lines are not counted), or npos: it is not that long yet
size_t endOfLine(const std::string &s, int lines)
{
    bool empty = true;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] != '\n') {
            empty = empty && (s[i] == ' ' || s[i] == '\r');
            continue;
        }
        if (!empty && --lines == 0)
            return i;
        empty = true;
    }
    return std::string::npos;
}

} // namespace

Model::~Model()
{
    dropContext();
    if (m_model)
        llama_model_free(m_model);
}

void Model::dropContext()
{
    if (m_batch)
        llama_batch_ext_free(m_batch);
    m_batch = nullptr;
    if (m_ctx)
        llama_free(m_ctx);
    m_ctx = nullptr;
    m_ctxTokens = 0;
    m_kept.clear();
}

bool Model::load(const std::string &path, ggml_backend_dev_t device, std::string *error)
{
    llama_model_params mp = llama_model_default_params();
    ggml_backend_dev_t devices[2] = {device, nullptr};   // (an empty list: the processor alone)
    mp.devices = devices;
    mp.split_mode = LLAMA_SPLIT_MODE_NONE;
    mp.n_gpu_layers = device ? 999 : 0;
    // Read, not mapped: for the processor most weights are rearranged into memory of their own, and a mapped file would stand in
    // the memory beside them (measured with Hy-MT3 7B: 5.3 GB instead of 9.7 GB while it works)
    // A file with 2 or 3 bits a weight is worked with as it is: mapped, it takes 0.4 GB of memory of its own instead of 3.3 GB
    // (Hy-MT3 7B IQ3_XXS), as fast, and the system can take the rest back at any time (a tablet with 8 GB)
    mp.load_mode = !device && staysAsItIs(path) ? LLAMA_LOAD_MODE_MMAP : LLAMA_LOAD_MODE_NONE;
    m_gpu = device != nullptr;
    m_model = llama_model_load_from_file(path.c_str(), mp);
    if (!m_model) {
        *error = "llama.cpp could not load the model " + path;
        return false;
    }
    m_vocab = llama_model_get_vocab(m_model);
    // the model's own chat template, asked for with a text that stands for the user's: what comes before and after it. The
    // user's text is cut into pieces apart from these, as plain text: a template word inside it cannot end the turn.
    static const char mark[] = "\x02\x02\x02";
    const char *tmpl = llama_model_chat_template(m_model, nullptr);
    const llama_chat_message message{"user", mark};
    std::vector<char> buffer(4096);
    const int n = tmpl ? llama_chat_apply_template(tmpl, &message, 1, true, buffer.data(), int(buffer.size())) : -1;
    const std::string filled(buffer.data(), n > 0 && n <= int(buffer.size()) ? size_t(n) : 0);
    const size_t at = filled.find(mark);
    if (at == std::string::npos) {
        *error = "the model has no chat template that this engine knows";
        return false;
    }
    m_before = filled.substr(0, at);
    m_after = filled.substr(at + std::strlen(mark));
    return true;
}

bool Model::ensureContext(int tokens, std::string *error)
{
    const int most = std::min(kLargest, llama_model_n_ctx_train(m_model));
    if (tokens > most) {
        *error = "the text is too long for the model";
        return false;
    }
    if (m_ctx && tokens <= m_ctxTokens)
        return true;
    dropContext();
    const int size = std::min(most, std::max(kSmallest, (tokens + kStep - 1) / kStep * kStep));
    llama_context_params cp = llama_context_default_params();
    cp.n_ctx = uint32_t(size);
    cp.n_batch = kBatch;
    cp.n_ubatch = kBatch;
    cp.n_seq_max = kMaxChoices + 1;
    cp.n_outputs_max = kMaxChoices + 1;  // (each holds a figure for every piece of the vocabulary)
    cp.n_outputs_max_per_seq = 1;
    cp.kv_unified = true;            // the choices share the memory of the text they have in common
    cp.offload_kqv = m_gpu;
    cp.op_offload = m_gpu;
    cp.no_perf = true;
    m_ctx = llama_init_from_model(m_model, cp);
    m_batch = m_ctx ? llama_batch_ext_init(m_ctx) : nullptr;
    if (!m_batch) {
        dropContext();
        *error = "llama.cpp could not make room for the text (memory)";
        return false;
    }
    m_ctxTokens = size;
    return true;
}

Model::Tokens Model::tokenize(const std::string &text, bool start, bool templateWords) const
{
    if (text.empty() && !start)
        return {};
    Tokens out(text.size() + 8);
    int n = llama_tokenize(m_vocab, text.data(), int32_t(text.size()), out.data(), int32_t(out.size()), start, templateWords);
    if (n < 0 && n != INT_MIN) {
        out.resize(size_t(-n));
        n = llama_tokenize(m_vocab, text.data(), int32_t(text.size()), out.data(), int32_t(out.size()), start, templateWords);
    }
    out.resize(size_t(std::max(0, n)));
    return out;
}

std::string Model::piece(llama_token t) const
{
    char small[64];
    const int n = llama_token_to_piece(m_vocab, t, small, sizeof small, 0, false);
    if (n >= 0)
        return std::string(small, size_t(n));
    std::string big(size_t(-n), '\0');
    const int m = llama_token_to_piece(m_vocab, t, &big[0], int32_t(big.size()), 0, false);
    big.resize(size_t(std::max(0, m)));
    return big;
}

const std::vector<char> &Model::banned(const char *const *texts)
{
    std::string key;
    for (const char *const *t = texts; t && *t; ++t)
        key += std::string(*t) + '\n';
    const auto it = m_bans.find(key);
    if (it != m_bans.end())
        return it->second;
    std::vector<char> &ban = m_bans[key];
    if (key.empty())
        return ban;
    ban.assign(size_t(llama_vocab_n_tokens(m_vocab)), 0);
    for (size_t i = 0; i < ban.size(); ++i) {
        const std::string p = piece(llama_token(i));
        for (const char *const *t = texts; *t && !ban[i]; ++t)
            ban[i] = **t && p.find(*t) != std::string::npos;
    }
    return ban;
}

std::vector<llama_token> Model::likeliest(int index, int count, const std::vector<char> *ban, bool mayEnd) const
{
    std::vector<llama_token> out;
    const float *logits = llama_get_logits_ith(m_ctx, index);
    if (!logits)
        return out;
    const int n = llama_vocab_n_tokens(m_vocab);
    auto allowed = [&](llama_token t) {
        return (!ban || ban->empty() || !(*ban)[size_t(t)]) && (mayEnd || !llama_vocab_is_eog(m_vocab, t));
    };
    for (llama_token t = 0; t < n; ++t) {
        if (int(out.size()) == count && logits[t] <= logits[out.back()])
            continue;
        if (!allowed(t))
            continue;
        const auto place = std::find_if(out.begin(), out.end(), [&](llama_token o) { return logits[t] > logits[o]; });
        out.insert(place, t);
        if (int(out.size()) > count)
            out.pop_back();
    }
    return out;
}

// The pieces from `from` on into sequence 0, in steps; the last one gives the output the next piece is read from.
int Model::process(const Tokens &tokens, int from, std::string *error)
{
    for (int start = from; start < int(tokens.size()); start += kBatch) {
        const int end = std::min(int(tokens.size()), start + kBatch);
        llama_batch_ext_clear(m_batch);
        for (llama_pos pos = start; pos < end; ++pos) {
            const int32_t i = llama_batch_ext_add_token(m_batch, 0, tokens[size_t(pos)]);
            llama_batch_ext_set_pos(m_batch, i, &pos);
            if (pos + 1 == int(tokens.size()))
                llama_batch_ext_set_output_logits(m_batch, i, true);
        }
        const int status = llama_process(m_ctx, LLAMA_PROCESS_TYPE_DECODE, m_batch);
        if (status != 0) {
            // what the context holds now is not known for certain: the next call starts from an empty one
            llama_memory_clear(llama_get_memory(m_ctx), false);
            m_kept.clear();
            if (status != 2)
                *error = "llama.cpp could not work on the text (" + std::to_string(status) + ")";
            return status == 2 ? QBAI_CANCELLED : QBAI_ERROR;
        }
    }
    return QBAI_OK;
}

int Model::answer(const qbai_answer_params &p, int threads, std::string *error)
{
    const Tokens text = tokenize(p.text, false, false);
    if (text.empty()) {
        *error = "no text";
        return QBAI_BAD_ARGS;
    }
    Tokens prompt = tokenize(m_before, true, true);
    prompt.insert(prompt.end(), text.begin(), text.end());
    const Tokens after = tokenize(m_after, false, true);
    prompt.insert(prompt.end(), after.begin(), after.end());
    if (p.begin && *p.begin) {
        const Tokens begin = tokenize(p.begin, false, false);
        prompt.insert(prompt.end(), begin.begin(), begin.end());
    }
    const int choices = std::max(1, std::min(p.choices, kMaxChoices));
    const int most = p.max_tokens > 0 ? p.max_tokens : int(text.size()) * 2 + 32;
    if (!ensureContext(int(prompt.size()) + choices * most, error))
        return QBAI_BAD_ARGS;
    llama_set_n_threads(m_ctx, std::max(1, threads), std::max(1, threads));
    struct Watch {   // the caller's cancel, asked by llama.cpp during a step
        llama_context *ctx;
        ~Watch() { llama_set_abort_callback(ctx, nullptr, nullptr); }
    } watch{m_ctx};
    llama_set_abort_callback(m_ctx, cancelled, const_cast<qbai_answer_params *>(&p));

    // the part this prompt shares with the last one is in the context already (the instruction, the background)
    int shared = 0;
    while (shared < int(m_kept.size()) && shared + 1 < int(prompt.size()) && m_kept[size_t(shared)] == prompt[size_t(shared)])
        ++shared;
    llama_memory_t memory = llama_get_memory(m_ctx);
    if (!llama_memory_seq_rm(memory, 0, shared, -1)) {
        llama_memory_clear(memory, false);
        shared = 0;
    }
    m_kept.clear();
    const int status = process(prompt, shared, error);
    if (status != QBAI_OK)
        return status;
    m_kept = prompt;

    const std::vector<char> &ban = banned(p.banned);
    struct Line {
        llama_token next = 0;
        std::string text;
        int count = 0;
        bool done = false;
        int output = -1;
    };
    std::vector<Line> lines;
    for (llama_token t : likeliest(-1, choices, &ban, choices == 1)) {
        Line l;
        l.next = t;
        lines.push_back(l);
    }
    const llama_pos base = llama_pos(prompt.size());
    // one answer goes on in sequence 0's own place (cleared for the next prompt), the choices in sequences of their own
    for (size_t i = 0; i < lines.size(); ++i)
        llama_memory_seq_cp(memory, 0, llama_seq_id(i + 1), -1, -1);
    int result = QBAI_OK;
    while (true) {
        llama_batch_ext_clear(m_batch);
        int entries = 0;
        for (size_t i = 0; i < lines.size(); ++i) {
            Line &l = lines[i];
            if (l.done)
                continue;
            if (llama_vocab_is_eog(m_vocab, l.next)) {
                l.done = true;
                continue;
            }
            l.text += piece(l.next);
            if (p.lines > 0) {
                const size_t end = endOfLine(l.text, p.lines);
                if (end != std::string::npos) {
                    l.text.resize(end);
                    l.done = true;
                    continue;
                }
            }
            const llama_pos pos = base + l.count++;
            if (l.count >= most) {
                l.done = true;
                continue;
            }
            const int32_t at = llama_batch_ext_add_token(m_batch, llama_seq_id(i + 1), l.next);
            llama_batch_ext_set_pos(m_batch, at, &pos);
            llama_batch_ext_set_output_logits(m_batch, at, true);
            l.output = at;
            ++entries;
        }
        if (entries == 0)
            break;
        const int step = cancelled(const_cast<qbai_answer_params *>(&p)) ? 2 : llama_process(m_ctx, LLAMA_PROCESS_TYPE_DECODE, m_batch);
        if (step != 0) {
            if (step != 2)
                *error = "llama.cpp could not go on with the answer (" + std::to_string(step) + ")";
            result = step == 2 ? QBAI_CANCELLED : QBAI_ERROR;
            break;
        }
        for (Line &l : lines) {
            if (l.done)
                continue;
            const std::vector<llama_token> next = likeliest(l.output, 1, &ban, true);
            if (next.empty())
                l.done = true;
            else
                l.next = next.front();
        }
    }
    for (size_t i = 0; i < lines.size(); ++i)
        llama_memory_seq_rm(memory, llama_seq_id(i + 1), -1, -1);
    if (result == QBAI_OK && p.answer) {
        for (size_t i = 0; i < lines.size(); ++i) {
            cutToCharacters(&lines[i].text);
            p.answer(int(i), lines[i].text.c_str(), p.user);
        }
    }
    return result;
}

} // namespace qbailang
