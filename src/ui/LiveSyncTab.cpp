#include "ui/LiveSyncTab.h"

#include "ui/HintLabel.h"
#include "ui/LiveSyncDialogs.h"
#include "ui/ProjectFonts.h"
#include "ui/ProjectFontsDialog.h"
#include "ui/ProjectQuestions.h"
#include "ui/QuestionsDialog.h"

#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QScrollArea>
#include <QTreeWidget>
#include <QStyle>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace qb {
namespace livesync {

QString resourceText(const QString &resource, const TitleResolver &titles)
{
    if (resource.startsWith(QLatin1String("doc:"))) {
        const QString t = titles ? titles(resource.mid(4)) : QString();
        return t.isEmpty() ? QCoreApplication::translate("LiveSync", "a document") : t;
    }
    if (resource == QLatin1String("structure"))
        return QCoreApplication::translate("LiveSync", "the binder's structure");
    if (resource == QLatin1String("settings"))
        return QCoreApplication::translate("LiveSync", "the project's settings");
    if (resource.startsWith(QLatin1String("object:")))
        return QCoreApplication::translate("LiveSync", "an object");
    if (resource.startsWith(QLatin1String("mindmap:")))
        return QCoreApplication::translate("LiveSync", "a mind map");
    if (resource == QLatin1String("project"))
        return QCoreApplication::translate("LiveSync", "the whole project");
    return resource;
}

namespace {

QString roleName(collab::ShareRole r)
{
    switch (r) {
    case collab::ShareRole::Host:
        return QCoreApplication::translate("LiveSync", "Host");
    case collab::ShareRole::Editor:
        return QCoreApplication::translate("LiveSync", "Editor");
    case collab::ShareRole::Reader:
        return QCoreApplication::translate("LiveSync", "Reader");
    }
    return QString();
}

QString seenText(const QDateTime &t)
{
    return t.isValid() ? QLocale().toString(t, QLocale::ShortFormat) : QString();
}

} // namespace

// ================================================================== the tab

LiveSyncTab::LiveSyncTab(QWidget *parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("liveSyncTab"));
    // The tab scrolls when the pane is low. Its rows were the tallest of the inspector's tabs and with the two of 0.111.0 kept the whole
    // pane 58 px higher than before, whichever tab was open: in the upright layout the editor lost them
    auto *whole = new QVBoxLayout(this);
    whole->setContentsMargins(0, 0, 0, 0);
    auto *scroll = new QScrollArea(this);
    scroll->setObjectName(QStringLiteral("lsScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    whole->addWidget(scroll);
    auto *rows = new QWidget;
    auto *v = new QVBoxLayout(rows);
    scroll->setWidget(rows);
    m_summary = new QLabel(this);
    m_summary->setObjectName(QStringLiteral("lsSummary"));
    m_summary->setWordWrap(true);
    m_summary->setTextInteractionFlags(Qt::TextSelectableByMouse);
    v->addWidget(m_summary);
    m_people = new QTreeWidget(this);
    m_people->setObjectName(QStringLiteral("lsPeople"));
    m_people->setAccessibleName(tr("Participants"));
    m_people->setRootIsDecorated(false);
    m_people->setHeaderLabels({tr("Device"), tr("State"), tr("Editing")});
    m_people->header()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_people->setMinimumHeight(90);
    v->addWidget(m_people, 1);

    m_backup = new QLabel(this);
    m_backup->setObjectName(QStringLiteral("lsBackup"));
    m_backup->setWordWrap(true);
    v->addWidget(m_backup);
    m_requestBackup = new QPushButton(tr("Request Backup"), this);
    m_requestBackup->setObjectName(QStringLiteral("lsRequestBackup"));
    v->addWidget(m_requestBackup);

    auto *drow = new QHBoxLayout;
    m_drafts = new QLabel(this);
    m_drafts->setObjectName(QStringLiteral("lsDrafts"));
    m_openDrafts = new QPushButton(tr("Recovery Drafts..."), this);
    m_openDrafts->setObjectName(QStringLiteral("lsOpenDrafts"));
    drow->addWidget(m_drafts, 1);
    drow->addWidget(m_openDrafts);
    v->addLayout(drow);

    // 0.111.0: what was changed on two devices
    auto *qrow = new QHBoxLayout;
    m_questionsText = new QLabel(this);
    m_questionsText->setObjectName(QStringLiteral("lsQuestions"));
    m_questionsText->setWordWrap(true);
    m_openQuestions = new QPushButton(tr("Decide..."), this);
    m_openQuestions->setObjectName(QStringLiteral("lsOpenQuestions"));
    m_openQuestions->setToolTip(tr("What was changed on two devices: compare both versions and choose."));
    qrow->addWidget(m_questionsText, 1);
    qrow->addWidget(m_openQuestions);
    v->addLayout(qrow);

    // 0.111.0: the fonts that go along with the project
    auto *frow = new QHBoxLayout;
    m_fontsText = new QLabel(this);
    m_fontsText->setObjectName(QStringLiteral("lsFonts"));
    m_fontsText->setWordWrap(true);
    m_openFonts = new QPushButton(tr("Fonts..."), this);
    m_openFonts->setObjectName(QStringLiteral("lsOpenFonts"));
    m_openFonts->setToolTip(tr("The fonts of this project: which ones this device has, and which ones are in the project."));
    frow->addWidget(m_fontsText, 1);
    frow->addWidget(m_openFonts);
    v->addLayout(frow);

    // 1.0 (card N3): over the internet, the program's sync server or one of this project's own
    auto *srow = new QHBoxLayout;
    m_server = new QLabel(this);
    m_server->setObjectName(QStringLiteral("lsServer"));
    m_server->setWordWrap(true);
    m_setServer = new QPushButton(tr("Sync Server..."), this);
    m_setServer->setObjectName(QStringLiteral("lsSetServer"));
    m_setServer->setToolTip(tr("Over the internet this project uses the program's sync server, or a server of its own."));
    srow->addWidget(m_server, 1);
    srow->addWidget(m_setServer);
    v->addLayout(srow);

    auto *box = new QGroupBox(tr("Selected Document"), this);
    auto *bv = new QVBoxLayout(box);
    m_doc = new QLabel(box);
    m_doc->setObjectName(QStringLiteral("lsDoc"));
    m_doc->setWordWrap(true);
    bv->addWidget(m_doc);
    auto *row = new QHBoxLayout;
    m_ask = new QPushButton(tr("Ask to Edit"), box);
    m_ask->setObjectName(QStringLiteral("lsAsk"));
    m_take = new QPushButton(tr("Take Over"), box);
    m_take->setObjectName(QStringLiteral("lsTake"));
    m_stop = new QPushButton(tr("Stop Editing"), box);
    m_stop->setObjectName(QStringLiteral("lsStop"));
    row->addWidget(m_ask);
    row->addWidget(m_take);
    row->addWidget(m_stop);
    bv->addLayout(row);
    v->addWidget(box);

    LiveSyncControl &c = liveSyncControl();
    connect(m_requestBackup, &QPushButton::clicked, this, [this] { liveSyncControl().actions()->requestBackup(m_uuid); });
    connect(m_openDrafts, &QPushButton::clicked, this, [this] { showDraftsDialog(window(), m_uuid); });
    connect(m_openFonts, &QPushButton::clicked, this, [this] { showProjectFontsDialog(window(), m_fonts); });
    connect(m_openQuestions, &QPushButton::clicked, this, [this] { showQuestionsDialog(window(), m_questions); });
    connect(m_setServer, &QPushButton::clicked, this, [this] {
        const QString program = tr("The program's sync server");
        const QString own = tr("A server of its own (paste its server code)");
        const QString pick = pickItem(this, tr("Sync Server"), tr("Over the internet, this project uses:"), {program, own});
        if (pick.isEmpty())
            return;
        collab::WanServer s;
        QString why;
        if (pick == own) {
            const QString code = inputText(this, tr("Paste Server Code"), tr("The server code (it starts with \"qbserver1~\"):"));
            if (code.isEmpty())
                return;
            if (!collab::parseServerCode(code, &s, &why)) {
                m_server->setText(why);
                return;
            }
        }
        if (!liveSyncControl().setProjectServer(m_uuid, s, &why))
            m_server->setText(why);
        else
            refresh();
    });
    connect(&c, &LiveSyncControl::wanChanged, this, &LiveSyncTab::refresh);
    connect(m_ask, &QPushButton::clicked, this, [this] { liveSyncControl().actions()->askToEdit(m_uuid, docResource(m_docId)); });
    connect(m_take, &QPushButton::clicked, this, [this] { liveSyncControl().actions()->takeOver(m_uuid, docResource(m_docId)); });
    connect(m_stop, &QPushButton::clicked, this, [this] { liveSyncControl().actions()->stopEditing(m_uuid, docResource(m_docId)); });
    connect(c.model(), &collab::StatusModel::projectChanged, this, [this](const QString &u) {
        if (u == m_uuid)
            refresh();
    });
    connect(c.model(), &collab::StatusModel::projectsChanged, this, &LiveSyncTab::refresh);
    connect(c.model(), &collab::StatusModel::locksChanged, this, [this](const QString &u) {
        if (u == m_uuid)
            refresh();
    });
    connect(&c, &LiveSyncControl::draftsChanged, this, &LiveSyncTab::refresh);
    refresh();
}

void LiveSyncTab::setContext(const QString &uuid, const QString &docId, const TitleResolver &titles)
{
    m_uuid = uuid;
    m_docId = docId;
    m_titles = titles;
    refresh();
}

void LiveSyncTab::setFonts(ProjectFonts *fonts)
{
    if (m_fonts)
        disconnect(m_fonts, nullptr, this, nullptr);
    m_fonts = fonts;
    if (fonts)
        connect(fonts, &ProjectFonts::changed, this, &LiveSyncTab::refreshFonts);
    refreshFonts();
}

void LiveSyncTab::setQuestions(ProjectQuestions *questions)
{
    if (m_questions)
        disconnect(m_questions, nullptr, this, nullptr);
    m_questions = questions;
    if (questions)
        connect(questions, &ProjectQuestions::changed, this, &LiveSyncTab::refreshQuestions);
    refreshQuestions();
}

void LiveSyncTab::refreshQuestions()
{
    const int n = m_questions ? int(m_questions->list().size()) : 0;
    m_questionsText->setText(n > 0 ? tr("Changed on two devices: %n, waiting for your decision.", nullptr, n) : QString());
    m_questionsText->setVisible(n > 0);
    m_openQuestions->setVisible(n > 0);
}

void LiveSyncTab::refreshFonts()
{
    m_openFonts->setEnabled(m_fonts);
    if (!m_fonts || !m_fonts->read()) {
        m_fontsText->clear();
        return;
    }
    const qsizetype gone = m_fonts->missing().size();
    const bool waits = !m_fonts->waiting().isEmpty();
    m_fontsText->setText(gone > 0 ? tr("%n font(s) of this project missing here.", nullptr, int(gone))
                         : waits && m_fonts->answer() != ProjectFonts::Answer::Send ? tr("Some fonts of this project are not sent.")
                                                                                    : tr("All fonts of this project are here."));
}

void LiveSyncTab::refresh()
{
    LiveSyncControl &c = liveSyncControl();
    const collab::ProjectStatus p = c.model()->project(m_uuid);
    m_people->clear();
    const bool shared = p.valid;
    m_requestBackup->setEnabled(shared);
    m_openDrafts->setEnabled(shared && p.draftCount > 0);
    m_setServer->setEnabled(shared);
    {
        const collab::WanServer own = shared ? c.projectServer(m_uuid) : collab::WanServer();
        m_server->setText(!shared ? QString()
                          : own.isSet() ? tr("Sync server over the internet: %1 (this project's own).").arg(own.host)
                                        : tr("Sync server over the internet: the program's."));
    }
    if (!shared) {
        m_summary->setText(tr("This project is not shared."));
        m_backup->clear();
        m_drafts->clear();
        m_doc->clear();
        m_ask->setEnabled(false);
        m_take->setEnabled(false);
        m_stop->setEnabled(false);
        return;
    }
    QString s = tr("Host: %1\nYour role: %2\nState: %3")
                    .arg(p.thisDeviceHosts() ? tr("this device") : p.hostName, roleName(p.role), collab::projectStateText(p));
    if (!p.problemText.isEmpty())
        s += QStringLiteral("\n") + problemSentence(p.problemText);
    if (p.readOnly && !p.readOnlyReason.isEmpty())
        s += QStringLiteral("\n") + tr("Read-only: %1").arg(p.readOnlyReason);
    if (const QString last = lastActiveText(p); !last.isEmpty())
        s += QStringLiteral("\n") + last;
    m_summary->setText(s);
    for (const collab::ParticipantStatus &x : p.participants) {
        QStringList editing;
        for (const QString &r : x.editing)
            editing << resourceText(r, m_titles);
        QString name = x.name;
        if (x.thisDevice)
            name += QLatin1Char(' ') + tr("(this device)");
        if (x.isHost)
            name += QLatin1Char(' ') + tr("(host)");
        const QString state = x.online ? tr("Online") : (x.lastSeen.isValid() ? tr("Not connected since %1").arg(seenText(x.lastSeen)) : tr("Not connected"));
        new QTreeWidgetItem(m_people, {name, state, editing.join(QStringLiteral(", "))});
    }
    const QString b = backupText(p.backup);
    m_backup->setText(b);
    m_drafts->setText(p.draftCount > 0 ? tr("%n recovery draft(s) on this device", nullptr, p.draftCount) : tr("No recovery drafts."));

    // the selected document
    m_ask->setEnabled(false);
    m_take->setEnabled(false);
    m_stop->setEnabled(false);
    if (m_docId.isEmpty()) {
        m_doc->setText(tr("No document is selected."));
        return;
    }
    const QString title = resourceText(docResource(m_docId), m_titles);
    const collab::LockInfo li = c.model()->lockInfo(m_uuid, docResource(m_docId));
    if (!li.held) {
        m_doc->setText(tr("Nobody is editing \"%1\".").arg(title));
    } else if (li.mine) {
        m_doc->setText(tr("You are editing \"%1\".").arg(title));
        m_stop->setEnabled(true);
    } else {
        QString t = li.unreachable ? tr("\"%1\" is held by %2, who has not been reachable since %3.").arg(title, li.holderName, seenText(li.since))
                                   : tr("\"%1\" is being edited on %2.").arg(title, li.holderName);
        if (li.askOpen) {
            if (li.askWaitMs <= 0)
                t += QLatin1Char(' ') + tr("There was no answer.");
            else if (li.declined)
                t += QLatin1Char(' ') + tr("The request was declined.");
            else
                t += QLatin1Char(' ') + tr("You asked; waiting for the answer.");
        }
        m_doc->setText(t);
        m_ask->setEnabled(!li.askOpen && p.role != collab::ShareRole::Reader && !p.readOnly);
        m_take->setEnabled(li.askOpen && li.askWaitMs <= 0 && p.role != collab::ShareRole::Reader);
    }
}

// ================================================================== the bars

namespace {

// (0.111.0) The text of a bar with its buttons beside it or, where that leaves the text too little room (a tablet held upright, a narrow
// editor), in lines below it. A row of four buttons made the text a column of ten short lines and the window wider than the screen.
// The first item is the text, all others are buttons.
class BarLayout : public QLayout
{
public:
    explicit BarLayout(QWidget *bar) : QLayout(bar)
    {
        setContentsMargins(8, 4, 8, 4);
        setSpacing(6);
    }
    ~BarLayout() override { qDeleteAll(m_items); }
    void addItem(QLayoutItem *item) override { m_items << item; }
    int count() const override { return int(m_items.size()); }
    QLayoutItem *itemAt(int i) const override { return m_items.value(i); }
    QLayoutItem *takeAt(int i) override { return i >= 0 && i < m_items.size() ? m_items.takeAt(i) : nullptr; }
    Qt::Orientations expandingDirections() const override { return Qt::Horizontal; }
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int width) const override { return arrange(QRect(0, 0, width, 0), false); }
    QSize sizeHint() const override
    {
        QSize s(0, 0);
        for (const QLayoutItem *i : m_items)
            s = QSize(s.width() + i->sizeHint().width() + spacing(), qMax(s.height(), i->sizeHint().height()));
        return s.grownBy(contentsMargins());
    }
    QSize minimumSize() const override
    {
        QSize s(0, 0);
        for (const QLayoutItem *i : m_items)
            s = s.expandedTo(i->minimumSize());
        return s.grownBy(contentsMargins());
    }
    void setGeometry(const QRect &r) override
    {
        QLayout::setGeometry(r);
        arrange(r, true);
    }

private:
    // the bar's height in this width; its parts are put in their places when `place` is true
    int arrange(const QRect &all, bool place) const
    {
        const QMargins around = contentsMargins();
        if (m_items.isEmpty())
            return around.top() + around.bottom();
        const QRect in = all.marginsRemoved(around);
        QLayoutItem *text = m_items.first();
        const auto textHeight = [text](int w) { return text->hasHeightForWidth() ? text->heightForWidth(w) : text->sizeHint().height(); };
        const auto put = [&](QLayoutItem *item, const QRect &r) {
            if (place)
                item->setGeometry(QStyle::visualRect(parentWidget() ? parentWidget()->layoutDirection() : Qt::LeftToRight, in, r));
        };
        int buttons = 0, high = 0;
        for (const QLayoutItem *i : m_items.sliced(1)) {
            buttons += i->sizeHint().width() + spacing();
            high = qMax(high, i->sizeHint().height());
        }
        const int least = parentWidget() ? parentWidget()->fontMetrics().averageCharWidth() * 44 : 280; // (for the text beside the buttons)
        const int beside = in.width() - buttons;
        if (buttons == 0 || beside >= least || (beside > 0 && textHeight(beside) <= textHeight(QWIDGETSIZE_MAX))) { // (the last: one short line)
            const int h = qMax(high, place ? in.height() : textHeight(beside));
            put(text, QRect(in.left(), in.top(), beside, h));
            int x = in.left() + beside + spacing();
            for (QLayoutItem *i : m_items.sliced(1)) {
                const QSize s = i->sizeHint();
                put(i, QRect(QPoint(x, in.top() + (h - s.height()) / 2), s));
                x += s.width() + spacing();
            }
            return h + around.top() + around.bottom();
        }
        const int h = textHeight(in.width());
        put(text, QRect(in.left(), in.top(), in.width(), h));
        int x = in.left(), y = in.top() + h + spacing();
        for (QLayoutItem *i : m_items.sliced(1)) {
            const QSize s(qMin(i->sizeHint().width(), in.width()), high);
            if (x > in.left() && x + s.width() > in.left() + in.width()) {
                x = in.left();
                y += high + spacing();
            }
            put(i, QRect(QPoint(x, y), s));
            x += s.width() + spacing();
        }
        return y + high - in.top() + around.top() + around.bottom();
    }
    QList<QLayoutItem *> m_items;
};

} // namespace

LiveSyncBars::LiveSyncBars(QWidget *parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("liveSyncBars"));
    m_lay = new QVBoxLayout(this);
    m_lay->setContentsMargins(0, 0, 0, 0);
    m_lay->setSpacing(1);
    hide();
    LiveSyncControl &c = liveSyncControl();
    connect(&c, &LiveSyncControl::editAsked, this, [this](const QString &uuid, const QString &res, const QString &who) {
        m_asked.insert(uuid + QLatin1Char('|') + res, who);
        refresh();
    });
    connect(&c, &LiveSyncControl::editAskEnded, this, [this](const QString &uuid, const QString &res) {
        m_asked.remove(uuid + QLatin1Char('|') + res);
        refresh();
    });
    connect(c.model(), &collab::StatusModel::projectChanged, this, [this](const QString &u) {
        if (u == m_uuid)
            refresh();
    });
    connect(c.model(), &collab::StatusModel::projectsChanged, this, &LiveSyncBars::refresh);
    connect(c.model(), &collab::StatusModel::locksChanged, this, [this](const QString &u) {
        if (u == m_uuid)
            refresh();
    });
}

