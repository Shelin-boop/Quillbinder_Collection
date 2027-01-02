#include "ui/SeriesUi.h"

#include "core/Objects.h"
#include "core/Project.h"
#include "core/SeriesPlaces.h"
#include "core/crypto/ProjectCrypto.h"
#include "ui/Ask.h"
#include "ui/HintLabel.h"
#include "ui/MenuGuard.h"

#include <QAbstractTextDocumentLayout>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QSplitter>
#include <QStackedWidget>
#include <QTextBrowser>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace qb {

using series::FieldState;
using series::World;

namespace seriesui {

static bool isDark(const QWidget *w) { return w->palette().color(QPalette::Window).lightness() < 128; }
static QColor twoColor(const QWidget *w) { return isDark(w) ? QColor(0xf2, 0xb1, 0x3c) : QColor(0xa8, 0x5b, 0x00); }
static QColor ownColor(const QWidget *w) { return isDark(w) ? QColor(0x7c, 0xb8, 0xff) : QColor(0x1a, 0x5f, 0xb4); }

QIcon icon(Sign sign, const QWidget *on, bool plain)
{
    QPixmap pm(128, 128);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(4, 4);
    QColor c = on->palette().color(QPalette::WindowText);
    if (sign == Sign::Linked)
        c.setAlpha(plain ? 220 : 150);
    else if (!plain)
        c = sign == Sign::Two ? twoColor(on) : ownColor(on);
    p.setPen(QPen(c, 3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    if (sign == Sign::Two) { // two sheets, one before the other
        p.drawRoundedRect(QRectF(4, 4, 16, 18), 2.5, 2.5);
        p.setBrush(on->palette().color(QPalette::Window));
        p.drawRoundedRect(QRectF(12, 10, 16, 18), 2.5, 2.5);
    } else if (sign == Sign::Linked) { // two links of a chain
        p.translate(16, 16);
        p.rotate(-35);
        p.drawRoundedRect(QRectF(-14, -5, 16, 10), 5, 5);
        p.drawRoundedRect(QRectF(-2, -5, 16, 10), 5, 5);
    } else { // one book
        QPainterPath b;
        b.moveTo(7, 27);
        b.lineTo(7, 8);
        b.quadTo(7, 5, 10, 5);
        b.lineTo(25, 5);
        b.lineTo(25, 27);
        b.lineTo(10, 27);
        b.quadTo(7, 27, 7, 24.5);
        b.quadTo(7, 22, 10, 22);
        b.lineTo(25, 22);
        p.drawPath(b);
    }
    return QIcon(pm);
}

World *worldOf(Project *p) { return p ? p->objects()->world() : nullptr; }
series::Exchange *exchangeOf(Project *p) { return p ? p->findChild<series::Exchange *>(QStringLiteral("seriesExchange"), Qt::FindDirectChildrenOnly) : nullptr; }

QString someNames(const QStringList &names, int most)
{
    if (names.size() <= most)
        return names.join(QStringLiteral(", "));
    return SeriesDialog::tr("%1 and %n more", nullptr, int(names.size()) - most).arg(names.mid(0, most).join(QStringLiteral(", ")));
}

QString newsText(const series::News &n)
{
    QStringList out;
    if (!n.two.isEmpty())
        out << SeriesDialog::tr("Two versions, please choose: %1.").arg(someNames(n.two));
    if (!n.added.isEmpty())
        out << SeriesDialog::tr("New from the series: %1.").arg(someNames(n.added));
    if (!n.changed.isEmpty())
        out << SeriesDialog::tr("Changed in the series: %1.").arg(someNames(n.changed));
    if (!n.asked.isEmpty())
        out << SeriesDialog::tr("Deleted in another book: %1.").arg(someNames(n.asked));
    return out.join(QLatin1Char(' '));
}

Hooks &hooks()
{
    static Hooks h;
    return h;
}

int askWriter(QWidget *parent, const QString &title, const QString &text, const QStringList &buttons, int dangerous)
{
    if (hooks().ask)
        return hooks().ask(title, text, buttons);
    QMessageBox box(dangerous >= 0 ? QMessageBox::Warning : QMessageBox::Question, title, text, QMessageBox::Cancel, parent);
    box.setTextFormat(Qt::PlainText);
    QList<QAbstractButton *> bs;
    for (int i = 0; i < buttons.size(); ++i)
        bs << box.addButton(buttons.at(i), i == dangerous ? QMessageBox::DestructiveRole : QMessageBox::AcceptRole);
    if (dangerous >= 0)
        box.setDefaultButton(QMessageBox::Cancel);
    else if (!bs.isEmpty())
        box.setDefaultButton(qobject_cast<QPushButton *>(bs.first()));
    box.setEscapeButton(QMessageBox::Cancel);
    box.exec();
    return int(bs.indexOf(box.clickedButton()));
}

void askBringIn(QWidget *parent, Project *project, const QString &id)
{
    World *w = worldOf(project);
    const QString name = w ? w->nameOf(id) : QString();
    if (name.isEmpty() || !w->active() || project->liveReadOnly())
        return;
    if (askWriter(parent, SeriesDialog::tr("Series"), SeriesDialog::tr("“%1” belongs to the series, but not to this book. Bring the sheet into this book?").arg(name), {SeriesDialog::tr("Bring It In")}) == 0)
        w->bringIn(id);
}

} // namespace seriesui

using namespace seriesui;

// ---------------------------------------------------------------- the mark beside a field

SeriesMark::SeriesMark(const QString &key, QWidget *parent) : QToolButton(parent), m_key(key)
{
    setObjectName(QStringLiteral("series:") + key);
    setAutoRaise(true);
    setPopupMode(QToolButton::InstantPopup);
    setFocusPolicy(Qt::NoFocus); // (Tab goes from field to field; the menus are also in the versions window and in the box)
    setStyleSheet(QStringLiteral("QToolButton::menu-indicator { image: none; }"));
    setFixedSize(30, 28); // (for a finger)
    auto *m = new QMenu(this);
    connect(m, &QMenu::aboutToShow, this, &SeriesMark::fill);
    setMenu(m);
}

void SeriesMark::showFor(Project *project, const QString &objectId)
{
    m_project = project;
    m_object = objectId;
    World *w = worldOf(project);
    m_state = w ? w->stateOf(objectId, m_key) : FieldState::None;
    setVisible(m_state != FieldState::None);
    if (m_state == FieldState::None)
        return;
    setIcon(seriesui::icon(m_state == FieldState::Two ? Sign::Two : m_state == FieldState::Own ? Sign::Alone : Sign::Linked, this, m_plain));
    setToolTip(stateText());
    setEnabled(w->state() == World::State::Active && !project->liveReadOnly());
}

QString SeriesMark::stateText() const
{
    return m_state == FieldState::Two   ? tr("Two books wrote different things here")
           : m_state == FieldState::Own ? tr("Only in this book; the other books keep the value of the series")
                                        : tr("The same in all books of the series");
}

void SeriesMark::fill()
{
    QMenu *m = menu();
    m->clear();
    World *w = worldOf(m_project);
    if (!w)
        return;
    m->addAction(stateText())->setEnabled(false); // (what the tool tip says: a finger has none)
    m->addSeparator();
    if (m_state == FieldState::Two) {
        m->addAction(tr("Choose Between Two Versions..."), this, [this] { emit versionsWanted(m_key); });
        m->addSeparator();
    }
    if (w->isOwn(m_object, m_key)) {
        m->addAction(tr("Use the Value of the Series"), this, [this] { worldOf(m_project)->useShared(m_object, m_key); });
        m->addAction(tr("Use This Value in All Books"), this, [this] { worldOf(m_project)->giveOwn(m_object, m_key); });
    } else {
        m->addAction(tr("Change It Only in This Book"), this, [this] { worldOf(m_project)->makeOwn(m_object, m_key); });
    }
    m->addSeparator();
    const QList<series::Shown> all = w->valuesOf(m_object, m_key);
    QAction *e = m->addAction(tr("Earlier Values..."), this, [this] { emit versionsWanted(m_key); });
    e->setEnabled(all.size() > 1);
}

// ---------------------------------------------------------------- the box

namespace {
// as high as its text (up to eight lines)
class StateEdit : public QPlainTextEdit
{
public:
    explicit StateEdit(QWidget *parent) : QPlainTextEdit(parent)
    {
        setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        connect(document()->documentLayout(), &QAbstractTextDocumentLayout::documentSizeChanged, this, [this] { fit(); });
        fit();
    }
    void fit()
    {
        int lines = qBound(1, int(document()->size().height()), 8); // (a plain text counts its height in lines)
        if (document()->isEmpty() && !placeholderText().isEmpty() && viewport()->width() > 40) { // (the hint in gray takes two lines in a narrow place)
            const QRect r = fontMetrics().boundingRect(QRect(0, 0, viewport()->width() - int(2 * document()->documentMargin()), 10000), Qt::TextWordWrap, placeholderText());
            lines = qBound(1, (r.height() + fontMetrics().lineSpacing() - 1) / fontMetrics().lineSpacing(), 3);
        }
        setFixedHeight(lines * fontMetrics().lineSpacing() + int(2 * document()->documentMargin()) + 2 * frameWidth() + 2);
    }

protected:
    void resizeEvent(QResizeEvent *e) override
    {
        QPlainTextEdit::resizeEvent(e);
        fit();
    }
    void changeEvent(QEvent *e) override
    {
        QPlainTextEdit::changeEvent(e);
        if (e->type() == QEvent::FontChange)
            fit();
    }
};
} // namespace

SeriesBox::SeriesBox(bool wide, QWidget *parent) : QFrame(parent), m_wide(wide)
{
    setObjectName(QStringLiteral("seriesBox"));
    setFrameShape(QFrame::StyledPanel);
    auto *l = new QVBoxLayout(this);
    l->setContentsMargins(8, 4, 8, 6);
    l->setSpacing(4);
    auto *top = new QHBoxLayout;
    m_sign = new QLabel(this);
    top->addWidget(m_sign);
    m_line = new QLabel(this);
    m_line->setObjectName(QStringLiteral("seriesLine"));
    m_line->setWordWrap(true);
    m_line->setTextFormat(Qt::PlainText);
    top->addWidget(m_line, 1);
    m_menu = new QToolButton(this);
    m_menu->setObjectName(QStringLiteral("seriesMenu"));
    m_menu->setAutoRaise(true);
    m_menu->setText(tr("Change"));
    m_menu->setPopupMode(QToolButton::InstantPopup);
    auto *menu = new QMenu(m_menu);
    m_menu->setMenu(menu);
    connect(menu, &QMenu::aboutToShow, this, [this, menu] {
        menu->clear();
        World *w = worldOf(m_project);
        if (!w)
            return;
        if (w->isShared(m_object))
            menu->addAction(tr("Take It Out of the Series..."), this, [this, w] {
                const objects::Object *o = m_project->objects()->object(m_object);
                if (o && askWriter(this, tr("Take Out of the Series"),
                             tr("“%1” becomes a sheet of its own in every book: each book keeps it as it is now, and later changes stay in the book where they are made.").arg(o->name),
                             {tr("Take Out")}) == 0)
                    w->takeOut(m_object);
            });
        else
            menu->addAction(tr("Share It With the Series"), this, [this, w] { w->share({m_object}); });
    });
    top->addWidget(m_menu, 0, Qt::AlignTop);
    l->addLayout(top);
    auto *note = new QHBoxLayout;
    m_note = new QLabel(this);
    m_note->setObjectName(QStringLiteral("seriesNote"));
    m_note->setWordWrap(true);
    m_note->setTextFormat(Qt::PlainText);
    note->addWidget(m_note, 1);
    m_noteButton = new QPushButton(this);
    m_noteButton->setObjectName(QStringLiteral("seriesNoteButton"));
    note->addWidget(m_noteButton);
    m_noteSecond = new QPushButton(tr("Keep It"), this);
    m_noteSecond->setObjectName(QStringLiteral("seriesNoteSecond"));
    note->addWidget(m_noteSecond);
    l->addLayout(note);
    connect(m_noteButton, &QPushButton::clicked, this, [this] {
        World *w = worldOf(m_project);
        const QStringList two = w ? w->twoVersions(m_object) : QStringList();
        if (!two.isEmpty())
            emit versionsWanted(two.first());
        else
            emit removeWanted();
    });
    connect(m_noteSecond, &QPushButton::clicked, this, [this] {
        if (World *w = worldOf(m_project))
            w->keepDeleted(m_object);
    });
    m_books = new QWidget(this);
    l->addWidget(m_books);
    hide();
}

void SeriesBox::showFor(Project *project, const QString &objectId)
{
    m_project = project;
    m_object = objectId;
    refresh();
}

void SeriesBox::rebuildBooks()
{
    World *w = worldOf(m_project);
    m_others.clear();
    m_state = nullptr;
    delete m_books->layout();
    for (QWidget *c : m_books->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly))
        delete c;
    auto *g = new QGridLayout(m_books);
    g->setContentsMargins(0, 2, 0, 0);
    g->setHorizontalSpacing(8);
    g->setVerticalSpacing(m_wide ? 3 : 1);
    g->setColumnStretch(1, 1);
    int row = 0;
    for (const series::Book &b : w->books()) {
        auto *name = new QLabel(m_books);
        name->setTextFormat(Qt::PlainText);
        name->setWordWrap(!m_wide);
        name->setText(b.number > 0 ? tr("%1. %2").arg(b.number).arg(b.title) : b.title);
        if (b.here || !m_wide) {
            QFont f = name->font();
            f.setBold(true);
            name->setFont(f);
        }
        QWidget *what = nullptr;
        if (b.here) {
            m_state = new StateEdit(m_books);
            m_state->setObjectName(QStringLiteral("seriesState"));
            m_state->setTabChangesFocus(true);
            m_state->setPlaceholderText(tr("What is different in this book, for example: lost an arm"));
            m_state->setToolTip(tr("Only for this book. The other books show it, and only this one can change it."));
            connect(m_state, &QPlainTextEdit::textChanged, this, [this] {
                if (World *x = worldOf(m_project); x && !m_loading) {
                    x->setStateText(m_object, m_state->toPlainText());
                }
            });
            what = m_state;
        } else {
            auto *t = new QLabel(m_books);
            t->setObjectName(QStringLiteral("seriesAdds:") + b.id);
            t->setTextFormat(Qt::PlainText);
            t->setWordWrap(true);
            t->setTextInteractionFlags(Qt::TextSelectableByMouse);
            m_others << Other{b.id, name, t};
            what = t;
        }
        if (m_wide) {
            g->addWidget(name, row, 0, Qt::AlignTop);
            g->addWidget(what, row++, 1);
        } else {
            g->addWidget(name, row++, 0, 1, 2);
            g->addWidget(what, row++, 0, 1, 2);
        }
    }
}

void SeriesBox::refresh()
{
    World *w = worldOf(m_project);
    const bool on = w && !m_object.isEmpty() && (w->state() == World::State::Active || w->state() == World::State::Paused);
    setVisible(on);
    if (!on)
        return;
    const bool shared = w->isShared(m_object), can = w->state() == World::State::Active && !m_project->liveReadOnly();
    m_sign->setPixmap(icon(shared ? Sign::Linked : Sign::Alone, this).pixmap(18, 18));
    m_line->setText(shared ? tr("Shared by the books of the series “%1”").arg(w->title()) : tr("Only in this book, not in the series “%1”").arg(w->title()));
    m_menu->setEnabled(can);
    // what has to be decided
    const QStringList two = w->twoVersions(m_object);
    bool deleted = false;
    for (const World::Missing &m : w->deletedElsewhere())
        deleted = deleted || m.sheet == m_object;
    QStringList labels;
    for (const QString &k : two)
        labels << w->labelOf(m_object, k);
    m_note->setText(!two.isEmpty() ? tr("Two versions: %1").arg(labels.join(QStringLiteral(", "))) : deleted ? tr("Another book deleted this sheet for all books. Here it is still complete.") : QString());
    QPalette pal = m_note->palette();
    pal.setColor(QPalette::WindowText, twoColor(this));
    m_note->setPalette(pal);
    m_note->setVisible(!two.isEmpty() || deleted);
    m_noteButton->setText(!two.isEmpty() ? tr("Choose...") : tr("Delete It Here, Too..."));
    m_noteButton->setVisible(m_note->isVisibleTo(this));
    m_noteButton->setEnabled(can);
    m_noteSecond->setVisible(two.isEmpty() && deleted);
    m_noteSecond->setEnabled(can);
    m_books->setVisible(shared);
    if (!shared)
        return;
    QStringList sign;
    for (const series::Book &b : w->books())
        sign << b.id + QLatin1Char('/') + QString::number(b.number) + b.title;
    const QString built = sign.join(QLatin1Char('|'));
    if (built != m_builtFor || !m_state) {
        rebuildBooks();
        m_builtFor = built;
    }
    m_loading = true;
    if (m_state) {
        const QString t = w->stateText(m_object, w->book());
        if (m_state->toPlainText() != t)
            m_state->setPlainText(t);
        m_state->setReadOnly(!can);
    }
    for (const auto &[book, name, label] : std::as_const(m_others)) { // (a book that adds nothing has no line)
        QStringList lines;
        if (const QString t = w->stateText(m_object, book); !t.isEmpty())
            lines << t;
        for (const auto &[field, value] : w->ownOf(m_object, book))
            lines << tr("%1: %2").arg(field, value.isEmpty() ? tr("(empty)") : value);
        label->setText(lines.join(QLatin1Char('\n')));
        label->setVisible(!lines.isEmpty());
        name->setVisible(!lines.isEmpty());
    }
    m_loading = false;
}

// Enter in a text field presses no button
static void noSurprise(QDialog *d)
{
    for (QPushButton *b : d->findChildren<QPushButton *>()) {
        b->setAutoDefault(false);
        b->setDefault(false);
    }
}

// ---------------------------------------------------------------- versions of a field

static QString whenText(const QDateTime &t) { return t.isValid() ? t.toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm")) : QString(); }

SeriesVersionsDialog::SeriesVersionsDialog(Project *project, const QString &objectId, const QString &key, QWidget *parent)
    : QDialog(parent), m_project(project), m_object(objectId), m_key(key)
{
    setObjectName(QStringLiteral("seriesVersions"));
    World *w = worldOf(project);
    const objects::Object *o = project->objects()->object(objectId);
    setWindowTitle(tr("%1: %2").arg(o ? o->name : QString(), w->labelOf(objectId, key)));
    auto *l = new QVBoxLayout(this);
    m_top = new QLabel(this);
    m_top->setWordWrap(true);
    l->addWidget(m_top);
    auto *split = new QSplitter(Qt::Vertical, this);
    m_list = new QTreeWidget(split);
    m_list->setObjectName(QStringLiteral("seriesVersionList"));
    m_list->setRootIsDecorated(false);
    m_list->setHeaderLabels({tr("Value"), tr("Written in"), tr("When")});
    m_list->setUniformRowHeights(true);
    m_text = new QTextBrowser(split);
    m_text->setObjectName(QStringLiteral("seriesVersionText"));
    m_text->setOpenLinks(false);
    split->addWidget(m_list);
    split->addWidget(m_text);
    split->setStretchFactor(0, 1);
    split->setStretchFactor(1, 2);
    split->setChildrenCollapsible(false);
    l->addWidget(split, 1);
    auto *box = new QDialogButtonBox(QDialogButtonBox::Close, this);
    box->button(QDialogButtonBox::Close)->setObjectName(QStringLiteral("seriesClose"));
    m_use = box->addButton(tr("Use This One"), QDialogButtonBox::ActionRole);
    m_use->setObjectName(QStringLiteral("seriesUse"));
    m_both = box->addButton(tr("Keep Both Texts"), QDialogButtonBox::ActionRole);
    m_both->setObjectName(QStringLiteral("seriesBoth"));
    m_both->setToolTip(tr("One text after the other in this field, for you to put together"));
    l->addWidget(box);
    connect(box, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_list, &QTreeWidget::currentItemChanged, this, &SeriesVersionsDialog::showCurrent);
    connect(m_use, &QPushButton::clicked, this, [this] {
        const int i = m_list->indexOfTopLevelItem(m_list->currentItem());
        if (i < 0 || i >= m_values.size())
            return;
        worldOf(m_project)->choose(m_object, m_key, m_values.at(i).mark);
        accept();
    });
    connect(m_both, &QPushButton::clicked, this, [this] {
        objects::FieldType t = objects::FieldType::Text;
        const objects::Object *obj = m_project->objects()->object(m_object);
        const objects::Category *c = obj ? m_project->objects()->category(obj->category) : nullptr;
        if (const objects::FieldDef *f = c ? c->field(m_key.mid(2)) : nullptr)
            t = f->type;
        worldOf(m_project)->chooseBoth(m_object, m_key, t == objects::FieldType::LongText ? QStringLiteral("\n\n") : QStringLiteral(" / "));
        accept();
    });
    fill();
    noSurprise(this);
    m_list->setFocus();
    resize(620, 460);
}

void SeriesVersionsDialog::fill()
{
    World *w = worldOf(m_project);
    m_values = w->valuesOf(m_object, m_key);
    bool two = false;
    for (const series::Shown &s : std::as_const(m_values)) {
        two = two || s.kind == series::Shown::Other;
        const QString first = s.text.simplified();
        auto *it = new QTreeWidgetItem({first.isEmpty() ? tr("(empty)") : first.size() > 80 ? first.left(77) + QStringLiteral("...") : first, s.book, whenText(s.at)});
        if (s.kind == series::Shown::Here)
            it->setText(0, tr("Now here: %1").arg(it->text(0)));
        else if (s.kind == series::Shown::Other)
            it->setText(0, tr("The other one: %1").arg(it->text(0)));
        else
            it->setText(0, tr("Earlier: %1").arg(it->text(0)));
        if (s.kind != series::Shown::Before) {
            QFont f = it->font(0);
            f.setBold(true);
            it->setFont(0, f);
        }
        m_list->addTopLevelItem(it);
    }
    m_top->setText(two ? tr("Two books changed this field without knowing of each other. Nothing is lost: both are here. The one that you choose counts in all books, and the other one stays among the earlier values.")
                       : tr("What stood in this field before. “Use This One” takes it back, and the value of now stays among the earlier ones."));
    m_both->setVisible(w->canJoinBoth(m_object, m_key));
    m_list->header()->setStretchLastSection(false);
    m_list->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_list->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_list->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    if (m_list->topLevelItemCount())
        m_list->setCurrentItem(m_list->topLevelItem(0));
    showCurrent();
}

void SeriesVersionsDialog::showCurrent()
{
    const int i = m_list->indexOfTopLevelItem(m_list->currentItem());
    const bool ok = i >= 0 && i < m_values.size();
    m_text->setMarkdown(ok ? m_values.at(i).text : QString());
    bool two = false;
    for (const series::Shown &s : std::as_const(m_values))
        two = two || s.kind == series::Shown::Other;
    World *w = worldOf(m_project);
    m_use->setEnabled(ok && (two || m_values.at(i).kind != series::Shown::Here) && w && w->active() && !m_project->liveReadOnly());
}

// ---------------------------------------------------------------- joining

enum { KindRole = Qt::UserRole, IdRole, OtherRole };

SeriesJoinDialog::SeriesJoinDialog(Project *project, const series::Peer &peer, QWidget *parent) : QDialog(parent), m_project(project), m_peer(peer)
{
    setObjectName(QStringLiteral("seriesJoin"));
    objects::Store *st = project->objects();
    m_plan = st->world()->planJoin(peer);
    // (the names of the series' side, read through a world of its own)
    const auto entry = [&](const QString &slot) {
        const series::Entry e = peer.head.entries.value(slot);
        return e.versions.isEmpty() ? QJsonValue() : e.versions.last().value;
    };
    const QString title = entry(QStringLiteral("title")).toString();
    setWindowTitle(tr("Join the Series “%1”").arg(title));
    auto *l = new QVBoxLayout(this);
    auto *f = new QFormLayout;
    m_title = new QLineEdit(project->title(), this);
    m_title->setObjectName(QStringLiteral("seriesJoinTitle"));
    f->addRow(tr("Title of this book:"), m_title);
    m_number = new QSpinBox(this);
    m_number->setObjectName(QStringLiteral("seriesJoinNumber"));
    m_number->setRange(1, 999);
    int most = 0;
    for (auto it = peer.head.entries.cbegin(); it != peer.head.entries.cend(); ++it)
        if (it.key().startsWith(QLatin1String("book:")) && !it->versions.isEmpty() && !it->versions.last().value.toObject().value(QStringLiteral("gone")).toBool())
            most = qMax(most, it->versions.last().value.toObject().value(QStringLiteral("number")).toInt());
    m_number->setValue(most + 1);
    m_number->setMaximumWidth(120);
    f->addRow(tr("Number in the series:"), m_number);
    l->addLayout(f);
    m_list = new QTreeWidget(this);
    m_list->setObjectName(QStringLiteral("seriesJoinList"));
    m_list->setHeaderLabels({tr("Sheets"), tr("What happens")});
    const auto group = [&](const QString &text, qsizetype n) {
        auto *g = new QTreeWidgetItem({QStringLiteral("%1 (%2)").arg(text).arg(n)});
        QFont b = g->font(0);
        b.setBold(true);
        g->setFont(0, b);
        m_list->addTopLevelItem(g);
        g->setFirstColumnSpanned(true);
        g->setFlags(Qt::ItemIsEnabled | Qt::ItemIsUserCheckable | Qt::ItemIsAutoTristate);
        g->setExpanded(true);
        return g;
    };
    const auto add = [&](QTreeWidgetItem *g, const QString &kind, const QString &id, const QString &other, const QString &name, const QString &what) {
        auto *it = new QTreeWidgetItem(g, {name, what});
        it->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
        it->setCheckState(0, Qt::Checked);
        it->setData(0, KindRole, kind);
        it->setData(0, IdRole, id);
        it->setData(0, OtherRole, other);
    };
    if (!m_plan.same.isEmpty()) {
        QTreeWidgetItem *g = group(tr("In both: become one sheet"), m_plan.same.size());
        for (const series::Same &s : std::as_const(m_plan.same))
            add(g, QStringLiteral("same"), s.sheet, s.object, s.name.isEmpty() ? st->object(s.object)->name : s.name,
                s.differs == 0 ? tr("they agree; empty fields are filled") : tr("%n field(s) (differs|differ): this book keeps its own", nullptr, s.differs));
    }
    if (!m_plan.fresh.isEmpty()) {
        QTreeWidgetItem *g = group(tr("In the series: come into this book"), m_plan.fresh.size());
        QMap<QString, QString> byName; // name + id -> id
        for (const QString &id : std::as_const(m_plan.fresh)) {
            const series::Entry e = peer.sheets.value(id).entries.value(QStringLiteral("name"));
            byName.insert((e.versions.isEmpty() ? QString() : e.versions.last().value.toString()) + QLatin1Char('\n') + id, id);
        }
        for (auto it = byName.cbegin(); it != byName.cend(); ++it) {
            const QJsonObject cat = entry(QStringLiteral("cat:") + peer.sheets.value(*it).category).toObject();
            add(g, QStringLiteral("bring"), *it, QString(), it.key().section(QLatin1Char('\n'), 0, 0), cat.value(QStringLiteral("name")).toString());
        }
    }
    if (!m_plan.own.isEmpty()) {
        QTreeWidgetItem *g = group(tr("Only in this book: are shared with the series"), m_plan.own.size());
        for (const objects::Object *o : st->objects())
            if (m_plan.own.contains(o->id)) {
                const objects::Category *c = st->category(o->category);
                add(g, QStringLiteral("share"), o->id, QString(), o->name, c ? c->name : QString());
            }
    }
    m_list->header()->setStretchLastSection(true);
    m_list->resizeColumnToContents(0);
    m_list->setColumnWidth(0, qMax(260, m_list->columnWidth(0)));
    l->addWidget(m_list, 1);
    auto *hint = new QLabel(tr("Untick what shall stay as it is. Nothing of this book is replaced. Whoever can read this book can read the sheets that come into it."), this);
    hintlabel::style(hint);
    l->addWidget(hint);
    auto *box = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
    box->button(QDialogButtonBox::Cancel)->setObjectName(QStringLiteral("seriesJoinCancel"));
    QPushButton *go = box->addButton(tr("Join"), QDialogButtonBox::ActionRole); // (an accept button would become the default one: Enter in the title would join)
    go->setObjectName(QStringLiteral("seriesJoinGo"));
    l->addWidget(box);
    connect(go, &QPushButton::clicked, this, &QDialog::accept);
    connect(box, &QDialogButtonBox::rejected, this, &QDialog::reject);
    noSurprise(this);
    m_list->setFocus();
    resize(640, 520);
}

series::News SeriesJoinDialog::join()
{
    QHash<QString, QString> same;
    QStringList share, bring;
    for (int g = 0; g < m_list->topLevelItemCount(); ++g)
        for (int i = 0; i < m_list->topLevelItem(g)->childCount(); ++i) {
            const QTreeWidgetItem *it = m_list->topLevelItem(g)->child(i);
            if (it->checkState(0) != Qt::Checked)
                continue;
            const QString kind = it->data(0, KindRole).toString(), id = it->data(0, IdRole).toString();
            if (kind == QLatin1String("same"))
                same.insert(id, it->data(0, OtherRole).toString());
            else if (kind == QLatin1String("bring"))
                bring << id;
            else
                share << id;
        }
    return m_project->objects()->world()->join(m_peer, m_title->text().trimmed().isEmpty() ? m_project->title() : m_title->text(), m_number->value(), same, share, bring);
}

// ---------------------------------------------------------------- Project > Series...

SeriesDialog::SeriesDialog(Project *project, QWidget *parent) : QDialog(parent), m_project(project)
{
    setObjectName(QStringLiteral("seriesDialog"));
    setWindowTitle(tr("Series"));
    auto *l = new QVBoxLayout(this);
    m_stack = new QStackedWidget(this);
    m_stack->addWidget(makeStart());
    m_stack->addWidget(makeSeries());
    m_stack->addWidget(makeSpecial());
    l->addWidget(m_stack, 1);
    auto *box = new QDialogButtonBox(QDialogButtonBox::Close, this);
    box->button(QDialogButtonBox::Close)->setObjectName(QStringLiteral("seriesClose"));
    l->addWidget(box);
    connect(box, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(world(), &World::changed, this, &SeriesDialog::refresh);
    connect(world(), &World::sheetChanged, this, [this] { fillSheets(); });
    if (series::Exchange *x = exchange())
        connect(x, &series::Exchange::compared, this, [this] {
            fillBooks();
            fillSheets();
        });
    refresh();
    noSurprise(this);
    if (world()->active())
        m_books->setFocus();
    else
        m_stack->setFocus(); // (no text field: the on-screen keyboard of a tablet would cover half of the window)
    resize(680, 600);
}

static QLabel *wrapped(const QString &text, QWidget *parent, bool hint = false)
{
    auto *l = new QLabel(text, parent);
    l->setWordWrap(true);
    l->setTextFormat(Qt::PlainText);
    if (hint)
        hintlabel::style(l);
    return l;
}

QWidget *SeriesDialog::makeStart()
{
    auto *w = new QWidget(this);
    auto *l = new QVBoxLayout(w);
    l->setContentsMargins(0, 0, 0, 0);
    l->addWidget(wrapped(tr("The books of a series can share their characters, places and things. You change a sheet in one book, and the others take it over when you open them. Every book keeps complete sheets of its own, so it stays whole when the other books are not there."), w));
    auto *back = new QHBoxLayout;
    m_left = wrapped(QString(), w);
    back->addWidget(m_left, 1);
    m_back = new QPushButton(tr("Come Back"), w);
    m_back->setObjectName(QStringLiteral("seriesBack"));
    back->addWidget(m_back);
    l->addLayout(back);
    auto *a = new QGroupBox(tr("Start a series with this book"), w);
    auto *f = new QFormLayout(a);
    m_newTitle = new QLineEdit(a);
    m_newTitle->setObjectName(QStringLiteral("seriesNewTitle"));
    m_newTitle->setPlaceholderText(tr("the title of the series"));
    f->addRow(tr("Series:"), m_newTitle);
    m_newBook = new QLineEdit(m_project->title(), a);
    m_newBook->setObjectName(QStringLiteral("seriesNewBook"));
    f->addRow(tr("Title of this book:"), m_newBook);
    m_newNumber = new QSpinBox(a);
    m_newNumber->setObjectName(QStringLiteral("seriesNewNumber"));
    m_newNumber->setRange(1, 999);
    m_newNumber->setMaximumWidth(120);
    f->addRow(tr("Number in the series:"), m_newNumber);
    m_shareAll = new QCheckBox(a);
    m_shareAll->setObjectName(QStringLiteral("seriesShareAll"));
    m_shareAll->setChecked(true);
    f->addRow(m_shareAll);
    m_start = new QPushButton(tr("Start the Series"), a);
    m_start->setObjectName(QStringLiteral("seriesStart"));
    auto *sr = new QHBoxLayout;
    sr->addWidget(m_start);
    sr->addStretch(1);
    f->addRow(sr);
    l->addWidget(a);
    auto *b = new QGroupBox(tr("Join a series"), w);
    auto *bl = new QVBoxLayout(b);
    m_known = new QComboBox(b);
    m_known->setObjectName(QStringLiteral("seriesKnown"));
    bl->addWidget(m_known);
    auto *jr = new QHBoxLayout;
    m_join = new QPushButton(tr("Join..."), b);
    m_join->setObjectName(QStringLiteral("seriesJoinKnown"));
    jr->addWidget(m_join);
    m_joinOther = new QPushButton(tr("Choose a Book of the Series..."), b);
    m_joinOther->setObjectName(QStringLiteral("seriesJoinOther"));
    jr->addWidget(m_joinOther);
    jr->addStretch(1);
    bl->addLayout(jr);
    l->addWidget(b);
    l->addStretch(1);
    connect(m_newTitle, &QLineEdit::textChanged, this, &SeriesDialog::updateButtons);
    connect(m_back, &QPushButton::clicked, this, [this] {
        world()->comeBack();
        if (exchange())
            exchange()->begin(0);
    });
    connect(m_start, &QPushButton::clicked, this, [this] {
        QStringList ids;
        if (m_shareAll->isChecked())
            for (const objects::Object *o : m_project->objects()->objects())
                ids << o->id;
        world()->start(m_newTitle->text(), m_newBook->text().trimmed().isEmpty() ? m_project->title() : m_newBook->text(), m_newNumber->value(), ids);
        m_project->save();
        if (exchange())
            exchange()->begin(0);
    });
    connect(m_join, &QPushButton::clicked, this, [this] { joinFrom(m_known->currentData().toString()); });
    connect(m_joinOther, &QPushButton::clicked, this, [this] {
        const QString f = hooks().folder ? hooks().folder(tr("Choose a Book of the Series"))
                                         : QFileDialog::getOpenFileName(this, tr("Choose a Book of the Series"), QFileInfo(m_project->displayFolder()).absolutePath(), tr("Projects (*.qbx)"));
        if (!f.isEmpty())
            joinFrom(QFileInfo(f).isDir() ? f : QFileInfo(f).absolutePath());
    });
    return w;
}

bool SeriesDialog::joinFrom(const QString &folder)
{
    if (folder.isEmpty())
        return false;
    const auto no = [&](const QString &text) {
        askWriter(this, tr("Join a Series"), text, {});
        return false;
    };
    if (series::places::same(folder, m_project->folderPath()))
        return no(tr("This is the book that is open here. Choose another book of the series."));
    const series::Peer::Problem a = series::accessOf(folder);
    if (a == series::Peer::Locked)
        return no(tr("This book is encrypted and cannot be opened on this device now. Open it once, then join."));
    const series::Peer peer = a == series::Peer::Ok ? series::readBook(folder) : series::Peer();
    if (peer.problem == series::Peer::NoSeries)
        return no(tr("This book belongs to no series yet. Open it and start the series there, then join with this one."));
    if (peer.problem != series::Peer::Ok)
        return no(tr("This book cannot be read."));
    bool plain = false;
    if (peer.encrypted && !m_project->isEncrypted()) {
        if (askWriter(this, tr("Join a Series"), tr("The other book is encrypted, and this one is not. The shared sheets would lie in this book unencrypted. (File > Options > Encryption encrypts this book as well.)"), {tr("Share Them All the Same")}) != 0)
            return false;
        plain = true;
    }
    SeriesJoinDialog dlg(m_project, peer, this);
    if (hooks().ask ? hooks().ask(dlg.windowTitle(), QStringLiteral("join"), {}) != 0 : dlg.exec() != QDialog::Accepted)
        return false;
    dlg.join();
    world()->setPlainAllowed(plain);
    m_project->save();
    if (exchange())
        exchange()->begin(0);
    return true;
}

bool SeriesDialog::repairFrom(const QString &folder)
{
    const series::Peer::Problem a = series::accessOf(folder);
    const series::Peer peer = a == series::Peer::Ok ? series::readBook(folder) : series::Peer();
    if (peer.problem != series::Peer::Ok || series::places::same(folder, m_project->folderPath())) {
        askWriter(this, tr("Repair"), tr("This project is no other book of a series, or it cannot be read on this device now."), {});
        return false;
    }
    // which of its books is this one? This device knows it when the book was open here before.
    QString book;
    for (const series::Place &p : series::places::all())
        if (p.series == peer.series() && series::places::same(p.folder, m_project->folderPath()))
            book = p.book;
    if (book.isEmpty()) {
        QStringList ids, titles;
        for (auto it = peer.head.entries.cbegin(); it != peer.head.entries.cend(); ++it)
            if (it.key().startsWith(QLatin1String("book:")) && !it->versions.isEmpty() && it.key().mid(5) != peer.book()) {
                ids << it.key().mid(5);
                titles << it->versions.last().value.toObject().value(QStringLiteral("title")).toString();
            }
        const int n = askWriter(this, tr("Repair"), tr("Which book of the series is this project (“%1”)?").arg(m_project->title()), titles);
        book = ids.value(n);
    }
    if (book.isEmpty() || !world()->repair(peer, book))
        return false;
    m_project->save();
    if (exchange())
        exchange()->begin(0);
    return true;
}

QWidget *SeriesDialog::makeSeries()
{
    auto *w = new QWidget(this);
    auto *l = new QVBoxLayout(w);
    l->setContentsMargins(0, 0, 0, 0);
    auto *tr1 = new QHBoxLayout;
    tr1->addWidget(new QLabel(tr("Series:"), w));
    m_title = new QLineEdit(w);
    m_title->setObjectName(QStringLiteral("seriesTitle"));
    tr1->addWidget(m_title, 1);
    m_compare = new QPushButton(tr("Compare Now"), w);
    m_compare->setObjectName(QStringLiteral("seriesCompare"));
    m_compare->setToolTip(tr("Reads the other books now. This happens by itself when a book is opened, and when you come back to its window."));
    tr1->addWidget(m_compare);
    l->addLayout(tr1);
    m_books = new QTreeWidget(w);
    m_books->setObjectName(QStringLiteral("seriesBooks"));
    m_books->setRootIsDecorated(false);
    m_books->setHeaderLabels({tr("No."), tr("Book"), tr("On this device")});
    m_books->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);
    l->addWidget(m_books, 2);
    auto *br = new QHBoxLayout;
    const auto button = [&](const QString &text, const char *name, QHBoxLayout *row) {
        auto *b = new QPushButton(text, w);
        b->setObjectName(QLatin1String(name));
        b->setAutoDefault(false);
        row->addWidget(b);
        return b;
    };
    m_up = button(tr("Up"), "seriesUp", br);
    m_down = button(tr("Down"), "seriesDown", br);
    m_edit = button(tr("Rename"), "seriesEdit", br);
    m_edit->setToolTip(tr("Changes the title of the book, as the series shows it. (The project keeps its name.)"));
    m_find = button(tr("Find It..."), "seriesFind", br);
    m_find->setToolTip(tr("Shows where this book lies on this device"));
    m_allow = button(tr("Allow..."), "seriesAllow", br);
    m_remove = button(tr("Remove From the List..."), "seriesRemove", br);
    br->addStretch(1);
    l->addLayout(br);
    m_count = wrapped(QString(), w);
    l->addWidget(m_count);
    m_sheets = new QTreeWidget(w);
    m_sheets->setObjectName(QStringLiteral("seriesSheets"));
    m_sheets->setHeaderLabels({tr("Sheets to look at"), QString()});
    m_sheets->setSelectionMode(QAbstractItemView::ExtendedSelection);
    l->addWidget(m_sheets, 3);
    auto *ar = new QHBoxLayout;
    m_act = button(QString(), "seriesAct", ar);
    m_act2 = button(tr("Keep It"), "seriesAct2", ar);
    ar->addStretch(1);
    l->addLayout(ar);
    auto *bottom = new QHBoxLayout;
    m_newOnes = new QCheckBox(tr("Share new sheets with the series"), w);
    m_newOnes->setObjectName(QStringLiteral("seriesNewOnes"));
    for (QCheckBox *c : {m_shareAll, m_newOnes}) // (as high as the buttons, whatever the letters: a finger has to hit it)
        c->setMinimumHeight(30);
    bottom->addWidget(m_newOnes, 1);
    m_leave = button(tr("Leave the Series..."), "seriesLeave", bottom);
    l->addLayout(bottom);
    connect(m_title, &QLineEdit::editingFinished, this, [this] {
        if (!m_loading && world()->active())
            world()->setTitle(m_title->text());
    });
    connect(m_books, &QTreeWidget::itemSelectionChanged, this, &SeriesDialog::updateButtons);
    connect(m_sheets, &QTreeWidget::itemSelectionChanged, this, &SeriesDialog::updateButtons);
    connect(m_sheets, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *it) {
        if (it->data(0, KindRole).toString() == QLatin1String("two"))
            act();
    });
    connect(m_books, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem *it, int) {
        if (!m_loading && !it->text(1).trimmed().isEmpty())
            world()->setBook(it->data(0, IdRole).toString(), it->text(1), it->text(0).toInt());
    });
    const auto move = [this](int by) {
        const QList<series::Book> all = world()->books();
        const QTreeWidgetItem *cur = m_books->currentItem();
        int at = -1;
        for (int i = 0; i < all.size(); ++i)
            if (cur && all.at(i).id == cur->data(0, IdRole).toString())
                at = i;
        if (at < 0 || at + by < 0 || at + by >= all.size())
            return;
        QList<series::Book> now = all;
        now.swapItemsAt(at, at + by);
        m_loading = true;
        for (int i = 0; i < now.size(); ++i) // (numbers that were the same become different ones)
            world()->setBook(now.at(i).id, now.at(i).title, i + 1);
        m_loading = false;
        fillBooks();
    };
    connect(m_edit, &QPushButton::clicked, this, [this] {
        if (QTreeWidgetItem *cur = m_books->currentItem())
            m_books->editItem(cur, 1);
    });
    connect(m_up, &QPushButton::clicked, this, [move] { move(-1); });
    connect(m_down, &QPushButton::clicked, this, [move] { move(1); });
    connect(m_find, &QPushButton::clicked, this, [this] {
        const QTreeWidgetItem *cur = m_books->currentItem();
        if (!cur || !exchange())
            return;
        const QString id = cur->data(0, IdRole).toString();
        const QString f = hooks().folder ? hooks().folder(tr("Find the Book"))
                                         : QFileDialog::getOpenFileName(this, tr("Find the Book “%1”").arg(cur->text(1)), QFileInfo(m_project->displayFolder()).absolutePath(), tr("Projects (*.qbx)"));
        QString why;
        if (!f.isEmpty() && !exchange()->setPlace(id, QFileInfo(f).isDir() ? f : QFileInfo(f).absolutePath(), &why))
            askWriter(this, tr("Find the Book"), why, {});
    });
    connect(m_allow, &QPushButton::clicked, this, [this] {
        if (askWriter(this, tr("Series"), tr("The other book is encrypted, and this one is not. The shared sheets would lie in this book unencrypted. (File > Options > Encryption encrypts this book as well.)"), {tr("Share Them All the Same")}) == 0) {
            world()->setPlainAllowed(true);
            if (exchange())
                exchange()->compareNow();
        }
    });
    connect(m_remove, &QPushButton::clicked, this, [this] {
        const QTreeWidgetItem *cur = m_books->currentItem();
        if (cur && askWriter(this, tr("Remove From the List"), tr("“%1” is taken off the list of the books. The project itself is not touched, and no sheet is deleted. When the book is opened again with the series, it comes back.").arg(cur->text(1)), {tr("Remove")}) == 0)
            world()->removeBook(cur->data(0, IdRole).toString());
    });
    connect(m_compare, &QPushButton::clicked, this, [this] {
        if (exchange())
            exchange()->compareNow();
    });
    connect(m_act, &QPushButton::clicked, this, &SeriesDialog::act);
    connect(m_act2, &QPushButton::clicked, this, [this] {
        for (const QTreeWidgetItem *it : m_sheets->selectedItems())
            if (it->data(0, KindRole).toString() == QLatin1String("deleted"))
                world()->keepDeleted(it->data(0, IdRole).toString());
    });
    connect(m_newOnes, &QCheckBox::toggled, this, [this](bool on) {
        if (!m_loading)
            world()->setNewOnesShared(on);
    });
    connect(m_leave, &QPushButton::clicked, this, [this] {
        if (askWriter(this, tr("Leave the Series"), tr("This book keeps all its sheets as they are now. Changes in the other books no longer come here, and changes here stay here. You can come back later."), {tr("Leave")}) == 0)
            world()->leave();
    });
    return w;
}

