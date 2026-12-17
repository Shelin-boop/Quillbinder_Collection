#pragma once
// 0.100.0 (item 136): the pronunciation list of a project: words the speech model reads wrongly (names, made-up words, foreign
// words) with a respelling that it reads right ("Hermione" -> "Her my oh nee"). The list belongs to the project: it is kept in the
// project file (Project::pronunciations, the section <Pronunciations>), so it travels with backups, in an encrypted project
// (the file is encrypted with the rest) and through Live Sync (a section of the project file). One entry serves every language of
// the project.
//
// The respelling is applied to the text BEFORE it is given to a speech engine (the engine takes no phonemes), so any engine can
// use it: apply() is pure text. Rules: a whole word only ("Ann" does not change "Anna"), upper and lower case alike, the longest
// entry first when several begin at the same place (an entry may hold several words: "New York"), and a respelling is never
// replaced again.
#include <QList>
#include <QString>

namespace qb {
namespace pronunciation {

// 0.100.0 (audit READALOUD-8): the list comes from a project file that may come from someone else (Live Sync, a backup, a sent
// project): at most kMaxEntries entries, a word of at most kMaxWord characters and a respelling of at most kMaxSpoken characters.
constexpr int kMaxEntries = 2000;
constexpr int kMaxWord = 100;
constexpr int kMaxSpoken = 200;

struct Entry {
    QString word;     // as the writer writes it (a word, or several words)
    QString spoken;   // how it is spelled for the voice
    bool operator==(const Entry &o) const { return word == o.word && spoken == o.spoken; }
};
using List = QList<Entry>;

// What the list keeps: entries with an empty word or an empty respelling are dropped, a word twice (any case) keeps the last
// one; sorted by the word (case-insensitively) so that the saved list is the same however it was typed. An entry with a word or
// respelling over the limits is dropped, and of more than kMaxEntries entries the first kMaxEntries (in that order) are kept.
List normalized(const List &entries);

// The text with every entry's word replaced by its respelling (whole words, case-insensitive). Text without a match is returned as
// it is. A character counts as part of a word when it is a letter, a digit, a mark or an underscore; an apostrophe inside a word
// ("O'Brien") belongs to it when the entry has it.
QString apply(const QString &text, const List &entries);

// How many words of `text` an entry of the list changes (for the dialog's "used n times")
int occurrences(const QString &text, const Entry &entry);

} // namespace pronunciation
} // namespace qb