void LiveSyncBars::setFonts(ProjectFonts *fonts)
{
    if (m_fonts)
        disconnect(m_fonts, nullptr, this, nullptr);
    m_fonts = fonts;
    if (fonts)
        connect(fonts, &ProjectFonts::changed, this, &LiveSyncBars::refresh);
    refresh();
}

void LiveSyncBars::setQuestions(ProjectQuestions *questions)
{
    if (m_questions)
        disconnect(m_questions, nullptr, this, nullptr);
    m_questions = questions;
    m_later.clear();
    if (questions)
        connect(questions, &ProjectQuestions::changed, this, &LiveSyncBars::refresh);
    refresh();
}

void LiveSyncBars::setContext(const QString &uuid, const QString &docId, const TitleResolver &titles)
{
    m_uuid = uuid;
    m_docId = docId;
    m_titles = titles;
    refresh();
}

void LiveSyncBars::makeBar(const QString &name, const QString &text, const QList<std::pair<QString, std::function<void()>>> &buttons)
{
    m_next << Bar{name, text, buttons};
}

// (0.111.0) The bars are made anew only when something in them changed: they are looked at again with every change of the project's state,
// and a button that goes away under the pointer takes the click with it.
void LiveSyncBars::showBars()
{
    const bool same = m_next.size() == m_shown.size() && std::equal(m_next.cbegin(), m_next.cend(), m_shown.cbegin(), [](const Bar &a, const Bar &b) {
        return a.name == b.name && a.text == b.text && a.buttons.size() == b.buttons.size()
               && std::equal(a.buttons.cbegin(), a.buttons.cend(), b.buttons.cbegin(), [](const auto &x, const auto &y) { return x.first == y.first; });
    });
    m_shown = std::exchange(m_next, {}); // (what the buttons do can be another thing in the same words)
    if (!same) {
        // remove the old bars at once (deleteLater would leave them in the layout until the next event round)
        while (QLayoutItem *it = m_lay->takeAt(0)) {
            if (QWidget *w = it->widget()) {
                w->hide();
                w->setParent(nullptr);
                w->deleteLater();
            }
            delete it;
        }
        for (qsizetype i = 0; i < m_shown.size(); ++i)
            addBar(i);
    }
    setVisible(barCount() > 0);
}

