// The system test's driver inside a real program (0.99.0, the family S-F, Live Sync between real programs). Linux only.
//
// Loaded with LD_PRELOAD into `quillbinder` when QB_CS_DRIVER is set, it serves the local socket "qbdrv-<pid>" and does with
// the real program's window what the in-process cases do with theirs: it clicks a button or triggers a menu command found
// by its object name (the menus it belongs to are refreshed first, as when they open), answers a question box or an input
// dialog, picks an entry of a list, reads the texts a window shows (labels, buttons, the bars, the window titles), the
// binder's rows with the tips a writer sees on them, and the editor's text, types keys into the editor (key events, as the
// harness types into its own windows), and saves a picture of a window. It uses Qt only: the program's own classes cannot
// be reached from a library, so it sees what a writer sees. Not in a `--live-sync-service` process, unless QB_CS_DRIVER_SERVICE_NAME
// names its socket (rc8, S-F15: the PIN window such a service shows). (rc8) It also runs in a released AppImage's program (S-F15): its
// Qt is the same 6.12.1 build as the test machine's.
//
// One JSON object per line each way: {"op": ..., ...} -> {"ok": true|false, ...}. Clicks and menu commands are carried out
// after the answer has been sent (a modal window they open runs its own event loop, in which the driver goes on serving).
#include "core/collab/ServiceClient.h"
#include "ui/CoOpWindow.h"
#include "ui/LiveSyncControl.h"

#include <QAbstractButton>
#include <QAbstractItemModel>
#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QGroupBox>
#include <QHelpEvent>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocalServer>
#include <QLocalSocket>
#include <QMainWindow>
#include <QMenuBar>
#include <QToolBar>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QFontInfo>
#include <QHash>
#include <QImage>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPointer>
#include <QScrollBar>
#include <QAbstractScrollArea>
#include <QTest>
#include <QTextEdit>
#include <QTime>
#include <QThread>
#include <QTimer>
#include <QToolButton>
#include <QToolTip>
#include <QTreeView>
#include <QTreeWidget>
#include <QJniEnvironment>
#include <QJniObject>
#include <QTcpSocket>
#include <QtCore/qcoreapplication_platform.h>
#include <algorithm>