QWidget *SeriesDialog::makeSpecial()
{
    auto *w = new QWidget(this);
    auto *l = new QVBoxLayout(w);
    l->setContentsMargins(0, 0, 0, 0);
    m_special = wrapped(QString(), w);
    m_special->setObjectName(QStringLiteral("seriesSpecial"));
    m_special->setTextInteractionFlags(Qt::TextSelectableByMouse);
    l->addWidget(m_special);
    const auto button = [&](const QString &text, const char *name, series::Exchange::Copy what) {
        auto *b = new QPushButton(text, w);
        b->setObjectName(QLatin1String(name));
        l->addWidget(b, 0, Qt::AlignLeft);
        connect(b, &QPushButton::clicked, this, [this, what] {
            if (exchange())
                exchange()->decideCopy(what);
            m_project->save();
            refresh();
        });
        return b;
    };
    m_repair = new QPushButton(tr("Repair It From Another Book..."), w);
    m_repair->setObjectName(QStringLiteral("seriesRepair"));
    l->addWidget(m_repair, 0, Qt::AlignLeft);
    connect(m_repair, &QPushButton::clicked, this, [this] {
        const QString f = hooks().folder ? hooks().folder(tr("Choose Another Book of the Series"))
                                         : QFileDialog::getOpenFileName(this, tr("Choose Another Book of the Series"), QFileInfo(m_project->displayFolder()).absolutePath(), tr("Projects (*.qbx)"));
        if (!f.isEmpty())
            repairFrom(QFileInfo(f).isDir() ? f : QFileInfo(f).absolutePath());
    });
    m_thisOne = button(tr("This One Counts From Now On"), "seriesThisOne", series::Exchange::Copy::ThisOne);
    m_further = button(tr("It Is a Further Book of the Series"), "seriesFurther", series::Exchange::Copy::Further);
    m_neither = button(tr("It Does Not Belong to the Series"), "seriesNeither", series::Exchange::Copy::Neither);
    l->addStretch(1);
    return w;
}

