#include "phonemize.h"

#include "vocab.h"

#include <espeak-ng/espeak_ng.h>
#include <espeak-ng/speak_lib.h>

#include <algorithm>
#include <cctype>
#include <mutex>
#if defined(_WIN32)
#include <windows.h>
#endif
#include <unordered_map>

namespace qbkokoro {

std::vector<unsigned> decodeUtf8(const std::string &s)
{
    std::vector<unsigned> out;
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        unsigned cp = c;
        int n = 0;
        if (c >= 0xF0) { cp = c & 0x07; n = 3; }
        else if (c >= 0xE0) { cp = c & 0x0F; n = 2; }
        else if (c >= 0xC0) { cp = c & 0x1F; n = 1; }
        else if (c >= 0x80) { cp = 0xFFFD; n = 0; }
        ++i;
        for (int k = 0; k < n && i < s.size(); ++k, ++i)
            cp = (cp << 6) | (static_cast<unsigned char>(s[i]) & 0x3F);
        out.push_back(cp);
    }
    return out;
}

void appendUtf8(std::string *s, unsigned cp)
{
    if (cp < 0x80) {
        s->push_back(char(cp));
    } else if (cp < 0x800) {
        s->push_back(char(0xC0 | (cp >> 6)));
        s->push_back(char(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        s->push_back(char(0xE0 | (cp >> 12)));
        s->push_back(char(0x80 | ((cp >> 6) & 0x3F)));
        s->push_back(char(0x80 | (cp & 0x3F)));
    } else {
        s->push_back(char(0xF0 | (cp >> 18)));
        s->push_back(char(0x80 | ((cp >> 12) & 0x3F)));
        s->push_back(char(0x80 | ((cp >> 6) & 0x3F)));
        s->push_back(char(0x80 | (cp & 0x3F)));
    }
}

static const std::unordered_map<unsigned, int> &vocab()
{
    static const std::unordered_map<unsigned, int> v = [] {
        std::unordered_map<unsigned, int> m;
        for (const VocabEntry &e : kVocab)
            m[e.codepoint] = e.id;
        return m;
    }();
    return v;
}

std::vector<int> tokensOf(const std::string &phonemes)
{
    std::vector<int> out;
    for (unsigned cp : decodeUtf8(phonemes)) {
        auto it = vocab().find(cp);
        if (it != vocab().end())
            out.push_back(it->second);
    }
    return out;
}

// ---- the mapping. espeak-ng writes IPA with ties ("^") inside multi-letter phonemes (a^ɪ, t^ʃ, o^ʊ). The rules follow what
// the Kokoro project's G2P does with espeak-ng's output (misaki's fallback for American English: diphthongs become the capital
// letters of the vocabulary, affricates its ligatures, r the American ɹ ...). Longest first, applied left to right.
namespace {

struct Rule {
    const char *from;
    const char *to;
};

// American English (espeak-ng's voice en-us)
const Rule kEnglish[] = {
    {"ʔˌn\xCC\xA9", "tn"}, {"ʔn\xCC\xA9", "tn"}, {"ʔn", "tn"}, {"ʔ", "t"},
    {"a^ɪ", "I"}, {"a^ʊ", "W"}, {"d^ʒ", "ʤ"}, {"e^ɪ", "A"}, {"t^ʃ", "ʧ"}, {"ɔ^ɪ", "Y"}, {"o^ʊ", "O"},
    {"ə^l", "ᵊl"}, {"ʲo", "jo"}, {"ʲə", "jə"}, {"ʲ", ""},
    {"ɚ", "əɹ"}, {"ɜːɹ", "ɜɹ"}, {"ɜː", "ɜɹ"}, {"ɪə", "iə"},
    {"r", "ɹ"}, {"x", "k"}, {"ç", "k"}, {"ɐ", "ə"}, {"ɬ", "l"}, {"e", "A"},
    {"ː", ""}, {"\xCC\x83", ""},
};

// German (espeak-ng's voice de). The symbols the vocabulary has (ç x ʁ ɐ ɔ œ ø ɛ ɪ ʊ ə ...) stay as espeak-ng writes them; the
// diphthongs and affricates become the vocabulary's own symbols. ʏ (short ü) is not in the vocabulary: y, the nearest.
const Rule kGerman[] = {
    {"a^ɪ", "I"}, {"a^ʊ", "W"}, {"ɔ^ʏ", "Y"}, {"ɔ^ɪ", "Y"}, {"t^s", "ʦ"}, {"t^ʃ", "ʧ"}, {"p^f", "pf"}, {"d^ʒ", "ʤ"},
    {"ʏ", "y"}, {"\xCC\x83", ""}, {"\xCC\xA9", ""},
};

template <size_t N>
std::string applyRules(const Rule (&rules)[N], const std::string &in)
{
    std::string out;
    size_t i = 0;
    while (i < in.size()) {
        const Rule *best = nullptr;
        size_t bestLen = 0;
        for (const Rule &r : rules) {
            const size_t n = std::char_traits<char>::length(r.from);
            if (n > bestLen && in.compare(i, n, r.from) == 0) {
                best = &r;
                bestLen = n;
            }
        }
        if (best) {
            out += best->to;
            i += bestLen;
        } else {
            out.push_back(in[i++]);
        }
    }
    return out;
}

} // namespace

std::string mapPhonemes(const std::string &language, const std::string &ipa)
{
    std::string mapped = language == "de" ? applyRules(kGerman, ipa) : applyRules(kEnglish, ipa);
    // what is left: the vocabulary's symbols only (a tie that no rule used is dropped with the rest)
    std::string out;
    for (unsigned cp : decodeUtf8(mapped))
        if (vocab().count(cp))
            appendUtf8(&out, cp);
    return out;
}

// ---- espeak-ng
namespace {

std::mutex g_mutex;
std::string g_data;
bool g_ready = false;

bool isPunct(unsigned cp)
{
    switch (cp) {
    case ';': case ':': case ',': case '.': case '!': case '?': case 0x2014: case 0x2026: case '"': case 0x201C: case 0x201D:
    case '(': case ')': case 0xAB: case 0xBB: case 0x201E:
        return true;
    default:
        return false;
    }
}

// the punctuation the vocabulary has; the others (guillemets) are written as the quotation marks it has
unsigned vocabPunct(unsigned cp)
{
    if (cp == 0xAB || cp == 0x201E)
        return 0x201C;
    if (cp == 0xBB)
        return 0x201D;
    return cp;
}

bool isDigit(unsigned cp) { return cp >= '0' && cp <= '9'; }

// the typographic apostrophes and dashes that espeak-ng reads as they are, in the forms it knows
unsigned normalizeChar(unsigned cp)
{
    if (cp == 0x2019 || cp == 0x2018 || cp == 0x02BC)
        return '\'';
    if (cp == 0x2013 || cp == 0x2012)
        return 0x2014;
    if (cp == 0x00A0 || cp == '\t' || cp == '\n' || cp == '\r')
        return ' ';
    return cp;
}

bool ensureInit(const std::string &data, std::string *error)
{
    if (g_ready && g_data == data)
        return true;
    if (g_ready) {   // a second data folder is not supported in one process: the first one stays
        return true;
    }
#if defined(_WIN32)
    // (Windows 0.100.0, audit WINwinpack-6) espeak-ng keeps its data folder in a buffer of 230 bytes on Windows and, when the
    // folder it is given cannot be used, takes the one of an eSpeak installed on the computer (the registry): a long folder
    // is given by its short (8.3) name, and the folder espeak-ng really uses must be the one given
    std::string use = data;
    if (use.size() >= 200) {
        const int n = MultiByteToWideChar(CP_UTF8, 0, data.c_str(), -1, nullptr, 0);
        std::wstring w(size_t(n > 0 ? n : 1), L'\0');
        if (n > 0)
            MultiByteToWideChar(CP_UTF8, 0, data.c_str(), -1, &w[0], n);
        std::wstring shortName(32768, L'\0');
        const DWORD k = GetShortPathNameW(w.c_str(), &shortName[0], DWORD(shortName.size()));
        if (k > 0 && k < shortName.size()) {
            shortName.resize(k);
            const int m = WideCharToMultiByte(CP_UTF8, 0, shortName.c_str(), int(shortName.size()), nullptr, 0, nullptr, nullptr);
            use.assign(size_t(m > 0 ? m : 0), '\0');
            if (m > 0)
                WideCharToMultiByte(CP_UTF8, 0, shortName.c_str(), int(shortName.size()), &use[0], m, nullptr, nullptr);
        }
        if (use.size() >= 200) {
            if (error)
                *error = "espeak-ng's data folder has too long a name for espeak-ng on Windows: " + data;
            return false;
        }
    }
    espeak_ng_InitializePath(use.c_str());
#else
    espeak_ng_InitializePath(data.c_str());
#endif
    espeak_ng_ERROR_CONTEXT ctx = nullptr;
    const espeak_ng_STATUS st = espeak_ng_Initialize(&ctx);
    if (st != ENS_OK) {
        char msg[256] = {0};
        espeak_ng_GetStatusCodeMessage(st, msg, sizeof msg);
        if (error)
            *error = std::string("espeak-ng could not start (") + msg + ") with the data folder " + data;
        return false;
    }
#if defined(_WIN32)
    {
        const char *where = nullptr;
        espeak_Info(&where);
        auto norm = [](std::string x) {
            for (char &c : x)
                c = c == '\\' ? '/' : char(std::tolower(static_cast<unsigned char>(c)));
            while (!x.empty() && x.back() == '/')
                x.pop_back();
            return x;
        };
        if (!where || norm(where) != norm(use)) {
            if (error)
                *error = "espeak-ng took another data folder (" + std::string(where ? where : "none") + ") than " + data;
            return false;
        }
    }
#endif
    espeak_ng_InitializeOutput(ENOUTPUT_MODE_SYNCHRONOUS, 0, nullptr);
    g_data = data;
    g_ready = true;
    return true;
}

// the phonemes (with ties) of one piece of text without punctuation
std::string clauses(const std::string &piece)
{
    std::string out;
    const void *p = piece.c_str();
    const int mode = 0x02 | 0x80 | ('^' << 8);   // IPA, tie "^"
    for (int guard = 0; p && guard < 10000; ++guard) {
        const char *r = espeak_TextToPhonemes(&p, espeakCHARS_UTF8, mode);
        if (r && *r) {
            if (!out.empty())
                out.push_back(' ');
            out += r;
        }
    }
    return out;
}

} // namespace

bool phonemize(const std::string &data, const std::string &language, const std::string &text, std::string *out, std::string *error)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!ensureInit(data, error))
        return false;
    const char *voice = language == "de" ? "de" : "en-us";
    if (espeak_ng_SetVoiceByName(voice) != ENS_OK) {
        if (error)
            *error = std::string("espeak-ng has no data for the voice ") + voice + " in " + data;
        return false;
    }
    // Split at the punctuation the model knows: it is kept (Kokoro hears it as phrasing) and the text between is phonemized
    // piece by piece. A point or comma between two digits belongs to the number.
    const std::vector<unsigned> cps = decodeUtf8(text);
    std::string result, piece, ipa;
    auto flush = [&] {
        // trim the piece's blanks
        size_t a = piece.find_first_not_of(' '), b = piece.find_last_not_of(' ');
        if (a != std::string::npos) {
            const std::string p = clauses(piece.substr(a, b - a + 1));
            result += mapPhonemes(language, p);
        }
        piece.clear();
    };
    for (size_t i = 0; i < cps.size(); ++i) {
        const unsigned cp = normalizeChar(cps[i]);
        const bool number = (cp == '.' || cp == ',') && i > 0 && i + 1 < cps.size() && isDigit(cps[i - 1]) && isDigit(cps[i + 1]);
        if (isPunct(cp) && !number) {
            flush();
            appendUtf8(&result, vocabPunct(cp));
            if (i + 1 < cps.size() && normalizeChar(cps[i + 1]) == ' ')
                result.push_back(' ');
        } else if (cp == ' ' && piece.empty() && !result.empty() && result.back() == ' ') {
            // (one blank is enough)
        } else if (cp == ' ' && piece.size() > 1000) {
            // espeak-ng gets no more than about 1000 bytes of text at a time (a limit on what a crafted text can do to its buffers)
            flush();
            if (!result.empty() && result.back() != ' ')
                result.push_back(' ');
        } else {
            appendUtf8(&piece, cp);
        }
    }
    flush();
    // a blank between two pieces of speech was lost by the trimming: it comes from the punctuation rule above; the text's own
    // end is trimmed
    size_t e = result.find_last_not_of(' ');
    result = e == std::string::npos ? std::string() : result.substr(0, e + 1);
    if (out)
        *out = result;
    return true;
}

std::string espeakVersion()
{
    const char *v = espeak_Info(nullptr);
    return v ? v : "";
}

} // namespace qbkokoro