void LiveSyncBars::addBar(qsizetype at)
{
    const auto &[name, text, buttons] = m_shown.at(at);
    auto *f = new QFrame(this);
    f->setObjectName(name);
    f->setFrameShape(QFrame::StyledPanel);
    f->setAutoFillBackground(true);
    QPalette pal = f->palette();
    pal.setColor(QPalette::Window, pal.color(QPalette::AlternateBase));
    f->setPalette(pal);
    auto *l = new BarLayout(f);
    auto *label = new QLabel(text, f);
    label->setObjectName(name + QStringLiteral("Text"));
    label->setTextFormat(Qt::PlainText); // (a title may look like markup)
    label->setWordWrap(true);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    l->addWidget(label); // (first: BarLayout)
    for (qsizetype i = 0; i < buttons.size(); ++i) {
        auto *btn = new QPushButton(buttons.at(i).first, f);
        btn->setObjectName(name + QStringLiteral(":") + buttons.at(i).first);
        connect(btn, &QPushButton::clicked, this, [this, at, i] {
            if (at < m_shown.size() && i < m_shown.at(at).buttons.size()) {
                const std::function<void()> act = m_shown.at(at).buttons.at(i).second; // (it may change the bars)
                act();
            }
        });
        l->addWidget(btn);
    }
    m_lay->addWidget(f);
}

