// SPDX-License-Identifier: GPL-3.0-or-later
// Based on the source preview 0.1.0 of the Story Arc Analyzer, changed for Quillbinder 0.108.0 (see Analysis.h).
#include "Analysis.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <sstream>

namespace storyarc {

namespace {

using Words = std::vector<std::string>;

Words split(const char *s)
{
    std::istringstream in(s);
    Words out;
    std::string w;
    while (in >> w)
        out.push_back(w);
    return out;
}

// The ten word lists of each language, in the order of kListFeature. A trailing "*" matches the start of a word. 0.108.0 (item
// 361): stems that also start common words of another meaning were replaced by the words themselves: German "rau*" (Raum),
// "grün*" (Gründe), "lieb*" (lieber), "hast*" (du hast), "fried*" (Friedrich, Friedhof), "wohn*" (Wohnung), "wein*" (Wein),
// "herz*" (Herzog), "heil*" (heilig), "schrei*" (schreiben), "krieg*" (kriegen), "gebor*" (geborgen); English "happ*"
// (happened), "over", "pain*" (painting), "soft*" (software). suite storyarc checks that none of these words is in a list.
const std::array<Words, 10> &german()
{
    static const std::array<Words, 10> lists = {{
        split("streit* droh* kämpf* kampf angrif* feind* widerstand hass* zorn* wut beschuldig* vorwurf verletz* krieg krieges "
              "kriegs* kriegerisch* schlag* schrei schreie schreien schreit schrie schrien zank*"),
        split("angst* furcht* gefahr* verdacht* unheimlich* heimlich* lauer* ungewiss* rätsel* geheimnis* bang* misstrau* "
              "zöger* fürcht* unheil* spannung* spannend*"),
        split("renn* sprint* stürz* sprang spring* flieh* flucht* riss griff* pack* jag* schleud* eilig* eilte eilten hetz* "
              "stoß* hastig* rannte warf flogen floh"),
        split("liebe lieben liebte liebten liebt geliebt* liebevoll* verliebt* trauer* weinen weinte weinten weint weinend* "
              "glück* freud* verzweifl* scham* sehnsucht* sehnte* schmerz* erleichter* herz herzen herzens herzlich* "
              "herzschlag* träne* wütend* erschrock* zitter* begeistert* einsam*"),
        split("deshalb deswegen folglich nämlich bedeut* ursprung* ursprüng* erklär* insofern weil somit daher beispiel* grund* "
              "voraussetz* historisch*"),
        split("dacht* denk* erinner* überleg* bereu* wünsch* hoff* glaub* fragte zweifel* ahnte ahnung* verstand* bewusst* "
              "begriff*"),
        split("endlich vorbei gelöst lösung* versöhn* frieden friedens friedlich* erleichtert* verzieh* beruhig* abschied* "
              "ruhe* heilen heilte heilung* geheilt* beendet* zurückkehr*"),
        split("farb* hell* dunkel* schatt* duft* riech* leucht* glänz* weich* rau raue rauen rauer raues rauh* still* kühl* "
              "warm* blau* grün grüne grünen grüner grünes grünlich* golden* geräusch* licht*"),
        split("plötzlich unerwartet* überrasch* enthüll* erkannt* entdeck* offenbarung* offenbarte* wahrheit* tatsächlich "
              "unvermittelt*"),
        split("erstmals ankunft* begann* beginn* geboren wohnte wohnten lebte hieß begegnet* kennenlernen* anfang*"),
    }};
    return lists;
}

const std::array<Words, 10> &english()
{
    static const std::array<Words, 10> lists = {{
        split("fight* threat* attack* enemy enemies conflict* rage anger argu* accus* betray* resist* scream* shout* war "
              "battle* struck hit hurt*"),
        split("fear* danger* suspect* secret* dread* ominous* creep* uncertainty uncertain* mystery* suspicious* lurk* "
              "hesitant* terror* anxious*"),
        split("ran run rush* sprint* jump* leap* fled flee* grab* seize* throw* chase* dash* crash* hurry* raced"),
        split("love* grief* sorrow* joy* happy happier happiest happily happiness despair* shame* longed longing pain pains "
              "painful* pained relief* heart* tears cried wept lonely* trembling"),
        split("because therefore consequently means meaning explain* origin* originally reason* example* thus hence history "
              "historical*"),
        split("thought* think* remember* regret* wonder* ponder* wish* hope* believe* doubt* realized* conscience*"),
        split("finally resolved resolution reconcil* peace* relief* forgive* forgiven calm* goodbye farewell ended* return*"),
        split("color* colour* bright* dark* shadow* scent* smell* gleam* soft softly softer softest softness rough* quiet* "
              "cool* warm* blue green golden* light*"),
        split("suddenly unexpected* surpris* reveal* discover* truth* actually abruptly revelation*"),
        split("firstly arrival* began begin* born lived named introduced* met newcomer* opening*"),
    }};
    return lists;
}

constexpr int kListFeature[] = {Conflict, Suspense, Action, Emotion, Explanation, Reflection, Resolution, Description, Surprise,
                                Intro};

const std::array<Words, 10> &listsOf(Language language) { return language == Language::German ? german() : english(); }

bool matches(const std::string &token, const std::string &pattern)
{
    if (!pattern.empty() && pattern.back() == '*')
        return token.compare(0, pattern.size() - 1, pattern, 0, pattern.size() - 1) == 0;
    return token == pattern;
}

double cap(double v) { return std::clamp(v, 0.0, 100.0); }

double strengthOf(const Features &f)
{
    return cap(.27 * f[Conflict] + .25 * f[Suspense] + .16 * f[Action] + .13 * f[Emotion] + .10 * f[Pace] + .09 * f[Surprise]);
}

} // namespace

unsigned WordCache::lists(const std::string &word, Language language)
{
    auto &map = language == Language::German ? m_de : m_en;
    const auto it = map.find(word);
    if (it != map.end())
        return it->second;
    unsigned bits = 0;
    const auto &lists = listsOf(language);
    for (int i = 0; i < 10; ++i)
        if (std::any_of(lists[i].begin(), lists[i].end(), [&](const std::string &p) { return matches(word, p); }))
            bits |= 1u << i;
    map.emplace(word, bits);
    return bits;
}

const std::vector<std::string> &wordList(Language language, int list) { return listsOf(language)[std::clamp(list, 0, 9)]; }

bool inAnyList(const std::string &word, Language language)
{
    for (const Words &l : listsOf(language))
        for (const std::string &p : l)
            if (matches(word, p))
                return true;
    return false;
}

Language detectLanguage(const std::vector<std::string> &tokens)
{
    // the most frequent words of each language that the other one does not use ("was", "war", "an", "in", "will" are both)
    static const std::set<std::string> de = {"der", "die", "das", "und", "ist", "nicht", "ein", "eine", "einen", "einem",
                                             "einer", "mit", "von", "zu", "den", "dem", "des", "auf", "für", "im", "sich",
                                             "auch", "als", "nach", "bei", "aus", "wie", "wir", "ihr", "sie", "er", "es",
                                             "ich", "du", "hat", "haben", "wird", "noch", "nur", "schon", "aber", "oder",
                                             "wenn", "dann", "dass", "kein", "keine", "sind", "über", "zum", "zur", "sagte"};
    static const std::set<std::string> en = {"the", "and", "of", "to", "is", "that", "it", "for", "on", "are", "with", "as",
                                             "his", "they", "be", "this", "have", "from", "or", "had", "by", "not", "but",
                                             "what", "were", "when", "we", "there", "can", "your", "which", "their", "said",
                                             "if", "each", "about", "how", "out", "them", "she", "would", "into", "has",
                                             "her", "like", "him", "could", "been", "its", "who", "my", "did", "you", "he",
                                             "i"};
    int nde = 0, nen = 0;
    bool umlaut = false;
    for (const std::string &t : tokens) {
        nde += int(de.count(t));
        nen += int(en.count(t));
        if (!umlaut && (t.find("\xc3\xa4") != std::string::npos || t.find("\xc3\xb6") != std::string::npos
                        || t.find("\xc3\xbc") != std::string::npos || t.find("\xc3\x9f") != std::string::npos))
            umlaut = true;
    }
    if (nde != nen)
        return nde > nen ? Language::German : Language::English;
    return umlaut ? Language::German : Language::English;
}

Analysis extract(const Input &in, Language language, WordCache &cache)
{
    Analysis a;
    a.language = language;
    a.words = int(in.tokens.size());
    if (!a.words)
        return a;
    static const std::set<std::string> negDe = {"nicht", "kein", "keine", "keinen", "keinem", "keiner", "nie", "niemals"};
    static const std::set<std::string> negEn = {"not", "no", "never"};
    const std::set<std::string> &neg = language == Language::German ? negDe : negEn;
    std::array<int, 10> counts{};
    for (size_t t = 0; t < in.tokens.size(); ++t) {
        const std::string &w = in.tokens[t];
        const unsigned bits = cache.lists(w, language);
        if (!bits)
            continue;
        const bool negated = t > 0 && neg.count(in.tokens[t - 1]);
        bool found = false;
        for (int i = 0; i < 10; ++i)
            if ((bits & (1u << i)) && (!negated || i == 4 || i == 5)) {   // a negation does not cancel explanation, reflection
                ++counts[i];
                found = true;
            }
        if (found)
            ++a.keywords[w];
    }
    // saturating rates by the length: a short text gives a weaker signal
    const double denom = std::max(40, a.words);
    for (int i = 0; i < 10; ++i)
        a.f[kListFeature[i]] = cap(100.0 * (1.0 - std::exp(-double(counts[i]) * 50.0 / denom)));
    const double mean = double(a.words) / std::max(1, in.sentences);
    a.f[Pace] = cap(100 * (22 - mean) / 18 + std::min(20.0, 100.0 * in.exclamations / denom));
    a.f[Dialogue] = cap(100.0 * in.dialogueWords / a.words);
    a.f[Suspense] = cap(a.f[Suspense] + std::min(20.0, 100.0 * in.questions / denom));
    return a;
}

Result classify(const Analysis &a, double pos, double prev, double next, const std::vector<Sample> &samples, bool adaptive)
{
    Result r;
    if (a.words < 12)
        return r;
    r.valid = true;
    const Features &f = a.f;
    pos = std::clamp(pos, 0.0, 1.0);
    r.strength = strengthOf(f);
    auto &s = r.scores;
    const double rise = std::max(0.0, r.strength - prev), fall = std::max(0.0, prev - r.strength);
    const double peak = std::max(0.0, r.strength - std::max(prev, next));
    s[Introduction] = .38 * f[Intro] + .28 * f[Description] + 20 * (1 - pos) + .12 * f[Explanation];
    s[Exposition] = .67 * f[Explanation] + .22 * f[Description] + .10 * f[Intro];
    s[Character] = .43 * f[Emotion] + .28 * f[Dialogue] + .28 * f[Reflection];
    s[BuildUp] = .57 * f[Suspense] + .18 * f[Conflict] + .20 * rise + .10 * f[Surprise];
    s[ConflictScene] = .54 * f[Conflict] + .20 * f[Action] + .18 * f[Emotion] + .10 * f[Dialogue];
    s[TurningPoint] = .58 * f[Surprise] + .20 * rise + .22 * f[Emotion];
    s[Climax] = .58 * r.strength + .27 * peak + .12 * f[Conflict] + 8 * pos;
    s[ResolutionScene] = .58 * f[Resolution] + .26 * fall + .14 * f[Emotion];
    s[Denouement] = .47 * f[Resolution] + .20 * f[Reflection] + 20 * pos - .12 * r.strength;
    s[Transition] = 12 + .20 * f[Action] + .10 * f[Intro] - .10 * r.strength;
    s[ReflectionScene] = .69 * f[Reflection] + .16 * f[Emotion];
    // method B: the nearest examples of the writer's (by the twelve values and the position) vote
    if (adaptive && !samples.empty()) {
        struct Neighbor {
            double d;
            const Sample *s;
        };
        std::vector<Neighbor> nn;
        for (const Sample &x : samples) {
            double d = 0;
            for (int i = 0; i < FeatureCount; ++i) {
                const double q = (x.f[i] - f[i]) / 100;
                d += q * q;
            }
            d = std::sqrt(d / FeatureCount + .10 * (x.position - pos) * (x.position - pos));
            nn.push_back({d, &x});
        }
        std::sort(nn.begin(), nn.end(), [](const Neighbor &l, const Neighbor &r) { return l.d < r.d; });
        double total = 0, st = 0, sw = 0;
        std::array<double, RoleCount> votes{};
        int k = 0;
        for (const Neighbor &n : nn) {
            if (k++ >= 7 || n.d > .42)
                break;
            const double w = 1 / (.045 + n.d);
            if (n.s->role >= 0 && n.s->role < Unknown) {
                votes[n.s->role] += w;
                total += w;
            }
            if (n.s->strength >= 0 && n.s->strength <= 100) {
                st += w * n.s->strength;
                sw += w;
            }
        }
        const double alpha = std::min(.75, .75 * double(samples.size()) / (double(samples.size()) + 5.0))
                             * std::max(0.0, 1 - nn.front().d / .42);
        r.adaptiveWeight = alpha;
        if (total > 0)
            for (int i = 0; i < Unknown; ++i)
                s[i] = (1 - alpha) * s[i] + alpha * 100 * votes[i] / total;
        if (sw > 0)
            r.strength = (1 - alpha) * r.strength + alpha * st / sw;
    }
    std::vector<int> order;
    for (int i = 0; i < Unknown; ++i)
        order.push_back(i);
    std::stable_sort(order.begin(), order.end(), [&](int i, int j) { return s[i] > s[j]; });
    r.role = order[0];
    r.alternative = order[1];
    r.margin = s[order[0]] - s[order[1]];
    if (s[order[0]] < 19 || r.margin < 1.5)
        r.role = Unknown;
    return r;
}

const char *roleKey(int r)
{
    static const char *k[] = {"Introduction", "Exposition / Worldbuilding", "Character development", "Build-up", "Conflict",
                              "Turning point", "Climax", "Resolution", "Denouement", "Transition", "Reflection", "Uncertain"};
    return k[std::clamp(r, 0, int(Unknown))];
}

const char *featureKey(int i)
{
    static const char *k[] = {"Conflict", "Suspense", "Action", "Emotion", "Explanation", "Reflection", "Resolution",
                              "Description", "Pace", "Dialogue", "Surprise", "Introduction"};
    return k[std::clamp(i, 0, int(FeatureCount) - 1)];
}

const std::vector<Reference> &references()
{
    // 0.108.0 (item 361): the curve of the beat sheets is called "Beat sheet" (the name of one book's sheet is a trademark)
    static const std::vector<Reference> r = {
        {"Freytag", {{0, 15}, {.15, 30}, {.50, 95}, {.8, 40}, {1, 12}}},
        {"Three-act", {{0, 12}, {.25, 45}, {.4, 32}, {.5, 65}, {.65, 50}, {.85, 95}, {1, 15}}},
        {"Hero's journey", {{0, 15}, {.15, 38}, {.28, 24}, {.45, 62}, {.58, 46}, {.76, 90}, {.89, 55}, {1, 18}}},
        {"Fichtean curve", {{0, 15}, {.15, 52}, {.23, 30}, {.38, 70}, {.48, 38}, {.65, 85}, {.74, 53}, {.88, 98}, {1, 15}}},
        {"Kishotenketsu", {{0, 20}, {.25, 35}, {.5, 45}, {.72, 82}, {.86, 50}, {1, 25}}},
        {"Beat sheet", {{0, 15}, {.1, 30}, {.2, 45}, {.3, 36}, {.5, 65}, {.65, 45}, {.75, 28}, {.9, 95}, {1, 15}}},
        {"Episodic", {{0, 15}, {.18, 65}, {.32, 20}, {.48, 75}, {.64, 25}, {.82, 92}, {1, 20}}},
        {"Escalation", {{0, 10}, {.2, 25}, {.4, 42}, {.6, 58}, {.8, 78}, {.92, 98}, {1, 25}}}};
    return r;
}

double interpolate(const Reference &r, double x)
{
    if (r.points.empty())
        return 0;
    if (x <= r.points.front().first)
        return r.points.front().second;
    for (size_t i = 1; i < r.points.size(); ++i) {
        const auto a = r.points[i - 1], b = r.points[i];
        if (x <= b.first)
            return a.second + (b.second - a.second) * (x - a.first) / (b.first - a.first);
    }
    return r.points.back().second;
}

} // namespace storyarc
