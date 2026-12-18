#pragma once
// 0.106.2 (item 259): the quick search's list has a heading before each kind of hit ("Titles", "Synopses", "Text"). A heading
// cannot be chosen (Qt::NoItemFlags), and Qt's completer made the first row of the list, the heading, its current row on the
// first Down, from where Down did not move on: the writer could not reach a hit by the keys. Down and Up now go from hit to hit
// and skip the headings; Up from the first hit goes back to the text that was typed.

#include <functional>

class QAbstractItemModel;
class QCompleter;
class QLineEdit;

namespace qb {
namespace quicksearch {

// the next row from `from` in the direction of `step` (1: down, -1: up) that can be chosen; -1 when there is none (from -1 and
// step 1: the first one)
int nextChoice(const QAbstractItemModel *model, int from, int step);
// Down and Up in the completer's list skip the rows that cannot be chosen
void skipHeadings(QCompleter *completer);
// 0.109.1 (item 363): a click into the field while it holds a search (two characters or more) and its list is folded up calls
// `refill`, which makes the list anew and drops it down again
void dropDownOnClick(QLineEdit *field, std::function<void()> refill);

} // namespace quicksearch
} // namespace qb