int LiveSyncBars::barCount() const
{
    int n = 0;
    for (int i = 0; i < m_lay->count(); ++i)
        if (m_lay->itemAt(i)->widget())
            ++n;
    return n;
}

QString LiveSyncBars::barText(const QString &name) const
{
    for (int i = 0; i < m_lay->count(); ++i)
        if (QWidget *w = m_lay->itemAt(i)->widget())
            if (w->objectName() == name)
                if (auto *l = w->findChild<QLabel *>(name + QStringLiteral("Text")))
                    return l->text();
    return QString();
}

void LiveSyncBars::refresh()
{
    m_next.clear();
    LiveSyncControl &c = liveSyncControl();
    const collab::ProjectStatus p = c.model()->project(m_uuid);
    if (p.valid && c.enabled()) {
        const QString uuid = m_uuid;
        collab::StatusActions *act = c.actions();
        if (p.state == collab::ShareState::Problem && !p.problemText.isEmpty())
            makeBar(QStringLiteral("barProblem"), problemSentence(p.problemText), {});
        if (p.state == collab::ShareState::NotConnected)
            makeBar(QStringLiteral("barOffline"), offlineText(p), {});
        else if (p.readOnly && !p.readOnlyReason.isEmpty())
            makeBar(QStringLiteral("barAccess"), tr("Read-only: %1").arg(p.readOnlyReason), {});
        // another device asks to edit a document this device holds
        const QString prefix = uuid + QLatin1Char('|');
        const QStringList keys = m_asked.keys();
        for (const QString &k : keys) {
            if (!k.startsWith(prefix))
                continue;
            const QString res = k.mid(prefix.size());
            const QString who = m_asked.value(k);
            makeBar(QStringLiteral("barAsked"),
                    tr("%1 asks to edit \"%2\".").arg(who, resourceText(res, m_titles)),
                    {{tr("Save and Hand Over"), [uuid, res] { liveSyncControl().handOver(uuid, res); }},
                     {tr("Decline"), [uuid, res] { liveSyncControl().decline(uuid, res); }}});
        }
        // the selected document, held by another device
        if (!m_docId.isEmpty()) {
            const QString res = docResource(m_docId);
            const QString title = resourceText(res, m_titles);
            const collab::LockInfo li = c.model()->lockInfo(uuid, res);
            if (li.held && !li.mine && !p.readOnly) {
                const QString holder = li.holderName.isEmpty() ? tr("another device") : li.holderName;
                if (li.askOpen && li.askWaitMs <= 0) {
                    makeBar(QStringLiteral("barWaiting"),
                            tr("%1 has not answered. You can take over \"%2\". What %1 has not sent yet is not lost: if you both changed the "
                               "document, you are asked which version stays.")
                                .arg(holder, title),
                            {{tr("Take Over"), [act, uuid, res] { act->takeOver(uuid, res); }},
                             {tr("Cancel"), [act, uuid, res] { act->cancelAsk(uuid, res); }}});
                } else if (li.askOpen) {
                    makeBar(QStringLiteral("barWaiting"),
                            li.declined ? tr("\"%1\" is being worked on on %2.").arg(title, holder)
                                        : tr("Asked %1 to let you edit \"%2\"...").arg(holder, title),
                            {{tr("Cancel"), [act, uuid, res] { act->cancelAsk(uuid, res); }}});
                } else {
                    makeBar(QStringLiteral("barReadOnly"),
                            li.unreachable ? tr("Read-only: held by %1, who has not been reachable since %2.")
                                                   .arg(holder, li.since.isValid() ? QLocale().toString(li.since, QLocale::ShortFormat) : tr("a while"))
                                           : tr("Read-only: being edited on %1.").arg(holder),
                            {{tr("Ask to Edit"), [act, uuid, res] { act->askToEdit(uuid, res); }}});
                }
            }
        }
        // 0.111.0: the question before the first font of this device goes into the project
        if (m_fonts && m_fonts->question()) {
            const QPointer<ProjectFonts> f = m_fonts;
            makeBar(QStringLiteral("barFonts"), f->questionText(),
                    {{tr("Send"), [f] { if (f) f->setAnswer(ProjectFonts::Answer::Send); }},
                     {tr("Do Not Send"), [f] { if (f) f->setAnswer(ProjectFonts::Answer::DoNotSend); }}});
        }
    }
    questionBars();
    showBars();
}

