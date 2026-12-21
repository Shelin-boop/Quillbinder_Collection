// Search tools of the main window: project replace, find by formatting,
// highlighting the matches of a project search, the quick search list.
#include "core/BinderItem.h"
#include "core/DocumentStore.h"
#include "core/ItemIcons.h"
#include "core/Search.h"
#include "core/Snapshots.h"
#include "text/FormatFind.h"
#include "text/TextUtil.h"
#include "ui/BinderPanel.h"
#include "ui/MainWindow.h"
#include "ui/SearchTools.h"
#include "ui/TargetLineEdit.h"
#include "ui/TextColumnView.h"
#include "ui/TextEditor.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QCompleter>
#include <QDirIterator>
#include <QLocale>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QSet>
#include <QStandardItemModel>
#include <QTextCursor>
#include <QTimer>

#include <limits>

namespace qb {

void MainWindow::applySearchHighlights()
{
    QRegularExpression re(QStringLiteral("(?")); // invalid = no highlights
    QString findText;
    if (m_project && m_binder->showsSearchResults()) {
        const SearchQuery q = m_binder->searchQuery();
        if (!q.invert && !q.text.trimmed().isEmpty()) {
            re = search::pattern(q);
            if (!q.regex)
                findText = q.exactPhrase ? q.text.trimmed() : q.text.split(QLatin1Char(' '), Qt::SkipEmptyParts).value(0);
        }
    }
    for (EditorPane *pane : m_panes)
        pane->setSearchPattern(re, findText);
    updateActions(); // the selection the commands act on may be another list now
}

void MainWindow::stepSearchHit(bool backward)
{
    if (!m_project || !m_binder->showsSearchResults())
        return;
    ItemListWidget *list = m_binder->resultsList();
    const int n = list->count();
    if (n == 0) {
        showStatusNote(tr("No hits."), 4000);
        return;
    }
    EditorPane *pane = binderTarget() ? binderTarget() : m_active;
    // the documents shown first; a result that is not shown yet is opened below
    const int row = list->currentRow();
    if (pane && row >= 0 && pane->stepMatch(backward))
        return;
    int next = row < 0 ? (backward ? n - 1 : 0) : row + (backward ? -1 : 1);
    bool wrapped = false;
    if (next < 0) {
        next = n - 1;
        wrapped = true;
    } else if (next >= n) {
        next = 0;
        wrapped = true;
    }
    list->setCurrentRow(next); // (the result opens in the pane: onBinderSelection, which shows its first hit)
    QTimer::singleShot(0, this, [this, backward, wrapped] {
        EditorPane *target = binderTarget() ? binderTarget() : m_active;
        const bool found = target && (backward ? target->revealLastMatch() : target->revealFirstMatch());
        if (!found)
            showStatusNote(tr("This result has its hit outside the text (a title, a synopsis, the notes or a keyword)."), 5000);
        else if (wrapped)
            showStatusNote(backward ? tr("Continued from the last hit.") : tr("Continued from the first hit."), 4000);
    });
}

void MainWindow::projectReplace()
{
    ProjectReplaceDialog dlg(m_project.get(), this);
    dlg.setSelection(m_binder->selectedItems());
    connect(&dlg, &ProjectReplaceDialog::replaced, this, [this](const ReplaceResult &r) { afterProjectWideChange(r.total()); });
    dlg.exec();
}

void MainWindow::afterProjectWideChange(int changes)
{
    if (changes == 0 || !m_project)
        return;
    for (EditorPane *pane : m_panes) {
        pane->refreshHeader();
        pane->updateFooter();
    }
    refreshInspector();
    updateWindowTitle();
    m_project->save(); // texts in files are already rewritten; bring the open ones and the titles along
    if (m_binder->showsSearchResults())
        m_binder->runSearch(m_binder->searchQuery());
}

void MainWindow::convertQuotes(bool typographic, const QString &style, QWidget *parent)
{
    if (!m_project)
        return;
    ConvertQuotesDialog dlg(m_project.get(), typographic, style, parent ? parent : this);
    dlg.setSelection(m_binder->selectedItems());
    connect(&dlg, &ConvertQuotesDialog::converted, this, [this](const ReplaceResult &r) { afterProjectWideChange(r.total()); });
    dlg.exec();
}

void MainWindow::showFormatFind()
{
    if (!m_formatFind) {
        m_formatFind = new FormatFindWindow(m_project.get(), this);
        m_formatFind->setAttribute(Qt::WA_DeleteOnClose);
        connect(m_formatFind, &FormatFindWindow::findRequested, this, [this](bool backward) { findFormatting(backward); });
    }
    m_formatFind->show();
    m_formatFind->raise();
    m_formatFind->activateWindow();
}

bool MainWindow::findFormatting(bool backward)
{
    if (!m_project)
        return false;
    if (!m_formatFind) {
        showFormatFind(); // nothing asked for yet
        return false;
    }
    const fmtfind::Query q = m_formatFind->query();
    const bool everywhere = m_formatFind->allDocuments();
    const Formatting f = m_project->formatting;
    QPointer<FormatFindWindow> win = m_formatFind;
    auto status = [win](const QString &text) {
        if (win)
            win->setStatus(text);
    };
    // The text the last hit was in: the walk goes on from there, also while
    // the keyboard is still in the Find by Formatting window (unless the
    // writer has clicked into another text since).
    static QPointer<TextEditor> lastHit, activeThen;
    auto select = [this](TextEditor *e, const fmtfind::Range &r) {
        QTextCursor c(e->document());
        c.setPosition(r.start);
        c.setPosition(r.end, QTextCursor::KeepAnchor);
        e->setTextCursor(c);
        m_active->textView()->ensureCursorVisible(e);
        if (!m_formatFind || !m_formatFind->isActiveWindow())
            e->setFocus();
        lastHit = e;
        activeThen = m_active->currentEditor();
    };
    auto endOf = [](TextEditor *e) { return e->document()->characterCount(); };

    // 1. the texts the active editor shows, from the cursor on
    const QList<TextEditor *> eds = m_active->textView()->editors();
    TextEditor *cur = m_active->currentEditor();
    if (lastHit && eds.contains(lastHit) && cur == activeThen)
        cur = lastHit;
    if (!eds.isEmpty() && !eds.contains(cur))
        cur = backward ? eds.last() : eds.first();
    if (cur && eds.contains(cur)) {
        const int idx = int(eds.indexOf(cur));
        for (int i = idx; i >= 0 && i < eds.size(); i += backward ? -1 : 1) {
            TextEditor *e = eds[i];
            const int from = i == idx ? (backward ? e->textCursor().selectionStart() : e->textCursor().selectionEnd())
                                      : (backward ? endOf(e) : 0);
            const fmtfind::Range r = fmtfind::next(e->document(), q, f, from, backward);
            if (r.isValid()) {
                select(e, r);
                status(QString());
                return true;
            }
        }
    }
    auto wrapShown = [&]() {
        // back to the start (the end) of what is shown
        for (int n = 0; n < eds.size(); ++n) {
            TextEditor *e = eds[backward ? eds.size() - 1 - n : n];
            const fmtfind::Range r = fmtfind::next(e->document(), q, f, backward ? endOf(e) : 0, backward);
            if (r.isValid()) {
                select(e, r);
                return true;
            }
        }
        return false;
    };
    if (!everywhere) {
        if (wrapShown()) {
            status(backward ? tr("Continued from the end.") : tr("Continued from the beginning."));
            return true;
        }
        status(tr("Not found in this editor."));
        QApplication::beep();
        return false;
    }

    // 2. the other documents of the project, in binder order
    QList<BinderItem *> order;
    for (BinderItem *it : m_project->allItems())
        if (it->hasText() && !m_project->isInTrash(it) && it->type != ItemType::Trash)
            order << it;
    QSet<BinderItem *> shown;
    for (TextEditor *e : eds)
        if (e->item())
            shown.insert(e->item());
    int start = backward ? int(order.size()) : -1;
    for (int i = 0; i < order.size(); ++i)
        if (shown.contains(order[i])) {
            start = i;
            if (backward)
                break; // before the first one shown
        }
    const int count = int(order.size());
    for (int n = 1; n <= count; ++n) {
        const int i = (((start + (backward ? -n : n)) % count) + count) % count;
        BinderItem *it = order[i];
        if (shown.contains(it))
            continue;
        const int hits = m_project->docs()->editStored(
            it->id, false, [&](QTextDocument *d) { return int(fmtfind::all(d, q, f).size()); });
        if (hits <= 0)
            continue;
        loadInPane(m_active, {it});
        m_updatingUi = true;
        m_binder->select({it}, false);
        m_updatingUi = false;
        const QList<TextEditor *> now = m_active->textView()->editors();
        if (now.isEmpty())
            continue;
        TextEditor *e = now.first();
        const fmtfind::Range r = fmtfind::next(e->document(), q, f, backward ? endOf(e) : 0, backward);
        if (!r.isValid())
            continue;
        select(e, r);
        status(tr("In \"%1\".").arg(it->title.isEmpty() ? tr("Untitled") : it->title));
        return true;
    }
    // 3. nothing elsewhere: around again in what is shown
    if (wrapShown()) {
        status(tr("No other document has it; continued from the %1.").arg(backward ? tr("end") : tr("beginning")));
        return true;
    }
    status(tr("Not found."));
    QApplication::beep();
    return false;
}

void MainWindow::fillQuickSearch(bool dropDown)
{
    m_completerModel->clear();
    // 0.109.2: the arrows go through the list as it is shown now
    m_quickIds.clear();
    m_quickKinds.clear();
    if (!m_project || m_quickSearch->text().trimmed().size() < 2) {
        // 0.109.1 (item 363): the field emptied (its X, the text deleted): the list goes too; Qt's completer had opened it again
        // with the old findings when the text changed, and an emptied list stayed open as an empty box
        if (m_completer && m_completer->popup())
            m_completer->popup()->hide();
        m_quickPrev->setVisible(false);
        m_quickNext->setVisible(false);
        return;
    }
    // 0.109.1 (item 363): all findings (before, ten of each kind); the list scrolls
    const QList<QuickHit> hits = quickSearchGrouped(m_project.get(), m_quickSearch->text(), std::numeric_limits<int>::max());
    int lastKind = -1;
    for (const QuickHit &h : hits) {
        if (int(h.kind) != lastKind) {
            lastKind = int(h.kind);
            auto *head = new QStandardItem(h.kind == QuickHit::Title ? tr("Titles")
                                           : h.kind == QuickHit::Synopsis ? tr("Synopses") : tr("Text"));
            head->setFlags(Qt::NoItemFlags);
            QFont hf = m_quickSearch->font();
            hf.setBold(true);
            hf.setPointSizeF(hf.pointSizeF() * 0.9);
            head->setFont(hf);
            head->setData(QStringLiteral("header"), Qt::UserRole + 2);
            m_completerModel->appendRow(head);
        }
        BinderItem *it = h.item;
        auto *row = new QStandardItem(icons::forItem(m_project.get(), it), it->title.isEmpty() ? tr("Untitled") : it->title);
        row->setData(it->id, Qt::UserRole + 1);
        QString path;
        for (BinderItem *p = it->parent; p && p->parent; p = p->parent)
            path.prepend(p->title + QStringLiteral(" › "));
        row->setToolTip(h.excerpt.isEmpty() ? path + it->title : path + it->title + QLatin1Char('\n') + h.excerpt);
        m_completerModel->appendRow(row);
        m_quickIds << it->id;
        m_quickKinds << int(h.kind);
    }
    // 0.109.2: the headings as high as a finding: Qt's completer counts the list's height from its first row, a heading in the
    // smaller font, and showed about five rows of the 22 it may show
    if (QAbstractItemView *view = m_completer->popup(); view && m_completerModel->rowCount() > 1) {
        const int h = view->sizeHintForRow(1);
        for (int r = 0; h > 0 && r < m_completerModel->rowCount(); ++r)
            if (QStandardItem *head = m_completerModel->item(r); head && !(head->flags() & Qt::ItemIsSelectable))
                head->setSizeHint(QSize(view->sizeHintForIndex(head->index()).width(), h));
    }
    // 0.109.2: the arrows while there is more than one match to go to: two documents or more, or one with two matches in its text
    bool several = hits.size() > 1;
    if (hits.size() == 1 && hits.first().item->hasText())
        several = search::countMatches(m_project->docs()->plainText(hits.first().item->id),
                                       search::quickPattern(m_quickSearch->text()), 2)
                  > 1;
    m_quickPrev->setVisible(several);
    m_quickNext->setVisible(several);
    if (!dropDown)
        return;
    // (0.109.2: what was typed is the prefix: Up past the first finding gives it back to the field)
    if (auto *field = qobject_cast<QLineEdit *>(m_completer->widget()))
        m_completer->setCompletionPrefix(field->text());
    m_completer->complete();
}

void MainWindow::clearQuickFindings(bool marks)
{
    if (m_completerModel)
        m_completerModel->clear();
    if (m_completer && m_completer->popup())
        m_completer->popup()->hide();
    m_quickIds.clear();
    m_quickKinds.clear();
    m_quickAt.clear();
    if (m_quickPrev)
        m_quickPrev->setVisible(false);
    if (m_quickNext)
        m_quickNext->setVisible(false);
    if (marks && m_quickSearchMark) {
        m_quickSearchMark = false;
        applySearchHighlights(); // (the project search's marks, where its results are shown, or none)
    }
}

void MainWindow::openQuickFinding(BinderItem *it, bool last, const QString &note)
{
    if (!m_project || !it || !m_active)
        return;
    // the words searched for are marked in the text and the first one is selected (0.14.1; 0.109.2: the last one when the
    // Previous arrow comes to the document)
    const QString term = m_quickSearch->term.trimmed();
    m_quickAt = it->id;
    EditorPane *pane = m_active;
    loadInPane(pane, {it});
    m_updatingUi = true;
    m_binder->select({it}, false);
    m_updatingUi = false;
    if (!term.isEmpty()) {
        m_quickSearchMark = true;
        pane->setSearchHighlight(term);
    }
    const int row = int(m_quickIds.indexOf(it->id));
    const int kind = row >= 0 ? m_quickKinds.value(row, QuickHit::Text) : int(QuickHit::Text);
    // (after the completer has written into the field: the field keeps the search; the list has folded up)
    QTimer::singleShot(0, this, [this, pane = QPointer<EditorPane>(pane), term, last, kind, note] {
        if (m_quickSearch && !m_quickSearch->term.isEmpty() && m_quickSearch->text() != m_quickSearch->term)
            m_quickSearch->setText(m_quickSearch->term);
        if (!pane)
            return;
        pane->focusEditor();
        const bool shown = !term.isEmpty() && (last ? pane->revealLastMatch() : pane->revealFirstMatch());
        // 0.109.2: a document found by its title or its synopsis alone opens; the status bar says where the match is
        QStringList notes;
        if (!note.isEmpty())
            notes << note;
        if (!term.isEmpty() && !shown && kind == QuickHit::Title)
            notes << tr("Found in the title.");
        else if (!term.isEmpty() && !shown && kind == QuickHit::Synopsis)
            notes << tr("Found in the synopsis.");
        if (!notes.isEmpty())
            showStatusNote(notes.join(QLatin1Char(' ')), 4000);
    });
}

void MainWindow::stepQuickSearch(bool backward)
{
    if (!m_project || !m_active)
        return;
    // a list still waiting for its 0.2 s is made now (the arrows go by the text in the field), without dropping it down
    if (m_quickTimer && m_quickTimer->isActive()) {
        m_quickTimer->stop();
        fillQuickSearch(false);
    }
    const QString term = m_quickSearch->term.trimmed();
    const int n = int(m_quickIds.size());
    if (term.size() < 2 || n == 0)
        return;
    if (m_completer && m_completer->popup())
        m_completer->popup()->hide();
    // 1. the next match in the document opened from the list, after (before) the cursor
    const int row = int(m_quickIds.indexOf(m_quickAt));
    BinderItem *at = row >= 0 ? m_project->item(m_quickAt) : nullptr;
    if (at && m_active->items() == QList<BinderItem *>{at}) {
        if (!m_quickSearchMark || m_active->searchPattern().pattern() != search::quickPattern(term).pattern()) {
            m_quickSearchMark = true; // (marked again: another document was chosen in between, or the text changed)
            m_active->setSearchHighlight(term);
        }
        if (m_active->stepMatch(backward)) {
            m_active->focusEditor();
            return;
        }
    }
    // 2. the next (previous) document of the list, at its first (last) match; after the end the first one (and the other way
    // round); a document no longer in the project (deleted, in the Trash) is passed over
    int next = row;
    bool wrapped = false;
    for (int tries = 0; tries < n; ++tries) {
        if (next < 0)
            next = backward ? n - 1 : 0;
        else
            next += backward ? -1 : 1;
        if (next < 0 || next >= n) {
            next = backward ? n - 1 : 0;
            wrapped = true;
        }
        BinderItem *it = m_project->item(m_quickIds.at(next));
        if (!it || m_project->isInTrash(it))
            continue;
        openQuickFinding(it, backward,
                         !wrapped ? QString() : backward ? tr("Continued from the last match.") : tr("Continued from the first match."));
        return;
    }
}

} // namespace qb

