#pragma once
// What the two suites of 0.115.0 around Quillbinder Server share (v0115n, v0115j): the server with its page and its locks, a PC of this process, and a
// tablet with keys of its own.
#include "nas_locks_fixture.h"

#include "core/crypto/Vault.h"

#define QS(x) QStringLiteral(x)

#ifdef QB_NAS_SERVER
// The server, a PC of this process and a tablet with keys of its own; both are let in, and the PC alone is ticked in the locks
struct Home {
    Server s;
    Browser b;
    LocksForm f;
    Dev desk;
    Changes changes;
    FarDev tablet;
    Made m;
    QString server, uuid, err;
    explicit Home(const QString &tmp, const QList<QPair<QString, QString>> &more = {}) : s(tmp + QS("/nas")), f{b}, desk(tmp, QS("Desk")), tablet(tmp, QS("Tablet"))
    {
        s.env = {{QS("QUILLBINDER_PASSWORD"), QS("page password")}, {QS("QB_TEST_NAS_VAULT_PORT"), QString::number(freePort())}, {QS("QB_TEST_NAS_LOOK_MS"), QS("300")}, {QS("QB_TEST_NAS_GONE_MS"), QS("2500")}};
        s.env += more;
        b.port = s.page;
        changes.of(desk.svc.get());
        changes.say.clear();
        tablet.run("changes", {{QS("say"), QString()}});
        m = makeProject(tmp + QS("/mine"), QS("Night Ferry"));
        check(crypto::encryptFolder(m.folder, keys().pair(), {}, &err), QS("(an encrypted project)"), [&] { return err; });
        check(start() && letIn(b, s, desk, &err) && tablet.letIn(b, s), QS("the server runs, and a PC and a tablet are let in"), [&] { return err + s.log; });
        server = desk.serverId();
    }
    bool start() { return s.start() && (b.cookie.clear(), b.login(QS("page password"))); }
    QString id() const { return desk.id->deviceId(); }
    QByteArray box() const { return readAll(s.data + QS("/encrypted/locks.json")); }
    // the form of the locks is filled in anew: these devices are ticked, and the button is pressed
    bool choose(const QStringList &ticked, const QString &file = QString())
    {
        b.get("/");
        b.get("/locks");
        return waitFor([&] {
            const auto there = f.boxes();
            return std::all_of(ticked.begin(), ticked.end(), [&](const QString &d) { return std::any_of(there.begin(), there.end(), [&](const auto &x) { return x.first.mid(7) == d; }); });
        }, 20000) && f.set(true, file, false, ticked);
    }
    bool done(int ms = 20000) { return waitFor([&] { return f.live().contains(QLatin1String("id=\"done\"")); }, ms); }
    bool asks(int ms = 20000) { return waitFor([&] { return b.live().contains(QLatin1String("id=\"change\"")); }, ms); }
    bool put(const QString &folder = QString())
    {
        const QString f = folder.isEmpty() ? m.folder : folder;
        const bool ok = waitFor([&] { return desk.svc->vaultOf(desk.serverId()).open; }, 20000) && putOn(desk, f, &err);
        RegistryEntry e;
        desk.svc->registry()->findByFolder(f, &e);
        uuid = e.uuid;
        return ok;
    }
    QString copy(const QString &of = QString()) const
    {
        QDirIterator it(s.data + QS("/encrypted/projects/") + (of.isEmpty() ? uuid : of), {QS("*.quillbinder")}, QDir::Dirs);
        return it.hasNext() ? it.next() : QString();
    }
    bool sees(FarDev &d, int ms)
    {
        return waitFor([&] {
            d.run("fetch");
            pause(200);
            return d.state().value(QS("remote")).toArray().contains(uuid);
        }, ms);
    }
    QString says()
    {
        s.readLog();
        return b.live() + QLatin1Char('\n') + f.live() + QLatin1Char('\n') + s.log + QString::fromUtf8(QJsonDocument(changes.asked).toJson(QJsonDocument::Compact));
    }
    // the page as it stands, in both languages, for whoever looks at the pictures of a run: a file for the browser, everything that opens on it open
    void keepPage(const QString &name, const QByteArray &path = "/")
    {
        const QByteArray was = b.language, css = b.get("/page.css").body;
        for (const char *l : {"en", "de"}) {
            b.language = l;
            QByteArray html = b.get(path).body;
            html.replace("<link rel=\"stylesheet\" href=\"/page.css\">", "<style>" + css + "</style>").replace("<script src=\"/page.js\"></script>", "").replace("<details id=\"startover\"", "<details open id=\"startover\"");
            QFile out(outDir + QS("/v0115n-page-%1-%2.html").arg(name, QLatin1String(l)));
            check(html.contains("</html>") && out.open(QIODevice::WriteOnly) && out.write(html) == html.size(), QS("(the page \"%1\", %2)").arg(name, QLatin1String(l)));
        }
        b.language = was;
        b.get(path); // (the notices of the server are in the language of whoever looked last)
    }
    bool logged(const char *text) { return waitFor([&] { return s.readLog(), s.log.contains(QLatin1String(text)); }, 5000); }
};
// the text of a document as its file has it, the encryption taken off
[[maybe_unused]] static QByteArray textIn(const QString &folder, const QString &doc) { return qb::vault::readOrEmpty(folder + QS("/content/") + doc + QS("/text.md")); }
[[maybe_unused]] static QJsonArray askedOf(FarDev &d) { return d.run("changes").value(QS("asked")).toArray(); }
#endif // QB_NAS_SERVER
