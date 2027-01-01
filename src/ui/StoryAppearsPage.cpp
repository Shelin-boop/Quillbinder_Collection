// Who appears where (0.116.0): a table of the scenes and the characters, places, and things; what the program found in the texts, and what the
// writer corrected.
#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "core/ItemIcons.h"
#include "core/Objects.h"
#include "core/Project.h"
#include "ui/FlowLayout.h"
#include "ui/HintLabel.h"
#include "ui/MenuGuard.h"
#include "ui/ObjectsUi.h"
#include "ui/StoryDialogs.h"
#include "ui/StoryPages.h"

#include <QButtonGroup>
#include <QComboBox>
#include <QCoreApplication>
#include <QHeaderView>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QRadioButton>
#include <QScopedValueRollback>
#include <QScrollArea>
#include <QSignalBlocker>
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

AppearsPage::AppearsPage(Project *project, Appearances *who, QWidget *parent) : StoryPage(TopHeader::Turned, Part::Appears, project, who, parent)
{
    setObjectName(QStringLiteral("storyAppears"));
    m_model = new AppearsModel(who, project, this);
    m_table->setModel(m_model);
    m_table->setObjectName(QStringLiteral("appearsTable"));
    m_table->setAccessibleName(S::tr("Who appears where"));

    m_show = new QComboBox(m_barBox);
    m_show->setObjectName(QStringLiteral("appearsShow"));
    m_show->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    m_bar->addWidget(barPair(S::tr("Show:"), m_show));
    m_rowsBox = new QComboBox(m_barBox);
    m_rowsBox->setObjectName(QStringLiteral("appearsRows"));
    m_rowsBox->addItem(S::tr("Scenes"));
    m_rowsBox->addItem(S::tr("Chapters"));
    m_bar->addWidget(barPair(S::tr("Rows:"), m_rowsBox));
    m_order = new QComboBox(m_barBox);
    m_order->setObjectName(QStringLiteral("appearsOrder"));
    m_order->addItem(S::tr("Most frequent first"));
    m_order->addItem(S::tr("First appearance first"));
    m_order->addItem(S::tr("By name"));
    m_bar->addWidget(barPair(S::tr("Order:"), m_order));
    m_gap = new QSpinBox(m_barBox);
    m_gap->setObjectName(QStringLiteral("appearsGap"));
    m_gap->setRange(1, 999);
    m_gap->setValue(5);
    m_gap->setToolTip(S::tr("An absence of this length and longer is marked"));
    m_bar->addWidget(barPair(S::tr("Mark absences from:"), m_gap));
    m_namesButton = new QToolButton(m_barBox);
    m_namesButton->setObjectName(QStringLiteral("appearsNames"));
    m_namesButton->setText(S::tr("Names to Look For..."));
    m_namesButton->setToolTip(S::tr("Which names count for a character, a place, or a thing"));
    m_bar->addWidget(m_namesButton);
    m_progress = new QLabel(m_barBox);
    m_progress->setObjectName(QStringLiteral("appearsProgress"));
    hintlabel::style(m_progress);
    m_progress->setWordWrap(false);
    m_bar->addWidget(m_progress);
    m_progress->hide();

    // the panel: of one cell
    m_cellBox = new QWidget(m_body);
    auto *cl = new QVBoxLayout(m_cellBox);
    cl->setContentsMargins(0, 0, 0, 0);
    cl->setSpacing(2);
    m_who_ = words(m_cellBox);
    m_who_->setObjectName(QStringLiteral("appearsWho"));
    cl->addWidget(m_who_);
    m_isHere = new QRadioButton(S::tr("Is in this scene"), m_cellBox);
    m_isHere->setObjectName(QStringLiteral("appearsHere"));
    m_isMentioned = new QRadioButton(S::tr("Is only mentioned"), m_cellBox);
    m_isMentioned->setObjectName(QStringLiteral("appearsMentioned"));
    m_isNot = new QRadioButton(S::tr("Is not in this scene"), m_cellBox);
    m_isNot->setObjectName(QStringLiteral("appearsNot"));
    auto *group = new QButtonGroup(this);
    for (QRadioButton *b : {m_isHere, m_isMentioned, m_isNot}) {
        group->addButton(b);
        b->setMinimumHeight(30); // (for a finger)
        cl->addWidget(b);
    }
    connect(m_isHere, &QRadioButton::clicked, this, [this] { setHere(Presence::Here); });
    connect(m_isMentioned, &QRadioButton::clicked, this, [this] { setHere(Presence::Mentioned); });
    connect(m_isNot, &QRadioButton::clicked, this, [this] { setHere(Presence::None); });
    m_found = words(m_cellBox, true);
    m_found->setObjectName(QStringLiteral("appearsFound"));
    cl->addWidget(m_found);
    m_passages = new QLabel(m_cellBox);
    m_passages->setObjectName(QStringLiteral("appearsPassages"));
    m_passages->setWordWrap(true);
    m_passages->setTextFormat(Qt::RichText);
    m_passages->setTextInteractionFlags(Qt::LinksAccessibleByMouse | Qt::LinksAccessibleByKeyboard);
    m_passages->setToolTip(S::tr("Click a passage to see it in the editor"));
    connect(m_passages, &QLabel::linkActivated, this, [this](const QString &link) {
        emit openPassageRequested(m_scene, QString::fromUtf8(QByteArray::fromPercentEncoding(link.section(QLatin1Char(':'), 1).toUtf8())),
                                  link.section(QLatin1Char(':'), 0, 0).toInt());
    });
    cl->addWidget(m_passages);
    m_bodyLayout->addWidget(m_cellBox);

    // of a whole column
    m_objectBox = new QWidget(m_body);
    auto *ol = new QVBoxLayout(m_objectBox);
    ol->setContentsMargins(0, 0, 0, 0);
    ol->setSpacing(6);
    m_summary = words(m_objectBox);
    m_summary->setObjectName(QStringLiteral("appearsSummary"));
    ol->addWidget(m_summary);
    m_sheet = new QPushButton(S::tr("Open Its Sheet"), m_objectBox);
    m_sheet->setObjectName(QStringLiteral("appearsSheet"));
    ol->addWidget(m_sheet, 0, Qt::AlignLeft);
    connect(m_sheet, &QPushButton::clicked, this, [this] { emit openObjectRequested(m_object); });
    m_objectNames = new QPushButton(S::tr("Names to Look For..."), m_objectBox);
    m_objectNames->setObjectName(QStringLiteral("appearsObjectNames"));
    ol->addWidget(m_objectNames, 0, Qt::AlignLeft);
    connect(m_objectNames, &QPushButton::clicked, this, [this] { NamesDialog::run(m_project, m_who, m_object, this); });
    m_bodyLayout->addWidget(m_objectBox);

    // who else
    m_sceneBox = new QWidget(m_body);
    auto *sl = new QVBoxLayout(m_sceneBox);
    sl->setContentsMargins(0, 0, 0, 0);
    sl->setSpacing(4);
    m_alsoLabel = words(m_sceneBox, true);
    sl->addWidget(m_alsoLabel);
    m_also = new ChipList(true, m_sceneBox);
    m_also->setObjectName(QStringLiteral("appearsAlso"));
    m_also->setWords(S::tr("Show"), S::tr("Is Not in This Scene"), S::tr("Add somebody or something that the text does not name..."));
    sl->addWidget(m_also);
    connect(m_also, &ChipList::activated, this, [this](const QString &id) { showObject(id); });
    connect(m_also, &ChipList::removeRequested, this, [this](const QString &id) { m_who->setPresence(m_scene, id, Presence::None); });
    connect(m_also, &ChipList::addRequested, this, &AppearsPage::addByHand);
    m_bodyLayout->addWidget(m_sceneBox);

    connect(m_show, &QComboBox::activated, this, &AppearsPage::applyView);
    connect(m_rowsBox, &QComboBox::activated, this, &AppearsPage::applyView);
    connect(m_order, &QComboBox::activated, this, &AppearsPage::applyView);
    connect(m_gap, &QSpinBox::valueChanged, this, &AppearsPage::applyView);
    connect(m_namesButton, &QToolButton::clicked, this, [this] { NamesDialog::run(m_project, m_who, m_object, this); });
    connect(m_who, &Appearances::progress, this, &AppearsPage::sayProgress);
    connect(m_table->selectionModel(), &QItemSelectionModel::currentChanged, this, [this](const QModelIndex &i) {
        if (!m_filling)
            chosen(i);
    });
    connect(m_table, &QTableView::doubleClicked, this, [this](const QModelIndex &i) {
        const Row r = m_model->rows().value(i.row());
        if (r.number > 0 && !m_model->chapters())
            emit openDocumentRequested(r.id);
    });
    connect(m_table, &QWidget::customContextMenuRequested, this, &AppearsPage::cellMenu);
    connect(m_table->side(), &QHeaderView::sectionClicked, this, [this](int row) {
        if (m_model->rows().value(row).number == 0)
            return; // (a folder)
        m_scene = m_model->rows().value(row).id;
        m_wholeRow = true;
        m_wholeColumn = false;
        const QScopedValueRollback<bool> f(m_filling, true);
        m_table->setCurrentIndex(m_model->index(row, qMax(0, int(m_model->columns().indexOf(m_object)))));
        fillPanel();
    });
    connect(m_table->top(), &QHeaderView::sectionClicked, this, [this](int column) {
        m_object = m_model->columns().value(column);
        m_wholeColumn = true;
        m_wholeRow = false;
        const QScopedValueRollback<bool> f(m_filling, true);
        m_table->setCurrentIndex(m_model->index(qMax(0, m_model->rowOf(m_scene)), column));
        fillPanel();
    });
    m_table->top()->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_table->top(), &QWidget::customContextMenuRequested, this, [this](const QPoint &p) {
        columnMenu(m_table->top()->logicalIndexAt(p), m_table->top()->viewport()->mapToGlobal(p));
    });
    m_empty->setText(S::tr("Click a cell to see where the text names somebody, and to correct it. Click a name at the top for an overview of all of its scenes."));
    forFingers(this);
}