namespace qb {

// ---------------------------------------------------------- old snapshots (0.61.1)

void MainWindow::updateSnapshotAction()
{
    QAction *ac = a.value(QStringLiteral("deleteSnapshots"));
    if (!ac)
        return;
    bool any = false;
    if (m_project)
        for (BinderItem *it : m_project->allItems())
            if (it->hasSnapshots) {
                any = true;
                break;
            }
    ac->setEnabled(any);
}

int MainWindow::deleteOldSnapshots(bool ask)
{
    if (!m_project)
        return 0;
    const snapshots::Totals t = snapshots::totals(m_project.get());
    if (t.snapshots == 0) {
        updateSnapshotAction();
        return 0;
    }
    if (ask) {
        // what the writer sees as the project: the .scriv of a Scrivener-format project
        qint64 bytes = t.bytes;
        if (!m_project->scrivenerPath.isEmpty()) {
            qint64 scriv = 0;
            QDirIterator it(m_project->scrivenerPath + QLatin1String("/Snapshots"), QDir::Files | QDir::Hidden,
                            QDirIterator::Subdirectories);
            while (it.hasNext()) {
                it.next();
                scriv += it.fileInfo().size();
            }
            bytes = qMax(bytes, scriv);
        }
        QMessageBox box(QMessageBox::Warning, tr("Delete Old Snapshots"),
                        tr("Delete all %Ln snapshot(s) of %1 forever?", "", t.snapshots).arg(tr("%Ln document(s)", "", t.documents)),
                        QMessageBox::Cancel, this);
        box.setObjectName(QStringLiteral("deleteSnapshotsQuestion"));
        box.setInformativeText(tr("They take %1. The texts stay as they are now; only their earlier versions go, also those "
                                  "of documents in the Trash. This cannot be undone: a backup (File > Back Up) beforehand "
                                  "is a good idea.")
                                   .arg(QLocale().formattedDataSize(bytes, 1, QLocale::DataSizeSIFormat)));
        QPushButton *del = box.addButton(tr("Delete Snapshots"), QMessageBox::DestructiveRole);
        box.setDefaultButton(QMessageBox::Cancel);
        box.exec();
        if (box.clickedButton() != del)
            return 0;
    }
    QString err;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const int n = snapshots::removeAll(m_project.get(), &err);
    // 0.100.0 (S-I11): the inspector is refreshed before the save, not after it: it reads the notes of the selected document
    // (also one in the Trash), and a text that is only shown counts as changed until the next save, so the project was not
    // "saved in full at once" when this function ended
    refreshInspector();
    updateSnapshotAction();
    // a Scrivener-format project takes them out of the .scriv with this full save; its result is checked (0.100.0)
    QString saveErr;
    const bool saved = m_project->save(&saveErr);
    QApplication::restoreOverrideCursor();
    if (!saved) {
        const QString why = saveErr.isEmpty() ? tr("The project could not be saved.") : saveErr;
        err = err.isEmpty() ? why : err + QLatin1Char('\n') + why;
    }
    if (!err.isEmpty())
        QMessageBox::warning(this, tr("Delete Old Snapshots"), err);
    else if (ask)
        showStatusNote(tr("%Ln snapshot(s) deleted.", "", n), 6000);
    return n;
}

} // namespace qb