namespace {

constexpr const char *kTestInput = "io/github/shelin_boop/quillbinder/TestInput";   // (Android 0.109.0)

QString cls(const QObject *o) { return QString::fromLatin1(o->metaObject()->className()); }

bool inside(const QWidget *w, const char *className)
{
    for (const QWidget *p = w; p; p = p->parentWidget())
        if (p->inherits(className))
            return true;
    return false;
}

QList<QWidget *> tops()
{
    QList<QWidget *> l;
    for (QWidget *t : QApplication::topLevelWidgets())
        if (t->isVisible())
            l << t;
    return l;
}

// the visible top-level window named by objectName, class or title ("" = every one)
QList<QWidget *> within(const QString &w)
{
    QList<QWidget *> l;
    for (QWidget *t : tops())
        if (w.isEmpty() || t->objectName() == w || cls(t) == w || t->windowTitle() == w)
            l << t;
    return l;
}

// (Android 0.109.1) what the windows' Live Sync clients were told, newest last (60 lines): commits of this device and the others,
// refused requests, recovery drafts kept, locks. S-F08's draft went missing on the second tablet in the runs of 2026-12-21 (a
// request of that device left its outbox without a draft after a takeover): this says what the host answered and when
QStringList &liveLog()
{
    static QStringList log;
    return log;
}

void liveNote(const QString &line)
{
    QStringList &log = liveLog();
    log << QTime::currentTime().toString(QStringLiteral("HH:mm:ss.zzz")) + QLatin1Char(' ') + line;
    while (log.size() > 60)
        log.removeFirst();
}

// (each client once, as soon as an answer finds it: a window's client comes with its shared project)
void watchLiveClients()
{
    using qb::collab::ServiceClient;
    for (QWidget *t : QApplication::topLevelWidgets())
        for (ServiceClient *c : t->findChildren<ServiceClient *>()) {
            if (c->property("qbDriverWatched").toBool())
                continue;
            c->setProperty("qbDriverWatched", true);
            liveNote(QStringLiteral("watching the client of %1").arg(QFileInfo(c->folder()).fileName()));
            QObject::connect(c, &ServiceClient::eventApplied, c,
                             [](qint64 seq, const QString &opId, const QString &actor, bool own, const QJsonArray &, const QStringList &paths) {
                                 liveNote(QStringLiteral("%1 seq %2 op %3: %4").arg(own ? QStringLiteral("own commit") : QStringLiteral("commit of ") + actor.left(8))
                                              .arg(seq).arg(opId.left(8), paths.join(QLatin1Char(','))));
                             });
            QObject::connect(c, &ServiceClient::committed, c, [](const QString &opId, qint64 seq) {
                liveNote(QStringLiteral("answer ok: op %1, seq %2").arg(opId.left(8)).arg(seq));
            });
            QObject::connect(c, &ServiceClient::rejected, c, [](const QString &opId, const QJsonArray &rejects) {
                liveNote(QStringLiteral("refused: op %1 %2").arg(opId.left(8), QString::fromUtf8(QJsonDocument(rejects).toJson(QJsonDocument::Compact)).left(200)));
            });
            QObject::connect(c, &ServiceClient::draftKept, c, [](const QString &opId, const QString &reason) {
                liveNote(QStringLiteral("draft kept: op %1 (%2)").arg(opId.left(8), reason));
            });
            QObject::connect(c, &ServiceClient::problem, c, [](const QString &opId, const QString &code) {
                liveNote(QStringLiteral("problem: op %1 %2").arg(opId.left(8), code));
            });
            QObject::connect(c, &ServiceClient::lockGranted, c, [](const QString &r) { liveNote(QStringLiteral("lock granted: ") + r); });
            QObject::connect(c, &ServiceClient::lockRevoked, c, [](const QString &r, const QString &reason) {
                liveNote(QStringLiteral("lock revoked: %1 (%2)").arg(r, reason));
            });
            QObject::connect(c, &ServiceClient::replicaReplaced, c, [] { liveNote(QStringLiteral("the copy was made again from the host")); });
            QObject::connect(c, &ServiceClient::lockDenied, c, [](const QString &r, const QString &holder, const QString &reason) {
                liveNote(QStringLiteral("lock denied: %1 (%2 %3)").arg(r, holder, reason));
            });
            QObject::connect(c, &ServiceClient::editAsked, c, [](const QString &r, const QString &asker, qint64 waitMs) {
                liveNote(QStringLiteral("%1 asks to edit %2 (wait %3 ms)").arg(asker, r).arg(waitMs));
            });
            QObject::connect(c, &ServiceClient::editStatus, c, [](const QString &r, bool declined, qint64 waitMs, bool mayForce, const QString &holder) {
                liveNote(QStringLiteral("asked %1 for %2: declined %3, wait %4 ms, may take over %5").arg(holder, r).arg(declined).arg(waitMs).arg(mayForce));
            });
            QObject::connect(c, &ServiceClient::stateChanged, c, [c] {
                liveNote(QStringLiteral("state %1, pending %2, drafts %3").arg(c->stateCode()).arg(c->pendingCount()).arg(c->draftCount()));
            });
        }
}

QMainWindow *mainWindow()
{
    QMainWindow *best = nullptr;
    for (QWidget *t : tops())
        if (auto *m = qobject_cast<QMainWindow *>(t))
            if (!best || m->width() * m->height() > best->width() * best->height())
                best = m;
    return best;
}

template <typename T>
QList<T *> visibleOf(const QString &in)
{
    QList<T *> l;
    for (QWidget *t : within(in)) {
        if (auto *self = qobject_cast<T *>(t))
            l << self;
        for (T *c : t->findChildren<T *>())
            if (c->isVisible())
                l << c;
    }
    return l;
}

// a name ends with '*': every object whose name starts with the rest
bool nameMatches(const QString &have, const QString &want)
{
    return want.endsWith(QLatin1Char('*')) ? have.startsWith(want.chopped(1)) : have == want;
}

QString plain(QString s) { return s.remove(QLatin1Char('&')); }

QAction *actionNamed(const QString &name)
{
    QAction *found = nullptr;
    for (QWidget *t : QApplication::topLevelWidgets()) {
        QList<QAction *> l = t->findChildren<QAction *>();
        l += t->actions();
        for (QAction *a : l)
            if (a->objectName() == name) {
                // the action of the menu bar (or a menu) is the one the writer chooses
                for (QObject *o : a->associatedObjects())
                    if (qobject_cast<QMenu *>(o))
                        return a;
                if (!found)
                    found = a;
            }
    }
    return found;
}

// the main editor: a visible text editor of the program inside an editor pane, not in the inspector (notes)
QTextEdit *mainEditor()
{
    QTextEdit *best = nullptr;
    QMainWindow *mw = mainWindow();
    if (!mw)
        return nullptr;
    for (QTextEdit *e : mw->findChildren<QTextEdit *>()) {
        if (!e->isVisible() || cls(e) != QLatin1String("qb::TextEditor") || !inside(e, "qb::EditorPane") || inside(e, "qb::Inspector"))
            continue;
        if (e->hasFocus())
            return e;
        if (!best || e->width() * e->height() > best->width() * best->height())
            best = e;
    }
    return best;
}

QTreeView *binderTree()
{
    QMainWindow *mw = mainWindow();
    if (!mw)
        return nullptr;
    for (QTreeView *v : mw->findChildren<QTreeView *>())
        if (v->isVisible() && cls(v) == QLatin1String("qb::BinderTree"))
            return v;
    return nullptr;
}

// (Android 0.109.0) why no binder was found: the windows, the binder trees with the first hidden one above them (Laptop's binder on
// the second tablet answered nothing, while its editor answered: the full run of 2026-12-20 on 7d91b94)
QString binderWhy()
{
    QStringList l;
    for (QWidget *t : tops())
        l << QStringLiteral("%1 %2x%3%4").arg(cls(t)).arg(t->width()).arg(t->height()).arg(t->isVisible() ? QString() : QStringLiteral(" hidden"));
    QMainWindow *mw = mainWindow();
    if (mw)
        for (QTreeView *v : mw->findChildren<QTreeView *>()) {
            if (cls(v) != QLatin1String("qb::BinderTree"))
                continue;
            QString above;
            for (QWidget *p = v; p && p != mw; p = p->parentWidget())
                if (p->isHidden()) {
                    above = cls(p) + (p->objectName().isEmpty() ? QString() : QLatin1Char(' ') + p->objectName());
                    break;
                }
            l << QStringLiteral("binder %1x%2%3").arg(v->width()).arg(v->height())
                     .arg(v->isVisible() ? QStringLiteral(" shown") : QStringLiteral(" hidden by ") + (above.isEmpty() ? QStringLiteral("?") : above));
        }
    return l.join(QStringLiteral("; "));
}

void rowsOf(QAbstractItemModel *m, const QModelIndex &parent, int depth, QList<QPair<QModelIndex, int>> *out)
{
    for (int r = 0; r < m->rowCount(parent); ++r) {
        const QModelIndex i = m->index(r, 0, parent);
        *out << qMakePair(i, depth);
        rowsOf(m, i, depth + 1, out);
    }
}

QModelIndex binderRow(QTreeView *v, const QString &title)
{
    QList<QPair<QModelIndex, int>> rows;
    rowsOf(v->model(), QModelIndex(), 0, &rows);
    for (const auto &r : rows)
        if (r.first.data(Qt::DisplayRole).toString() == title)
            return r.first;
    return QModelIndex();
}

// the tips a writer sees when the pointer rests on a row: every distinct text along the row (the lock mark has its own)
QStringList tipsOf(QTreeView *v, const QModelIndex &i)
{
    QStringList tips;
    v->scrollTo(i);
    const QRect r = v->visualRect(i);
    if (!r.isValid())
        return tips;
    QWidget *vp = v->viewport();
    for (int x = vp->width() - 2; x > 2; x -= 3) {
        const QPoint p(x, r.center().y());
        QHelpEvent he(QEvent::ToolTip, p, vp->mapToGlobal(p));
        QApplication::sendEvent(vp, &he);
        const QString t = QToolTip::text();
        if (!t.isEmpty() && !tips.contains(t))
            tips << t;
        if (x < vp->width() - 120)
            break; // the marks sit at the row's right end
    }
    QToolTip::hideText();
    return tips;
}

QJsonObject widgetInfo(QWidget *w)
{
    QJsonObject o{{"name", w->objectName()}, {"class", cls(w)}, {"enabled", w->isEnabled()}};
    if (auto *l = qobject_cast<QLabel *>(w))
        o["text"] = l->text();
    else if (auto *b = qobject_cast<QAbstractButton *>(w)) {
        o["text"] = plain(b->text());
        if (b->isCheckable())
            o["checked"] = b->isChecked();
    } else if (auto *e = qobject_cast<QLineEdit *>(w))
        o["text"] = e->text();
    else if (auto *g = qobject_cast<QGroupBox *>(w))
        o["text"] = g->title();
    else if (auto *c = qobject_cast<QComboBox *>(w))
        o["text"] = c->currentText();
    if (!w->toolTip().isEmpty())
        o["tip"] = w->toolTip();
    // rc8 (item 277): where it stands in its window, and the window, for a pointer from outside (KWin's virtual session)
    const QPoint at = w->mapTo(w->window(), QPoint());
    o["x"] = at.x();
    o["y"] = at.y();
    o["w"] = w->width();
    o["h"] = w->height();
    o["visible"] = w->isVisible();
    o["win"] = w->window()->objectName().isEmpty() ? cls(w->window()) : w->window()->objectName();
    return o;
}

// rc8 (item 277): the last mouse event a window of the program had, in that window's coordinates (a pointer moved from outside
// through the compositor: where it arrived)
struct LastMouse {
    QPointF at;
    QString win, type;
    int count = 0;
};
LastMouse &lastMouse()
{
    static LastMouse m;
    return m;
}
class MouseWatch : public QObject
{
public:
    using QObject::QObject;
    bool eventFilter(QObject *o, QEvent *e) override
    {
        const QEvent::Type t = e->type();
        if ((t == QEvent::MouseMove || t == QEvent::MouseButtonPress || t == QEvent::MouseButtonRelease) && o->isWidgetType()) {
            auto *w = static_cast<QWidget *>(o);
            auto *me = static_cast<QMouseEvent *>(e);
            LastMouse &m = lastMouse();
            m.at = me->scenePosition();
            m.win = w->window()->objectName().isEmpty() ? cls(w->window()) : w->window()->objectName();
            m.type = t == QEvent::MouseMove ? QStringLiteral("move") : t == QEvent::MouseButtonPress ? QStringLiteral("press") : QStringLiteral("release");
            ++m.count;
        }
        return false;
    }
};

class Driver : public QObject
{
public:
    explicit Driver(QObject *parent) : QObject(parent)
    {
        m_server = new QLocalServer(this);
        // (rc8, S-F15: a program started through an AppImage's runtime has another process id than the one the case started; the
        // case then names the socket itself)
        // (a Live Sync service process, where the case asks for it: the window the service shows itself, its PIN window)
        const bool service = QCoreApplication::arguments().contains(QStringLiteral("--live-sync-service"));
        const QString fixed = qEnvironmentVariable(service ? "QB_CS_DRIVER_SERVICE_NAME" : "QB_CS_DRIVER_NAME");
        const QString name = fixed.isEmpty() ? QStringLiteral("qbdrv-%1").arg(QCoreApplication::applicationPid()) : fixed;
        QLocalServer::removeServer(name);
        m_server->listen(name);
        connect(m_server, &QLocalServer::newConnection, this, [this] {
            while (QLocalSocket *s = m_server->nextPendingConnection()) {
                connect(s, &QLocalSocket::readyRead, this, [this, s] { serve(s); });
                connect(s, &QLocalSocket::disconnected, s, &QObject::deleteLater);
            }
        });
        m_typer.setInterval(100);
        connect(&m_typer, &QTimer::timeout, this, [this] { typeOne(); });
        m_clock.start();
        m_watcher.setInterval(10);
        connect(&m_watcher, &QTimer::timeout, this, [this] { lookForWords(); });
        m_pulse.setInterval(10);
        connect(&m_pulse, &QTimer::timeout, this, [this] { pulse(); });
        qApp->installEventFilter(new MouseWatch(this));
    }

private:
    void serve(QLocalSocket *s)
    {
        // (Android 0.109.0, S-F14 on 1cd9c7b) not while the window waits for the Live Sync service with its old project closed
        // (MainWindow's "qbLinking"): a question about the binder in that moment ended the program; a window that asks something
        // (a modal one) is answered all the same
        QMainWindow *mw = mainWindow();
        if (mw && mw->property("qbLinking").toBool() && !QApplication::activeModalWidget()) {
            QPointer<QLocalSocket> p(s);
            QTimer::singleShot(50, this, [this, p] {
                if (p)
                    serve(p);
            });
            return;
        }
        while (s->canReadLine()) {
            const QJsonObject q = QJsonDocument::fromJson(s->readLine()).object();
            QJsonObject a;
            std::function<void()> later;
            a = handle(q, &later);
            s->write(QJsonDocument(a).toJson(QJsonDocument::Compact) + '\n');
            s->flush();
            if (later)
                QTimer::singleShot(0, this, later);
        }
    }

