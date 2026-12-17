// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Writing tool "Story Arc Analyzer" (0.108.0, items 360 and 361): the documents of the Draft, their analysis and the writer's
// corrections. Qt Core only; Analyzer runs in the window's worker thread.
//
// Based on the source preview 0.1.0 of the Story Arc Analyzer, changed for Quillbinder (see Analysis.h).
#include "Analysis.h"

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QString>

namespace storyarc {

// The writer's correction of a document, kept in the project (tooldata/story-arc/<dataName>.json). Since 0.108.0 (item 361,
// schema 2) it keeps the twelve values the text had when it was corrected: the correction stays after the text is edited, and
// as an example for method B it stands for the text the writer judged. A correction of schema 1 (the preview) held only the
// text's checksum and counts only while the text is the same.
struct Correction {
    bool exists = false;
    bool train = false;    // an example for method B
    int role = Unknown;
    int strength = -1;     // 0 to 100
    bool measured = false; // the twelve values below are the ones of the corrected text (schema 2)
    Features f{};
    double position = 0.5;
};

QByteArray correctionJson(int role, int strength, bool train, const Features &f, double position, const QString &digest);
Correction parseCorrection(const QByteArray &json, const QString &currentDigest);
// the name of a document's data file: no binder id is stored in the open (40 hexadecimal characters of its SHA-256)
QString dataName(const QString &documentId);
QString digestOf(const QString &text);
Input tokenize(const QString &text);

// what the window hands the worker: one document of the Draft (words: the program's own count)
struct DocInput {
    QString id, title, path, text;
    int words = 0;
};

struct Doc {
    QString id, title, path, digest;
    Analysis a;
    Result result;
    Correction correction;
    double position = 0.5;
    int words = 0;
};

// the language of the word lists: 0 the one each document is written in (found by its words), 1 English, 2 German
enum class LanguageChoice { Automatic = 0, English = 1, German = 2 };

// The analysis of documents, with a cache of the words looked up and of the texts measured (by their checksum): a text that did
// not change is not read again. One Analyzer per thread.
class Analyzer
{
public:
    Doc analyze(const DocInput &in, LanguageChoice choice);
    int measured() const { return m_measured; }      // texts measured so far (not taken from the cache)
    size_t cachedWords() const { return m_words.size(); }

private:
    WordCache m_words;
    QHash<QString, Analysis> m_byDigest;   // "<choice>:<digest>"
    int m_measured = 0;
};

int effectiveRole(const Doc &d);
int effectiveStrength(const Doc &d);
bool valid(const Doc &d);
// the positions (by words), the tension of the neighbours and the role of every document; `adaptive`: method B with the
// corrections marked as examples (a document is never its own example). Returns the number of examples.
int classifyAll(QList<Doc> &docs, bool adaptive);

} // namespace storyarc
