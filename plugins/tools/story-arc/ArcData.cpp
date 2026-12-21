// SPDX-License-Identifier: GPL-3.0-or-later
// Based on the source preview 0.1.0 of the Story Arc Analyzer, changed for Quillbinder 0.108.0 (see Analysis.h).
#include "ArcData.h"

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

#include <algorithm>

namespace storyarc {

QString digestOf(const QString &text)
{
    return QString::fromLatin1(QCryptographicHash::hash(text.toUtf8(), QCryptographicHash::Sha256).toHex());
}

QString dataName(const QString &documentId) { return digestOf(documentId).left(40); }

QByteArray correctionJson(int role, int strength, bool train, const Features &f, double position, const QString &digest)
{
    QJsonArray values;
    for (double v : f)
        values.append(qRound(v * 100) / 100.0);
    const QJsonObject o{{QStringLiteral("schema"), 2},
                        {QStringLiteral("role"), role},
                        {QStringLiteral("strength"), strength},
                        {QStringLiteral("train"), train},
                        {QStringLiteral("features"), values},
                        {QStringLiteral("position"), position},
                        {QStringLiteral("digest"), digest}};
    return QJsonDocument(o).toJson(QJsonDocument::Compact);
}

Correction parseCorrection(const QByteArray &json, const QString &currentDigest)
{
    Correction c;
    const QJsonObject o = QJsonDocument::fromJson(json).object();
    const int schema = o.value(QStringLiteral("schema")).toInt();
    const int role = o.value(QStringLiteral("role")).toInt(-1), strength = o.value(QStringLiteral("strength")).toInt(-1);
    if (role < 0 || role >= RoleCount || strength < 0 || strength > 100)
        return c;
    if (schema == 1) {
        // the preview's form: only while the text is the one that was corrected
        if (o.value(QStringLiteral("digest")).toString() != currentDigest)
            return c;
    } else if (schema == 2) {
        const QJsonArray values = o.value(QStringLiteral("features")).toArray();
        if (values.size() != FeatureCount)
            return c;
        for (int i = 0; i < FeatureCount; ++i)
            c.f[i] = std::clamp(values.at(i).toDouble(), 0.0, 100.0);
        c.position = std::clamp(o.value(QStringLiteral("position")).toDouble(0.5), 0.0, 1.0);
        c.measured = true;
    } else {
        return c;
    }
    c.exists = true;
    c.train = o.value(QStringLiteral("train")).toBool();
    c.role = role;
    c.strength = strength;
    return c;
}

Input tokenize(const QString &text)
{
    Input in;
    static const QRegularExpression word(QStringLiteral("[\\p{L}\\p{M}]+(?:['\u2019][\\p{L}\\p{M}]+)?"));
    static const QRegularExpression sentences(QStringLiteral("[.!?\u2026]+(?=\\s|$|[\u201d\u2019\u00bb\u201c\"\u00ab])"));
    static const QRegularExpression dialogue(
        QStringLiteral("\u201e[^\u201c]*\u201c|\u201c[^\u201d]*\u201d|\u00bb[^\u00ab]*\u00ab|\u00ab[^\u00bb]*\u00bb|\"[^\"]*\"|(?:^|\\n)\\s*[\u2014\u2013]\\s+[^\\n]+"));
    const QString lower = text.normalized(QString::NormalizationForm_C).toLower();
    for (auto it = word.globalMatch(lower); it.hasNext();)
        in.tokens.push_back(it.next().captured().toStdString());
    auto count = [](const QRegularExpression &r, const QString &s) {
        int n = 0;
        for (auto m = r.globalMatch(s); m.hasNext(); m.next())
            ++n;
        return n;
    };
    in.sentences = std::max(1, count(sentences, text));
    in.questions = int(text.count(QLatin1Char('?')));
    in.exclamations = int(text.count(QLatin1Char('!')));
    for (auto q = dialogue.globalMatch(text); q.hasNext();)
        in.dialogueWords += count(word, q.next().captured());
    return in;
}

Doc Analyzer::analyze(const DocInput &in, LanguageChoice choice)
{
    Doc d;
    d.id = in.id;
    d.title = in.title;
    d.path = in.path;
    d.words = in.words;
    d.digest = digestOf(in.text);
    const QString key = QString::number(int(choice)) + QLatin1Char(':') + d.digest;
    const auto hit = m_byDigest.constFind(key);
    if (hit != m_byDigest.constEnd()) {
        d.a = hit.value();
        return d;
    }
    const Input tokens = tokenize(in.text);
    const Language language = choice == LanguageChoice::German    ? Language::German
                              : choice == LanguageChoice::English ? Language::English
                                                                  : detectLanguage(tokens.tokens);
    d.a = extract(tokens, language, m_words);
    ++m_measured;
    if (m_byDigest.size() > 20000)   // a very long session: the cache starts again rather than grow without end
        m_byDigest.clear();
    m_byDigest.insert(key, d.a);
    return d;
}

int effectiveRole(const Doc &d) { return d.correction.exists ? d.correction.role : d.result.role; }
int effectiveStrength(const Doc &d) { return d.correction.exists ? d.correction.strength : qRound(d.result.strength); }
bool valid(const Doc &d) { return d.correction.exists || d.result.valid; }

int classifyAll(QList<Doc> &docs, bool adaptive)
{
    const int n = int(docs.size());
    double total = 0;
    for (const Doc &d : docs)
        total += std::max(1, d.words);
    double pos = 0;
    QList<double> base;
    std::vector<Sample> samples;
    std::vector<int> sampleOf;   // the document each example comes from
    for (int i = 0; i < n; ++i) {
        Doc &d = docs[i];
        const double w = std::max(1, d.words);
        d.position = total > 0 ? (pos + w / 2) / total : 0.5;
        pos += w;
        base << classify(d.a, d.position, 0, 0).strength;
        const Correction &c = d.correction;
        if (c.exists && c.train && (c.measured || d.a.words >= 12)) {
            samples.push_back({c.measured ? c.f : d.a.f, c.measured ? c.position : d.position, c.role, c.strength});
            sampleOf.push_back(i);
        }
    }
    for (int i = 0; i < n; ++i) {
        std::vector<Sample> others;
        for (size_t s = 0; s < samples.size(); ++s)
            if (sampleOf[s] != i)
                others.push_back(samples[s]);
        Doc &d = docs[i];
        d.result = classify(d.a, d.position, i ? base[i - 1] : base[i], i + 1 < n ? base[i + 1] : base[i], others, adaptive);
    }
    return int(samples.size());
}

} // namespace storyarc