void SeriesDialog::fillKnown()
{
    const QString was = m_known->currentData().toString();
    m_known->clear();
    QMap<QString, QPair<QString, int>> bySeries; // series -> a folder, how many books
    QHash<QString, QString> titles;
    for (const series::Place &p : series::places::all()) {
        const bool distant = series::places::onNetwork(p.folder); // (not looked at here: another computer may take long to answer)
        if (p.replaced || series::places::same(p.folder, m_project->folderPath()) || (!distant && !QFileInfo(p.folder).isDir()))
            continue;
        auto &e = bySeries[p.series];
        if (e.first.isEmpty() || !distant)
            e.first = p.folder;
        ++e.second;
        titles.insert(p.series, p.seriesTitle);
    }
    for (auto it = bySeries.cbegin(); it != bySeries.cend(); ++it)
        m_known->addItem(tr("%1 (%n book(s) on this device)", nullptr, it->second).arg(titles.value(it.key())), it->first);
    if (m_known->count() == 0)
        m_known->addItem(tr("No series has been opened on this device yet"));
    m_known->setEnabled(!bySeries.isEmpty());
    m_join->setEnabled(!bySeries.isEmpty());
    if (const int i = m_known->findData(was); i >= 0 && !was.isEmpty())
        m_known->setCurrentIndex(i);
}