    QJsonObject handle(const QJsonObject &q, std::function<void()> *later)
    {
        const QString op = q.value("op").toString();
        const QString name = q.value("name").toString();
        const QString in = q.value("in").toString();
        watchLiveClients(); // (Android 0.109.1)
        if (op == QLatin1String("ping")) {
            QMainWindow *mw = mainWindow();
            QWidget *modal = QApplication::activeModalWidget();
            return {{"ok", true}, {"main", mw != nullptr}, {"title", mw ? mw->windowTitle() : QString()}, {"platform", QGuiApplication::platformName()},
                    {"modal", modal ? modal->objectName() + QLatin1Char('|') + modal->windowTitle() : QString()}};
        }
        if (op == QLatin1String("windows")) {
            QJsonArray l;
            for (QWidget *t : tops())
                l << QJsonObject{{"name", t->objectName()}, {"class", cls(t)}, {"title", t->windowTitle()}, {"modal", t->isModal()},
                                 {"active", t->isActiveWindow()}, {"full", t->isFullScreen()}, {"max", t->isMaximized()}, {"w", t->width()},
                                 {"h", t->height()}};
            QWidget *popup = QApplication::activePopupWidget();
            return {{"ok", true}, {"windows", l}, {"popup", popup ? cls(popup) + QLatin1Char('|') + popup->objectName() : QString()}};
        }
        if (op == QLatin1String("popups")) {
            // rc8 (item 277): the open menus (the newest last): where each stands by Qt's count, and its entries
            QJsonArray l;
            for (QWidget *t : tops())
                if (auto *m = qobject_cast<QMenu *>(t)) {
                    QJsonArray entries;
                    for (QAction *a : m->actions()) {
                        if (a->isSeparator())
                            continue;
                        const QRect r = m->actionGeometry(a);
                        entries << QJsonObject{{"text", plain(a->text())}, {"x", r.x()}, {"y", r.y()}, {"w", r.width()}, {"h", r.height()},
                                               {"enabled", a->isEnabled()}, {"sub", a->menu() != nullptr}};
                    }
                    l << QJsonObject{{"name", m->objectName()}, {"title", plain(m->title())}, {"x", m->x()}, {"y", m->y()}, {"w", m->width()}, {"h", m->height()},
                                     {"active", m == QApplication::activePopupWidget()}, {"entries", entries}};
                }
            return {{"ok", !l.isEmpty()}, {"popups", l}};
        }
        if (op == QLatin1String("menuEntry")) {
            // rc8 (items 265, 266): an entry of a menu that has no command name of its own (View > Profiles > a profile), by its text
            const QString text = q.value("text").toString();
            for (QWidget *t : QApplication::allWidgets())
                if (auto *m = qobject_cast<QMenu *>(t); m && nameMatches(m->objectName(), name)) {
                    emit m->aboutToShow(); // (filled when it opens)
                    for (QAction *a : m->actions())
                        if (!a->isSeparator() && plain(a->text()) == text) {
                            QPointer<QAction> p(a);
                            *later = [p] {
                                if (p)
                                    p->trigger();
                            };
                            return {{"ok", a->isEnabled()}, {"checked", a->isChecked()}};
                        }
                    return {{"ok", false}, {"error", "no such entry"}};
                }
            return {{"ok", false}, {"error", "no such menu"}};
        }
        if (op == QLatin1String("scrollbars")) {
            // rc8 (item 266): the scroll bars of a list or view (by its class, e.g. qb::BinderTree, or its name): shown, and their range
            for (QWidget *t : QApplication::allWidgets())
                if (auto *sa = qobject_cast<QAbstractScrollArea *>(t); sa && sa->isVisible() && (cls(sa) == name || sa->objectName() == name)) {
                    QScrollBar *h = sa->horizontalScrollBar(), *v = sa->verticalScrollBar();
                    return {{"ok", true}, {"h", h->isVisible()}, {"hmax", h->maximum()}, {"v", v->isVisible()}, {"vmax", v->maximum()},
                            {"w", sa->viewport()->width()}, {"ww", sa->width()}};
                }
            return {{"ok", false}};
        }
        if (op == QLatin1String("lastMouse")) {
            const LastMouse &m = lastMouse();
            return {{"ok", m.count > 0}, {"x", m.at.x()}, {"y", m.at.y()}, {"win", m.win}, {"type", m.type}, {"count", m.count}};
        }
        if (op == QLatin1String("window")) {
            // rc8 (item 277): the main window maximized, normal or in full screen, as the window manager's buttons do
            QMainWindow *mw = mainWindow();
            if (!mw)
                return {{"ok", false}};
            const QString state = q.value("state").toString();
            QPointer<QMainWindow> p(mw);
            if (!state.isEmpty())
                *later = [p, state] {
                    if (!p)
                        return;
                    if (state == QLatin1String("maximized"))
                        p->showMaximized();
                    else if (state == QLatin1String("normal"))
                        p->showNormal();
                    p->activateWindow();
                };
            return {{"ok", true}, {"full", mw->isFullScreen()}, {"max", mw->isMaximized()}, {"w", mw->width()}, {"h", mw->height()},
                    {"active", mw->isActiveWindow()}};
        }
        if (op == QLatin1String("texts")) {
            QJsonArray l;
            for (QWidget *t : within(in)) {
                QList<QWidget *> ws = t->findChildren<QWidget *>();
                for (QWidget *w : ws)
                    if (w->isVisible() && (qobject_cast<QLabel *>(w) || qobject_cast<QAbstractButton *>(w) || qobject_cast<QLineEdit *>(w)
                                           || qobject_cast<QGroupBox *>(w) || qobject_cast<QComboBox *>(w))
                        && (name.isEmpty() || nameMatches(w->objectName(), name) || inside(w, name.toLatin1().constData())))
                        l << widgetInfo(w);
            }
            return {{"ok", true}, {"texts", l}};
        }
        if (op == QLatin1String("find")) {
            for (QWidget *t : within(in))
                for (QWidget *w : t->findChildren<QWidget *>())
                    if (nameMatches(w->objectName(), name) && w->isVisible()) {
                        QJsonObject o = widgetInfo(w);
                        o["ok"] = true;
                        return o;
                    }
            return {{"ok", false}};
        }
        if (op == QLatin1String("click")) {
            const QString text = q.value("text").toString();
            // (looked up again when the click is made: a bar that was built anew meanwhile has a new button of the same name)
            auto find = [name, text, in]() -> QAbstractButton * {
                for (QAbstractButton *b : visibleOf<QAbstractButton>(in))
                    if ((!name.isEmpty() && nameMatches(b->objectName(), name)) || (name.isEmpty() && !text.isEmpty() && plain(b->text()) == text))
                        return b;
                return nullptr;
            };
            if (QAbstractButton *b = find()) {
                const bool en = b->isEnabled();
                if (en)
                    *later = [find] {
                        if (QAbstractButton *now = find(); now && now->isEnabled())
                            now->click();
                    };
                return {{"ok", en}, {"found", true}, {"enabled", en}, {"text", plain(b->text())}};
            }
            return {{"ok", false}, {"found", false}};
        }
        if (op == QLatin1String("trigger") || op == QLatin1String("action")) {
            QAction *a = actionNamed(name);
            if (!a)
                return {{"ok", false}, {"found", false}};
            for (QObject *o : a->associatedObjects())
                if (auto *m = qobject_cast<QMenu *>(o))
                    emit m->aboutToShow(); // (menus are filled and checked when they open)
            const bool en = a->isEnabled();
            if (op == QLatin1String("trigger") && en) {
                QPointer<QAction> p(a);
                *later = [p] {
                    if (p)
                        p->trigger();
                };
            }
            return {{"ok", op == QLatin1String("action") || en}, {"found", true}, {"enabled", en}, {"text", plain(a->text())}, {"checked", a->isChecked()}};
        }
        if (op == QLatin1String("input")) {
            for (QInputDialog *d : visibleOf<QInputDialog>(QString())) {
                d->setTextValue(q.value("text").toString());
                QPointer<QInputDialog> p(d);
                *later = [p] {
                    if (p)
                        p->accept();
                };
                return {{"ok", true}, {"label", d->labelText()}};
            }
            return {{"ok", false}};
        }
        if (op == QLatin1String("msgbox")) {
            const QString want = q.value("button").toString();
            for (QMessageBox *b : visibleOf<QMessageBox>(QString())) {
                QJsonArray buttons;
                QAbstractButton *hit = nullptr;
                for (QAbstractButton *x : b->buttons()) {
                    buttons << plain(x->text());
                    if (!want.isEmpty() && plain(x->text()) == want)
                        hit = x;
                }
                if (hit) {
                    QPointer<QAbstractButton> p(hit);
                    *later = [p] {
                        if (p)
                            p->click();
                    };
                }
                return {{"ok", want.isEmpty() || hit}, {"title", b->windowTitle()}, {"text", b->text()}, {"buttons", buttons}, {"name", b->objectName()}};
            }
            return {{"ok", false}};
        }
        if (op == QLatin1String("combo")) {
            for (QComboBox *c : visibleOf<QComboBox>(in))
                if (nameMatches(c->objectName(), name)) {
                    QJsonArray items;
                    for (int i = 0; i < c->count(); ++i)
                        items << c->itemText(i);
                    const int idx = c->findText(q.value("text").toString());
                    if (idx >= 0) {
                        QPointer<QComboBox> p(c);
                        *later = [p, idx] {
                            if (!p)
                                return;
                            p->setCurrentIndex(idx);
                            emit p->activated(idx);
                        };
                    }
                    return {{"ok", idx >= 0}, {"items", items}, {"name", c->objectName()}};
                }
            return {{"ok", false}};
        }
        if (op == QLatin1String("items") || op == QLatin1String("pick")) {
            const QString text = q.value("text").toString();
            const int col = q.value("column").toInt(0);
            for (QAbstractItemView *v : visibleOf<QAbstractItemView>(in)) {
                if (!nameMatches(v->objectName(), name) || !v->model())
                    continue;
                QList<QPair<QModelIndex, int>> rows;
                rowsOf(v->model(), v->rootIndex(), 0, &rows);
                QJsonArray items;
                QModelIndex hit;
                for (const auto &r : rows) {
                    QStringList cells;
                    for (int c = 0; c < v->model()->columnCount(r.first.parent()); ++c)
                        cells << r.first.sibling(r.first.row(), c).data(Qt::DisplayRole).toString();
                    items << cells.join(QLatin1String(" | "));
                    const QString cell = r.first.sibling(r.first.row(), col).data(Qt::DisplayRole).toString();
                    if ((!hit.isValid() || q.value("last").toBool()) && !text.isEmpty()
                        && (cell == text || (text.endsWith(QLatin1Char('*')) && cell.startsWith(text.chopped(1)))))
                        hit = r.first; // (the first match, or with "last" the last one)
                }
                if (op == QLatin1String("pick") && hit.isValid()) {
                    v->setCurrentIndex(hit);
                    if (v->selectionModel())
                        v->selectionModel()->select(hit, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
                }
                return {{"ok", op == QLatin1String("items") || hit.isValid()}, {"items", items}};
            }
            return {{"ok", false}, {"items", QJsonArray()}};
        }
        if (op == QLatin1String("binder")) {
            QTreeView *v = binderTree();
            if (!v)
                return {{"ok", false}, {"why", binderWhy()}};
            v->expandAll();
            QList<QPair<QModelIndex, int>> rows;
            rowsOf(v->model(), QModelIndex(), 0, &rows);
            QJsonArray l;
            const bool tips = q.value("tips").toBool(true);
            for (const auto &r : rows)
                l << QJsonObject{{"title", r.first.data(Qt::DisplayRole).toString()}, {"depth", r.second},
                                 {"tips", tips ? QJsonArray::fromStringList(tipsOf(v, r.first)) : QJsonArray()}};
            return {{"ok", true}, {"rows", l}};
        }
        if (op == QLatin1String("show")) {
            QTreeView *v = binderTree();
            if (!v)
                return {{"ok", false}, {"why", binderWhy()}};
            v->expandAll();
            const QModelIndex i = binderRow(v, q.value("title").toString());
            if (!i.isValid())
                return {{"ok", false}, {"why", QStringLiteral("no row of that title")}};
            v->scrollTo(i);
            const QRect r = v->visualRect(i);
            QTest::mouseClick(v->viewport(), Qt::LeftButton, Qt::NoModifier, r.center());
            return {{"ok", true}};
        }
        if (op == QLatin1String("editor")) {
            QTextEdit *e = mainEditor();
            if (!e)
                return {{"ok", false}};
            // 0.105.0 (item 250, Co-Op): the writer's mark in a watcher's editor (TextEditor's dynamic properties)
            const QVariant cur = e->property("qbCoOpCursor");
            // 0.106.0 (item 253): the count in the editor's foot as it shows ("Words: 19")
            QString count;
            for (QWidget *p = e->parentWidget(); p && count.isEmpty(); p = p->parentWidget())
                if (auto *b = p->findChild<QToolButton *>(QStringLiteral("countButton")); b && b->isVisible())
                    count = b->text();
            return {{"ok", true}, {"text", e->toPlainText()}, {"readOnly", e->isReadOnly()}, {"focus", e->hasFocus()},
                    {"coopCursor", cur.isValid() ? cur.toInt() : -1}, {"coopColor", e->property("qbCoOpColor").toString()},
                    {"coopName", e->property("qbCoOpName").toString()}, {"coopTints", e->property("qbCoOpTints").toInt()},
                    {"count", count}};
        }
        if (op == QLatin1String("focusEditor")) {
            QTextEdit *e = mainEditor();
            if (!e)
                return {{"ok", false}};
            // (Android 0.109.0) on the tablet the window comes to the front as Android's (its task first), as a desktop's window is
            // raised: a program behind another has no focus, and its editor sends no Co-Op cursor (S-F09, the full run of 2026-12-20)
            const QJniObject activity(QNativeInterface::QAndroidApplication::context());
            if (!QJniObject::callStaticMethod<jboolean>("io/github/shelin_boop/quillbinder/ChildActivity", "toFront", "(Landroid/app/Activity;)Z",
                                                        activity.object()))
                qWarning("driver: focusEditor could not bring the window to the front");
            e->window()->raise();
            e->window()->activateWindow();
            e->setFocus(Qt::OtherFocusReason);
            if (q.value("end").toBool(true))
                e->moveCursor(QTextCursor::End);
            return {{"ok", true}};
        }
        if (op == QLatin1String("type")) {
            m_toType = q.value("text").toString();
            m_typed = 0;
            m_keyAt.clear();
            m_typer.setInterval(qMax(5, q.value("ms").toInt(100)));
            m_pauseEvery = q.value("pauseEvery").toInt(0);
            m_pauseMs = q.value("pauseMs").toInt(0);
            m_target = mainEditor();
            if (!m_target)
                return {{"ok", false}};
            m_target->setFocus(Qt::OtherFocusReason);
            m_target->moveCursor(QTextCursor::End);
            m_active = true;
            m_targetReadOnly = m_target->isReadOnly();
            liveNote(QStringLiteral("typing starts: %1 keys, one every %2 ms%3").arg(m_toType.size()).arg(m_typer.interval())
                         .arg(m_targetReadOnly ? QStringLiteral(", the editor is read-only") : QString()));
            m_typer.start();
            startPulse();
            return {{"ok", true}};
        }
        if (op == QLatin1String("standStill")) {
            // (0.110.0, S-F02) the program stands still for "ms", "in" ms from now, as a computer under load lets it
            QTimer::singleShot(q.value("in").toInt(), this, [ms = q.value("ms").toInt()] { QThread::msleep(ulong(qBound(0, ms, 3000))); });
            return {{"ok", true}};
        }
        if (op == QLatin1String("typing")) {
            if (q.value("stop").toBool()) {
                if (m_active)
                    liveNote(QStringLiteral("typing stopped by the case after %1 keys").arg(m_typed));
                m_typer.stop();
                m_active = false;
            }
            // (Android 0.109.1, S-F09) how long ago keys were typed, on this program's own clock: the last key, the first, and the
            // last key of a word of the text ("word"; -1: not typed yet). The case counts from the real keys, not from when its
            // question found the typing over.
            const qint64 now = m_clock.elapsed();
            QJsonObject ans{{"ok", true}, {"typed", m_typed}, {"left", int(m_toType.size()) - m_typed}, {"running", m_active},
                          {"text", m_toType.left(m_typed)}, {"sinceLastKey", m_lastKeyAt < 0 ? -1 : now - m_lastKeyAt},
                          {"sinceFirstKey", m_keyAt.isEmpty() ? -1 : now - m_keyAt.first()}};
            const QString word = q.value("word").toString();
            if (!word.isEmpty()) {
                const qsizetype at = m_toType.indexOf(word);
                const qsizetype end = at < 0 ? -1 : at + word.size() - 1;
                const qint64 typedAt = end >= 0 && end < m_keyAt.size() ? m_keyAt.at(end) : -1;
                ans.insert(QStringLiteral("sinceWord"), typedAt >= 0 ? now - typedAt : -1);
                // (0.110.0) from the word's last key to the message that carried it (the first one after that key)
                const auto sent = std::lower_bound(m_sentAt.begin(), m_sentAt.end(), typedAt);
                ans.insert(QStringLiteral("wordToSent"), typedAt >= 0 && sent != m_sentAt.end() ? *sent - typedAt : -1);
            }
            return ans;
        }
        // (0.110.0, S-F09) how long the program was busy at a stretch since its last typing or watching began: a timer of 10 ms, and the
        // times between its beats
        if (op == QLatin1String("pulse")) {
            QList<qint64> gaps = m_gaps, keys;
            for (qsizetype i = 1; i < m_keyAt.size(); ++i)
                keys << m_keyAt.at(i) - m_keyAt.at(i - 1);
            std::sort(gaps.begin(), gaps.end());
            std::sort(keys.begin(), keys.end());
            const auto part = [](const QList<qint64> &l, int percent) { return l.isEmpty() ? qint64(-1) : l.at((l.size() - 1) * percent / 100); };
            return {{"ok", true}, {"longest", part(gaps, 100)}, {"over100", int(std::count_if(gaps.begin(), gaps.end(), [](qint64 g) { return g > 100; }))},
                    {"keysHalf", part(keys, 50)}, {"keysLongest", part(keys, 100)}};
        }
        // (Android 0.109.1, S-F09) words to look for in the editor: when each first shows there, on this program's own clock (looked
        // for every 10 ms, until each has shown or 60 s have passed); "seen" answers how long ago ("since", -1: not yet; "watched"
        // false: not asked for). A word that is in the text already when asked for counts as shown then ("early").
        if (op == QLatin1String("watchWords")) {
            const QString text = mainEditor() ? mainEditor()->toPlainText() : QString();
            for (const QJsonValue &v : q.value("words").toArray()) {
                const QString w = v.toString();
                if (w.isEmpty())
                    continue;
                m_seenAt.insert(w, text.contains(w) ? m_clock.elapsed() : -1);
                if (text.contains(w))
                    m_early.insert(w, true);
                else
                    m_early.remove(w);
            }
            m_watchUntil = m_clock.elapsed() + 60000;
            m_watcher.start();
            startPulse();
            return {{"ok", true}};
        }
        if (op == QLatin1String("seen")) {
            const QString w = q.value("word").toString();
            lookForWords();
            const qint64 at = m_seenAt.value(w, -1);
            return {{"ok", true}, {"watched", m_seenAt.contains(w)}, {"since", at < 0 ? -1 : m_clock.elapsed() - at},
                    {"early", m_early.value(w, false)}};
        }
        if (op == QLatin1String("key")) {
            const QKeySequence seq(q.value("keys").toString());
            QWidget *w = QApplication::focusWidget() ? QApplication::focusWidget() : mainEditor();
            if (!w || seq.isEmpty())
                return {{"ok", false}};
            const QKeyCombination k = seq[0];
            QTest::keyClick(w, k.key(), k.keyboardModifiers());
            return {{"ok", true}};
        }
        if (op == QLatin1String("lineEdit")) {
            for (QLineEdit *e : visibleOf<QLineEdit>(in))
                if (nameMatches(e->objectName(), name)) {
                    e->setFocus();
                    e->clear();
                    QTest::keyClicks(e, q.value("text").toString());
                    if (q.value("enter").toBool()) {
                        QPointer<QLineEdit> p(e);
                        *later = [p] {
                            if (p)
                                QTest::keyClick(p, Qt::Key_Return);
                        };
                    }
                    return {{"ok", true}};
                }
            return {{"ok", false}};
        }
        if (op == QLatin1String("close")) {
            for (QWidget *t : within(in)) {
                QPointer<QWidget> p(t);
                *later = [p] {
                    if (!p)
                        return;
                    if (auto *d = qobject_cast<QDialog *>(p.data()))
                        d->reject();
                    else
                        p->close();
                };
                return {{"ok", true}};
            }
            return {{"ok", false}};
        }
        if (op == QLatin1String("prop")) {
            QObject *o = nullptr;
            for (QWidget *t : QApplication::topLevelWidgets()) {
                if (t->objectName() == name)
                    o = t;
                for (QObject *c : t->findChildren<QObject *>())
                    if (!o && c->objectName() == name)
                        o = c;
            }
            if (!o)
                return {{"ok", false}};
            const QVariant v = o->property(q.value("prop").toString().toLatin1().constData());
            if (v.typeId() == QMetaType::QRect) { // rc8: "x,y,w,h"
                const QRect r = v.toRect();
                return {{"ok", true}, {"value", QStringLiteral("%1,%2,%3,%4").arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height())}};
            }
            return {{"ok", v.isValid()}, {"value", v.toString()}};
        }
        // (Windows 0.106.0, items 299, 300: W-D01) what the window looks like: the style, the menu bar's and the first visible
        // toolbar's colors as drawn (the mean of a picture of each), the palette's window color, and the text font of the editor
        if (op == QLatin1String("look")) {
            auto mean = [](QWidget *w) {
                const QImage img = w->grab().toImage().convertToFormat(QImage::Format_RGB32);
                qint64 r = 0, g = 0, b = 0, n = 0;
                for (int y = 0; y < img.height(); y += 2)
                    for (int x = 0; x < img.width(); x += 2) {
                        const QRgb p = img.pixel(x, y);
                        r += qRed(p);
                        g += qGreen(p);
                        b += qBlue(p);
                        ++n;
                    }
                return n ? QColor(int(r / n), int(g / n), int(b / n)).name() : QString();
            };
            QJsonObject o{{"ok", true}, {"style", QApplication::style() ? QApplication::style()->name() : QString()},
                          {"window", QApplication::palette().color(QPalette::Window).name()}};
            if (QMainWindow *mw = mainWindow()) {
                if (mw->menuBar() && mw->menuBar()->isVisible())
                    o["menuBar"] = mean(mw->menuBar());
                for (QToolBar *tb : mw->findChildren<QToolBar *>())
                    if (tb->isVisible() && tb->width() > 40) {
                        o["toolBar"] = mean(tb);
                        o["toolBarName"] = tb->objectName();
                        break;
                    }
            }
            if (QTextEdit *e = mainEditor()) {
                o["editorFont"] = e->document()->defaultFont().family();
                o["editorFontShown"] = QFontInfo(e->currentFont()).family();
            }
            return o;
        }
        if (op == QLatin1String("activate")) {
            // (Android 0.106.0, item 343) the visible window whose title holds `title`: raised and active (plat::focusWindowTitled on the
            // tablet); with "keys", a key sequence to its focus widget after the answer (plat::returnToWindowTitled)
            const QString part = q.value("title").toString();
            for (QWidget *t : tops())
                if (t->windowTitle().contains(part)) {
                    t->raise();
                    t->activateWindow();
                    const QKeySequence seq(q.value("keys").toString());
                    if (!seq.isEmpty()) {
                        QPointer<QWidget> p(t);
                        const QKeyCombination k = seq[0];
                        *later = [p, k] {
                            if (p)
                                QTest::keyClick(p->focusWidget() ? p->focusWidget() : p.data(), k.key(), k.keyboardModifiers());
                        };
                    }
                    return {{"ok", true}};
                }
            return {{"ok", false}};
        }
        if (op == QLatin1String("front")) {
            // (Android 0.106.0, item 343) this process's activity in front of the others of the app, so that the keys and the pointer of
            // Android reach it (a second process of the system test's app: tests/android/java/ChildActivity.java)
            // (Android 0.111.0) "task": another program's activity, which this one, in front, brings back (one that Android has put away
            // cannot do it itself); the answer names this program's own task
            const QJniObject activity(QNativeInterface::QAndroidApplication::context());
            const int task = q.value("task").toInt(-1);
            const jboolean ok = task >= 0 ? QJniObject::callStaticMethod<jboolean>("io/github/shelin_boop/quillbinder/ChildActivity", "toFront",
                                                                                   "(Landroid/app/Activity;I)Z", activity.object(), jint(task))
                                          : QJniObject::callStaticMethod<jboolean>("io/github/shelin_boop/quillbinder/ChildActivity", "toFront",
                                                                                   "(Landroid/app/Activity;)Z", activity.object());
            return {{"ok", bool(ok)}, {"task", int(activity.callMethod<jint>("getTaskId"))}};
        }
        // (Android 0.109.0) keys and the pointer from inside this program, when its window is the one in front (the case asks
        // "inFront" first, cs_plat_android.cpp): Android 16 refuses the test app's own injection into another process's window, and
        // any app's injected pointer events (tests/android/java/TestInput.java). Keys go through Android's input path from here (into
        // this process's own window), one Android refuses and the pointer's steps to this window's views on its activity's thread.
        if (op == QLatin1String("liveSync")) {
            // (Android 0.109.0) what this program's Live Sync sees: on, its port and addresses, the devices found, the paired hosts it
            // reaches and their projects (the full run of 2026-12-20: S-F01's Join a Project listed nothing for 30 s, with no clue why)
            const qb::livesync::LiveSyncControl &c = qb::livesync::liveSyncControl();
            QJsonArray found, hosts, projects;
            for (const qb::livesync::DiscoveredDevice &d : c.discovered())
                found.append(QStringLiteral("%1 %2%3").arg(d.name, d.address, d.paired ? QStringLiteral(" (paired)") : QString()));
            for (const auto &h : c.reachableHosts())
                hosts.append(h.second + QLatin1Char(' ') + h.first.left(8));
            for (const qb::livesync::RemoteProject &r : c.remoteProjects())
                projects.append(QStringLiteral("%1 by %2%3").arg(r.title, r.hostName, r.hostOnline ? QString() : QStringLiteral(" (not reachable)")));
            // (and the switches this program was given: the case's port, discovery off, the others' addresses)
            QJsonObject sw;
            for (const char *k : {"QB_LS_PORT", "QB_LS_NO_DISCOVERY", "QB_LS_PEERS", "QB_LS_BLOCK"})
                sw.insert(QLatin1String(k), qEnvironmentVariableIsSet(k) ? QJsonValue(qEnvironmentVariable(k)) : QJsonValue());
            // (and whether a plain connection reaches each other's address, and this program's own port, from here: the run on
            // 7dae8d4 had the right keys, ports and addresses and still nothing reachable)
            QJsonObject tcp;
            QStringList targets = qEnvironmentVariable("QB_LS_PEERS").split(QLatin1Char(';'), Qt::SkipEmptyParts);
            targets << QStringLiteral("self=127.0.0.1:%1").arg(c.port());
            for (const QString &t : targets) {
                const QString addr = t.section(QLatin1Char('='), 1);
                QTcpSocket probe;
                probe.connectToHost(addr.section(QLatin1Char(':'), 0, 0), quint16(addr.section(QLatin1Char(':'), 1).toUInt()));
                const bool reached = probe.waitForConnected(2000);
                tcp.insert(t.section(QLatin1Char('='), 0, 0).left(8) + QLatin1Char('@') + addr,
                           reached ? QStringLiteral("connects") : probe.errorString());
                probe.abort();
            }
            // (Android 0.109.1) and the shared projects as the menu counts them: role, state, requests not yet confirmed, recovery
            // drafts (S-F08's Recovery Drafts... stayed closed on Laptop in the runs of 2026-12-21 on d0d7209, with no clue why)
            QJsonArray shared;
            for (const qb::collab::ProjectStatus &p : qb::livesync::liveSyncControl().model()->projects())
                shared.append(QStringLiteral("%1: role %2, state %3, pending %4, drafts %5%6")
                                  .arg(p.title).arg(int(p.role)).arg(int(p.state)).arg(p.pendingChanges).arg(p.draftCount)
                                  .arg(p.readOnly ? QStringLiteral(", read-only (") + p.readOnlyReason + QLatin1Char(')') : QString()));
            return {{"ok", true}, {"enabled", c.enabled()}, {"waiting", c.waiting()}, {"unavailable", c.unavailableReason()}, {"port", c.port()},
                    {"addresses", QJsonArray::fromStringList(c.addresses())}, {"found", found}, {"reachable", hosts}, {"projects", projects},
                    {"shared", shared}, {"log", QJsonArray::fromStringList(liveLog())}, {"switches", sw}, {"fingerprint", c.fingerprint()},
                    {"tcp", tcp}};
        }
        if (op == QLatin1String("inFront")) {
            const QJniObject activity(QNativeInterface::QAndroidApplication::context());
            return {{"ok", true}, {"front", bool(QJniObject::callStaticMethod<jboolean>(kTestInput, "inFront", "(Landroid/app/Activity;)Z",
                                                                                          activity.object()))}};
        }
        if (op == QLatin1String("pointer") || op == QLatin1String("keys") || op == QLatin1String("keyEvent") || op == QLatin1String("startSender")) {
            const QJniObject activity(QNativeInterface::QAndroidApplication::context());
            QJniObject::callStaticMethod<void>(kTestInput, "setActivity", "(Landroid/app/Activity;)V", activity.object());
            // (a ticket, as the pointer's: "pointerState"; "keyEvent", since "key" above is the old op that types a key sequence into
            // the focused widget: X-17's keys from outside got no ticket, the full run of 2026-12-20)
            if (op == QLatin1String("keyEvent")) {
                const jint ticket = QJniObject::callStaticMethod<jint>(kTestInput, "keyStart", "(IZ)I", jint(q.value("code").toInt()),
                                                                       jboolean(q.value("down").toBool()));
                return {{"ok", ticket > 0}, {"ticket", int(ticket)}};
            }
            if (op == QLatin1String("startSender"))
                return {{"ok", bool(QJniObject::callStaticMethod<jboolean>(
                            kTestInput, "startSender", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;IJID)Z",
                            QJniObject::fromString(q.value("text").toString()).object<jstring>(),
                            QJniObject::fromString(q.value("log").toString()).object<jstring>(),
                            QJniObject::fromString(q.value("stop").toString()).object<jstring>(),
                            QJniObject::fromString(q.value("profile").toString()).object<jstring>(), jint(q.value("seconds").toInt()),
                            jlong(q.value("seed").toDouble()), jint(q.value("burst").toInt()), jdouble(q.value("startDelay").toDouble())))}};
            const QJsonArray items = q.value(op == QLatin1String("keys") ? "chords" : "steps").toArray();
            QJniEnvironment env;
            jobjectArray arr = env->NewObjectArray(jsize(items.size()), env.findClass("java/lang/String"), nullptr);
            for (int i = 0; i < items.size(); ++i) {
                const QJniObject one = QJniObject::fromString(items.at(i).toString());
                env->SetObjectArrayElement(arr, jsize(i), one.object<jstring>());
            }
            const QJniObject list = QJniObject::fromLocalRef(arr);
            if (op == QLatin1String("keys")) {
                const jint ticket = QJniObject::callStaticMethod<jint>(kTestInput, "keysStart", "([Ljava/lang/String;)I", list.object<jobjectArray>());
                return {{"ok", ticket > 0}, {"ticket", int(ticket)}};
            }
            const jint ticket = QJniObject::callStaticMethod<jint>(kTestInput, "pointerStart", "(Landroid/app/Activity;[Ljava/lang/String;)I",
                                                                   activity.object(), list.object<jobjectArray>());
            return {{"ok", ticket > 0}, {"ticket", int(ticket)}};
        }
        if (op == QLatin1String("pointerState"))
            return {{"ok", true}, {"state", int(QJniObject::callStaticMethod<jint>(kTestInput, "pointerState", "(I)I",
                                                                                jint(q.value("ticket").toInt())))}};
        if (op == QLatin1String("senderRunning"))
            return {{"ok", true}, {"running", bool(QJniObject::callStaticMethod<jboolean>(kTestInput, "senderRunning", "()Z"))}};
        if (op == QLatin1String("stopSender")) {
            QJniObject::callStaticMethod<void>(kTestInput, "stopSender", "()V");
            return {{"ok", true}};
        }
        if (op == QLatin1String("grab")) {
            QWidget *w = in.isEmpty() ? static_cast<QWidget *>(mainWindow()) : within(in).value(0);
            if (!w)
                return {{"ok", false}};
            return {{"ok", w->grab().save(q.value("file").toString())}};
        }
        return {{"ok", false}, {"error", QStringLiteral("unknown op ") + op}};
    }

