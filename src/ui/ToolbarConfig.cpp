#include "ui/ToolbarConfig.h"
#include "core/ItemIcons.h"
#include "ui/AppSettings.h"
#include "ui/Commands.h"
#include "ui/handwriting/HandwritingSettings.h"

#include <QAction>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QGridLayout>
#include <QHash>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>

namespace qb {
namespace toolbars {

const QString Separator = QStringLiteral("|");
const QString Spacer = QStringLiteral("<>");

QList<Bar> allBars()
{
    return {Bar::Main, Bar::Themes, Bar::Search, Bar::Tools, Bar::Format, Bar::Character, Bar::Paragraph};
}

int nearestSize(int side)
{
    return side <= (kSmall + kNormal) / 2 ? kSmall : side <= (kNormal + kLarge) / 2 ? kNormal : kLarge;
}

QString sizeName(int side)
{
    switch (nearestSize(side)) {
    case kSmall: return QObject::tr("Small");
    case kLarge: return QObject::tr("Large");
    default: return QObject::tr("Normal");
    }
}

double boxFontFactor(int side)
{
    if (side <= kSmall)
        return 0.9;
    if (side >= kLarge)
        return 1.3;
    if (side <= kNormal)
        return 0.9 + 0.1 * (side - kSmall) / double(kNormal - kSmall);
    return 1.0 + 0.3 * (side - kNormal) / double(kLarge - kNormal);
}

bool isFormatBar(Bar bar) { return bar == Bar::Format || bar == Bar::Character || bar == Bar::Paragraph; }

QString barKey(Bar bar)
{
    switch (bar) {
    case Bar::Main: return QStringLiteral("main");
    case Bar::Themes: return QStringLiteral("themes");
    case Bar::Search: return QStringLiteral("search");
    case Bar::Tools: return QStringLiteral("tools");
    case Bar::Format: return QStringLiteral("style");
    case Bar::Character: return QStringLiteral("character");
    case Bar::Paragraph: return QStringLiteral("paragraph");
    }
    return QString();
}

QString barName(Bar bar)
{
    switch (bar) {
    case Bar::Main: return QObject::tr("Main");
    case Bar::Themes: return QObject::tr("Themes");
    case Bar::Search: return QObject::tr("Search");
    case Bar::Tools: return QObject::tr("Tools");
    case Bar::Format: return QObject::tr("Style and Font");
    case Bar::Character: return QObject::tr("Character and Alignment");
    case Bar::Paragraph: return QObject::tr("Paragraph and Insert");
    }
    return QString();
}

QString barObjectName(Bar bar)
{
    switch (bar) {
    case Bar::Main: return QStringLiteral("mainToolbar");
    case Bar::Format: return QStringLiteral("formatBar");
    default: return barKey(bar) + QLatin1String("Bar");
    }
}

QString barCommand(Bar bar)
{
    QString key = barKey(bar);
    key[0] = key.at(0).toUpper();
    return QLatin1String("showBar") + key;
}

// The controls of the main toolbars can stand on any of them, those of the format toolbars on any of those; a
// control exists once (ToolbarDialog::addItem moves it).
QList<Special> specials(Bar bar)
{
    if (!isFormatBar(bar))
        return {
            {QStringLiteral("view"), QObject::tr("View (binder, collections, inspector, layouts)"), QStringLiteral("view-sidetree")},
            {QStringLiteral("add"), QObject::tr("Add (new text, folder, from template, import)"), QStringLiteral("document-new")},
            {QStringLiteral("searchMenu"), QObject::tr("Search (project search and the other search tools)"), QStringLiteral("search")},
            {QStringLiteral("search"), QObject::tr("Quick Search field with target bars"), QStringLiteral("edit-find")},
            {QStringLiteral("viewModes"), QObject::tr("View Mode (document, corkboard, outliner)"), QStringLiteral("view-list-icons")},
            {QStringLiteral("bookmarks"), QObject::tr("Project Bookmarks"), QStringLiteral("bookmarks")},
            {QStringLiteral("notes"), QObject::tr("Comments and Footnotes"), QStringLiteral("edit-comment")},
            {QStringLiteral("layoutsButton"), QObject::tr("Layouts"), QStringLiteral("view-split-left-right")},
            // 0.90.2: the theme list; 0.91.0: with the buttons Bright, Dark, U1 and U2; 0.94.0: one button with a menu
            // 0.99.0 (item 112): shown only while the handwriting button is switched on (View > Toolbars, File > Options > Handwriting)
            {QStringLiteral("handwriting"), QObject::tr("Handwriting (off, editor, inspector, both)"), QStringLiteral("handwriting-off")},
            {QStringLiteral("themePicker"), QObject::tr("Theme button (Light, Dark, My Look 1, My Look 2 and all themes)"), QStringLiteral("format-text-color")},
        };
    return {
        {QStringLiteral("styleCombo"), QObject::tr("Style list"), QStringLiteral("format-text-bold")},
        {QStringLiteral("fontCombo"), QObject::tr("Font list"), QStringLiteral("font")},
        {QStringLiteral("sizeSpin"), QObject::tr("Font size"), QStringLiteral("format-font-size-more")},
        {QStringLiteral("lineCombo"), QObject::tr("Line spacing list"), QStringLiteral("format-justify-fill")},
        // the paragraph buttons (0.60.4)
        {QStringLiteral("spaceBefore"), QObject::tr("Space before the paragraph"), QLatin1String(icons::kSpaceBefore)},
        {QStringLiteral("spaceAfter"), QObject::tr("Space after the paragraph"), QLatin1String(icons::kSpaceAfter)},
        {QStringLiteral("indentFirst"), QObject::tr("Indent of the first line"), QLatin1String(icons::kIndentFirst)},
        {QStringLiteral("indentLeft"), QObject::tr("Indent of the whole paragraph"), QLatin1String(icons::kIndentLeft)},
    };
}

bool isSpecial(const QString &id)
{
    for (Bar b : {Bar::Main, Bar::Format})
        for (const Special &s : specials(b))
            if (s.id == id)
                return true;
    return false;
}

static QList<ToolButton> &toolButtonList()
{
    static QList<ToolButton> list;
    return list;
}

void setToolButtons(const QList<ToolButton> &buttons) { toolButtonList() = buttons; }
QList<ToolButton> toolButtons() { return toolButtonList(); }

bool placedByProgram(const QString &id)
{
    return id != QLatin1String(kSpeechButton) && id != QLatin1String(kTranslationButton);
}

// puts the tool buttons into a bar before their items (at the end when the item is not there)
static void insertToolButtons(QStringList &bar, const QList<ToolButton> &buttons)
{
    for (const ToolButton &b : buttons) {
        if (bar.contains(b.id) || !placedByProgram(b.id))
            continue;
        int at = b.before.isEmpty() ? -1 : int(bar.indexOf(b.before));
        bar.insert(at < 0 ? int(bar.size()) : at, b.id);
    }
}

bool placeToolButtonsOnce(QStringList &bar, QStringList &done)
{
    QList<ToolButton> fresh;
    for (const ToolButton &b : toolButtonList())
        if (!done.contains(b.id)) {
            fresh << b;
            done << b.id;
        }
    if (fresh.isEmpty() || bar.isEmpty()) // an empty list is the standard set, which has them
        return false;
    const QStringList before = bar;
    insertToolButtons(bar, fresh);
    return bar != before;
}

bool usableOnBar(const QString &id)
{
    return !id.contains(QLatin1Char(':')) || id.startsWith(QLatin1String("tool:"));
}

QStringList standard(Bar bar)
{
    switch (bar) {
    case Bar::Main:
        // Undo and Redo after Move to Trash (0.61, where the writer put them); Save and Save As before it (0.102.0, item 182)
        return {QStringLiteral("view"), Separator, QStringLiteral("add"), QStringLiteral("newFolder"), QStringLiteral("save"),
                QStringLiteral("saveAs"), QStringLiteral("trash"), QStringLiteral("undo"), QStringLiteral("redo")};
    case Bar::Themes:
        return {QStringLiteral("themePicker")};
    case Bar::Search:
        return {QStringLiteral("searchMenu"), QStringLiteral("search"), QStringLiteral("viewModes")};
    case Bar::Tools: {
        // 0.103.1 (item 226): Image here (from Paragraph and Insert), Show Invisibles there; the buttons of Speech Transcription and
        // Translation Helper only when the writer adds them (placedByProgram)
        QStringList list = {QStringLiteral("bookmarks"), QStringLiteral("quickRef"), QStringLiteral("notes"), QStringLiteral("image"), Separator,
                            QStringLiteral("compile"), Separator, QStringLiteral("composition"), QStringLiteral("handwriting"),
                            QStringLiteral("showInspector")};
        insertToolButtons(list, toolButtonList());
        return list;
    }
    case Bar::Format:
        return {QStringLiteral("styleCombo"), QStringLiteral("fontCombo"), QStringLiteral("sizeSpin"), QStringLiteral("lineCombo"),
                QStringLiteral("defaultTextFormatting")};
    case Bar::Character:
        return {QStringLiteral("showFonts"), Separator, QStringLiteral("bold"), QStringLiteral("italic"), QStringLiteral("underline"),
                QStringLiteral("strike"), QStringLiteral("highlight"), QStringLiteral("textColor"), Separator,
                QStringLiteral("alignLeft"), QStringLiteral("alignCenter"), QStringLiteral("alignRight"), QStringLiteral("alignJustify")};
    case Bar::Paragraph:
        // 0.103.1 (item 226): Show Invisibles where the insert buttons were (Comment, Footnote and Annotation are on the Tools bar's
        // Comments and Footnotes button, Image is on the Tools bar)
        return {QStringLiteral("bullets"), QStringLiteral("numbers"), Separator, QStringLiteral("spaceBefore"),
                QStringLiteral("spaceAfter"), QStringLiteral("indentFirst"), QStringLiteral("indentLeft"), Separator,
                QStringLiteral("showInvisibles")};
    }
    return {};
}

QStringList standardBefore1031(Bar bar)
{
    switch (bar) {
    case Bar::Tools:
        return {QStringLiteral("bookmarks"), QStringLiteral("quickRef"), QStringLiteral("notes"), Separator, QStringLiteral("compile"), Separator,
                QStringLiteral("showInvisibles"), QStringLiteral("composition"), QStringLiteral("handwriting"), QStringLiteral("showInspector")};
    case Bar::Paragraph:
        return {QStringLiteral("bullets"), QStringLiteral("numbers"), Separator, QStringLiteral("spaceBefore"),
                QStringLiteral("spaceAfter"), QStringLiteral("indentFirst"), QStringLiteral("indentLeft"), Separator,
                QStringLiteral("comment"), QStringLiteral("footnote"), QStringLiteral("annotation"), QStringLiteral("image")};
    default:
        return standard(bar);
    }
}

// 0.103.1 (item 226): the de-cluttering applied once to the writer's own lists (an empty list is the standard set)
bool declutter1031(QStringList lists[BarCount])
{
    QStringList l[BarCount];
    for (Bar b : allBars())
        l[int(b)] = lists[int(b)].isEmpty() ? standardBefore1031(b) : lists[int(b)];
    auto anywhere = [&l](const QString &id) {
        for (Bar b : allBars())
            if (l[int(b)].contains(id))
                return true;
        return false;
    };
    for (Bar b : allBars()) {
        l[int(b)].removeAll(QLatin1String(kSpeechButton));
        l[int(b)].removeAll(QLatin1String(kTranslationButton));
    }
    QStringList &tools = l[int(Bar::Tools)], &para = l[int(Bar::Paragraph)];
    int at = -1; // where the insert buttons began on Paragraph and Insert
    for (const QString &id : {QStringLiteral("comment"), QStringLiteral("footnote"), QStringLiteral("annotation"), QStringLiteral("image")}) {
        const int i = int(para.indexOf(id));
        if (i >= 0 && (at < 0 || i < at))
            at = i;
    }
    for (const QString &id : {QStringLiteral("comment"), QStringLiteral("footnote"), QStringLiteral("annotation")})
        para.removeAll(id);
    if (para.removeAll(QStringLiteral("image")) > 0 && !anywhere(QStringLiteral("image"))) {
        const int notes = int(tools.indexOf(QStringLiteral("notes")));
        tools.insert(notes >= 0 ? notes + 1 : int(tools.size()), QStringLiteral("image"));
    }
    if (tools.removeAll(QStringLiteral("showInvisibles")) > 0 && !anywhere(QStringLiteral("showInvisibles"))) {
        at = at < 0 ? int(para.size()) : qMin(at, int(para.size()));
        para.insert(at, QStringLiteral("showInvisibles"));
    }
    // no separator at an end or twice in a row
    for (Bar b : allBars()) {
        QStringList &x = l[int(b)];
        for (int i = int(x.size()) - 1; i >= 0; --i)
            if (x.at(i) == Separator && (i == 0 || i == int(x.size()) - 1 || x.at(i - 1) == Separator))
                x.removeAt(i);
    }
    bool changed = false;
    for (Bar b : allBars()) {
        const QStringList next = l[int(b)] == standard(b) ? QStringList() : l[int(b)];
        if (next != lists[int(b)]) {
            lists[int(b)] = next;
            changed = true;
        }
    }
    return changed;
}

QStringList configured(Bar bar)
{
    const QStringList own = AppSettings::instance().toolbarList(int(bar));
    return own.isEmpty() ? standard(bar) : own;
}

Split splitFormer(const QStringList &formerMain, const QStringList &formerFormat)
{
    Split out;
    auto split = [&out](const QStringList &former, const QList<Bar> &row) {
        if (former.isEmpty())
            return; // the standard set then, the standard sets now
        QHash<QString, Bar> home;
        for (Bar b : row)
            for (const QString &id : standard(b))
                if (id != Separator && id != Spacer)
                    home.insert(id, b);
        QStringList lists[BarCount];
        Bar at = row.first();
        bool separator = false;
        for (const QString &id : former) {
            if (id == Spacer)
                continue;
            if (id == Separator) {
                separator = true;
                continue;
            }
            const Bar to = home.value(id, at);
            if (separator && to == at && !lists[int(at)].isEmpty())
                lists[int(at)] << Separator;
            separator = false;
            at = to;
            if (!lists[int(at)].contains(id))
                lists[int(at)] << id;
        }
        for (Bar b : row) {
            if (lists[int(b)].isEmpty())
                out.hidden << barKey(b);
            else if (lists[int(b)] != standard(b))
                out.lists[int(b)] = lists[int(b)];
        }
    };
    split(formerMain, {Bar::Main, Bar::Themes, Bar::Search, Bar::Tools});
    split(formerFormat, {Bar::Format, Bar::Character, Bar::Paragraph});
    return out;
}

QString label(const QString &id)
{
    if (id == Separator)
        return QObject::tr("――  Separator  ――");
    if (id == Spacer)
        return QObject::tr("←  Flexible Space  →");
    for (Bar b : {Bar::Main, Bar::Format})
        for (const Special &s : specials(b))
            if (s.id == id)
                return s.label;
    if (const commands::Command *c = commands::find(id))
        return c->label();
    return QString();
}

QIcon icon(const QString &id)
{
    for (Bar b : {Bar::Main, Bar::Format})
        for (const Special &s : specials(b))
            if (s.id == id)
                return icons::action(s.icon);
    return commands::listIcon(id);
}

} // namespace toolbars

// ------------------------------------------------------------------ dialog

ToolbarDialog::ToolbarDialog(QWidget *parent, toolbars::Bar bar) : QDialog(parent)
{
    setWindowTitle(tr("Customize Toolbars"));
    resize(820, 560);
    const AppSettings &s = AppSettings::instance();
    for (toolbars::Bar b : toolbars::allBars())
        m_lists[int(b)] = toolbars::configured(b);
    // 0.106.0 (item 329): the Handwriting button switched off is on no bar for the writer (it does not show); in the dialog it is
    // among the available items, and putting it on a bar switches it on (apply())
    m_hwShownAtStart = handwriting::HandwritingConfig::instance().get().buttonShown;
    if (!m_hwShownAtStart)
        for (toolbars::Bar b : toolbars::allBars()) {
            const int at = m_lists[int(b)].indexOf(QStringLiteral("handwriting"));
            if (at >= 0) {
                m_hwBar = int(b);
                m_hwRow = at;
                m_lists[int(b)].removeAt(at);
                break;
            }
        }

    auto *lay = new QVBoxLayout(this);
    auto *top = new QHBoxLayout;
    top->addWidget(new QLabel(tr("Toolbar:"), this));
    m_barCombo = new QComboBox(this);
    m_barCombo->setObjectName(QStringLiteral("toolbarBar"));
    for (toolbars::Bar b : toolbars::allBars()) // 0.91.0: seven toolbars
        m_barCombo->addItem(toolbars::barName(b), int(b));
    top->addWidget(m_barCombo);
    top->addStretch(1);
    lay->addLayout(top);

    auto *grid = new QGridLayout;
    grid->addWidget(new QLabel(tr("Available commands"), this), 0, 0);
    grid->addWidget(new QLabel(tr("In the toolbar (from left to right)"), this), 0, 2);
    m_filter = new QLineEdit(this);
    m_filter->setPlaceholderText(tr("Search commands"));
    m_filter->setClearButtonEnabled(true);
    grid->addWidget(m_filter, 1, 0);
    m_available = new QListWidget(this);
    m_available->setObjectName(QStringLiteral("toolbarAvailable"));
    grid->addWidget(m_available, 2, 0);
    m_current = new QListWidget(this);
    m_current->setObjectName(QStringLiteral("toolbarCurrent"));
    m_current->setDragDropMode(QAbstractItemView::InternalMove);
    grid->addWidget(m_current, 1, 2, 2, 1);

    auto *mid = new QVBoxLayout;
    auto button = [this](const QString &icon, const QString &tip, const QString &name) {
        auto *b = new QToolButton(this);
        b->setIcon(icons::action(icon));
        b->setToolTip(tip);
        b->setObjectName(name);
        b->setIconSize(QSize(22, 22));
        return b;
    };
    auto *add = button(QStringLiteral("arrow-right"), tr("Add to the toolbar"), QStringLiteral("toolbarAdd"));
    auto *remove = button(QStringLiteral("arrow-left"), tr("Remove from the toolbar"), QStringLiteral("toolbarRemove"));
    auto *up = button(QStringLiteral("arrow-up"), tr("Move to the left"), QStringLiteral("toolbarUp"));
    auto *down = button(QStringLiteral("arrow-down"), tr("Move to the right"), QStringLiteral("toolbarDown"));
    mid->addStretch(1);
    for (QToolButton *b : {add, remove})
        mid->addWidget(b);
    mid->addSpacing(16);
    for (QToolButton *b : {up, down})
        mid->addWidget(b);
    mid->addStretch(1);
    grid->addLayout(mid, 2, 1);
    grid->setColumnStretch(0, 1);
    grid->setColumnStretch(2, 1);
    lay->addLayout(grid, 1);

    auto *opts = new QHBoxLayout;
    opts->addWidget(new QLabel(tr("Size of all toolbars:"), this));
    m_iconSize = new QComboBox(this);
    m_iconSize->setObjectName(QStringLiteral("toolbarIconSize"));
    for (int side : {toolbars::kSmall, toolbars::kNormal, toolbars::kLarge})
        m_iconSize->addItem(toolbars::sizeName(side), side);
    m_iconSize->setCurrentIndex(qMax(0, m_iconSize->findData(toolbars::nearestSize(s.toolbarIconSize))));
    opts->addWidget(m_iconSize);
    m_style = new QComboBox(this);
    m_style->setObjectName(QStringLiteral("toolbarStyle"));
    m_style->addItem(tr("Icons only"), QStringLiteral("icons"));
    m_style->addItem(tr("Text beside the icons"), QStringLiteral("beside"));
    m_style->addItem(tr("Text under the icons"), QStringLiteral("under"));
    m_style->setCurrentIndex(qMax(0, m_style->findData(s.toolbarStyle)));
    opts->addWidget(m_style);
    opts->addStretch(1);
    auto *reset = new QPushButton(tr("Reset"), this); // 0.99.0: "Standard Set" before; no question, the buttons come back
    reset->setObjectName(QStringLiteral("toolbarReset"));
    reset->setToolTip(tr("Put the standard buttons back into this toolbar"));
    opts->addWidget(reset);
    lay->addLayout(opts);

    auto *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Apply | QDialogButtonBox::Cancel, this);
    lay->addWidget(bb);
    connect(bb, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(bb->button(QDialogButtonBox::Apply), &QPushButton::clicked, this, &ToolbarDialog::apply);

    connect(m_barCombo, qOverload<int>(&QComboBox::activated), this,
            [this](int i) { setBar(toolbars::Bar(m_barCombo->itemData(i).toInt())); });
    connect(m_filter, &QLineEdit::textChanged, this, [this] { fillAvailable(); });
    auto addSelected = [this] {
        if (QListWidgetItem *it = m_available->currentItem())
            addItem(it->data(Qt::UserRole).toString(), m_current->currentRow() < 0 ? -1 : m_current->currentRow() + 1);
    };
    connect(add, &QToolButton::clicked, this, addSelected);
    connect(m_available, &QListWidget::itemDoubleClicked, this, addSelected);
    auto removeSelected = [this] {
        const int row = m_current->currentRow();
        if (row < 0)
            return;
        delete m_current->takeItem(row);
        m_current->setCurrentRow(qMin(row, m_current->count() - 1));
        fillAvailable();
    };
    connect(remove, &QToolButton::clicked, this, removeSelected);
    connect(m_current, &QListWidget::itemDoubleClicked, this, removeSelected);
    connect(up, &QToolButton::clicked, this, [this] { moveItem(m_current->currentRow(), -1); });
    connect(down, &QToolButton::clicked, this, [this] { moveItem(m_current->currentRow(), 1); });
    connect(reset, &QPushButton::clicked, this, &ToolbarDialog::resetToStandard);

    m_bar = bar;
    m_barCombo->setCurrentIndex(m_barCombo->findData(int(bar)));
    fillCurrent(m_lists[int(m_bar)]);
    fillAvailable();
}

QStringList ToolbarDialog::items() const
{
    QStringList ids;
    for (int i = 0; i < m_current->count(); ++i)
        ids << m_current->item(i)->data(Qt::UserRole).toString();
    return ids;
}

void ToolbarDialog::storeCurrent() { m_lists[int(m_bar)] = items(); }

void ToolbarDialog::setBar(toolbars::Bar bar)
{
    storeCurrent();
    m_bar = bar;
    m_barCombo->setCurrentIndex(m_barCombo->findData(int(bar)));
    fillCurrent(m_lists[int(bar)]);
    fillAvailable();
}

static QListWidgetItem *makeItem(const QString &id)
{
    const QString label = toolbars::label(id);
    if (label.isEmpty())
        return nullptr; // a command this version does not have
    auto *it = new QListWidgetItem(toolbars::icon(id), label);
    it->setData(Qt::UserRole, id);
    if (const commands::Command *c = commands::find(id))
        it->setToolTip(c->category + QStringLiteral(" ▸ ") + c->fullLabel());
    if (id == toolbars::Separator || id == toolbars::Spacer)
        it->setForeground(QPalette().color(QPalette::Disabled, QPalette::Text));
    return it;
}

void ToolbarDialog::fillCurrent(const QStringList &ids)
{
    m_current->clear();
    for (const QString &id : ids)
        if (QListWidgetItem *it = makeItem(id))
            m_current->addItem(it);
}

void ToolbarDialog::fillAvailable()
{
    const QString keep = m_available->currentItem() ? m_available->currentItem()->data(Qt::UserRole).toString() : QString();
    const QString filter = m_filter->text().trimmed();
    const QStringList used = items();
    m_available->clear();
    auto offer = [&](const QString &id, const QString &extra = QString()) {
        const bool repeatable = id == toolbars::Separator || id == toolbars::Spacer;
        if (!repeatable && used.contains(id))
            return;
        QListWidgetItem *it = makeItem(id);
        if (!it)
            return;
        if (!filter.isEmpty() && !it->text().contains(filter, Qt::CaseInsensitive) && !extra.contains(filter, Qt::CaseInsensitive)) {
            delete it;
            return;
        }
        m_available->addItem(it);
        if (id == keep)
            m_available->setCurrentItem(it);
    };
    offer(toolbars::Separator);
    offer(toolbars::Spacer);
    for (const toolbars::Special &s : toolbars::specials(m_bar))
        offer(s.id);
    for (const commands::Command &c : commands::all())
        if (!c.dynamic)
            offer(c.key, c.category + QLatin1Char(' ') + c.path);
}

bool ToolbarDialog::addItem(const QString &id, int row)
{
    const bool repeatable = id == toolbars::Separator || id == toolbars::Spacer;
    if (!repeatable && items().contains(id))
        return false;
    // styles and layouts come and go with projects and files: not for a toolbar (writing tools' commands are)
    if (!toolbars::usableOnBar(id))
        return false;
    // the controls of the main toolbars cannot move to the format toolbars, nor the other way
    if (toolbars::isSpecial(id)) {
        bool mine = false;
        for (const toolbars::Special &s : toolbars::specials(m_bar))
            mine = mine || s.id == id;
        if (!mine)
            return false;
        // 0.91.0: a control exists once: it moves here from the bar that has it
        for (toolbars::Bar b : toolbars::allBars())
            if (b != m_bar)
                m_lists[int(b)].removeAll(id);
    }
    QListWidgetItem *it = makeItem(id);
    if (!it)
        return false;
    if (row < 0 || row > m_current->count())
        row = m_current->count();
    m_current->insertItem(row, it);
    m_current->setCurrentItem(it);
    fillAvailable();
    return true;
}

bool ToolbarDialog::removeItem(const QString &id)
{
    for (int i = 0; i < m_current->count(); ++i)
        if (m_current->item(i)->data(Qt::UserRole).toString() == id) {
            delete m_current->takeItem(i);
            fillAvailable();
            return true;
        }
    return false;
}

bool ToolbarDialog::moveItem(int row, int delta)
{
    const int to = row + delta;
    if (row < 0 || row >= m_current->count() || to < 0 || to >= m_current->count())
        return false;
    QListWidgetItem *it = m_current->takeItem(row);
    m_current->insertItem(to, it);
    m_current->setCurrentItem(it);
    return true;
}

void ToolbarDialog::resetToStandard()
{
    const QStringList standard = toolbars::standard(m_bar);
    // 0.91.0: a control of the standard set that was moved to another bar comes back from there
    for (const QString &id : standard)
        if (toolbars::isSpecial(id))
            for (toolbars::Bar b : toolbars::allBars())
                if (b != m_bar)
                    m_lists[int(b)].removeAll(id);
    fillCurrent(standard);
    fillAvailable();
}

void ToolbarDialog::apply()
{
    storeCurrent();
    AppSettings &s = AppSettings::instance();
    // 0.106.0 (item 329): the Handwriting button on a bar is switched on; taken off every bar, it is switched off. Left among the
    // available items while it was off, it goes back to where it stood, so that a standard bar stays the standard one.
    bool hwOnBar = false;
    for (toolbars::Bar b : toolbars::allBars())
        hwOnBar = hwOnBar || m_lists[int(b)].contains(QStringLiteral("handwriting"));
    QStringList lists[toolbars::BarCount];
    for (toolbars::Bar b : toolbars::allBars())
        lists[int(b)] = m_lists[int(b)];
    if (!hwOnBar && !m_hwShownAtStart && m_hwBar >= 0)
        lists[m_hwBar].insert(qBound(0, m_hwRow, int(lists[m_hwBar].size())), QStringLiteral("handwriting"));
    {
        handwriting::HandwritingSettings hw = handwriting::HandwritingConfig::instance().get();
        const bool on = hwOnBar && !hw.buttonShown;                          // put on a bar
        const bool off = !hwOnBar && m_hwShownAtStart && hw.buttonShown;    // taken off every bar
        if (on || off) {
            hw.buttonShown = on;
            handwriting::HandwritingConfig::instance().set(hw);   // (the controller follows: View > Toolbars, the bar's button)
        }
    }
    // the standard set is stored as "nothing of one's own", so later versions can extend it
    for (toolbars::Bar b : toolbars::allBars()) {
        const QStringList &list = lists[int(b)];
        s.toolbarList(int(b)) = list == toolbars::standard(b) ? QStringList() : list;
        // 0.91.0: a bar with nothing in it is switched off (an empty list means the standard set)
        if (list.isEmpty() && !s.toolbarHidden.contains(toolbars::barKey(b)))
            s.toolbarHidden << toolbars::barKey(b);
    }
    s.toolbarIconSize = m_iconSize->currentData().toInt();
    s.toolbarStyle = m_style->currentData().toString();
    s.notifyChanged();
    // (Apply, then OK: the second call starts from what the first left)
    m_hwShownAtStart = handwriting::HandwritingConfig::instance().get().buttonShown;
    if (m_hwShownAtStart)
        m_hwBar = m_hwRow = -1;
}

void ToolbarDialog::accept()
{
    apply();
    QDialog::accept();
}

} // namespace qb
