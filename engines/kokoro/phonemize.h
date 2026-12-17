#pragma once
// Text -> the phoneme string Kokoro's vocabulary knows (espeak-ng's IPA of the language, mapped; see phonemize.cpp).
#include <string>
#include <vector>

namespace qbkokoro {

// `data` is espeak-ng's data folder, `language` "en" (voice en-us) or "de". false with *error set.
bool phonemize(const std::string &data, const std::string &language, const std::string &text, std::string *out, std::string *error);

// the mapping alone (the checks): espeak-ng's IPA text with ties ("a^ɪ") of one language -> the vocabulary's symbols, symbols
// the vocabulary does not have left out
std::string mapPhonemes(const std::string &language, const std::string &ipa);

// the token ids of a phoneme string (symbols without an id are skipped)
std::vector<int> tokensOf(const std::string &phonemes);

// The text's UTF-8 decoded to code points / back (the callers do not need more)
std::vector<unsigned> decodeUtf8(const std::string &s);
void appendUtf8(std::string *s, unsigned cp);

std::string espeakVersion();

} // namespace qbkokoro
