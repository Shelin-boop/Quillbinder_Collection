#include "ui/LiveSyncUi.h"
#include "ui/CoOpWindow.h"
#include "ui/JoinLinks.h"

#include <QSignalBlocker>
#include <QTimer>

#include "core/Project.h"
#include "core/collab/KeyAccess.h"
#include "ui/AccessAsk.h"
#include "ui/BinderPanel.h"
#include "ui/EditorPane.h"
#include "ui/Inspector.h"
#include "ui/LiveSyncDialogs.h"
#include "ui/LiveSyncTab.h"
#include "ui/LiveSyncWallet.h"
#include "ui/NetStatusIcons.h"
#include "ui/ProjectFonts.h"
#include "ui/ProjectFontsDialog.h"
#include "ui/ProjectQuestions.h"
#include "ui/QuestionsDialog.h"
#include "ui/PutOnServerDialog.h"
#include "ui/SharedFolder.h"
#include "ui/WindowCare.h"

#include <QAction>
#include <QApplication>
#include <QLocale>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QStyleOption>
#include <QToolButton>

namespace qb {
namespace livesync {

namespace {

QColor stateColor(collab::ShareState s, const QColor &ink)
{
    switch (s) {
    case collab::ShareState::NotShared:
        return ink;
    case collab::ShareState::UpToDate:
        return QColor(40, 150, 70);
    case collab::ShareState::Sending:
        return QColor(40, 120, 210);
    case collab::ShareState::NotConnected:
        return QColor(215, 125, 20);
    case collab::ShareState::Problem:
        return QColor(205, 45, 45);
    }
    return ink;
}

} // namespace

QIcon stateIcon(collab::ShareState state, const QColor &ink, int side)
{
    QIcon icon;
    for (int px : {side, side * 2}) {
        QPixmap pm(px, px);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);
        const qreal u = px / 24.0;
        auto pt = [&](qreal x, qreal y) { return QPointF(x * u, y * u); };
        const QColor c = stateColor(state, ink);
        QPen pen(c, 2.0 * u);
        pen.setCapStyle(Qt::RoundCap);
        pen.setJoinStyle(Qt::RoundJoin);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        switch (state) {
        case collab::ShareState::NotShared: {
            // a dashed circle: nothing is connected
            QPen dashed = pen;
            dashed.setStyle(Qt::DashLine);
            p.setPen(dashed);
            p.drawEllipse(QRectF(pt(3.5, 3.5), pt(20.5, 20.5)));
            break;
        }
        case collab::ShareState::UpToDate:
            p.drawEllipse(QRectF(pt(3, 3), pt(21, 21)));
            p.drawPolyline(QPolygonF({pt(7.5, 12.5), pt(10.8, 16), pt(16.8, 8.5)}));
            break;
        case collab::ShareState::Sending: {
            // two arrows chasing each other
            p.drawArc(QRectF(pt(4, 4), pt(20, 20)), 30 * 16, 120 * 16);
            p.drawArc(QRectF(pt(4, 4), pt(20, 20)), 210 * 16, 120 * 16);
            p.setBrush(c);
            p.drawPolygon(QPolygonF({pt(14.5, 4.2), pt(20.5, 6.5), pt(16.2, 10.8)}));
            p.drawPolygon(QPolygonF({pt(9.5, 19.8), pt(3.5, 17.5), pt(7.8, 13.2)}));
            break;
        }
        case collab::ShareState::NotConnected:
            p.drawEllipse(QRectF(pt(3, 3), pt(21, 21)));
            p.drawLine(pt(6, 18), pt(18, 6));
            break;
        case collab::ShareState::Problem: {
            QPainterPath tri;
            tri.moveTo(pt(12, 3));
            tri.lineTo(pt(21.5, 20));
            tri.lineTo(pt(2.5, 20));
            tri.closeSubpath();
            p.drawPath(tri);
            p.drawLine(pt(12, 9), pt(12, 14));
            p.drawPoint(pt(12, 17));
            break;
        }
        }
        p.end();
        icon.addPixmap(pm);
    }
    return icon;
}

// ---------------------------------------------------------------- the button and the status icons in a footer

namespace {
constexpr int kPlaceGap = 4;

// The button with the state's word: a word that has no room is painted with "..." at its end; text() is always the whole one (the tool tip
// and the name for screen readers have it, too).
class PlaceButton : public QToolButton
{
public:
    explicit PlaceButton(QWidget *parent) : QToolButton(parent) {}
    // what the button needs beside its word: icon, frame, the menu's arrow
    int beside() const { return QToolButton::sizeHint().width() - wordWidth(text()); }
    int wordWidth(const QString &t) const { return fontMetrics().size(Qt::TextShowMnemonic, t).width(); }

