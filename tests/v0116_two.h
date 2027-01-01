#pragma once
// Two programs that share the book with Live Sync, each with its window, in one process (0.116.0): for the suites of the story window.
#include "v0116_story.h"

#include "core/collab/HostSession.h"
#include "core/collab/Service.h"
#include "core/collab/ServiceClient.h"
#include "core/collab/StatusModel.h"
#include "core/collab/net/DeviceIdentity.h"
#include "core/collab/net/PeerStore.h"
#include "core/collab/proto/Messages.h"
#include "ui/LiveSyncControl.h"
#include "ui/LiveSyncServiceControl.h"
#include "ui/MainWindowLiveSync.h"

using namespace qb::collab;

struct Two {
    struct Device {
        std::unique_ptr<net::DeviceIdentity> id;
        std::unique_ptr<Service> svc;
        std::unique_ptr<livesync::ServiceControl> control;
        std::unique_ptr<MainWindow> w;
        QString folder;
        Project *p() const { return w->project(); }
        Board *board() const { return Board::of(w->project()); }
    } a, b; // a hosts
    QString uuid;
    bool ok = false;

    static void use(Device &d)
    {
        livesync::setLiveSyncControl(d.control.get());
        ui::setInProcessLiveSyncService(d.svc.get());
    }
    static void make(Device &d, const QString &dir, const QString &name)
    {
        d.id = net::DeviceIdentity::createEphemeral(name);
        Service::Config cfg;
        cfg.dir = dir + QLatin1Char('/') + name;
        cfg.identity = d.id.get();
        cfg.deviceName = name;
        cfg.address = QHostAddress::LocalHost;
        cfg.port = 0;
        cfg.discovery = false;
        d.svc = std::make_unique<Service>(cfg);
        QString err;
        check(d.svc->start(&err), QS("(the service of \"%1\" runs)").arg(name), err);
        d.control = std::make_unique<livesync::ServiceControl>(d.svc.get());
    }
    Two(const QString &dir, const Book &book, Role role = Role::Editor)
    {
        make(a, dir, QS("Desk"));
        make(b, dir, QS("Tablet"));
        // paired
        QObject ctx;
        QString ca, cb;
        bool okA = false, okB = false;
        QObject::connect(a.svc.get(), &Service::pairingCodeReady, &ctx, [&](const QString &c, const QString &, bool) { ca = c; });
        QObject::connect(b.svc.get(), &Service::pairingCodeReady, &ctx, [&](const QString &c, const QString &, bool) { cb = c; });
        QObject::connect(a.svc.get(), &Service::pairingFinished, &ctx, [&](bool o, const QString &) { okA = o; });
        QObject::connect(b.svc.get(), &Service::pairingFinished, &ctx, [&](bool o, const QString &) { okB = o; });
        a.svc->openPairing();
        b.svc->pairWith(QS("127.0.0.1"), a.svc->port());
        until([&] { return !ca.isEmpty() && !cb.isEmpty(); });
        a.svc->confirmPairing(ca == cb);
        b.svc->confirmPairing(ca == cb);
        check(until([&] { return okA && okB; }), QS("(the two devices are paired)"));
        // shared and joined
        QString err;
        a.folder = book.folder;
        uuid = a.svc->shareProject(a.folder, &err);
        a.svc->setAccess(uuid, b.id->deviceId(), role);
        b.folder = b.svc->joinProject(a.id->deviceId(), uuid, QS("The Salt Road"), QS("127.0.0.1"), a.svc->port(), &err);
        check(until([&] { return b.svc->clientSession(uuid) && b.svc->clientSession(uuid)->state() == ClientSession::State::Ready && !Project::resolveProjectFile(b.folder).isEmpty(); }, 25000),
              QS("(the book is shared and joined)"), err);
        for (Device *d : {&a, &b}) {
            use(*d);
            d->w = std::make_unique<MainWindow>();
            d->w->resize(1100, 720);
            d->w->show();
            QTest::qWait(50);
            const bool opened = d->w->openProject(Project::resolveProjectFile(d->folder));
            check(opened && d->w->project() && d->w->project()->isFollower(), QS("(each program has the book open, shared)"));
            ok = opened && d->w->project();
            if (!ok)
                return;
        }
    }
    ~Two()
    {
        for (Device *d : {&b, &a}) {
            use(*d);
            if (d->w && d->w->project())
                d->w->closeProject();
            d->w.reset();
        }
        livesync::setLiveSyncControl(nullptr);
        ui::setInProcessLiveSyncService(nullptr);
    }
    StoryWindow *open(Device &d, const QString &key) const
    {
        use(d);
        if (QAction *act = d.w->findChild<QAction *>(key))
            act->trigger();
        StoryWindow *s = StoryWindow::existing(d.w->project());
        if (s) {
            until([&] { return s->who()->pending() == 0; });
            s->reloadNow();
        }
        return s;
    }
};
