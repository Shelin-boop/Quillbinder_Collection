#pragma once
// This program as one of the devices, with its main window: what the suites of the shared projects with keys of their own do in the windows (0.113.0).
// `kSuite`: the begin of the pictures' names, defined before the include. (Out of v0113s_tests.cpp.)
#include "keys_fixture.h"

#include "core/crypto/KeyFolder.h"
#include "ui/ChangeOver.h"
#include "ui/MainWindow.h"
#include "ui/MainWindowLiveSync.h"
#include "ui/RecoverySheet.h"

#include <QAbstractButton>
#include <QComboBox>
#include <QLabel>
#include <QTreeWidget>
#include <qpa/qwindowsysteminterface.h>

// (Android) another app comes in front of this one, or it is there again: as Android says it to Qt
static void otherAppInFront(bool yes)
{
    QWindowSystemInterface::handleApplicationStateChanged<QWindowSystemInterface::SynchronousDelivery>(yes ? Qt::ApplicationInactive : Qt::ApplicationActive);
    pause(200);
}

template <class T> static T *top(const char *name)
{
    for (QWidget *w : QApplication::topLevelWidgets())
        if (w->isVisible() && w->objectName() == QLatin1String(name))
            return qobject_cast<T *>(w);
    for (QWidget *w : QApplication::allWidgets()) // (a child of the main window is a window of its own as well)
        if (w->isWindow() && w->isVisible() && w->objectName() == QLatin1String(name))
            return qobject_cast<T *>(w);
    return nullptr;
}
template <class T> static T *in(QWidget *w, const char *name) { return w ? w->findChild<T *>(QLatin1String(name)) : nullptr; }
static void click(QWidget *w, const char *name)
{
    if (auto *b = in<QAbstractButton>(w, name); b && b->isVisible() && b->isEnabled())
        b->click();
    else
        check(false, QS("(the button %1 can be pressed)").arg(QLatin1String(name)));
}
static bool shows(QWidget *w, const char *name) { auto *x = in<QWidget>(w, name); return x && x->isVisible(); }
static QString says(QWidget *w, const char *name) { auto *l = in<QLabel>(w, name); return l ? l->text() : QString(); }
static void shot(QWidget *w, const QString &name)
{
    if (w)
        w->grab().save(outDir + QLatin1Char('/') + QLatin1String(kSuite) + QLatin1Char('-') + name + QS(".png"));
}
// this program as a device with a window
struct Here {
    Dev dev;
    livesync::ServiceControl ctl;
    MainWindow *w;
    KeyAccess *keys;
    Here(const QString &tmp, const QString &name) : dev(tmp, name), ctl(dev.svc.get()), keys(dev.svc->keyAccess())
    {
        livesync::setLiveSyncControl(&ctl);
        ui::setInProcessLiveSyncService(dev.svc.get());
        w = new MainWindow;
        w->resize(1100, 700);
        w->show();
        waitFor([&] { return w->findChild<livesync::LiveSyncUi *>() != nullptr; }, 2000);
    }
    ~Here()
    {
        w->closeProject();
        delete w;
        ui::setInProcessLiveSyncService(nullptr);
        livesync::setLiveSyncControl(nullptr);
    }
    bool pair(Far &far)
    {
        QString err;
        dev.svc->openPairing(&err);
        dev.code.clear();
        dev.answered = dev.paired = false;
        if (!is(far.run("pair", {{QS("port"), int(dev.svc->port())}}), "ok") || !waitFor([&] { return !dev.code.isEmpty(); }))
            return false;
        const bool same = text(far.run("code"), "code") == dev.code;
        dev.svc->confirmPairing(true);
        const bool ok = is(far.run("confirm"), "ok") && waitFor([&] { return dev.answered; }) && dev.paired;
        dev.svc->setPeerAddress(far.id, QS("127.0.0.1"), quint16(far.port));
        far.run("at", {{QS("device"), dev.id->deviceId()}, {QS("port"), int(dev.svc->port())}});
        return same && ok;
    }
    QAction *menu(const char *name) { return w->findChild<QAction *>(QLatin1String(name)); }
};


// ================================================================== a project from before 0.113, and Change Over...

// the writer's keys of before 0.113, made on this device; `usb`: the file on the USB stick, for the other ones ("usb")
static const crypto::Recipients &writersKeys(const QString &usb)
{
    static crypto::Recipients r;
    static QByteArray stick;
    const auto put = [&usb] { // (every part has a folder of its own, and so a stick of its own)
        QFile f(usb);
        check(f.open(QIODevice::WriteOnly) && f.write(stick) == stick.size(), QS("(the old keys are on the USB stick)"));
    };
    if (!r.writer.isEmpty()) {
        put();
        return r;
    }
    crypto::KeyRing &ring = crypto::KeyRing::device();
    r = {ring.createKey(QS("Quillbinder key"), "the writer's passphrase"), ring.createKey(QS("Quillbinder recovery key"), "the recovery words"), {}};
    ring.removeKey(r.recovery, true);
    stick = ring.exportSecretKey(r.writer) + '\n' + ring.exportPublicKey(r.recovery);
    put();
    ring.unlock(r.writer, "the writer's passphrase");
    crypto::KeyStore::system().write(crypto::KeyStore::passphraseEntry(r.writer), "the writer's passphrase");
    ring.save(crypto::KeyRing::deviceDir());
    crypto::keyfolder::setRoles(crypto::keyfolder::Roles{r.writer, r.recovery});
    return r;
}
static bool hasKeys(Far &d, const QString &usb) { return is(d.run("usb", {{QS("file"), usb}, {QS("passphrase"), QS("the writer's passphrase")}}), "ok"); }

// Change Over... in the window, from the list of the devices to the result; `look` does what the writer does before the button is pressed
struct Changed {
    bool done = false;
    QString result;
    QStringList steps;
    sheetui::Sheet sheet;
};
static Changed changeOver(MainWindow *w, const std::function<void(QDialog *)> &look, const std::function<void(const QString &)> &at = {}, int ms = 60000)
{
    Changed c;
    sheetui::hooks().confirm = [&](const sheetui::Sheet &x) {
        c.sheet = x;
        return true;
    };
    changeover::hooks() = {};
    changeover::hooks().finished = [&](const QString &t) {
        c.result = t;
        shot(top<QDialog>("changeOver"), QS("over-result"));
    };
    changeover::hooks().step = [&](const QString &n) {
        c.steps << n;
        if (at)
            at(n);
    };
    QTimer::singleShot(200, qApp, [&] {
        QDialog *d = top<QDialog>("changeOver");
        if (!d)
            return;
        look(d);
        auto *go = in<QPushButton>(d, "changeOverGo");
        if (waitFor([&] { return go->isEnabled(); }, ms)) {
            shot(d, QS("over-ready"));
            go->click();
        } else {
            c.result = says(d, "changeOverNote");
            d->reject();
        }
    });
    c.done = changeover::run(w);
    changeover::hooks() = {};
    return c;
}
static QTreeWidgetItem *overRow(QDialog *d, const QString &name)
{
    auto *t = in<QTreeWidget>(d, "changeOverDevices");
    for (int i = 0; t && i < t->topLevelItemCount(); ++i)
        if (t->topLevelItem(i)->text(0) == name)
            return t->topLevelItem(i);
    return nullptr;
}
// the devices that ask this program for access
static QStringList asksHere(Here &h, const QString &uuid)
{
    QStringList l;
    for (const KeyAccess::Ask &a : h.keys->asks())
        if (a.uuid == uuid)
            l << a.device;
    return l;
}