    // the word as it is painted in the room it has
    QString shown() const
    {
        const int room = width() - m_beside;
        if (m_beside <= 0 || wordWidth(text()) <= room)
            return text();
        QString t = text();
        while (!t.isEmpty() && (t.endsWith(QLatin1Char('.')) || t.endsWith(QLatin1Char(' ')) || wordWidth(t + QStringLiteral("...")) > room))
            t.chop(1);
        return t + QStringLiteral("...");
    }

protected:
    void initStyleOption(QStyleOptionToolButton *o) const override
    {
        QToolButton::initStyleOption(o);
        if (o && toolButtonStyle() == Qt::ToolButtonTextBesideIcon)
            o->text = shown();
    }

public:
    int m_beside = 0; // set by LiveSyncPlace::measure (sizeHint() asks for the option itself)
};
}

LiveSyncPlace::LiveSyncPlace(QWidget *parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("liveSyncPlace"));
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    m_button = new PlaceButton(this);
    m_button->setObjectName(QStringLiteral("liveSyncButton"));
    m_button->setPopupMode(QToolButton::InstantPopup);
    m_button->setAutoRaise(true);
    if (windowcare::tabletMode())
        m_button->setMinimumSize(48, 48); // a finger's size
    m_icons = new NetStatusIcons(this);
    connect(m_icons, &NetStatusIcons::sizeChanged, this, &LiveSyncPlace::measure);
    measure();
}

int LiveSyncPlace::iconsWidth() const { return m_icons->isHidden() ? 0 : kPlaceGap + m_icons->sizeHint().width(); }

void LiveSyncPlace::measure()
{
    auto *b = static_cast<PlaceButton *>(m_button);
    b->setToolButtonStyle(Qt::ToolButtonIconOnly);
    m_small = b->sizeHint().expandedTo(b->minimumSize());
    b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    b->m_beside = b->beside();
    int longest = b->wordWidth(b->text());
    for (const collab::ShareState s : {collab::ShareState::NotShared, collab::ShareState::UpToDate, collab::ShareState::Sending, collab::ShareState::NotConnected, collab::ShareState::Problem})
        longest = qMax(longest, b->wordWidth(collab::shareStateText(s)));
    const int sent = b->wordWidth(collab::everythingSentText());
    m_full = QSize(b->m_beside + qMax(longest, sent), b->sizeHint().height()).expandedTo(b->minimumSize());
    m_least = qMax(b->m_beside + sent, b->minimumWidth());
    updateGeometry();
    arrange();
}

QString LiveSyncPlace::shownWord() const { return m_button->toolButtonStyle() == Qt::ToolButtonIconOnly ? QString() : static_cast<PlaceButton *>(m_button)->shown(); }

QSize LiveSyncPlace::sizeHint() const
{
    return QSize(m_full.width() + iconsWidth(), qMax(m_full.height(), m_icons->sizeHint().height()));
}

QSize LiveSyncPlace::minimumSizeHint() const { return QSize(m_small.width() + iconsWidth(), sizeHint().height()); }

void LiveSyncPlace::arrange()
{
    const int room = width() - iconsWidth();
    const bool word = room >= m_least;
    const QSize b = word ? QSize(qMin(room, m_full.width()), m_full.height()) : m_small;
    m_button->setToolButtonStyle(word ? Qt::ToolButtonTextBesideIcon : Qt::ToolButtonIconOnly);
    const QSize i = m_icons->sizeHint();
    QRect br(QPoint(0, (height() - b.height()) / 2), b);
    QRect ir(QPoint(b.width() + kPlaceGap, (height() - i.height()) / 2), i);
    if (layoutDirection() == Qt::RightToLeft) {
        br.moveLeft(width() - br.right() - 1);
        ir.moveLeft(width() - ir.right() - 1);
    }
    m_button->setGeometry(br);
    m_icons->setGeometry(ir);
}