    void typeOne()
    {
        if (!m_active || m_typed >= m_toType.size() || !m_target) {
            // (Android 0.109.1) why the typing ended, in the Live Sync log (S-F08: the second tablet's typing seemed to stop early)
            if (m_active)
                liveNote(!m_target ? QStringLiteral("typing stopped after %1 keys: the editor it typed into is gone").arg(m_typed)
                                   : QStringLiteral("typing done: %1 keys").arg(m_typed));
            m_typer.stop();
            m_active = false;
            return;
        }
        if (m_target->isReadOnly() != m_targetReadOnly) {
            m_targetReadOnly = m_target->isReadOnly();
            liveNote(QStringLiteral("the editor is %1 at key %2").arg(m_targetReadOnly ? QStringLiteral("read-only") : QStringLiteral("writable")).arg(m_typed));
        }
        if (m_pauseEvery > 0 && m_typed > 0 && m_typed % m_pauseEvery == 0 && !m_paused) {
            m_paused = true;
            m_typer.stop();
            QTimer::singleShot(m_pauseMs, this, [this] {
                if (m_active)
                    m_typer.start();
            });
            return;
        }
        m_paused = false;
        const QChar c = m_toType.at(m_typed);
        if (c == QLatin1Char('\n'))
            QTest::keyClick(m_target, Qt::Key_Return);
        else
            QTest::keyClicks(m_target, QString(c));
        ++m_typed;
        m_lastKeyAt = m_clock.elapsed();
        m_keyAt << m_lastKeyAt;
    }

