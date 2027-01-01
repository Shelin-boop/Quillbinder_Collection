#include "SetupPage.h"

#include "AppInfo.h"
#include "core/translation/Wire.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QSet>
#include <QStringTokenizer>

using namespace qb::collab;

namespace qbns {

namespace {

constexpr char kCookie[] = "quillbinder-server";
constexpr qint64 kLittle = 2'000'000'000; // less free space than this is said on the page

QString e(const QString &s) { return s.toHtmlEscaped(); }

// "name:port" -> "name" ("[::1]:80" -> "::1")
QString hostName(const QByteArray &host)
{
    const QString h = QString::fromLatin1(host);
    if (h.startsWith(QLatin1Char('[')))
        return h.mid(1, h.indexOf(QLatin1Char(']')) - 1);
    return h.section(QLatin1Char(':'), 0, 0);
}

QString idOf(const QString &what, const QString &id) { return what + QLatin1Char('-') + id; }

} // namespace

SetupPage::SetupPage(NasServer *server, Locks *locks, PagePassword *password, QObject *parent)
    : QObject(parent), m_server(server), m_locks(locks), m_password(password)
{
    (void)m_german.load(QStringLiteral(":/nas/translations/server_de.qm"));
    m_clock.start();
    m_now = [this] { return m_clock.elapsed(); };
}

// ---------------------------------------------------------------- who may ask

bool SetupPage::allowedFrom(const QHostAddress &from) { return qb::translation::isLocalAddress(from); }

bool SetupPage::allowedHost(const QByteArray &host)
{
    const QString h = hostName(host).toLower();
    if (h.isEmpty())
        return false;
    if (!QHostAddress(h).isNull() || !h.contains(QLatin1Char('.')))
        return true;
    for (const char *end : {".local", ".lan", ".home", ".internal", ".home.arpa", ".localdomain", ".fritz.box", ".speedport.ip"})
        if (h.endsWith(QLatin1String(end)))
            return true;
    return false;
}

QString SetupPage::addressIn(const QByteArray &host)
{
    const QHostAddress a(hostName(host));
    return a.protocol() == QAbstractSocket::IPv4Protocol && !a.isLoopback() ? a.toString() : QString();
}

bool SetupPage::ownForm(const HttpRequest &r)
{
    const QByteArray origin = r.header("origin"), host = r.header("host"), site = r.header("sec-fetch-site");
    // (every browser of today names the origin of a form that it sends; one that does not is refused)
    return !host.isEmpty() && (origin == "http://" + host || origin == "https://" + host) && (site.isEmpty() || site == "same-origin");
}

QString SetupPage::languageOf(const QByteArray &accept)
{
    QString best = QStringLiteral("en");
    double most = 0;
    for (const QByteArray &part : accept.left(500).toLower().split(',')) {
        const QList<QByteArray> p = part.split(';');
        const QByteArray name = p.first().trimmed().split('-').first();
        double q = 1;
        for (qsizetype i = 1; i < p.size(); ++i)
            if (const QByteArray v = p.at(i).trimmed(); v.startsWith("q="))
                q = v.mid(2).toDouble();
        if ((name == "de" || name == "en") && q > most) {
            most = q;
            best = QString::fromLatin1(name);
        }
    }
    return best;
}

SetupPage::Session *SetupPage::sessionOf(const HttpRequest &r)
{
    const qint64 now = m_now();
    m_sessions.removeIf([&](const auto &it) { return now - it.value().used > kSessionMs; });
    const auto it = m_sessions.find(r.cookie(kCookie));
    if (it == m_sessions.end())
        return nullptr;
    it->used = now;
    return &it.value();
}

// ---------------------------------------------------------------- words

QString SetupPage::t(const char *text) const
{
    if (m_language == QLatin1String("de"))
        if (const QString g = m_german.translate("qbns::SetupPage", text); !g.isEmpty())
            return g;
    return QString::fromUtf8(text);
}

// The messages of Live Sync and of the server are made when something happens, not when the page is shown: from now on in the language of whoever
// looks at the page.
void SetupPage::useLanguage(const QString &language)
{
    if (language == m_installed)
        return;
    m_installed = language;
    QCoreApplication::removeTranslator(&m_program);
    QCoreApplication::removeTranslator(&m_qt);
    QCoreApplication::removeTranslator(&m_german);
    if (language != QLatin1String("de"))
        return;
    QCoreApplication::installTranslator(&m_german);
    if (m_qt.load(QStringLiteral(":/nas/translations/qt_de.qm")))
        QCoreApplication::installTranslator(&m_qt);
    if (m_program.load(QStringLiteral(":/nas/translations/quillbinder_de.qm")))
        QCoreApplication::installTranslator(&m_program);
}

QString SetupPage::when(const QDateTime &at) const { return at.toString(QStringLiteral("yyyy-MM-dd HH:mm")); }

QString SetupPage::size(qint64 bytes) const
{
    const QLocale l(m_language == QLatin1String("de") ? QLocale::German : QLocale::English);
    return l.formattedDataSize(bytes, 1, QLocale::DataSizeSIFormat);
}

// ---------------------------------------------------------------- answers

HttpAnswer SetupPage::page(const QString &body, bool live) const
{
    HttpAnswer a;
    a.body = QStringLiteral("<!DOCTYPE html>\n<html lang=\"%1\">\n<head>\n<meta charset=\"utf-8\">\n"
                            "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n<title>Quillbinder Server</title>\n"
                            "<link rel=\"icon\" href=\"/icon.svg\">\n<link rel=\"stylesheet\" href=\"/page.css\">\n</head>\n<body>\n<main>\n%2</main>\n%3"
                            "</body>\n</html>\n")
                 .arg(m_language, body, live ? QStringLiteral("<script src=\"/page.js\"></script>\n") : QString())
                 .toUtf8();
    return a;
}

HttpAnswer SetupPage::refused(int status, const char *text) const
{
    HttpAnswer a = page(QStringLiteral("<header><img src=\"/icon.svg\" alt=\"\"><div><h1>Quillbinder Server</h1></div></header>\n<section><p>%1</p>"
                                       "<p><a href=\"/\">%2</a></p></section>\n").arg(e(t(text)), e(t(QT_TR_NOOP("Back to the page")))), false);
    a.status = status;
    return a;
}

HttpAnswer SetupPage::go(const QByteArray &where) const
{
    HttpAnswer a;
    a.status = 303;
    a.type = "text/plain; charset=utf-8";
    a.headers.append({"Location", where});
    return a;
}

HttpAnswer SetupPage::handle(const HttpRequest &r)
{
    m_language = languageOf(r.header("accept-language"));
    if (!allowedFrom(r.from))
        return refused(403, QT_TR_NOOP("This page answers only in the home network."));
    if (!allowedHost(r.header("host")))
        return refused(403, QT_TR_NOOP("Open this page by the address of the NAS in your home network, for example http://192.168.1.20:50575."));
    m_address = addressIn(r.header("host"));
    const bool post = r.method == "POST";
    if (!post) {
        if (r.path == "/health") {
            const bool ok = m_server->service() && m_server->service()->isRunning();
            HttpAnswer a;
            a.status = ok ? 200 : 503;
            a.type = "text/plain; charset=utf-8";
            a.body = ok ? "ok\n" : "not running\n";
            return a;
        }
        for (const auto &[path, file, type] : {std::tuple{"/page.css", ":/nas/page.css", "text/css; charset=utf-8"},
                                               {"/page.js", ":/nas/page.js", "text/javascript; charset=utf-8"},
                                               {"/icon.svg", ":/nas/icon.svg", "image/svg+xml"}})
            if (r.path == path) {
                QFile f((QString::fromLatin1(file)));
                HttpAnswer a;
                a.type = type;
                if (f.open(QIODevice::ReadOnly))
                    a.body = f.readAll();
                return a;
            }
    } else if (!ownForm(r)) {
        return refused(403, QT_TR_NOOP("This form was not sent by this page. Nothing was done."));
    }
    if (post && r.path == "/login")
        return login(r);
    Session *s = sessionOf(r);
    if (!s) {
        if (r.path == "/")
            return loginPage(QString(), 200);
        if (r.path == "/live" || r.path == "/locks/live" || r.path == "/locks/tokens")
            return refused(403, QT_TR_NOOP("Log in first."));
        return post ? go("/") : refused(404, QT_TR_NOOP("There is no such page."));
    }
    useLanguage(m_language);
    if (post) {
        if (!sameBytes(r.form.value(QStringLiteral("token")).toLatin1(), s->token))
            return refused(403, QT_TR_NOOP("This form was not sent by this page. Nothing was done."));
        return action(r, *s);
    }
    if (r.path == "/live") {
        HttpAnswer a;
        a.body = live(*s).toUtf8();
        return a;
    }
    if (r.path == "/locks/live") {
        HttpAnswer a;
        a.body = locksLive(*s).toUtf8();
        return a;
    }
    if (r.path == "/locks/tokens") {
        HttpAnswer a;
        a.body = tokensLive(*s).toUtf8();
        return a;
    }
    if (r.path == "/locks") {
        m_locks->askForKeys();
        return page(locksForm(*s), true);
    }
    if (r.path != "/")
        return refused(404, QT_TR_NOOP("There is no such page."));
    if (m_locks->setUpResult() == Locks::SetUpResult::Done)
        s->typed.clear(); // (the locks are set up: their page begins anew the next time)
    QString body = QStringLiteral("<header><img src=\"/icon.svg\" alt=\"\"><div><h1>%1</h1><span class=\"soft\">Quillbinder Server %2</span></div>%3</header>\n")
                       .arg(e(m_server->config().name), e(QStringLiteral(QB_APP_VERSION)), button(*s, "/logout", t(QT_TR_NOOP("Log Out"))));
    body += QStringLiteral("<p id=\"away\" class=\"note\" role=\"alert\">%1</p>\n").arg(e(t(QT_TR_NOOP("The server does not answer now. This page tries again by itself."))));
    if (!s->note.isEmpty())
        body += QStringLiteral("<p id=\"note\" class=\"note\" role=\"status\">%1</p>\n").arg(e(s->note));
    s->note.clear();
    body += QStringLiteral("<div id=\"live\">\n%1</div>\n").arg(live(*s));
    body += QStringLiteral("<footer><p>%1</p><p>%2</p></footer>\n")
                .arg(e(t(QT_TR_NOOP("This page is not encrypted. Use it in your home network only, and never open its port to the internet."))),
                     e(t(QT_TR_NOOP("The server keeps your projects and makes backups on this NAS. Keep a copy of the backups in a second place as well."))));
    return page(body, true);
}

// ---------------------------------------------------------------- the login

HttpAnswer SetupPage::loginPage(const QString &problem, int status) const
{
    QString body = QStringLiteral("<header><img src=\"/icon.svg\" alt=\"\"><div><h1>Quillbinder Server</h1></div></header>\n<section>\n");
    if (!problem.isEmpty())
        body += QStringLiteral("<p id=\"problem\" class=\"bad\" role=\"alert\">%1</p>\n").arg(e(problem));
    body += QStringLiteral("<form method=\"post\" action=\"/login\"><label for=\"password\">%1</label>"
                           "<input type=\"password\" id=\"password\" name=\"password\" autocomplete=\"current-password\" required autofocus>"
                           "<div class=\"row\"><button class=\"main\" type=\"submit\">%2</button></div></form>\n<p class=\"soft\">%3</p>\n</section>\n")
                .arg(e(t(QT_TR_NOOP("Password"))), e(t(QT_TR_NOOP("Log In"))),
                     e(t(QT_TR_NOOP("It is the password that you set for the container (QUILLBINDER_PASSWORD, at least 8 characters). If you set none, the "
                                    "server made one: it stands in the container's log."))));
    HttpAnswer a = page(body, false);
    a.status = status;
    return a;
}

HttpAnswer SetupPage::login(const HttpRequest &r)
{
    const qint64 now = m_now();
    if (const qint64 wait = m_limit.waitMs(r.from, now); wait > 0) {
        HttpAnswer a = loginPage(t(QT_TR_NOOP("Too many wrong passwords. Try again in %1 min.")).arg((wait + 59999) / 60000), 429);
        a.headers.append({"Retry-After", QByteArray::number((wait + 999) / 1000)});
        return a;
    }
    if (!m_password->check(r.form.value(QStringLiteral("password")))) {
        m_limit.wrong(r.from, now);
        emit logged(QStringLiteral("A wrong password was typed on the setup page (from %1).").arg(r.from.toString()));
        return loginPage(t(QT_TR_NOOP("This is not the password.")), 403);
    }
    m_limit.right(r.from);
    m_password->used();
    while (m_sessions.size() >= kMaxSessions) { // (the one that was not used for longest goes)
        auto old = m_sessions.begin();
        for (auto it = m_sessions.begin(); it != m_sessions.end(); ++it)
            if (it->used < old->used)
                old = it;
        m_sessions.erase(old);
    }
    const QByteArray id = randomToken();
    m_sessions.insert(id, {randomToken(), now, QString()});
    HttpAnswer a = go("/");
    a.headers.append({"Set-Cookie", QByteArray(kCookie) + '=' + id + "; Path=/; Max-Age=" + QByteArray::number(kSessionMs / 1000) + "; HttpOnly; SameSite=Strict"});
    return a;
}

// ---------------------------------------------------------------- the buttons

HttpAnswer SetupPage::action(const HttpRequest &r, Session &s)
{
    const auto field = [&](const char *name) { return r.form.value(QString::fromLatin1(name)); };
    if (r.path == "/logout") {
        m_sessions.remove(r.cookie(kCookie)); // (`s` is gone)
        HttpAnswer a = go("/");
        a.headers.append({"Set-Cookie", QByteArray(kCookie) + "=; Path=/; Max-Age=0; HttpOnly; SameSite=Strict"});
        return a;
    }
    if (m_server->isEnding()) {
        s.note = t(QT_TR_NOOP("The server is being stopped."));
        return go("/");
    }
    Service *service = m_server->service();
    if (r.path == "/pair") {
        m_server->letDeviceIn();
    } else if (r.path == "/pair/stop") {
        m_server->stopPairing();
    } else if (r.path == "/pair/yes" || r.path == "/pair/no") {
        if (!m_server->answerCode(field("code"), r.path == "/pair/yes"))
            s.note = t(QT_TR_NOOP("These digits do not count any more. Let the device in again."));
    } else if (r.path == "/device/remove") {
        QString name;
        for (const DeviceStatus &d : service->statusModel()->devices())
            if (d.deviceId == field("device"))
                name = d.name;
        if (!name.isEmpty()) {
            m_server->removeDevice(field("device"));
            if (!m_server->isLeaving(field("device"))) {
                emit logged(QStringLiteral("The device \"%1\" was removed on the setup page.").arg(name));
                s.note = t(QT_TR_NOOP("\"%1\" was removed.")).arg(name);
            }
        }
    } else if (r.path.startsWith("/locks/")) {
        return locksAction(r, s);
    } else if (r.path == "/project/backup") {
        if (Service *with = hostOf(field("project"))->service(); with->isHosting(field("project")))
            with->statusActions()->requestBackup(field("project"));
    } else if (r.path == "/project/old/delete") {
        QString why;
        NasServer *vault = m_locks ? m_locks->vault() : nullptr;
        if (vault && vault->deleteOldVersion(field("project"), &why))
            s.note = t(QT_TR_NOOP("The old version was deleted."));
        else
            s.note = t(QT_TR_NOOP("The old version could not be deleted. %1")).arg(why);
    } else if (r.path == "/project/host") {
        QString why;
        if (hostOf(field("project"))->giveLead(field("project"), field("device"), &why))
            s.note = t(QT_TR_NOOP("Hosting is being transferred."));
        else {
            emit logged(QStringLiteral("Hosting could not be transferred: %1").arg(why));
            s.note = t(QT_TR_NOOP("Hosting could not be transferred. The device has to be connected, with a complete copy of the project."));
        }
    } else {
        return refused(404, QT_TR_NOOP("There is no such page."));
    }
    return go("/");
}

QString SetupPage::button(const Session &s, const char *path, const QString &text, const QHash<QString, QString> &fields, bool main) const
{
    QString h = QStringLiteral("<form method=\"post\" action=\"%1\"><input type=\"hidden\" name=\"token\" value=\"%2\">")
                    .arg(QLatin1String(path), QString::fromLatin1(s.token));
    for (auto it = fields.begin(); it != fields.end(); ++it)
        h += QStringLiteral("<input type=\"hidden\" name=\"%1\" value=\"%2\">").arg(e(it.key()), e(it.value()));
    return h + QStringLiteral("<button type=\"submit\"%1>%2</button></form>").arg(main ? QStringLiteral(" class=\"main\"") : QString(), e(text));
}

// ---------------------------------------------------------------- what changes while the page is open

QString SetupPage::live(const Session &s) const
{
    return pairing(s) + devices(s) + projects(s) + locks(s) + space() + messages();
}

QString SetupPage::pairing(const Session &s) const
{
    QString h = QStringLiteral("<section id=\"pairing\">\n<h2>%1</h2>\n").arg(e(t(QT_TR_NOOP("Let a Device In"))));
    const QString device = e(m_server->pairDevice());
    const auto p = [&](const QString &html, const char *kind = nullptr) {
        h += kind ? QStringLiteral("<p class=\"%1\">%2</p>\n").arg(QLatin1String(kind), html) : QStringLiteral("<p>%1</p>\n").arg(html);
    };
    switch (m_server->pairState()) {
    case NasServer::PairState::Closed:
        switch (m_server->pairResult()) {
        case NasServer::PairResult::None:
            break;
        case NasServer::PairResult::LetIn:
            p(e(t(QT_TR_NOOP("\"%1\" was let in."))).arg(device), "good");
            break;
        case NasServer::PairResult::Differ:
            p(e(t(QT_TR_NOOP("The device was not let in, because the digits differed on the two sides. Try again. If they differ again, somebody else may be "
                             "between the two devices: do not go on in this network."))), "bad");
            break;
        case NasServer::PairResult::Failed:
            p(e(t(QT_TR_NOOP("The device was not let in: the connection ended, or nobody answered in time. Try again."))), "bad");
            break;
        case NasServer::PairResult::TooOften:
            p(e(t(QT_TR_NOOP("This was tried too often in a short time. Wait ten minutes, then try again."))), "bad");
            break;
        }
        p(e(t(QT_TR_NOOP("A device that is let in can open and change every project on this server that is not encrypted, and it can put projects on the "
                         "server. Let in only your own devices. Of an encrypted project it sees only the title until one of the devices that have access to "
                         "the project lets it in there."))));
        h += QStringLiteral("<div class=\"row\">%1</div>\n").arg(button(s, "/pair", t(QT_TR_NOOP("Let a Device In")), {}, true));
        break;
    case NasServer::PairState::Waiting: {
        // (a server that was not let in yet does not tell the network its name: the list on the device shows its address)
        const quint16 port = m_server->service()->port();
        const bool usual = port == net::TlsServer::kPreferredPort;
        if (m_address.isEmpty()) {
            p(e(t(QT_TR_NOOP("Now, within two minutes, open Quillbinder on the device: File > Options > Live Sync > Pair a Device... The list there shows this server by "
                             "the address of this NAS, not by its name, until the device is let in. Pick it and press Pair With Selected Device."))));
            p(e(t(QT_TR_NOOP("If this server is not in the list, press Connect by Address... there and type the address of this NAS, the one in the address line of this "
                             "browser (without http:// and without the number after the colon)."))), "soft");
            if (!usual)
                p(e(t(QT_TR_NOOP("Add :%1 to that address, because this server uses another port than usual."))).arg(port), "soft");
        } else {
            p(e(t(QT_TR_NOOP("Now, within two minutes, open Quillbinder on the device: File > Options > Live Sync > Pair a Device... The list there shows this server by "
                             "its address, %1, not by its name, until the device is let in. Pick it and press Pair With Selected Device."))).arg(e(m_address)));
            p(e(t(QT_TR_NOOP("If it is not in the list, press Connect by Address... there and type %1."))).arg(e(usual ? m_address : m_address + QLatin1Char(':') + QString::number(port))),
              "soft");
        }
        h += QStringLiteral("<div class=\"row\">%1</div>\n").arg(button(s, "/pair/stop", t(QT_TR_NOOP("Stop"))));
        break;
    }
    case NasServer::PairState::Compare: {
        const QString code = m_server->pairCode();
        p(e(t(QT_TR_NOOP("\"%1\" wants in. Does it show these same six digits now?"))).arg(device));
        h += QStringLiteral("<p class=\"code\" id=\"code\">%1</p>\n").arg(e(code));
        h += QStringLiteral("<div class=\"row\">%1%2</div>\n")
                 .arg(button(s, "/pair/yes", t(QT_TR_NOOP("They Match")), {{QStringLiteral("code"), code}}, true),
                      button(s, "/pair/no", t(QT_TR_NOOP("They Do Not Match")), {{QStringLiteral("code"), code}}));
        break;
    }
    case NasServer::PairState::Answered:
        p(e(t(QT_TR_NOOP("Now press Codes Match on \"%1\" as well."))).arg(device));
        break;
    }
    return h + QStringLiteral("</section>\n");
}

QString SetupPage::devices(const Session &s) const
{
    QString h = QStringLiteral("<section id=\"devices\">\n<h2>%1</h2>\n").arg(e(t(QT_TR_NOOP("Devices"))));
    const QList<DeviceStatus> all = m_server->service()->statusModel()->devices();
    if (all.isEmpty())
        return h + QStringLiteral("<p class=\"soft\">%1</p>\n</section>\n").arg(e(t(QT_TR_NOOP("No device was let in yet."))));
    // (a device that has only encrypted projects here is connected with the server's second name)
    QSet<QString> there;
    if (const NasServer *v = m_locks->vault(); v && v->service())
        for (const DeviceStatus &d : v->service()->statusModel()->devices())
            if (d.online)
                there.insert(d.deviceId);
    // (0.112.1: a device that was let in is not yet one that may open the encrypted projects)
    QSet<QString> without, older;
    if (m_locks->state() == Locks::State::Open && m_locks->box().namesDevices())
        for (const Locks::Device &d : m_locks->devices())
            if (!d.allowed)
                (d.own.fingerprint.isEmpty() ? older : without).insert(d.id); // (0.113.0: a device with a key of its own needs no tick to write)
    h += QStringLiteral("<ul>\n");
    for (const DeviceStatus &d : all) {
        const bool online = d.online || there.contains(d.deviceId);
        h += QStringLiteral("<li><h3>%1</h3><p class=\"%2\">%3</p>").arg(e(d.name), online ? QStringLiteral("good") : QStringLiteral("soft"),
                                                                         e(online ? t(QT_TR_NOOP("Connected")) : t(QT_TR_NOOP("Not connected now"))));
        if (without.contains(d.deviceId))
            h += QStringLiteral("<p class=\"soft\">%1</p>").arg(e(t(QT_TR_NOOP("It cannot open the locks. If it should, press Change the Locks... below, and tick it."))));
        else if (older.contains(d.deviceId))
            h += QStringLiteral("<p class=\"soft\">%1</p>").arg(e(t(QT_TR_NOOP("It gets no encrypted projects. If it should, press Change the Locks... below, and tick it."))));
        if (m_server->isLeaving(d.deviceId)) {
            h += QStringLiteral("<p>%1</p></li>\n").arg(e(t(QT_TR_NOOP("It is being removed. It hosts a project just now, and gives it back to this server first. That takes a minute or two."))));
            continue;
        }
        h += QStringLiteral("<div class=\"row\"><details id=\"%1\"><summary>%2</summary><p>%3</p>%4</details></div></li>\n")
                 .arg(e(idOf(QStringLiteral("remove"), d.deviceId)), e(t(QT_TR_NOOP("Remove..."))),
                      e(t(QT_TR_NOOP("The device then gets no more changes from this server, and the server takes none from it. The copies it has stay on it. If it was "
                                     "stolen, take its access to the encrypted projects away as well: in Quillbinder, on one of your own devices, under File > Options "
                                     "> Encryption > Devices..."))),
                      button(s, "/device/remove", t(QT_TR_NOOP("Remove This Device")), {{QStringLiteral("device"), d.deviceId}}));
    }
    return h + QStringLiteral("</ul>\n</section>\n");
}

NasServer *SetupPage::hostOf(const QString &project) const
{
    NasServer *v = m_locks->vault();
    return v && v->service() && v->service()->projectUuids().contains(project) ? v : m_server;
}

QString SetupPage::projects(const Session &s) const
{
    QString h = QStringLiteral("<section id=\"projects\">\n<h2>%1</h2>\n").arg(e(t(QT_TR_NOOP("Projects")))), list;
    projectsOf(s, m_server, &list);
    if (m_locks->vault())
        projectsOf(s, m_locks->vault(), &list);
    const bool closed = m_locks->state() == Locks::State::Closed && m_locks->hasProjects();
    if (!list.isEmpty())
        h += QStringLiteral("<ul>\n") + list + QStringLiteral("</ul>\n");
    else if (!closed)
        h += QStringLiteral("<p class=\"soft\">%1</p>\n")
                 .arg(e(t(QT_TR_NOOP("There is no project here yet. Open one in Quillbinder on a device that was let in, and choose Put on the Server... in the menu of the "
                                     "Live Sync button under the binder."))));
    if (closed)
        h += QStringLiteral("<p class=\"soft\">%1</p>\n").arg(e(t(QT_TR_NOOP("The encrypted projects are listed here when their locks are open."))));
    for (const auto &[title, device] : m_server->encryptedOffers()) {
        // (one that is on its way to the server for encrypted projects is offered to both: that is no news)
        if (m_locks->state() == Locks::State::Open)
            continue;
        h += QStringLiteral("<p class=\"bad\">%1</p>\n")
                 .arg(e(m_locks->state() == Locks::State::NotSetUp
                            ? t(QT_TR_NOOP("\"%1\" on \"%2\" is encrypted. It stays there until you set up the locks for encrypted projects (below)."))
                            : t(QT_TR_NOOP("\"%1\" on \"%2\" is encrypted. It stays there while the locks of this server are closed.")))
                          .arg(e(title), e(device)));
    }
    return h + QStringLiteral("</section>\n");
}

void SetupPage::projectsOf(const Session &s, NasServer *server, QString *list) const
{
    Service *service = server->service();
    if (!service || !service->isRunning())
        return;
    QString &h = *list;
    const QList<ProjectStatus> all = service->statusModel()->projects();
    const QList<NasServer::OldVersion> old = server->config().vault ? server->oldVersions() : QList<NasServer::OldVersion>();
    for (const ProjectStatus &p : all) {
        h += QStringLiteral("<li><h3>%1</h3>").arg(e(p.title));
        if (server->config().vault)
            h += QStringLiteral("<p class=\"soft\">%1</p>").arg(e(t(QT_TR_NOOP("Encrypted"))));
        const auto line = [&](const QString &text, const char *kind) { h += QStringLiteral("<p class=\"%1\">%2</p>").arg(QLatin1String(kind), e(text)); };
        const Authority *a = service->authority(p.uuid);
        const bool moving = a && a->handoverRunning();
        QString host = p.hostName;
        if (a)
            if (const Member *m = a->membership().find(a->host()))
                host = m->name;
        if (moving) {
            line(t(QT_TR_NOOP("Hosting is being transferred.")), "soft");
        } else if (p.thisDeviceHosts() && service->isHosting(p.uuid)) {
            int there = 0;
            for (const ParticipantStatus &q : p.participants)
                there += q.online && !q.thisDevice;
            if (p.state == ShareState::Problem)
                line(p.problemText.isEmpty() ? t(QT_TR_NOOP("There is a problem. See the messages below.")) : p.problemText, "bad");
            else
                line(t(QT_TR_NOOP("This server hosts it. Connected devices: %1")).arg(there), "good");
        } else if (p.state == ShareState::Problem && p.problemText.startsWith(QLatin1String("NO_ACCESS"))) {
            line(t(QT_TR_NOOP("\"%1\" hosts it and gives this server no access. The project leaves this page in a moment.")).arg(host), "soft");
        } else if (p.state == ShareState::Problem && p.problemText.startsWith(QLatin1String("UNKNOWN_PROJECT"))) {
            line(t(QT_TR_NOOP("\"%1\" does not share it any more. The copy here is as it was the last time.")).arg(host), "soft");
        } else if (p.state == ShareState::Problem && p.problemText.startsWith(QLatin1String("UNSUPPORTED_VERSION"))) {
            line(t(QT_TR_NOOP("\"%1\" hosts it with another version of Quillbinder. Update both to the same version.")).arg(host), "bad");
        } else if (p.state == ShareState::Problem) {
            line(p.problemText.isEmpty() ? t(QT_TR_NOOP("There is a problem. See the messages below.")) : p.problemText, "bad");
        } else {
            const ClientSession *c = service->clientSession(p.uuid);
            // (0.116.0: not the session of a copy that goes on by itself. Before, the page said "up to date" a few seconds after the host was switched off)
            const bool ready = c && !service->worksAlone(p.uuid) && c->state() == ClientSession::State::Ready;
            if (!ready)
                line(t(QT_TR_NOOP("\"%1\" hosts it and cannot be reached now. The copy here is as it was the last time.")).arg(host), "soft");
            else if (!c->replicaReady())
                line(t(QT_TR_NOOP("\"%1\" hosts it. The copy for this server is being made.")).arg(host), "soft");
            else
                line(t(QT_TR_NOOP("\"%1\" hosts it. The copy here is up to date.")).arg(host), "good");
        }
        if (!moving && server->waitsForReaders(p.uuid))
            line(t(QT_TR_NOOP("What you ticked does not count for this project yet, because \"%1\" hosts it just now. After a start of the server, the server gets it back "
                              "within a minute or two. If that does not happen, choose Transfer Hosting... on \"%1\".")).arg(host), "soft");
        if (const Service::Sealing x = service->sealing(p.uuid); x.running && x.total > 0) // (0.112.1: a device was ticked, or is not any more)
            line((server->hasOwnKeys(p.uuid) ? t(QT_TR_NOOP("It is being encrypted once more with its new key: %1 of %2 files"))
                                             : t(QT_TR_NOOP("It is being encrypted once more for the devices that you ticked: %1 of %2 files")))
                     .arg(x.done).arg(x.total), "soft");
        // the backup: only the host makes them, in its own backup folder
        if (p.thisDeviceHosts()) {
            const QString last = p.backup.lastSuccess.isValid() ? t(QT_TR_NOOP("Last backup: %1")).arg(when(p.backup.lastSuccess)) : t(QT_TR_NOOP("There is no backup yet."));
            switch (p.backup.state) {
            case BackupStatus::Running:
                line(t(QT_TR_NOOP("A backup is being made...")), "soft");
                break;
            case BackupStatus::Waiting:
            case BackupStatus::Incomplete:
            case BackupStatus::Failed:
                line(last, "soft");
                line(t(QT_TR_NOOP("The last backup did not work as it should: %1")).arg(p.backup.detail), "bad");
                break;
            default:
                line(last, "soft");
            }
            const QStringList ready = server->readyToLead(p.uuid);
            QString give = QStringLiteral("<p>%1</p>").arg(
                e(t(QT_TR_NOOP("The device you choose then hosts the project, also while this server runs, and makes its backups. The server keeps a copy that follows. Do this "
                               "before you take a project off the server."))));
            if (ready.isEmpty()) {
                give += QStringLiteral("<p class=\"soft\">%1</p>").arg(e(t(QT_TR_NOOP("No device with a complete copy of this project is connected now."))));
            } else {
                const QString choice = idOf(QStringLiteral("to"), p.uuid);
                give += QStringLiteral("<form method=\"post\" action=\"/project/host\"><input type=\"hidden\" name=\"token\" value=\"%1\"><input type=\"hidden\" "
                                       "name=\"project\" value=\"%2\"><label for=\"%3\">%4</label><select id=\"%3\" name=\"device\">")
                            .arg(QString::fromLatin1(s.token), e(p.uuid), e(choice), e(t(QT_TR_NOOP("Device"))));
                for (const QString &d : ready) {
                    const Member *m = a ? a->membership().find(d) : nullptr;
                    give += QStringLiteral("<option value=\"%1\">%2</option>").arg(e(d), e(m ? m->name : d));
                }
                give += QStringLiteral("</select><div class=\"row\"><button type=\"submit\">%1</button></div></form>").arg(e(t(QT_TR_NOOP("Transfer Hosting"))));
            }
            h += QStringLiteral("<div class=\"row\">%1<details id=\"%2\"><summary>%3</summary>%4</details></div>")
                     .arg(button(s, "/project/backup", t(QT_TR_NOOP("Back Up Now")), {{QStringLiteral("project"), p.uuid}}),
                          e(idOf(QStringLiteral("host"), p.uuid)), e(t(QT_TR_NOOP("Transfer Hosting..."))), give);
        }
        // the copy of before the project got keys of its own (0.113.0)
        for (const NasServer::OldVersion &o : old)
            if (o.uuid == p.uuid)
                h += QStringLiteral("<p>%1</p><div class=\"row\"><details id=\"%2\"><summary>%3</summary><p>%4</p>%5</details></div>")
                         .arg(e(t(QT_TR_NOOP("The old version of this project, from before it got keys of its own, is still on the NAS (%1).")).arg(when(o.at))),
                              e(idOf(QStringLiteral("old"), p.uuid)), e(t(QT_TR_NOOP("Delete the Old Version..."))),
                              e(t(QT_TR_NOOP("Do this when you have opened the project in Quillbinder and everything is there. The old version cannot be brought back. The "
                                             "project itself and its backups stay."))),
                              button(s, "/project/old/delete", t(QT_TR_NOOP("Delete the Old Version")), {{QStringLiteral("project"), p.uuid}}));
        h += QStringLiteral("</li>\n");
    }
}

QString SetupPage::space() const
{
    QString h = QStringLiteral("<section id=\"space\">\n<h2>%1</h2>\n").arg(e(t(QT_TR_NOOP("Space on the NAS"))));
    const auto folder = [&](const char *name, const QString &path) {
        const NasServer::Space s = NasServer::spaceOf(path);
        h += QStringLiteral("<p>%1</p>\n").arg(e(t(name)).arg(s.free < 0 ? QStringLiteral("?") : e(size(s.free)), s.total < 0 ? QStringLiteral("?") : e(size(s.total))));
        if (!s.writable)
            h += QStringLiteral("<p class=\"bad\">%1</p>\n")
                     .arg(e(t(QT_TR_NOOP("The server cannot write to this folder. Check that it is there, and that the user of the container (PUID and PGID) may write to it."))));
        else if (s.free >= 0 && s.free < kLittle)
            h += QStringLiteral("<p class=\"bad\">%1</p>\n")
                     .arg(e(t(QT_TR_NOOP("There is little space left. When the NAS is full the server takes no more changes; the devices then keep them until there is space again."))));
    };
    folder(QT_TR_NOOP("Projects: %1 free of %2"), m_server->config().data);
    folder(QT_TR_NOOP("Backups: %1 free of %2"), m_server->config().backups);
    return h + QStringLiteral("</section>\n");
}

QString SetupPage::messages() const
{
    const QList<NasServer::Notice> all = m_server->notices();
    if (all.isEmpty())
        return QString();
    QString h = QStringLiteral("<section id=\"messages\">\n<h2>%1</h2>\n<ul>\n").arg(e(t(QT_TR_NOOP("Messages"))));
    for (auto it = all.crbegin(); it != all.crend(); ++it)
        h += QStringLiteral("<li><span class=\"soft\">%1</span><br>%2</li>\n").arg(e(when(it->at)), e(it->text));
    return h + QStringLiteral("</ul>\n</section>\n");
}

} // namespace qbns