void SeriesDialog::refresh()
{
    World *w = world();
    if (!w || m_loading)
        return;
    using S = World::State;
    const S s = w->state();
    m_stack->setCurrentIndex(s == S::Active ? 1 : s == S::None || s == S::Left ? 0 : 2);
    const bool can = !m_project->liveReadOnly();
    m_stack->setEnabled(can);
    if (s == S::None || s == S::Left) {
        m_left->setText(tr("This book left the series “%1”. Its sheets are all here.").arg(w->title()));
        m_left->setVisible(s == S::Left);
        m_back->setVisible(s == S::Left);
        const int n = m_project->objects()->count();
        m_shareAll->setText(tr("Share the %n sheet(s) of this book", nullptr, n));
        m_shareAll->setVisible(n > 0);
        fillKnown();
    } else if (s == S::Active) {
        m_loading = true;
        if (m_title->text() != w->title() && (!m_title->hasFocus() || !m_title->isModified())) // (the field gets the focus with the page: only what is being typed stays)
            m_title->setText(w->title());
        m_newOnes->setChecked(w->newOnesShared());
        m_loading = false;
        fillBooks();
        fillSheets();
    } else {
        const bool copy = s == S::Paused;
        const QString other = exchange() ? exchange()->copyAt() : QString();
        m_special->setText(copy ? tr("The book “%1” of the series “%2” lies in two folders on this device. The other one is:\n%3\n\nIs this project a copy? Until you say which one counts, nothing is exchanged with the other books. All sheets are here, and you can go on writing.")
                                      .arg(w->bookTitle(w->book()), w->title(), QDir::toNativeSeparators(other))
                                : w->problem());
        m_repair->setVisible(!copy && w->canRepair());
        m_thisOne->setVisible(copy);
        m_further->setVisible(copy);
        m_neither->setVisible(copy);
    }
    updateButtons();
}