void LiveSyncPlace::resizeEvent(QResizeEvent *e)
{
    QWidget::resizeEvent(e);
    arrange();
}

void LiveSyncPlace::changeEvent(QEvent *e)
{
    QWidget::changeEvent(e);
    if (e->type() == QEvent::FontChange || e->type() == QEvent::StyleChange || e->type() == QEvent::LanguageChange)
        measure();
}

LiveSyncUi::LiveSyncUi(QWidget *window) : QObject(window), m_window(window)
{
    installWalletDialogs();
    LiveSyncControl &c = liveSyncControl();

    m_menu = new QMenu(window);
    m_menu->setObjectName(QStringLiteral("liveSyncMenu"));
    m_share = m_menu->addAction(tr("Share This Project..."));
    m_share->setObjectName(QStringLiteral("lsShareProject"));
    m_join = m_menu->addAction(tr("Join a Project..."));
    m_join->setObjectName(QStringLiteral("lsJoinProject"));
    m_invite = m_menu->addAction(tr("Invite over the Internet..."));
    m_invite->setObjectName(QStringLiteral("lsInvite"));
    m_server = m_menu->addAction(tr("Put on the Server..."));
    m_server->setObjectName(QStringLiteral("lsPutOnServer"));
    m_access = m_menu->addAction(tr("Access to Projects..."));
    m_access->setObjectName(QStringLiteral("lsAccess"));
    m_access->setToolTip(tr("A device wants to open an encrypted project, or this one waits to be let in."));
    m_menu->addSeparator();
    m_backup = m_menu->addAction(tr("Request Backup"));
    m_backup->setObjectName(QStringLiteral("lsRequestBackup"));
    m_transfer = m_menu->addAction(tr("Transfer Hosting..."));
    m_transfer->setObjectName(QStringLiteral("lsTransferHosting"));
    m_hosted = m_menu->addAction(tr("Hosted Projects..."));
    m_hosted->setObjectName(QStringLiteral("lsHostedProjects"));
    m_drafts = m_menu->addAction(tr("Recovery Drafts..."));
    m_drafts->setObjectName(QStringLiteral("lsRecoveryDrafts"));
    m_questionList = m_menu->addAction(tr("Changed on Two Devices..."));
    m_questionList->setObjectName(QStringLiteral("lsQuestionList"));
    m_fontList = m_menu->addAction(tr("Fonts of This Project..."));
    m_fontList->setObjectName(QStringLiteral("lsProjectFonts"));
    m_menu->addSeparator();
    // 0.105.0 (item 250, Co-Op): a watcher's view follows the cursor of the one who writes (each device its own choice)
    m_follow = m_menu->addAction(tr("Follow the Writer"));
    m_follow->setObjectName(QStringLiteral("lsCoopFollow"));
    m_follow->setCheckable(true);
    m_follow->setChecked(CoOpWindow::followSetting());
    m_follow->setToolTip(tr("While another device writes in the document you look at, your view goes with its cursor."));
    connect(m_follow, &QAction::toggled, this, [](bool on) { CoOpWindow::setFollowSetting(on); });
    m_menu->addSeparator();
    m_stop = m_menu->addAction(tr("Stop Sharing"));
    m_stop->setObjectName(QStringLiteral("lsStopSharing"));

    connect(m_share, &QAction::triggered, this, [this] { share(); });
    // (0.103.0, item 212: what the writer does with Live Sync starts it, if it has not started in this session yet)
    connect(m_join, &QAction::triggered, this, [this] {
        if (!readyForUse(m_window))
            return;
        JoinDialog *d = showJoinDialog(m_window);
        connect(d, &JoinDialog::openProject, this, &LiveSyncUi::openProjectRequested, Qt::UniqueConnection);
    });
    connect(m_invite, &QAction::triggered, this, [this] {
        if (readyForUse(m_window))
            showInviteDialog(m_window, projectUuid());
    });
    connect(m_server, &QAction::triggered, this, [this] { // 0.111.0
        if (m_project && readyForUse(m_window))
            showPutOnServerDialog(m_window, m_project->folderPath(), m_project->title());
    });
    connect(m_access, &QAction::triggered, this, [this] { showAccess(); });
    connect(m_backup, &QAction::triggered, this, [this] { liveSyncControl().actions()->requestBackup(projectUuid()); });
    connect(m_transfer, &QAction::triggered, this, [this] { transferHostingFlow(m_window, projectUuid()); });
    connect(m_hosted, &QAction::triggered, this, [this] {
        if (readyForUse(m_window))
            showHostedProjectsDialog(m_window, projectUuid());
    });
    connect(m_drafts, &QAction::triggered, this, [this] {
        if (readyForUse(m_window))
            showDraftsDialog(m_window, projectUuid());
    });
    connect(m_questionList, &QAction::triggered, this, [this] { showQuestionsDialog(m_window, m_questions); });
    connect(m_fontList, &QAction::triggered, this, [this] { showProjectFontsDialog(m_window, m_fonts); });
    connect(m_stop, &QAction::triggered, this, [this] { stopSharingFlow(m_window, projectUuid()); });
    connect(m_menu, &QMenu::aboutToShow, this, [this] { refreshMenu(); });

    m_place = new LiveSyncPlace(window);
    m_place->hide(); // (until attachFooter)
    m_place->button()->setMenu(m_menu);
    m_tab = new LiveSyncTab;
    m_bars = new LiveSyncBars;
    m_tab->setContext(QString(), QString(), [this](const QString &id) { return documentTitle(id); });

    connect(c.model(), &collab::StatusModel::projectsChanged, this, &LiveSyncUi::refresh);
    connect(c.model(), &collab::StatusModel::projectChanged, this, &LiveSyncUi::refresh);
    connect(c.model(), &collab::StatusModel::locksChanged, this, &LiveSyncUi::refresh);
    connect(&c, &LiveSyncControl::enabledChanged, this, &LiveSyncUi::refresh);
    connect(&c, &LiveSyncControl::draftsChanged, this, &LiveSyncUi::refresh);
    connect(&c, &LiveSyncControl::pairingCode, this, [this](const QString &name, const QString &code) {
        showPairingDialog(m_window)->showCode(name, code);
    });
    // 1.0 (card N4): an invitation's link that was opened (a second start, the system's link handler, Android): the Join window
    // with it filled in (the first window that is there takes it)
    auto takeLink = [this] {
        if (!m_window->isVisible())
            return;
        const QString code = takePendingJoinCode();
        if (code.isEmpty())
            return;
        readyForUse(m_window); // (the Join window says that Live Sync is off, if it is)
        JoinDialog *d = showJoinDialog(m_window);
        connect(d, &JoinDialog::openProject, this, &LiveSyncUi::openProjectRequested, Qt::UniqueConnection);
        d->setCode(code);
        m_window->raise();
        m_window->activateWindow();
    };
    connect(&joinlink::Notifier::instance(), &joinlink::Notifier::linkOpened, this, takeLink);
    QTimer::singleShot(0, this, takeLink); // (a link the program was started with)
    // 1.0 (card N4): a device with a join code asks to join while no invitation window is open (it was closed by the writer
    // after the code went out): the window opens to ask
    connect(&c, &LiveSyncControl::joinAsked, this, [this](const QString &uuid, const QString &name, const QString &title) {
        showInviteDialog(m_window, uuid, false)->askJoin(name, title);
    });
    // 0.103.0 (item 214): a paired device asks to join a project
    connect(&c, &LiveSyncControl::accessAsked, this, [this](const QString &device, const QString &name, const QString &uuid) {
        showAccessAsk(m_window, device, name, uuid);
    });
    // 0.112.0: a server asks this device to open the locks of its encrypted projects (also one that asked before there was a window).
    // (Android) Only while the app is in front: Live Sync goes on for a moment after Android has put the app away, and nobody sees a window
    // that opens then. The question stands until it is answered or over, so it comes when the app is in front again; one that was open
    // already stays as it is, also with its passphrase half typed.
    const auto standing = [this] {
        if (QGuiApplication::applicationState() != Qt::ApplicationActive)
            return;
        for (const LiveSyncControl::VaultQuestion &q : liveSyncControl().vaultQuestions())
            if (!isVaultAskOpen(q))
                showVaultAsk(m_window, q);
    };
    connect(&c, &LiveSyncControl::vaultAsked, this, [this](const LiveSyncControl::VaultQuestion &q) {
        if (QGuiApplication::applicationState() == Qt::ApplicationActive)
            showVaultAsk(m_window, q);
    });
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, standing, Qt::QueuedConnection);
    QTimer::singleShot(0, this, standing);
    watchAccess();
    connect(&c, &LiveSyncControl::foundUnknownHostRefused, this, [this](const QString &title) {
        auto *box = new QMessageBox(QMessageBox::Warning, tr("Live Sync"),
                                    tr("An unknown device tried to take over hosting of \"%1\". It was refused.").arg(title), QMessageBox::Ok,
                                    m_window);
        box->setAttribute(Qt::WA_DeleteOnClose);
        box->setModal(false);
        box->show();
    });
    connect(&c, &LiveSyncControl::folderTouched, this, &LiveSyncUi::lookAtFolder, Qt::QueuedConnection); // 0.114.0
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, [this] {
        if (m_folderWaits)
            lookAtFolder();
    }, Qt::QueuedConnection);
    refresh();
}

