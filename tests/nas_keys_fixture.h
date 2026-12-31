#pragma once
// What the suites share that put projects with keys of their own on a real server (0.113.0; out of v0113n_tests.cpp): the server with its locks and its page, and
// what the devices do with it. For a build with the server program (QB_NAS_SERVER).
#include "keys_here_fixture.h"
#include "nas_locks_fixture.h"

#include <QDirIterator>
#include <QRegularExpression>

static bool letInAt(Browser &b, Server &s, Far &d)
{
    if (b.press("/pair").status != 303 || !is(d.run("pair", {{QS("port"), int(s.port)}}), "ok"))
        return false;
    const QString code = text(d.run("code"), "code");
    QString shown;
    waitFor([&] {
        static const QRegularExpression re(QS("id=\"code\">([0-9 ]+)<"));
        shown = re.match(b.live()).captured(1);
        return !shown.isEmpty();
    }, 3000);
    if (code.isEmpty() || shown != code)
        return false;
    b.press("/pair/yes", {{QS("code"), shown}});
    return is(d.run("confirm"), "ok");
}

// the server with its page; its locks: the devices that are ticked, and nothing else (or a key file)
struct Nas {
    Server s;
    Browser b;
    LocksForm f;
    explicit Nas(const QString &tmp) : s(tmp + QS("/nas")), f{b}
    {
        s.env = {{QS("QUILLBINDER_PASSWORD"), QS("page password")}, {QS("QB_TEST_NAS_VAULT_PORT"), QString::number(freePort())},
                 {QS("QB_TEST_NAS_LOOK_MS"), QS("300")}, {QS("QB_TEST_NAS_GONE_MS"), QS("2500")}};
        b.port = s.page;
    }
    bool start() { return s.start() && (b.cookie.clear(), b.login(QS("page password"))); }
    bool again() { return s.stop() >= 0 && start(); }
    bool lock(const QStringList &devices, const QString &file = QString())
    {
        b.get("/");
        b.get("/locks");
        return waitFor([&] {
            QStringList there;
            for (const auto &x : f.boxes())
                there << x.first.mid(7);
            return std::all_of(devices.begin(), devices.end(), [&](const QString &d) { return there.contains(d); });
        }, 20000) && f.set(file.isEmpty(), file, false, devices) && waitFor([&] { return f.live().contains(QLatin1String("id=\"done\"")); });
    }
    bool isOpen(int ms = 20000) { return waitFor([&] { return pageSays(b) == QLatin1String("open"); }, ms); }
    QString copy(const QString &uuid) const
    {
        QDirIterator it(s.data + QS("/encrypted/projects/") + uuid, {QS("*.quillbinder")}, QDir::Dirs);
        return it.hasNext() ? it.next() : QString();
    }
    bool hosts(const QString &title, int ms = 90000)
    {
        return waitFor([&] {
            const QString l = b.live();
            const int at = int(l.indexOf(QS("<h3>") + title));
            return at >= 0 && l.indexOf(QLatin1String("This server hosts it"), at) > 0 && l.indexOf(QLatin1String("This server hosts it"), at) < l.indexOf(QLatin1String("</li>"), at);
        }, ms);
    }
    QString says()
    {
        s.readLog();
        return b.live() + QLatin1Char('\n') + s.log;
    }
};

static QJsonObject put(Far &d, const QString &folder) { return d.run("put", {{QS("folder"), folder}}); }
static bool offered(Far &d, const QString &uuid, int ms = 15000)
{
    return waitFor([&] {
        d.run("fetch");
        pause(200);
        return d.run("server").value(QS("remote")).toObject().contains(uuid);
    }, ms);
}
static QString take(Far &d, const QString &uuid) { return text(d.run("take", {{QS("uuid"), uuid}}), "folder"); }
// the texts of a project, as they lie on the drive
static QMap<QString, QByteArray> contentOf(const QString &folder)
{
    QMap<QString, QByteArray> m;
    for (const QString &f : filesOf(folder))
        if (f.startsWith(QLatin1String("content/")))
            m.insert(f, readAll(folder + QLatin1Char('/') + f));
    return m;
}
// the owner lets a device in that this owner's device has never met: both show the same digits
static bool letInByDigits(Far &owner, Far &d, const QString &uuid, const pk::Right right)
{
    if (!asks(owner, uuid, d.id, 30000) || !is(owner.run("letin", {{QS("uuid"), uuid}, {QS("device"), d.id}, {QS("right"), pk::rightWord(right)}}), "ok"))
        return false;
    const auto code = [&](Far &x) { return x.state(uuid).value(QS("codes")).toArray().first().toObject().value(QS("code")).toString(); };
    QString a, b;
    if (!waitFor([&] { return !(a = code(owner)).isEmpty() && !(b = code(d)).isEmpty(); }) || a != b)
        return false;
    d.run("digits", {{QS("uuid"), uuid}, {QS("device"), owner.id}, {QS("same"), true}});
    owner.run("digits", {{QS("uuid"), uuid}, {QS("device"), d.id}, {QS("same"), true}});
    return isIn(d, uuid, 30000);
}