void SeriesDialog::fillBooks()
{
    World *w = world();
    if (!w || !w->active() || m_loading)
        return;
    m_loading = true;
    const QString was = m_books->currentItem() ? m_books->currentItem()->data(0, IdRole).toString() : QString();
    m_books->clear();
    for (const series::Book &b : w->books()) {
        QString where;
        QString tip;
        const series::BookState st = exchange() ? exchange()->stateOf(b.id) : series::BookState();
        if (b.here)
            where = tr("this book");
        else if (st.folder.isEmpty())
            where = tr("not opened on this device yet");
        else if (st.asksPlain)
            where = tr("encrypted, this book is not: press Allow...");
        else
            switch (st.problem) {
            case series::Peer::Ok:
                where = st.compared.isValid() ? tr("compared at %1").arg(st.compared.toString(QStringLiteral("HH:mm"))) : tr("not compared yet");
                break;
            case series::Peer::NotThere: where = tr("not reachable now"); break;
            case series::Peer::Locked: where = tr("encrypted and locked: open it once"); break;
            case series::Peer::NoSeries: where = tr("left the series"); break;
            case series::Peer::Damaged: where = tr("cannot be read"); break;
            }
        tip = QDir::toNativeSeparators(b.here ? m_project->folderPath() : st.folder);
        auto *it = new QTreeWidgetItem({b.number > 0 ? QString::number(b.number) : QString(), b.title, where});
        it->setData(0, IdRole, b.id);
        it->setData(0, KindRole, b.here);
        it->setToolTip(2, tip);
        it->setFlags(it->flags() | Qt::ItemIsEditable);
        if (b.here) {
            QFont f = it->font(1);
            f.setBold(true);
            it->setFont(1, f);
        }
        m_books->addTopLevelItem(it);
        if (b.id == was)
            m_books->setCurrentItem(it);
    }
    m_books->header()->setStretchLastSection(false);
    m_books->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_books->header()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_books->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_loading = false;
    updateButtons();
}