LiveSyncUi::~LiveSyncUi()
{
    // the tab and the bars belong to the inspector and the window once installed; else to nobody
    if (m_tab && !m_tab->parent())
        delete m_tab;
    if (m_bars && !m_bars->parent())
        delete m_bars;
}

QToolButton *LiveSyncUi::button() const { return m_place ? m_place->button() : nullptr; }
NetStatusIcons *LiveSyncUi::netIcons() const { return m_place ? m_place->icons() : nullptr; }

void LiveSyncUi::attachFooter(BinderPanel *binder, EditorPane *pane)
{
    m_footerBinder = binder;
    m_footerPane = pane;
    if (binder)
        binder->installEventFilter(this);
    updatePlace();
    refreshButton();
}

bool LiveSyncUi::eventFilter(QObject *o, QEvent *e)
{
    // (later: the binder is on its way in or out, and the small interface moves it between two places)
    if (o == m_footerBinder && (e->type() == QEvent::Show || e->type() == QEvent::Hide || e->type() == QEvent::ParentChange))
        QTimer::singleShot(0, this, &LiveSyncUi::updatePlace);
    return QObject::eventFilter(o, e);
}

void LiveSyncUi::updatePlace()
{
    if (!m_place || !m_footerBinder)
        return;
    const bool inBinder = m_footerBinder->isVisibleTo(m_window) || !m_footerPane;
    if (inBinder) {
        m_footerBinder->setFooterWidget(m_place);
        if (m_footerPane)
            m_footerPane->setFooterLeft(nullptr);
    } else {
        m_footerPane->setFooterLeft(m_place);
    }
    m_place->setVisible(active());
}