void AppearsPage::applyView()
{
    if (m_filling)
        return;
    const bool chapters = m_rowsBox->currentIndex() == 1;
    if (chapters != m_model->chapters() && !m_scene.isEmpty()) { // (a scene becomes its chapter, a chapter its first scene)
        QString next;
        for (const Row &r : m_who->rows())
            if (r.number > 0 && next.isEmpty() && (chapters ? r.id : r.chapter) == m_scene)
                next = chapters ? r.chapter : r.id;
        m_scene = next;
    }
    reload();
}

void AppearsPage::refresh()
{
    const QScopedValueRollback<bool> f(m_filling, true);
    // the list of what can be shown
    const QString was = m_show->count() > 0 ? m_show->currentData().toString() : property("show").toString();
    {
        const QSignalBlocker b(m_show);
        m_show->clear();
        m_show->addItem(S::tr("Characters and places"), QString());
        m_show->addItem(S::tr("Everything"), QStringLiteral("*"));
        for (const objects::Category &c : m_project->objects()->schema().categories)
            m_show->addItem(c.name, c.id);
        m_show->setCurrentIndex(qMax(0, m_show->findData(was)));
    }
    m_gap->setSuffix(m_rowsBox->currentIndex() == 1 ? S::tr(" chapters") : S::tr(" scenes"));
    m_model->setView(m_show->currentData().toString(), m_rowsBox->currentIndex() == 1, AppearsModel::Order(m_order->currentIndex()), m_gap->value());
    const int row = m_model->rowOf(m_scene), column = int(m_model->columns().indexOf(m_object));
    if (row >= 0 && column >= 0)
        m_table->setCurrentIndex(m_model->index(row, column));
    else if (row >= 0 && !m_model->columns().isEmpty())
        m_table->setCurrentIndex(m_model->index(row, 0));
    if (row < 0)
        m_scene.clear();
    if (column < 0 && !m_object.isEmpty() && !m_project->objects()->object(m_object))
        m_object.clear();
    if (m_model->rows().isEmpty())
        m_table->setHint(S::tr("There is no scene in the draft yet."));
    else if (m_model->columns().isEmpty())
        m_table->setHint(m_project->objects()->objects().isEmpty()
                             ? S::tr("The names come from the objects of the project. Add a character or a place (Window > Objects), and its scenes are found in the text by themselves.")
                             : S::tr("No object of this kind. Choose another one at the top left (Show)."));
    else
        m_table->setHint(QString());
    m_legend->setText(S::tr("A number: how often the text names them. A check mark: added by hand or on the object's sheet. A ring: only mentioned. Yellow: away for long."));
    sayProgress();
}