void SeriesDialog::fillSheets()
{
    World *w = world();
    if (!w || !w->active())
        return;
    objects::Store *st = m_project->objects();
    QSet<QString> sel;
    for (const QTreeWidgetItem *it : m_sheets->selectedItems())
        sel.insert(it->data(0, IdRole).toString());
    m_sheets->clear();
    const auto catName = [&](const QString &id) {
        const objects::Category *c = st->category(id);
        return c ? c->name : QString();
    };
    const auto group = [&](const QString &text, int n) {
        auto *g = new QTreeWidgetItem({QStringLiteral("%1 (%2)").arg(text).arg(n)});
        QFont b = g->font(0);
        b.setBold(true);
        g->setFont(0, b);
        g->setFlags(Qt::ItemIsEnabled);
        m_sheets->addTopLevelItem(g);
        g->setFirstColumnSpanned(true);
        g->setExpanded(true);
        return g;
    };
    const auto add = [&](QTreeWidgetItem *g, const char *kind, const QString &id, const QString &name, const QString &what, const QString &other = QString()) {
        auto *it = new QTreeWidgetItem(g, {name, what});
        it->setData(0, KindRole, QLatin1String(kind));
        it->setData(0, IdRole, id);
        it->setData(0, OtherRole, other);
        it->setSelected(sel.contains(id));
    };
    if (const QStringList two = w->withTwoVersions(); !two.isEmpty()) {
        QTreeWidgetItem *g = group(tr("Two versions: please choose"), int(two.size()));
        g->setForeground(0, twoColor(this));
        for (const QString &o : two)
            for (const QString &k : w->twoVersions(o))
                add(g, "two", o, st->object(o)->name, w->labelOf(o, k), k);
    }
    if (const auto gone = w->deletedElsewhere(); !gone.isEmpty()) {
        QTreeWidgetItem *g = group(tr("Deleted for all books in another book, still here"), int(gone.size()));
        for (const World::Missing &m : gone)
            add(g, "deleted", m.sheet, m.name, catName(m.category));
    }
    if (const auto away = w->notHere(); !away.isEmpty()) {
        QTreeWidgetItem *g = group(tr("In the series, not in this book"), int(away.size()));
        for (const World::Missing &m : away)
            add(g, "away", m.sheet, m.name, catName(m.category));
    }
    QList<const objects::Object *> alone;
    for (const objects::Object *o : st->objects())
        if (!w->isShared(o->id))
            alone << o;
    if (!alone.isEmpty()) {
        QTreeWidgetItem *g = group(tr("Only in this book"), int(alone.size()));
        for (const objects::Object *o : std::as_const(alone))
            add(g, "alone", o->id, o->name, catName(o->category));
    }
    m_sheets->header()->setStretchLastSection(true);
    m_sheets->setColumnWidth(0, 320);
    m_count->setText(tr("%n sheet(s) of this book (is|are) shared with the series.", nullptr, w->sharedCount()));
    const bool any = m_sheets->topLevelItemCount() > 0;
    m_sheets->setVisible(any);
    updateButtons();
}