void LiveSyncUi::installInspectorTab(Inspector *inspector)
{
    m_inspector = inspector;
    inspector->addExtraTab(QStringLiteral("livesync"), m_tab, stateIcon(collab::ShareState::UpToDate, inspector->palette().color(QPalette::WindowText), 20),
                           tr("Live Sync"));
    refresh();
}

void LiveSyncUi::attachBinder(BinderPanel *binder)
{
    m_binder = binder;
    refreshMarks();
}

QWidget *LiveSyncUi::bars() const { return m_bars.data(); }
LiveSyncTab *LiveSyncUi::tab() const { return m_tab.data(); }
LiveSyncBars *LiveSyncUi::barsWidget() const { return m_bars.data(); }

void LiveSyncUi::setProject(Project *project)
{
    m_project = project;
    m_docId.clear();
    refresh();
    if (project)
        QTimer::singleShot(0, this, &LiveSyncUi::lookAtFolder);
}

// 0.114.0: the folder of the shared project lies in a sync program's, or such a program changed something in it
void LiveSyncUi::lookAtFolder()
{
    // (Android) a window that opens while another app is in front is seen by nobody: it comes when this app is there again
    if (QGuiApplication::applicationState() != Qt::ApplicationActive) {
        m_folderWaits = true;
        return;
    }
    m_folderWaits = false;
    if (const QString uuid = projectUuid(); !uuid.isEmpty())
        tellSyncedFolder(m_window, m_project->folderPath(), m_project->title(), uuid, liveSyncControl().takeFolderNote(uuid));
}

void LiveSyncUi::setSelectedDocument(const QString &docId)
{
    m_docId = docId;
    refresh();
}

QString LiveSyncUi::documentTitle(const QString &docId) const
{
    if (!m_project)
        return QString();
    const BinderItem *it = m_project->item(docId);
    return it ? it->title : QString();
}