void AppearsPage::sayProgress()
{
    const int left = m_who->pending();
    m_progress->setVisible(left > 0);
    if (left > 0)
        m_progress->setText(S::tr("Reading the texts, %n more scene(s)...", nullptr, left));
}

void AppearsPage::chosen(const QModelIndex &i)
{
    if (!i.isValid())
        return;
    m_scene = m_model->rows().value(i.row()).id;
    m_object = m_model->columns().value(i.column());
    m_wholeColumn = m_wholeRow = false;
    fillPanel();
}

bool AppearsPage::showScene(const QString &id)
{
    const int row = m_model->rowOf(id);
    if (row < 0)
        return false;
    m_scene = id;
    m_wholeRow = m_object.isEmpty();
    m_wholeColumn = false;
    if (!m_model->columns().isEmpty()) {
        const QScopedValueRollback<bool> f(m_filling, true);
        const QModelIndex i = m_model->index(row, qMax(0, int(m_model->columns().indexOf(m_object))));
        m_table->setCurrentIndex(i);
        m_table->scrollTo(i);
    }
    fillPanel();
    return true;
}

void AppearsPage::showObject(const QString &id)
{
    const int column = int(m_model->columns().indexOf(id)), row = qMax(0, m_model->rowOf(m_scene));
    m_object = id;
    m_wholeColumn = m_scene.isEmpty();
    m_wholeRow = false;
    if (column >= 0) {
        const QScopedValueRollback<bool> f(m_filling, true);
        m_table->setCurrentIndex(m_model->index(row, column));
        m_table->scrollTo(m_model->index(row, column));
    }
    fillPanel();
}