    void lookForWords()
    {
        bool waiting = false;
        QTextEdit *e = mainEditor();
        const QString text = e ? e->toPlainText() : QString();
        for (auto it = m_seenAt.begin(); it != m_seenAt.end(); ++it) {
            if (it.value() >= 0)
                continue;
            if (text.contains(it.key()))
                it.value() = m_clock.elapsed();
            else
                waiting = true;
        }
        if (!waiting || m_clock.elapsed() > m_watchUntil)
            m_watcher.stop();
    }

    void startPulse()
    {
        m_gaps.clear();
        m_sentAt.clear();
        m_sentSeen = -1;
        m_beat = m_clock.elapsed();
        m_pulseUntil = m_beat + 60000;
        m_pulse.start();
    }

    void pulse()
    {
        const qint64 now = m_clock.elapsed();
        m_gaps << now - m_beat;
        m_beat = now;
        if (!m_coop)
            for (const QWidget *w : QApplication::topLevelWidgets())
                if (qb::CoOpWindow *c = w->findChild<qb::CoOpWindow *>())
                    m_coop = c;
        if (const int sent = m_coop ? m_coop->sentCount() : -1; sent != m_sentSeen) {
            if (m_sentSeen >= 0)
                m_sentAt << now;
            m_sentSeen = sent;
        }
        if ((!m_active && !m_watcher.isActive() && now - m_lastKeyAt > 1000) || now > m_pulseUntil)
            m_pulse.stop();
    }