bool LiveSyncUi::active() const { return liveSyncControl().enabled(); }

QString LiveSyncUi::projectUuid() const
{
    if (!m_project)
        return QString();
    return liveSyncControl().model()->projectOfFolder(m_project->folderPath()).uuid;
}

void LiveSyncUi::refresh()
{
    const QString uuid = projectUuid();
    const TitleResolver titles = [this](const QString &id) { return documentTitle(id); };
    m_tab->setContext(uuid, m_docId, titles);
    m_bars->setContext(uuid, m_docId, titles);
    refreshButton();
    refreshMenu();
    refreshMarks();
    if (m_inspector)
        m_inspector->setExtraTabVisible(QStringLiteral("livesync"), active());
}

void LiveSyncUi::refreshButton()
{
    if (!m_place || !m_footerBinder)
        return;
    m_place->setVisible(active()); // (with Live Sync off nothing of it shows)
    QToolButton *m_button = m_place->button();
    LiveSyncControl &c = liveSyncControl();
    const collab::ProjectStatus p = c.model()->project(projectUuid());
    const collab::ShareState state = p.valid ? collab::shownState(p) : c.model()->overallState();
    const QString text = p.valid ? collab::projectStateText(p) : collab::shareStateText(state);
    m_button->setText(text);
    m_button->setIcon(stateIcon(state, m_button->palette().color(QPalette::ButtonText)));
    m_button->setAccessibleName(tr("Live Sync, %1").arg(text));
    QString tip = tr("Live Sync: %1").arg(text);
    if (p.valid) {
        if (!p.thisDeviceHosts() && !p.hostName.isEmpty())
            tip += QLatin1Char('\n') + tr("Host: %1").arg(p.hostName);
        if (p.pendingChanges > 0)
            tip += QLatin1Char('\n') + tr("%n change(s) waiting to be sent", nullptr, p.pendingChanges);
        if (p.state == collab::ShareState::UpToDate && p.everythingSent) // (0.111.0)
            tip += QLatin1Char('\n') + tr("What you wrote on this device is on another device, too: you can switch it off or take it with you.");
        if (p.state == collab::ShareState::NotConnected)
            tip += QLatin1Char('\n') + offlineText(p);
        else if (const QString last = lastActiveText(p); !last.isEmpty())
            tip += QLatin1Char('\n') + last;
        if (!p.problemText.isEmpty())
            tip += QLatin1Char('\n') + problemSentence(p.problemText);
        tip += QLatin1Char('\n') + backupText(p.backup);
    } else if (c.waiting()) {
        tip += QLatin1Char('\n') + tr("It starts when you open a shared project or use it.");
    }
    m_button->setToolTip(tip);
    m_place->measure();
}

void LiveSyncUi::setFonts(ProjectFonts *fonts)
{
    m_fonts = fonts;
    if (m_tab)
        m_tab->setFonts(fonts);
    if (m_bars)
        m_bars->setFonts(fonts);
}

void LiveSyncUi::setQuestions(ProjectQuestions *questions)
{
    if (m_questions)
        disconnect(m_questions, nullptr, this, nullptr);
    m_questions = questions;
    if (m_tab)
        m_tab->setQuestions(questions);
    if (m_bars)
        m_bars->setQuestions(questions);
    if (questions)
        connect(questions, &ProjectQuestions::changed, this, &LiveSyncUi::refreshQuestionMarks);
    refreshQuestionMarks();
}

void LiveSyncUi::refreshQuestionMarks()
{
    if (!m_binder)
        return;
    QHash<QString, QString> tips;
    if (m_questions)
        for (const collab::Conflict &q : m_questions->list())
            if (!q.doc.isEmpty() && !tips.contains(q.doc))
                tips.insert(q.doc, tr("Changed on two devices (%1). Select it to choose which version stays.").arg(m_questions->whatText(q)));
    m_binder->setQuestionMarks(tips);
}