void AppearsPage::setHere(Presence p)
{
    if (!m_scene.isEmpty() && !m_object.isEmpty())
        m_who->setPresence(m_scene, m_object, p);
    fillPanel(); // (also when nothing could be changed: the buttons show what is)
}

void AppearsPage::addByHand()
{
    if (m_scene.isEmpty())
        return;
    QStringList there = m_who->present(m_scene, Kind::Person) + m_who->present(m_scene, Kind::Place) + m_who->present(m_scene, Kind::Thing);
    const QString id = ObjectChooser::choose(m_project, ObjectChooser::Objects, {}, there, this, S::tr("Who or What Is in This Scene, Too?"));
    if (!id.isEmpty())
        m_who->setPresence(m_scene, id, Presence::Here);
}

void AppearsPage::fillPanel()
{
    const Row *row = nullptr;
    for (const Row &r : m_model->rows())
        if (r.id == m_scene)
            row = &r;
    const bool chapters = m_model->chapters(), column = m_wholeColumn && !m_object.isEmpty();
    const QString who = nameOf(m_object);
    if (column && !who.isEmpty()) {
        const int c = int(m_model->columns().indexOf(m_object));
        setHead(who, m_project->objects()->category(m_project->objects()->object(m_object)->category)
                         ? m_project->objects()->category(m_project->objects()->object(m_object)->category)->name
                         : QString(),
                QString());
        m_cellBox->hide();
        m_sceneBox->hide();
        m_objectBox->show();
        QStringList t;
        if (c >= 0) {
            const Course &k = m_model->course(c);
            const auto name = [&](int i) { return m_model->rows().value(i).title; };
            if (k.count == 0) {
                t << S::tr("In no scene yet.");
            } else {
                t << (chapters ? S::tr("In %n chapter(s).", nullptr, k.count) : S::tr("In %n scene(s).", nullptr, k.count));
                t << S::tr("First: %1").arg(name(k.first));
                t << S::tr("Last: %1").arg(name(k.last));
                if (k.longest > 0)
                    t << (chapters ? S::tr("Longest absence: %n chapter(s)", nullptr, k.longest) : S::tr("Longest absence: %n scene(s)", nullptr, k.longest));
                int after = 0;
                for (int i = k.last + 1; i < m_model->rows().size(); ++i)
                    after += m_model->rows().at(i).number > 0 ? 1 : 0;
                if (after > 0)
                    t << (chapters ? S::tr("Not in the %n chapter(s) after that", nullptr, after) : S::tr("Not in the %n scene(s) after that", nullptr, after));
            }
        }
        m_summary->setText(t.join(QLatin1Char('\n')));
        return;
    }
    if (!row || row->number == 0) {
        m_open->hide();
        if (row) {
            setHead(row->title, S::tr("A folder without a text of its own"), QString());
            m_body->hide();
        } else {
            setHead(QString(), QString(), QString());
        }
        return;
    }
    setHead(row->title, chapters ? S::tr("Chapter %1").arg(row->number)
                        : row->chapter != row->id && !titleOf(row->chapter).isEmpty() ? S::tr("Scene %1, in \"%2\"").arg(row->number).arg(titleOf(row->chapter))
                                                                                     : S::tr("Scene %1").arg(row->number),
            S::tr("Open"));
    m_objectBox->hide();
    const Cell cell = m_model->cellAt(m_model->rowOf(m_scene), m_object);
    const bool one = !m_wholeRow && !who.isEmpty(), change = !chapters && canChange(m_scene);
    m_cellBox->setVisible(one);
    if (one) {
        m_who_->setText(who);
        for (QRadioButton *b : {m_isHere, m_isMentioned, m_isNot}) {
            b->setVisible(!chapters);
            b->setEnabled(change);
        }
        m_isHere->setChecked(cell.isHere());
        m_isMentioned->setChecked(cell.presence == Presence::Mentioned);
        m_isNot->setChecked(cell.presence == Presence::None);
        if (chapters) {
            m_found->setText(cell.count > 0 ? S::tr("Named %n time(s) in this chapter", nullptr, cell.count) : S::tr("Not named in this chapter"));
            m_passages->hide();
        } else {
            const QHash<QString, int> found = m_who->wordsIn(m_scene, m_object);
            QStringList w = found.keys();
            std::sort(w.begin(), w.end(), [&](const QString &a, const QString &b) { return found.value(a) != found.value(b) ? found.value(a) > found.value(b) : a < b; });
            int all = 0;
            QStringList parts;
            for (const QString &x : std::as_const(w)) {
                all += found.value(x);
                if (parts.size() < 6)
                    parts << S::tr("%1 (%2)", "a name, how often").arg(x).arg(found.value(x));
            }
            QString t = all > 0 ? S::tr("Named %n time(s) in the text: %1", nullptr, all).arg(parts.join(QStringLiteral(", "))) : S::tr("Not named in the text.");
            if (cell.presence == Presence::Linked)
                t += QLatin1Char('\n') + S::tr("The sheet of the object names this scene.");
            m_found->setText(t);
            const int most = 12;
            const QList<Passage> passages = m_who->passages(m_scene, m_object, most);
            const QString color = palette().color(QPalette::Text).name(), strong = palette().color(QPalette::Link).name();
            const QString text = all > 0 ? m_project->docs()->plainText(m_scene) : QString();
            QString html;
            for (const Passage &p : passages) {
                const int nth = int(QStringView(text).left(p.at).count(p.hit));
                html += QStringLiteral("<p style=\"margin-top:0;margin-bottom:7px\"><a href=\"%1:%2\" style=\"color:%3;text-decoration:none\">%4<b><span style=\"color:%5\">%6</span></b>%7</a></p>")
                            .arg(nth)
                            .arg(QString::fromLatin1(p.hit.toUtf8().toPercentEncoding()), color, p.before.toHtmlEscaped(), strong, p.hit.toHtmlEscaped(), p.after.toHtmlEscaped());
            }
            if (all > passages.size())
                html += QStringLiteral("<p style=\"margin-top:0\">%1</p>").arg(S::tr("... and %n more", nullptr, all - int(passages.size())));
            m_passages->setText(html);
            m_passages->setVisible(!html.isEmpty());
        }
    }
    m_sceneBox->setVisible(!chapters);
    if (!chapters) {
        QStringList l = m_who->present(m_scene, Kind::Person) + m_who->present(m_scene, Kind::Place) + m_who->present(m_scene, Kind::Thing);
        if (one)
            l.removeAll(m_object);
        m_alsoLabel->setText(one ? S::tr("Also in this scene:") : S::tr("In this scene:"));
        fillChips(m_also, l, true);
        m_also->addButton()->setEnabled(change);
    }
}