void SeriesDialog::updateButtons()
{
    World *w = world();
    if (!w)
        return;
    m_start->setEnabled(!m_newTitle->text().trimmed().isEmpty());
    if (!w->active())
        return;
    const QTreeWidgetItem *b = m_books->selectedItems().isEmpty() ? nullptr : m_books->selectedItems().first();
    const int row = b ? m_books->indexOfTopLevelItem(const_cast<QTreeWidgetItem *>(b)) : -1;
    const bool here = b && b->data(0, KindRole).toBool();
    m_up->setEnabled(row > 0);
    m_edit->setEnabled(b != nullptr);
    m_down->setEnabled(row >= 0 && row + 1 < m_books->topLevelItemCount());
    const series::BookState st = b && exchange() ? exchange()->stateOf(b->data(0, IdRole).toString()) : series::BookState();
    m_find->setEnabled(b && !here && exchange() && st.problem != series::Peer::Ok);
    m_remove->setEnabled(b && !here);
    bool asks = false;
    if (exchange())
        for (const series::Book &x : w->books())
            asks = asks || (!x.here && exchange()->stateOf(x.id).asksPlain);
    m_allow->setVisible(asks);
    QString kind;
    bool mixed = false;
    for (const QTreeWidgetItem *it : m_sheets->selectedItems()) {
        const QString k = it->data(0, KindRole).toString();
        mixed = mixed || (!kind.isEmpty() && k != kind);
        kind = k;
    }
    const bool none = kind.isEmpty() || mixed;
    m_act->setVisible(m_sheets->isVisibleTo(this));
    m_act->setEnabled(!none);
    if (kind.isEmpty() && m_sheets->topLevelItemCount() && m_sheets->topLevelItem(0)->childCount())
        kind = m_sheets->topLevelItem(0)->child(0)->data(0, KindRole).toString(); // (nothing chosen: the button says what it does with the first group)
    m_act->setText(kind == QLatin1String("two") ? tr("Choose...") : kind == QLatin1String("deleted") ? tr("Delete Here, Too...") : kind == QLatin1String("away") ? tr("Bring Into This Book") : tr("Share With the Series"));
    m_act2->setVisible(!none && kind == QLatin1String("deleted"));
}

void SeriesDialog::act()
{
    World *w = world();
    QStringList ids, others;
    QString kind;
    for (const QTreeWidgetItem *it : m_sheets->selectedItems()) {
        kind = it->data(0, KindRole).toString();
        ids << it->data(0, IdRole).toString();
        others << it->data(0, OtherRole).toString();
    }
    if (ids.isEmpty())
        return;
    if (kind == QLatin1String("two")) {
        SeriesVersionsDialog dlg(m_project, ids.first(), others.first(), this);
        dlg.exec();
    } else if (kind == QLatin1String("deleted")) {
        QStringList names;
        for (const QString &id : std::as_const(ids))
            names << m_project->objects()->object(id)->name;
        if (askWriter(this, tr("Delete"), tr("Delete %1 in this book, too? Links to it in other objects are removed as well.").arg(someNames(names)), {tr("Delete")}, 0) == 0)
            for (const QString &id : std::as_const(ids))
                m_project->objects()->remove(id);
    } else if (kind == QLatin1String("away")) {
        for (const QString &id : std::as_const(ids))
            w->bringIn(id);
    } else {
        w->share(ids);
    }
    refresh();
}

} // namespace qb
