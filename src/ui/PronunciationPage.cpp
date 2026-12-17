#include "ui/PronunciationPage.h"

#include "core/Project.h"
#include "core/ReadAloud.h"
#include "ui/PronunciationDialog.h"
#include "ui/ProjectLook.h"

#include <QDir>

#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

namespace qb {

PronunciationPage::PronunciationPage(Project *project, QWidget *parent)
    : QWidget(parent), m_project(project), m_folder(project ? QDir::cleanPath(project->folderPath()) : QString())
{
    setObjectName(QStringLiteral("pronunciationPage"));
    auto *lay = new QVBoxLayout(this);
    m_note = new QLabel(tr("Open a project to keep a pronunciation list: it is saved in the project."), this);
    m_note->setObjectName(QStringLiteral("pronNoProject"));
    m_note->setWordWrap(true);
    lay->addWidget(m_note);
    m_table = new QTableWidget(0, 2, this);
    m_table->setObjectName(QStringLiteral("pronTable"));
    m_table->setHorizontalHeaderLabels({tr("Word"), tr("Spoken as")});
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setMinimumHeight(140);
    m_table->setToolTip(tr("Words that the voice reads wrongly (names, made-up words, foreign words) with a spelling that it "
                           "reads right. The list belongs to this project and counts for every language of it."));
    lay->addWidget(m_table, 1);
    auto *row = new QHBoxLayout;
    m_add = new QPushButton(tr("Add..."), this);
    m_add->setObjectName(QStringLiteral("pronAdd"));
    m_change = new QPushButton(tr("Change..."), this);
    m_change->setObjectName(QStringLiteral("pronChange"));
    m_remove = new QPushButton(tr("Remove"), this);
    m_remove->setObjectName(QStringLiteral("pronRemove"));
    row->addWidget(m_add);
    row->addWidget(m_change);
    row->addWidget(m_remove);
    row->addStretch(1);
    lay->addLayout(row);

    connect(m_add, &QPushButton::clicked, this, [this] { editEntry(-1); });
    connect(m_change, &QPushButton::clicked, this, [this] { editEntry(m_table->currentRow()); });
    connect(m_remove, &QPushButton::clicked, this, [this] { removeEntry(m_table->currentRow()); });
    connect(m_table, &QTableWidget::itemSelectionChanged, this, [this] { updateButtons(); });
    connect(m_table, &QTableWidget::cellDoubleClicked, this, [this](int r, int) { editEntry(r); });
    if (m_project)
        m_list = pronunciation::normalized(m_project->pronunciations);
    m_note->setVisible(!m_project);
    fill();
}

void PronunciationPage::fill()
{
    m_table->setRowCount(0);
    for (const pronunciation::Entry &e : m_list) {
        const int r = m_table->rowCount();
        m_table->insertRow(r);
        m_table->setItem(r, 0, new QTableWidgetItem(e.word));
        m_table->setItem(r, 1, new QTableWidgetItem(e.spoken));
    }
    updateButtons();
}

void PronunciationPage::updateButtons()
{
    const bool has = m_table->currentRow() >= 0 && m_table->currentRow() < m_list.size();
    m_table->setEnabled(m_project != nullptr);
    m_add->setEnabled(m_project != nullptr);
    m_change->setEnabled(m_project && has);
    m_remove->setEnabled(m_project && has);
}

void PronunciationPage::setEntries(const pronunciation::List &list)
{
    m_list = pronunciation::normalized(list);
    fill();
}

void PronunciationPage::addEntry(const pronunciation::Entry &e)
{
    if (e.word.trimmed().isEmpty() || e.spoken.trimmed().isEmpty())
        return;
    pronunciation::List l = m_list;
    l << e;
    setEntries(l);
}

void PronunciationPage::removeEntry(int row)
{
    if (row < 0 || row >= m_list.size())
        return;
    m_list.removeAt(row);
    fill();
}

bool PronunciationPage::editEntry(int row)
{
    if (!m_project)
        return false;
    const bool isNew = row < 0 || row >= m_list.size();
    PronunciationDialog dlg(isNew ? pronunciation::Entry() : m_list[row], this);
    if (dlg.exec() != QDialog::Accepted)
        return false;
    const pronunciation::Entry e = dlg.entry();
    if (e.word.isEmpty() || e.spoken.isEmpty())
        return false;
    pronunciation::List l = m_list;
    if (!isNew)
        l.removeAt(row);
    l << e;   // (normalized(): a word twice keeps the last one)
    setEntries(l);
    return true;
}

void PronunciationPage::apply()
{
    Project *p = m_project.data();
    if (!p && !m_folder.isEmpty()) {   // (item 229) closed meanwhile: the same project opened again (Live Sync)?
        Project *now = look::project();
        if (now && QDir::cleanPath(now->folderPath()) == m_folder)
            p = now;
    }
    if (!p)
        return;
    m_project = p;
    p->setPronunciations(m_list);
    readaloud::Session::shared().setPronunciations(p->pronunciations);
}

} // namespace qb