void AppearsPage::cellMenu(const QPoint &pos)
{
    const QModelIndex i = m_table->indexAt(pos);
    if (!i.isValid() || m_model->rows().value(i.row()).number == 0)
        return;
    m_table->setCurrentIndex(i);
    chosen(i);
    QMenu m;
    if (!m_model->chapters()) {
        const bool change = canChange(m_scene);
        const Cell c = m_model->cellAt(i.row(), m_object);
        QAction *here = m.addAction(S::tr("Is in This Scene"), this, [this] { setHere(Presence::Here); });
        QAction *men = m.addAction(S::tr("Is Only Mentioned"), this, [this] { setHere(Presence::Mentioned); });
        QAction *no = m.addAction(S::tr("Is Not in This Scene"), this, [this] { setHere(Presence::None); });
        for (QAction *a : {here, men, no}) {
            a->setCheckable(true);
            a->setEnabled(change);
        }
        here->setChecked(c.isHere());
        men->setChecked(c.presence == Presence::Mentioned);
        no->setChecked(c.presence == Presence::None);
        m.addSeparator();
        m.addAction(S::tr("Open the Scene"), this, [this] { emit openDocumentRequested(m_scene); });
    }
    m.addAction(S::tr("Open the Sheet of \"%1\"").arg(nameOf(m_object)), this, [this] { emit openObjectRequested(m_object); });
    qb::execGuarded(m, m_table->viewport()->mapToGlobal(pos), this);
}