void LiveSyncUi::watchAccess()
{
    // (Android) a window that opens while another app is in front is seen by nobody: a question waits until this app is there again
    const auto inFront = [this] { return m_window->isVisible() && QGuiApplication::applicationState() == Qt::ApplicationActive; };
    LiveSyncControl &c = liveSyncControl();
    collab::KeyAccess *k = c.keys();
    if (!k)
        return;
    connect(k, &collab::KeyAccess::asked, this, [this, inFront](const QString &uuid, const QString &device) {
        if (!inFront())
            return;
        m_askSeen.insert(uuid + QLatin1Char('|') + device);
        showAccessQuestion(m_window, uuid, device);
    });
    connect(k, &collab::KeyAccess::asksChanged, this, [this, k] {
        refreshMenu();
        QSet<QString> now;
        for (const collab::KeyAccess::Ask &a : k->asks())
            now.insert(a.uuid + QLatin1Char('|') + a.device);
        m_askSeen.intersect(now);
    });
    connect(&c, &LiveSyncControl::joinFinished, this, [](const QString &uuid, bool ok, const QString &folder) {
        if (ok)
            accessWaitOver(uuid, folder);
    });
    // a device that waits: its window comes up by itself once for each thing that it says (Android: what came while another app was in front
    // is said at the return)
    const auto newWaits = [this, inFront] {
        const collab::KeyAccess *now = liveSyncControl().keys();
        if (!now || !inFront())
            return;
        for (const collab::KeyAccess::Wait &w : now->waits())
            if (m_waitSeen.value(w.uuid, -1) != int(w.state)) {
                m_waitSeen.insert(w.uuid, int(w.state));
                showWait(w.uuid);
            }
    };
    connect(k, &collab::KeyAccess::waitChanged, this, [this, k, newWaits](const QString &uuid) {
        refreshMenu();
        newWaits();
        if (!k->waitsFor(uuid))
            m_waitSeen.remove(uuid);
    });
    connect(k, &collab::KeyAccess::codeReady, this, [this, k, inFront](const QString &uuid, const QString &device) {
        for (const collab::KeyAccess::Code &x : k->codes())
            if (x.uuid == uuid && x.device == device && inFront()) {
                if (x.asked)
                    showAccessQuestion(m_window, uuid, device);
                else
                    showWait(uuid);
            }
    });
    // (questions from before there was a window, and, on Android, from the time in which another app was in front)
    const auto standing = [this, inFront, newWaits] {
        collab::KeyAccess *now = liveSyncControl().keys();
        if (!now || !inFront())
            return;
        // (once: a question that was answered with Later does not come up at every return, it is in the menu)
        for (const collab::KeyAccess::Ask &a : now->asks())
            if (const QString key = a.uuid + QLatin1Char('|') + a.device; !m_askSeen.contains(key)) {
                m_askSeen.insert(key);
                showAccessQuestion(m_window, a.uuid, a.device);
            }
        newWaits();
        for (const collab::KeyAccess::Code &x : now->codes()) // (six digits that the other device has shown meanwhile)
            if (!x.asked)
                showWait(x.uuid);
    };
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, standing, Qt::QueuedConnection);
    QTimer::singleShot(0, this, standing);
}

void LiveSyncUi::showWait(const QString &uuid)
{
    if (accessui::WaitDialog *d = showAccessWait(m_window, uuid))
        connect(d, &accessui::WaitDialog::openProject, this, &LiveSyncUi::openProjectRequested, Qt::UniqueConnection);
}

void LiveSyncUi::showAccess()
{
    collab::KeyAccess *k = liveSyncControl().keys();
    if (!k)
        return;
    for (const collab::KeyAccess::Wait &w : k->waits())
        showWait(w.uuid);
    for (const collab::KeyAccess::Ask &a : k->asks())
        showAccessQuestion(m_window, a.uuid, a.device);
}