    QLocalServer *m_server = nullptr;
    QTimer m_typer;
    QString m_toType;
    int m_typed = 0, m_pauseEvery = 0, m_pauseMs = 0;
    bool m_paused = false;
    bool m_active = false; // typing (also during a pause), until the text is typed or the typing is stopped
    bool m_targetReadOnly = false; // (Android 0.109.1) the editor's state at the last key, for the log
    // (Android 0.109.1, S-F09) this program's own clock (ms); when each key of the text was typed, and the last key of any typing
    QElapsedTimer m_clock;
    QList<qint64> m_keyAt;
    qint64 m_lastKeyAt = -1;
    // the words looked for in the editor and when each first showed there (-1: not yet); those that were there before they were asked for
    QHash<QString, qint64> m_seenAt;
    QHash<QString, bool> m_early;
    QTimer m_watcher;
    qint64 m_watchUntil = 0;
    // (0.110.0, S-F09) the beats of a 10 ms timer while the program types or watches, and when it sent a Co-Op message
    QTimer m_pulse;
    QList<qint64> m_gaps, m_sentAt;
    qint64 m_beat = 0, m_pulseUntil = 0;
    int m_sentSeen = -1;
    QPointer<qb::CoOpWindow> m_coop;
    QPointer<QTextEdit> m_target;
};

void startDriver()
{
    if (qEnvironmentVariableIsEmpty("QB_CS_DRIVER")
        || (QCoreApplication::arguments().contains(QStringLiteral("--live-sync-service")) && qEnvironmentVariableIsEmpty("QB_CS_DRIVER_SERVICE_NAME")))
        return;
    // (rc8) nor in the AppImage's own installation of its parts before the first start (--install-builtin-folder and the like)
    for (const QString &a : QCoreApplication::arguments())
        if (a.startsWith(QLatin1String("--install")))
            return;
    QTimer::singleShot(0, qApp, [] { new Driver(qApp); });
}

} // namespace

Q_COREAPP_STARTUP_FUNCTION(startDriver)
