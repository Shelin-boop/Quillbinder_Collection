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
    if (text.mid(pos, word.size()).compare(word, Qt::CaseInsensitive) != 0)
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
        if (w.isEmpty() || s.isEmpty())
            continue;
        const QString key = w.toCaseFolded();
        byWord.insert(key, {w, s});
    }
    List out = byWord.values();
    std::sort(out.begin(), out.end(), [](const Entry &a, const Entry &b) {
        const int c = a.word.compare(b.word, Qt::CaseInsensitive);
        return c != 0 ? c < 0 : a.word < b.word;
    });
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
    QString out;
    out.reserve(text.size() + 16);
    int i = 0;
    bool changed = false;
    while (i < text.size()) {
        bool done = false;
        for (const Entry &e : std::as_const(sorted)) {
            if (matchesAt(text, i, e.word)) {
                out += e.spoken;
                i += e.word.size();
                changed = done = true;
                break;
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