void LiveSyncUi::refreshMenu()
{
    LiveSyncControl &c = liveSyncControl();
    const bool on = active();
    const QString uuid = projectUuid();
    const collab::ProjectStatus p = c.model()->project(uuid);
    const bool shared = p.valid;
    int hosted = 0, drafts = 0;
    for (const collab::ProjectStatus &x : c.model()->projects()) {
        if (x.thisDeviceHosts())
            ++hosted;
        drafts += x.draftCount;
    }
    bool canTransfer = false;
    if (on && shared && p.thisDeviceHosts())
        for (const AccessEntry &e : c.access(uuid))
            if (e.role == AccessEntry::Editor && e.mayHost && e.online)
                canTransfer = true;
    // (what the window has of a project in Scrivener's format is a copy of the program's own: Live Sync cannot share it)
    const bool own = m_project && m_project->scrivenerPath.isEmpty();
    m_share->setEnabled(on && own && !shared);
    m_join->setEnabled(on);
    // (1.0, card N4) only on the host, with sync over the internet on
    m_invite->setEnabled(on && shared && p.thisDeviceHosts() && c.wanEnabled());
    // 0.111.0: with a paired server, on the device that hosts the project (or will, when it is not shared yet)
    m_server->setEnabled(on && own && (!shared || p.thisDeviceHosts()) && !c.servers().isEmpty());
    collab::KeyAccess *keys = c.keys(); // 0.113.0
    const bool questions = on && keys && (!keys->asks().isEmpty() || !keys->waits().isEmpty());
    m_access->setVisible(questions);
    m_access->setEnabled(questions); // (in this order: an action that is hidden cannot be enabled)
    m_backup->setEnabled(on && shared);
    m_transfer->setEnabled(canTransfer);
    m_hosted->setEnabled(on && (hosted > 0 || c.waiting()));
    m_drafts->setEnabled(on && (drafts > 0 || c.waiting()));
    m_questionList->setEnabled(m_questions && !m_questions->list().isEmpty()); // 0.111.0
    m_fontList->setEnabled(m_fonts);
    m_stop->setEnabled(on && shared);
    m_follow->setEnabled(on && shared); // (it acts only on a shared project's documents)
    if (m_follow->isChecked() != CoOpWindow::followSetting()) {
        const QSignalBlocker quiet(m_follow);
        m_follow->setChecked(CoOpWindow::followSetting()); // (another window may have changed it)
    }
    m_stop->setText(shared && !p.thisDeviceHosts() ? tr("Leave") : tr("Stop Sharing"));
}

void LiveSyncUi::refreshMarks()
{
    if (!m_binder)
        return;
    QHash<QString, QString> tips;
    QHash<QString, int> kinds;
    LiveSyncControl &c = liveSyncControl();
    const collab::ProjectStatus p = c.model()->project(projectUuid());
    if (active() && p.valid) {
        for (const collab::ParticipantStatus &x : p.participants)
            for (const QString &r : x.editing) {
                if (!r.startsWith(QLatin1String("doc:")))
                    continue;
                const QString id = r.mid(4);
                if (x.thisDevice) {
                    tips.insert(id, tr("You are editing this document"));
                    kinds.insert(id, 1);
                } else if (!x.online) {
                    tips.insert(id, x.lastSeen.isValid() ? tr("Not reachable since %1").arg(QLocale().toString(x.lastSeen, QLocale::ShortFormat))
                                                          : tr("Not reachable"));
                    kinds.insert(id, 2);
                } else {
                    tips.insert(id, tr("Being edited on %1").arg(x.name));
                }
            }
    } else {
        // nothing of Live Sync to show: leave the marks of the sync-program lock (the main window) alone, unless ours are there
        m_binder->setLockKinds({});
        if (m_marked)
            m_binder->setLockMarks({});
        m_marked = false;
        return;
    }
    m_marked = true;
    m_binder->setLockMarks(tips);
    m_binder->setLockKinds(kinds);
}

void LiveSyncUi::share()
{
    if (!m_project || !readyForUse(m_window) || !syncedFolderFlow(m_window, m_project->folderPath()) || !m_project || !earlierSharingFlow(m_window, m_project->folderPath()) || !m_project)
        return;
    QString error;
    if (!liveSyncControl().shareProject(m_project->folderPath(), &error)) {
        auto *box = new QMessageBox(QMessageBox::Warning, tr("Share This Project"),
                                    tr("This project cannot be shared: %1").arg(error.isEmpty() ? tr("Live Sync is not running.") : error),
                                    QMessageBox::Ok, m_window);
        box->setAttribute(Qt::WA_DeleteOnClose);
        box->setModal(false);
        box->show();
        return;
    }
    // (0.102.0) a paired device may join only when it was given access: the window for it comes by itself
    const QString folder = m_project->folderPath();
    QTimer::singleShot(0, this, [this, folder] {
        const QString uuid = liveSyncControl().model()->projectOfFolder(folder).uuid;
        if (!uuid.isEmpty() && !liveSyncControl().access(uuid).isEmpty())
            showHostedProjectsDialog(m_window, uuid);
    });
}

} // namespace livesync
} // namespace qb
