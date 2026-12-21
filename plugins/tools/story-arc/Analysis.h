// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Writing tool "Story Arc Analyzer" (0.108.0, items 360 and 361): the analysis of one text, without Qt.
//
// Based on the source preview 0.1.0 of the Story Arc Analyzer (GPL-3.0-or-later), changed for Quillbinder: reformatted, split
// into analysis, data, graph and window; one word list per language, chosen per document; stems that match unrelated words
// taken out; a cache of the words already looked up; the reference curves renamed where a name is a trademark.
//
// A text is measured in twelve values from 0 to 100 (Features): the share of words of each word list (conflict, suspense,
// action, emotion, explanation, reflection, resolution, description, surprise, introduction), the pace (short sentences,
// exclamations) and the share of dialogue. classify() turns them into the tension of the text (0 to 100) and the role it most
// likely plays in the story. The values are estimates; the method is rules (A), or rules corrected by the writer's own
// corrections (B, a weighted nearest-neighbour vote over the twelve values: no text, no word leaves the computer or is kept).
#include <array>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

namespace storyarc {

enum Feature { Conflict, Suspense, Action, Emotion, Explanation, Reflection, Resolution, Description, Pace, Dialogue, Surprise,
               Intro, FeatureCount };
enum Role { Introduction, Exposition, Character, BuildUp, ConflictScene, TurningPoint, Climax, ResolutionScene, Denouement,
            Transition, ReflectionScene, Unknown, RoleCount };
// the two languages of the program (0.108.0)
enum class Language { English, German };

using Features = std::array<double, FeatureCount>;

struct Input {
    std::vector<std::string> tokens;   // the words, lower case, UTF-8
    int sentences = 0;
    int dialogueWords = 0;
    int questions = 0;
    int exclamations = 0;
};

struct Analysis {
    Features f{};
    std::map<std::string, int> keywords;   // the words of a list that were found, with their count
    int words = 0;
    Language language = Language::English;
};

// an example of the writer's (method B): the twelve values the text had when it was corrected
struct Sample {
    Features f{};
    double position = 0.5;
    int role = Unknown;
    int strength = -1;
};

struct Result {
    int role = Unknown;
    int alternative = Unknown;
    double strength = 0;
    double margin = 0;
    double adaptiveWeight = 0;   // how much the examples moved the result (0 to 0.75)
    bool valid = false;          // false: too little text (under 12 words)
    std::array<double, RoleCount> scores{};
};

// The words already looked up, per language: which word lists a word is in (a bit per list). One cache per thread.
class WordCache
{
public:
    unsigned lists(const std::string &word, Language language);
    size_t size() const { return m_en.size() + m_de.size(); }

private:
    std::unordered_map<std::string, unsigned> m_en, m_de;
};

// The language of a text by its most frequent words: German or English (English when nothing tells).
Language detectLanguage(const std::vector<std::string> &tokens);
Analysis extract(const Input &in, Language language, WordCache &cache);
Result classify(const Analysis &a, double position, double previous, double next, const std::vector<Sample> &samples = {},
                bool adaptive = false);
const char *roleKey(int role);        // English names, for the program's translation
const char *featureKey(int feature);

// The word lists, for the checks: the patterns of a list (a trailing "*" matches the start of a word)
const std::vector<std::string> &wordList(Language language, int list);
// true when `word` is in one of the lists of `language`
bool inAnyList(const std::string &word, Language language);

// Schematic reference curves (illustrations of common story shapes, not measured from any work); they change no analysis.
struct Reference {
    const char *name;
    std::vector<std::pair<double, double>> points;   // (position 0..1, tension 0..100)
};
const std::vector<Reference> &references();
double interpolate(const Reference &r, double x);

} // namespace storyarc
