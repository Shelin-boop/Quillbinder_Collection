#pragma once
// The language models of libqbai (interface version 4): one .gguf file, run by llama.cpp's libllama on the package's ggml.
// Used by the Translation Helper for Hy-MT3 7B (addons/translation-proofreading). One model per object; the calls on it from
// one thread at a time (as every handle of QbAi.h).
#include "tools/QbAi.h"

#include <ggml-backend.h>
#include <llama.h>

#include <map>
#include <string>
#include <vector>

namespace qbailang {

class Model
{
public:
    ~Model();
    Model() = default;
    Model(const Model &) = delete;
    Model &operator=(const Model &) = delete;

    // device: null for the processor, else the graphics card the whole model goes to
    bool load(const std::string &path, ggml_backend_dev_t device, std::string *error);
    // qbai_api::answer; threads: the processor threads of this call. A qbai_status, the reason in *error.
    int answer(const qbai_answer_params &p, int threads, std::string *error);

private:
    using Tokens = std::vector<llama_token>;
    bool ensureContext(int tokens, std::string *error);
    void dropContext();
    Tokens tokenize(const std::string &text, bool start, bool templateWords) const;
    std::string piece(llama_token t) const;
    const std::vector<char> &banned(const char *const *texts);
    // the `count` most likely pieces after output `index` of the last step, the likeliest first
    std::vector<llama_token> likeliest(int index, int count, const std::vector<char> *ban, bool mayEnd) const;
    int process(const Tokens &tokens, int from, std::string *error);

    llama_model *m_model = nullptr;
    llama_context *m_ctx = nullptr;
    llama_batch_ext *m_batch = nullptr;
    const llama_vocab *m_vocab = nullptr;
    std::string m_before, m_after;           // the model's chat template around the user's text
    bool m_gpu = false;
    int m_ctxTokens = 0;
    Tokens m_kept;                           // what sequence 0 of the context holds: the next prompt goes on from the part it shares
    std::map<std::string, std::vector<char>> m_bans;   // per list of banned texts: which pieces of the vocabulary hold one
};

} // namespace qbailang
