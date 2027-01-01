// The plot grid (0.116.0): a column for each plot line, a row for each scene, a short note in each cell.
#include "core/BinderModel.h"
#include "core/ItemIcons.h"
#include "core/Project.h"
#include "ui/Ask.h"
#include "ui/FlowLayout.h"
#include "ui/HintLabel.h"
#include "ui/MenuGuard.h"
#include "ui/ObjectsUi.h"
#include "ui/StoryDialogs.h"
#include "ui/StoryPages.h"

#include <QCheckBox>
#include <QCoreApplication>
#include <QHeaderView>
#include <QLabel>
#include <QMenu>
#include <QPlainTextEdit>
#include <QScopedValueRollback>
#include <QScrollArea>
#include <QSpinBox>
#include <QToolButton>
#include <QVBoxLayout>

namespace qb {
namespace story {

namespace {
struct S {
    Q_DECLARE_TR_FUNCTIONS(Story)
};
} // namespace

PlotPage::PlotPage(Project *project, Appearances *who, QWidget *parent) : StoryPage(TopHeader::Lying, Part::Plot, project, who, parent)
{
    setObjectName(QStringLiteral("storyPlot"));
    m_model = new PlotModel(who, m_board, this);
    m_table->setModel(m_model);
    m_table->setObjectName(QStringLiteral("plotTable"));
    m_table->setAccessibleName(S::tr("Plot grid"));

    m_new = new QToolButton(m_barBox);
    m_new->setObjectName(QStringLiteral("plotNew"));
    m_new->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_new->setIcon(icons::action(QStringLiteral("list-add")));
    m_new->setText(S::tr("New Plot Line..."));
    m_bar->addWidget(m_new);
    m_onlyNoted = new QCheckBox(S::tr("Only scenes with notes"), m_barBox);
    m_onlyNoted->setObjectName(QStringLiteral("plotOnlyNoted"));
    m_bar->addWidget(m_onlyNoted);
    m_gap = new QSpinBox(m_barBox);
    m_gap->setObjectName(QStringLiteral("plotGap"));
    m_gap->setRange(1, 999);
    m_gap->setValue(5);
    m_gap->setSuffix(S::tr(" scenes"));
    m_gap->setToolTip(S::tr("A plot line that is dropped for so many scenes or more is marked"));
    m_bar->addWidget(barPair(S::tr("Mark dropped lines from:"), m_gap));

    m_lineBox = new QWidget(m_body);
    m_lineLayout = new QVBoxLayout(m_lineBox);
    m_lineLayout->setContentsMargins(0, 0, 0, 0);
    m_lineLayout->setSpacing(3);
    m_bodyLayout->addWidget(m_lineBox);
    m_peopleLabel = words(m_body, true);
    m_peopleLabel->setText(S::tr("In this scene:"));
    m_bodyLayout->addWidget(m_peopleLabel);
    m_people = new ChipList(false, m_body);
    m_people->setObjectName(QStringLiteral("plotPeople"));
    m_people->setWords(S::tr("Open the Sheet"), QString(), QString());
    m_bodyLayout->addWidget(m_people);
    m_synopsisLabel = words(m_body, true);
    m_synopsisLabel->setText(S::tr("Synopsis:"));
    m_bodyLayout->addWidget(m_synopsisLabel);
    m_synopsis = words(m_body);
    m_synopsis->setObjectName(QStringLiteral("plotSynopsis"));
    m_bodyLayout->addWidget(m_synopsis);

    m_typed.setSingleShot(true);
    m_typed.setInterval(900);
    connect(&m_typed, &QTimer::timeout, this, &PlotPage::commitFields);
    connect(m_new, &QToolButton::clicked, this, &PlotPage::newLine);
    connect(m_onlyNoted, &QCheckBox::toggled, this, &PlotPage::applyView);
    connect(m_gap, &QSpinBox::valueChanged, this, &PlotPage::applyView);
    connect(m_people, &ChipList::activated, this, &StoryPage::openObjectRequested);
    connect(m_table->selectionModel(), &QItemSelectionModel::currentChanged, this, [this](const QModelIndex &i) {
        if (m_filling || !i.isValid())
            return;
        commitFields();
        m_scene = m_model->rows().value(i.row()).id;
        fillPanel();
    });
    connect(m_table->side(), &QHeaderView::sectionClicked, this, [this](int row) {
        if (m_model->rows().value(row).number == 0)
            return; // (a folder)
        commitFields();
        m_scene = m_model->rows().value(row).id;
        if (m_model->columnCount() > 0) {
            const QScopedValueRollback<bool> f(m_filling, true);
            m_table->setCurrentIndex(m_model->index(row, qMax(0, m_table->currentIndex().column())));
        }
        fillPanel();
    });
    connect(m_table, &StoryTable::columnMenu, this, &PlotPage::lineMenu);
    connect(m_table, &QWidget::customContextMenuRequested, this, &PlotPage::cellMenu);
    m_table->top()->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_table->top(), &QWidget::customContextMenuRequested, this, [this](const QPoint &p) {
        lineMenu(m_table->top()->logicalIndexAt(p), m_table->top()->viewport()->mapToGlobal(p));
    });
    // (a note was typed in the table: what came meanwhile is shown now)
    connect(m_table->itemDelegate(), &QAbstractItemDelegate::closeEditor, this, [this] { QTimer::singleShot(0, this, &StoryPage::reload); });
#ifdef Q_OS_ANDROID
    m_empty->setText(S::tr("Tap a cell to choose the scene. Tap it again to write a note there."));
#else
    m_empty->setText(S::tr("Click a cell to choose the scene. Double-click it, or simply begin to type, to write a note there."));
#endif
    forFingers(this);
}

QPlainTextEdit *PlotPage::cellEditor() const
{
    for (QPlainTextEdit *e : m_table->findChildren<QPlainTextEdit *>(QStringLiteral("plotCellEditor")))
        if (!e->isHidden()) // (one that was closed is hidden until it goes)
            return e;
    return nullptr;
}

bool PlotPage::isTyping() const { return cellEditor() != nullptr; }

void PlotPage::applyView()
{
    if (!m_filling)
        reload();
}

void PlotPage::commit()
{
    if (QPlainTextEdit *e = cellEditor()) {
        emit m_table->itemDelegate()->commitData(e);
        emit m_table->itemDelegate()->closeEditor(e, QAbstractItemDelegate::NoHint);
    }
    commitFields();
}

void PlotPage::keep()
{
    if (QPlainTextEdit *e = cellEditor()) {
        const QPersistentModelIndex i = m_table->currentIndex();
        emit m_table->itemDelegate()->commitData(e);
        if (i.isValid())
            e->setProperty("before", i.data(Qt::EditRole));
    }
    commitFields();
}

void PlotPage::commitFields()
{
    m_typed.stop();
    if (m_fieldScene.isEmpty() || !m_project || !m_project->item(m_fieldScene))
        return;
    for (const QString &l : std::as_const(m_fieldLines))
        if (QPlainTextEdit *e = m_fields.value(l); e && e->document()->isModified()) {
            e->document()->setModified(false);
            m_board->setNote(m_fieldScene, l, noteOfBoth(e->property("before").toString(), e->toPlainText(), m_board->note(m_fieldScene, l)));
            e->setProperty("before", m_board->note(m_fieldScene, l));
        }
}

void PlotPage::refresh()
{
    const QScopedValueRollback<bool> f(m_filling, true);
    const int column = m_table->currentIndex().column();
    m_model->setView(m_onlyNoted->isChecked(), m_gap->value());
    const int row = m_model->rowOf(m_scene);
    if (row >= 0 && m_model->columnCount() > 0) {
        if (m_table->currentIndex().row() != row || m_table->currentIndex().column() < 0)
            m_table->setCurrentIndex(m_model->index(row, qBound(0, column, m_model->columnCount() - 1)));
    }
    if (!m_project->item(m_scene))
        m_scene.clear();
    if (m_model->columnCount() == 0)
        m_table->setHint(S::tr("There is no plot line yet. Press \"New Plot Line...\", for example for the main plot, a love story, or a riddle. Each one becomes a column, and in each scene you can note what happens for it."));
    else if (m_model->rows().isEmpty())
        m_table->setHint(m_onlyNoted->isChecked() ? S::tr("No scene has a note yet.") : S::tr("There is no scene in the draft yet."));
    else
        m_table->setHint(QString());
    m_legend->setText(S::tr("Enter keeps a note, Shift+Enter begins a new line in it, Esc leaves it as it was. Yellow: the line is dropped for long and comes back. Notes are never part of the text."));
    m_new->setEnabled(canChange());
}

bool PlotPage::showScene(const QString &id)
{
    const int row = m_model->rowOf(id);
    if (row < 0)
        return false;
    commitFields();
    m_scene = id;
    if (m_model->columnCount() > 0) {
        const QScopedValueRollback<bool> f(m_filling, true);
        const QModelIndex i = m_model->index(row, qMax(0, m_table->currentIndex().column()));
        m_table->setCurrentIndex(i);
        m_table->scrollTo(i);
    }
    fillPanel();
    return true;
}

void PlotPage::newLine()
{
    PlotLine l;
    l.color = m_board->nextColor();
    LineDialog d(l, true, this);
    if (d.exec() != QDialog::Accepted)
        return;
    PlotLine made = d.line();
    const QString id = m_board->addLine(made.name, made.color);
    if (!made.about.isEmpty())
        if (const PlotLine *p = m_board->line(id)) {
            PlotLine x = *p;
            x.about = made.about;
            m_board->setLine(x);
        }
    reload();
    for (int i = 0; i < m_model->lines().size(); ++i)
        if (m_model->lines().at(i).id == id) {
            int row = m_model->rowOf(m_scene);
            while (row < 0 || (row < m_model->rows().size() && m_model->rows().at(row).number == 0))
                ++row; // (a folder has no cells: the first scene in it)
            const QModelIndex at = m_model->index(row, i);
            if (at.isValid()) {
                m_table->setCurrentIndex(at);
                m_table->scrollTo(at);
            }
        }
}

void PlotPage::fillPanel()
{
    const Row *row = nullptr;
    for (const Row &r : m_who->rows())
        if (r.id == m_scene)
            row = &r;
    if (!row || row->number == 0) {
        commitFields();
        m_fieldScene.clear();
        setHead(row ? row->title : QString(), row ? S::tr("A folder without a text of its own") : QString(), QString());
        if (row)
            m_body->hide();
        return;
    }
    setHead(row->title, row->chapter != row->id && !titleOf(row->chapter).isEmpty() ? S::tr("Scene %1, in \"%2\"").arg(row->number).arg(titleOf(row->chapter))
                                                                                  : S::tr("Scene %1").arg(row->number),
            S::tr("Open"));
    // a field for each line; those that are there stay (somebody may be typing in one)
    const QList<PlotLine> lines = m_board->lines();
    QStringList ids;
    for (const PlotLine &l : lines)
        ids << l.id;
    if (ids != m_fieldLines) {
        commitFields();
        for (const QString &id : std::as_const(m_fieldLines)) {
            delete m_fields.take(id);
            delete m_fieldNames.take(id);
        }
        m_fieldLines = ids;
        for (const QString &id : ids) {
            QLabel *name = words(m_lineBox);
            name->setTextFormat(Qt::RichText);
            auto *e = new QPlainTextEdit(m_lineBox);
            e->setObjectName(QStringLiteral("plotNote:") + id);
            e->setTabChangesFocus(true);
            e->setPlaceholderText(S::tr("nothing in this scene"));
            e->setFixedHeight(QFontMetrics(font()).lineSpacing() * 3 + 12);
            name->setBuddy(e);
            m_lineLayout->addWidget(name);
            m_lineLayout->addWidget(e);
            m_fields.insert(id, e);
            m_fieldNames.insert(id, name);
            connect(e, &QPlainTextEdit::textChanged, this, [this, e] {
                if (e->document()->isModified())
                    m_typed.start();
            });
            e->installEventFilter(this);
        }
    }
    const bool change = canChange(m_scene), other = m_fieldScene != m_scene;
    m_fieldScene = m_scene;
    for (const PlotLine &l : lines) {
        QPlainTextEdit *e = m_fields.value(l.id);
        const QString note = m_board->note(m_scene, l.id);
        if (other || (!e->document()->isModified() && e->toPlainText().trimmed() != note)) {
            e->setPlainText(note);
            e->setProperty("before", note);
            e->document()->setModified(false);
        }
        e->setReadOnly(!change);
        m_fieldNames.value(l.id)->setText(QStringLiteral("<span style=\"color:%1\">&#9632;</span>&nbsp;%2").arg(l.color.name(), l.name.toHtmlEscaped()));
        e->setAccessibleName(l.name);
    }
    m_lineBox->setVisible(!lines.isEmpty());
    const QStringList people = m_who->present(m_scene, Kind::Person) + m_who->present(m_scene, Kind::Place);
    fillChips(m_people, people, false);
    m_peopleLabel->setVisible(!people.isEmpty());
    m_people->setVisible(!people.isEmpty());
    const BinderItem *it = m_project->item(m_scene);
    const QString synopsis = it ? it->synopsis.trimmed() : QString();
    m_synopsis->setText(synopsis);
    m_synopsis->setVisible(!synopsis.isEmpty());
    m_synopsisLabel->setVisible(!synopsis.isEmpty());
}

bool PlotPage::eventFilter(QObject *o, QEvent *e)
{
    if (e->type() == QEvent::FocusOut)
        QTimer::singleShot(0, this, &PlotPage::commitFields);
    return StoryPage::eventFilter(o, e);
}

void PlotPage::lineMenu(int column, const QPoint &globalPos)
{
    if (column < 0 || column >= m_model->lines().size())
        return;
    const PlotLine l = m_model->lines().at(column);
    const bool change = canChange();
    QMenu m;
    m.addAction(S::tr("Name, Color, and Description..."), this, [this, l] {
        LineDialog d(l, false, this);
        if (d.exec() == QDialog::Accepted)
            m_board->setLine(d.line());
    })->setEnabled(change);
    m.addSeparator();
    m.addAction(S::tr("Move to the Left"), this, [this, l, column] { m_board->moveLine(l.id, column - 1); })->setEnabled(change && !l.lost && column > 0);
    m.addAction(S::tr("Move to the Right"), this, [this, l, column] { m_board->moveLine(l.id, column + 1); })
        ->setEnabled(change && !l.lost && column + 1 < m_model->lines().size() && !m_model->lines().at(column + 1).lost);
    m.addSeparator();
    m.addAction(S::tr("Delete Plot Line..."), this, [this, l] {
        const int notes = m_board->notesOf(l.id);
        const QString text = notes > 0 ? S::tr("Delete the plot line \"%1\" and its notes in %n scene(s)? The text of the scenes is not touched. You can take this back (Undo) as long as this project stays open.", nullptr, notes).arg(l.name)
                                       : S::tr("Delete the plot line \"%1\"? It has no notes yet.").arg(l.name);
        if (qb::ask::confirm(this, S::tr("Delete Plot Line"), text, S::tr("Delete Plot Line")))
            m_board->removeLine(l.id);
    })->setEnabled(change);
    qb::execGuarded(m, globalPos, this);
}

void PlotPage::cellMenu(const QPoint &pos)
{
    const QModelIndex i = m_table->indexAt(pos);
    if (!i.isValid() || m_model->rows().value(i.row()).number == 0)
        return;
    m_table->setCurrentIndex(i);
    const QString scene = m_model->rows().at(i.row()).id, line = m_model->lines().at(i.column()).id;
    const bool change = canChange(scene);
    QMenu m;
    m.addAction(S::tr("Write a Note"), this, [this, i] { m_table->edit(i); })->setEnabled(change);
    m.addAction(S::tr("Delete the Note"), this, [this, scene, line] { m_board->setNote(scene, line, QString()); })->setEnabled(change && !m_board->note(scene, line).isEmpty());
    m.addSeparator();
    m.addAction(S::tr("Open the Scene"), this, [this, scene] { emit openDocumentRequested(scene); });
    qb::execGuarded(m, m_table->viewport()->mapToGlobal(pos), this);
}

QVariantMap PlotPage::saveState() const
{
    QVariantMap m = StoryPage::saveState();
    m.insert(QStringLiteral("only"), m_onlyNoted->isChecked());
    m.insert(QStringLiteral("gap"), m_gap->value());
    return m;
}

void PlotPage::restoreState(const QVariantMap &m)
{
    StoryPage::restoreState(m);
    const QScopedValueRollback<bool> f(m_filling, true);
    m_onlyNoted->setChecked(m.value(QStringLiteral("only")).toBool());
    m_gap->setValue(m.value(QStringLiteral("gap"), 5).toInt());
}

} // namespace story
} // namespace qb
