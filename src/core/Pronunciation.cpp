#include "core/Pronunciation.h"

#include <QHash>
#include <algorithm>

namespace qb {
namespace pronunciation {

namespace {

bool wordChar(QChar c) { return c.isLetterOrNumber() || c.isMark() || c == QLatin1Char('_'); }

// the entry's word matches at `pos` as a whole word (case-insensitive)
bool matchesAt(const QString &text, int pos, const QString &word)
{
    if (pos + word.size() > text.size())
        return false;
    if (pos > 0 && wordChar(text[pos - 1]) && wordChar(word[0]))
        return false;
    if (QStringView(text).mid(pos, word.size()).compare(word, Qt::CaseInsensitive) != 0)   // in place: no copy per try
        return false;
    const int end = pos + word.size();
    if (end < text.size() && wordChar(text[end]) && wordChar(word[word.size() - 1]))
        return false;
    return true;
}

} // namespace

List normalized(const List &entries)
{
    QHash<QString, Entry> byWord;
    for (const Entry &e : entries) {
        const QString w = e.word.trimmed(), s = e.spoken.trimmed();
        if (w.isEmpty() || s.isEmpty() || w.size() > kMaxWord || s.size() > kMaxSpoken)
            continue;
        const QString key = w.toCaseFolded();
        byWord.insert(key, {w, s});
    }
    List out = byWord.values();
    std::sort(out.begin(), out.end(), [](const Entry &a, const Entry &b) {
        const int c = a.word.compare(b.word, Qt::CaseInsensitive);
        return c != 0 ? c < 0 : a.word < b.word;
    });
    if (out.size() > kMaxEntries)
        out.erase(out.begin() + kMaxEntries, out.end());
    return out;
}

QString apply(const QString &text, const List &entries)
{
    if (text.isEmpty() || entries.isEmpty())
        return text;
    // the longest word first, so that "New York" wins over "New"
    List sorted;
    for (const Entry &e : entries)
        if (!e.word.trimmed().isEmpty() && !e.spoken.isEmpty())
            sorted.append({e.word.trimmed(), e.spoken});
    if (sorted.isEmpty())
        return text;
    std::stable_sort(sorted.begin(), sorted.end(), [](const Entry &a, const Entry &b) { return a.word.size() > b.word.size(); });
    // the entries by their first letter (case-folded), longest first inside: a place in the text looks at the few entries that can
    // begin there, not at all of them (a list of thousands of entries must not freeze the window)
    QHash<uint, QList<int>> byFirst;
    for (int k = 0; k < sorted.size(); ++k)
        byFirst[uint(QChar::toCaseFolded(char32_t(sorted[k].word[0].unicode())))].append(k);
    QString out;
    out.reserve(text.size() + 16);
    int i = 0;
    bool changed = false;
    while (i < text.size()) {
        bool done = false;
        const auto cand = byFirst.constFind(uint(QChar::toCaseFolded(char32_t(text[i].unicode()))));
        if (cand != byFirst.constEnd()) {
            for (int k : std::as_const(cand.value())) {
                const Entry &e = sorted[k];
                if (matchesAt(text, i, e.word)) {
                    out += e.spoken;
                    i += e.word.size();
                    changed = done = true;
                    break;
                }
            }
        }
        if (!done) {
            out += text[i];
            ++i;
        }
    }
    return changed ? out : text;
}

int occurrences(const QString &text, const Entry &entry)
{
    const QString w = entry.word.trimmed();
    if (w.isEmpty())
        return 0;
    int n = 0;
    for (int i = 0; i < text.size();) {
        if (matchesAt(text, i, w)) {
            ++n;
            i += w.size();
        } else {
            ++i;
        }
    }
    return n;
}

} // namespace pronunciation
} // namespace qb