// 0.111.0: what was changed on two devices: the selected document's question with its answers, else that there are some
void LiveSyncBars::questionBars()
{
    if (!m_questions)
        return;
    const QPointer<ProjectQuestions> all = m_questions;
    const QPointer<QWidget> self(this);
    if (const QStringList told = all->told(); !told.isEmpty())
        makeBar(QStringLiteral("barMet"), told.join(QLatin1Char(' ')), {{tr("OK"), [all] { if (all) all->toldSeen(); }}});
    if (const QList<collab::Conflict> here = all->ofDocument(m_docId); !here.isEmpty()) {
        const collab::Conflict q = here.first();
        const QString id = q.id;
        QString text = all->sentence(q);
        if (here.size() > 1)
            text += QLatin1Char(' ') + tr("(1 of %1 for this document)").arg(here.size());
        QList<std::pair<QString, std::function<void()>>> buttons{{tr("Compare"), [self, all, id] { if (self && all) showQuestionsDialog(self->window(), all, id); }}};
        if (all->whyNot().isEmpty())
            for (const collab::Keep keep : all->answers(q))
                buttons << std::make_pair(all->buttonText(q, keep), std::function<void()>([all, id, keep] {
                    QString why;
                    if (all && !all->answer(id, keep, &why) && all && !why.isEmpty())
                        emit all->note(why, 0);
                }));
        makeBar(QStringLiteral("barQuestion"), text, buttons);
        return;
    }
    QStringList waiting;
    for (const collab::Conflict &q : all->list())
        if (!m_later.contains(q.id))
            waiting << q.id;
    if (waiting.isEmpty())
        return;
    makeBar(QStringLiteral("barQuestions"), tr("Changed on two devices: %n, waiting for your decision.", nullptr, int(all->list().size())),
            {{tr("Decide..."), [self, all] { if (self && all) showQuestionsDialog(self->window(), all); }},
             {tr("Later"), [this, self, waiting] {
                  if (!self)
                      return;
                  m_later.unite(QSet<QString>(waiting.begin(), waiting.end()));
                  refresh();
              }}});
}

} // namespace livesync
} // namespace qb
