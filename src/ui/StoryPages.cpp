#include "ui/StoryPages.h"

#include "core/BinderModel.h"
#include "core/ItemIcons.h"
#include "core/Objects.h"
#include "core/Project.h"
#include "ui/FlowLayout.h"
#include "ui/HintLabel.h"
#include "ui/ObjectsUi.h"

#include <QCoreApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QResizeEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QSplitter>
#include <QToolButton>
#include <QVBoxLayout>

namespace qb {
namespace story {

namespace {
struct S {
    Q_DECLARE_TR_FUNCTIONS(Story)
};
} // namespace

StoryPage::StoryPage(TopHeader::Look look, Part part, Project *project, Appearances *who, QWidget *parent)
    : QWidget(parent), m_project(project), m_board(Board::of(project)), m_who(who), m_part(part)
{
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(6, 6, 6, 4);
    outer->setSpacing(5);
    m_barBox = new QWidget(this);
    m_bar = new FlowLayout(m_barBox, 12, 5);
    QSizePolicy sp(QSizePolicy::Preferred, QSizePolicy::Fixed);
    sp.setHeightForWidth(true);
    m_barBox->setSizePolicy(sp);
    outer->addWidget(m_barBox);

    m_split = new QSplitter(Qt::Horizontal, this);
    m_split->setChildrenCollapsible(false);
    m_split->setHandleWidth(8);
    outer->addWidget(m_split, 1);
    m_table = new StoryTable(look, m_split);
    m_split->addWidget(m_table);
    m_area = new QScrollArea(m_split);
    m_area->setWidgetResizable(true);
    m_area->setFrameShape(QFrame::StyledPanel);
    m_area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_panel = new QWidget;
    m_panelLayout = new QVBoxLayout(m_panel);
    m_panelLayout->setContentsMargins(10, 8, 10, 8);
    m_panelLayout->setSpacing(8);
    auto *head = new QHBoxLayout;
    auto *names = new QVBoxLayout;
    names->setSpacing(1);
    m_title = words(m_panel);
    m_title->setObjectName(QStringLiteral("storyTitle"));
    QFont f = m_title->font();
    f.setBold(true);
    m_title->setFont(f);
    names->addWidget(m_title);
    m_below = words(m_panel, true);
    m_below->setObjectName(QStringLiteral("storyBelow"));
    names->addWidget(m_below);
    head->addLayout(names, 1);
    m_open = new QToolButton(m_panel);
    m_open->setObjectName(QStringLiteral("storyOpen"));
    m_open->setToolButtonStyle(Qt::ToolButtonTextOnly);
    connect(m_open, &QToolButton::clicked, this, [this] {
        if (!m_scene.isEmpty())
            emit openDocumentRequested(m_scene);
    });
    head->addWidget(m_open, 0, Qt::AlignTop);
    m_panelLayout->addLayout(head);
    m_empty = words(m_panel, true);
    m_empty->setObjectName(QStringLiteral("storyEmpty"));
    m_panelLayout->addWidget(m_empty);
    m_body = new QWidget(m_panel);
    m_bodyLayout = new QVBoxLayout(m_body);
    m_bodyLayout->setContentsMargins(0, 0, 0, 0);
    m_bodyLayout->setSpacing(8);
    m_panelLayout->addWidget(m_body);
    m_panelLayout->addStretch(1);
    m_area->setWidget(m_panel);
    m_split->addWidget(m_area);
    m_split->setStretchFactor(0, 1);
    m_split->setStretchFactor(1, 0);

    m_legend = words(this, true);
    m_legend->setObjectName(QStringLiteral("storyLegend"));
    outer->addWidget(m_legend);
    setHead(QString(), QString(), QString());
}

QLabel *StoryPage::words(QWidget *parent, bool hint)
{
    auto *l = new QLabel(parent);
    l->setWordWrap(true);
    l->setTextFormat(Qt::PlainText);
    if (hint)
        hintlabel::style(l);
    return l;
}

QLabel *StoryPage::barLabel(const QString &text, QWidget *buddy)
{
    auto *l = new QLabel(text, m_barBox);
    l->setBuddy(buddy);
    return l;
}

QWidget *StoryPage::barPair(const QString &text, QWidget *field)
{
    auto *box = new QWidget(m_barBox);
    auto *l = new QHBoxLayout(box);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(5);
    auto *label = barLabel(text, field);
    label->setParent(box);
    l->addWidget(label);
    field->setParent(box);
    l->addWidget(field);
    return box;
}

void StoryPage::setHead(const QString &title, const QString &below, const QString &open)
{
    m_title->setText(title);
    m_title->setVisible(!title.isEmpty());
    m_below->setText(below);
    m_below->setVisible(!below.isEmpty());
    m_open->setText(open);
    m_open->setVisible(!open.isEmpty());
    m_body->setVisible(!title.isEmpty());
    m_empty->setVisible(title.isEmpty());
}

bool StoryPage::canChange(const QString &scene) const { return m_board->canChange(m_part, scene); }

QString StoryPage::titleOf(const QString &id) const
{
    const BinderItem *it = m_project ? m_project->item(id) : nullptr;
    return it ? it->title : QString();
}

QString StoryPage::nameOf(const QString &object) const
{
    const objects::Object *o = m_project ? m_project->objects()->object(object) : nullptr;
    return o ? o->name : QString();
}

void StoryPage::fillChips(ChipList *list, const QStringList &objects, bool hand) const
{
    QList<ChipList::Chip> chips;
    const objects::Store *store = m_project ? m_project->objects() : nullptr;
    for (const QString &id : objects)
        if (const objects::Object *o = store ? store->object(id) : nullptr) {
            ChipList::Chip c;
            c.id = id;
            c.text = o->name;
            c.color = store->colorOf(*o);
            const Cell cell = m_who->cell(m_scene, id);
            c.tip = cell.count > 0 ? S::tr("Named %n time(s)", nullptr, cell.count) : S::tr("Not named in the text");
            if (hand)
                c.tip += QLatin1Char('\n') + S::tr("Click to see where");
            chips << c;
        }
    const QList<ChipList::Chip> old = list->chips();
    const bool same = std::equal(old.begin(), old.end(), chips.begin(), chips.end(), [](const ChipList::Chip &a, const ChipList::Chip &b) {
        return a.id == b.id && a.text == b.text && a.color == b.color && a.tip == b.tip;
    });
    if (!same)
        list->setChips(chips);
    forFingers(list);
}

void StoryPage::reload()
{
    if (!m_project || isTyping())
        return; // (the page reloads when the typing has ended)
    refresh();
    m_table->fitSizes();
    fillPanel();
}

QVariantMap StoryPage::saveState() const
{
    QVariantMap m;
    if (!m_scene.isEmpty())
        m.insert(QStringLiteral("scene"), m_scene);
    return m;
}

void StoryPage::restoreState(const QVariantMap &m) { m_scene = m.value(QStringLiteral("scene")).toString(); }

void StoryPage::changeEvent(QEvent *e)
{
    QWidget::changeEvent(e);
    if (e->type() == QEvent::FontChange) { // (the title stays bold, its size follows the zoom)
        QFont f = font();
        f.setBold(true);
        m_title->setFont(f);
    }
}

void StoryPage::resizeEvent(QResizeEvent *e)
{
    QWidget::resizeEvent(e);
    const int em = QFontMetrics(font()).height();
#ifdef Q_OS_ANDROID
    const bool tall = width() < qMax(em * 48, 900); // (a tablet held upright, whatever its letters)
#else
    const bool tall = width() < em * 48;
#endif
    const Qt::Orientation o = tall ? Qt::Vertical : Qt::Horizontal;
    const int whole = tall ? m_split->height() : m_split->width();
    if (m_split->orientation() != o || e->oldSize().width() <= 0) {
        m_split->setOrientation(o);
        const int panel = tall ? qBound(em * 8, whole * 38 / 100, em * 22) : qBound(em * 15, whole * 28 / 100, em * 22);
        m_split->setSizes({qMax(1, whole - panel), panel});
    }
    m_area->setMinimumWidth(tall ? 0 : em * 14);
    m_area->setMinimumHeight(tall ? em * 6 : 0);
}

} // namespace story
} // namespace qb