void AppearsPage::columnMenu(int column, const QPoint &globalPos)
{
    const QString id = m_model->columns().value(column);
    if (id.isEmpty())
        return;
    QMenu m;
    m.addAction(S::tr("Open the Sheet of \"%1\"").arg(nameOf(id)), this, [this, id] { emit openObjectRequested(id); });
    m.addAction(S::tr("Names to Look For..."), this, [this, id] { NamesDialog::run(m_project, m_who, id, this); });
    qb::execGuarded(m, globalPos, this);
}

QVariantMap AppearsPage::saveState() const
{
    QVariantMap m = StoryPage::saveState();
    m.insert(QStringLiteral("show"), m_show->currentData().toString());
    m.insert(QStringLiteral("rows"), m_rowsBox->currentIndex());
    m.insert(QStringLiteral("order"), m_order->currentIndex());
    m.insert(QStringLiteral("gap"), m_gap->value());
    return m;
}

void AppearsPage::restoreState(const QVariantMap &m)
{
    StoryPage::restoreState(m);
    const QScopedValueRollback<bool> f(m_filling, true);
    setProperty("show", m.value(QStringLiteral("show")));
    m_rowsBox->setCurrentIndex(qBound(0, m.value(QStringLiteral("rows")).toInt(), 1));
    m_order->setCurrentIndex(qBound(0, m.value(QStringLiteral("order")).toInt(), 2));
    m_gap->setValue(m.value(QStringLiteral("gap"), 5).toInt());
}

} // namespace story
} // namespace qb
