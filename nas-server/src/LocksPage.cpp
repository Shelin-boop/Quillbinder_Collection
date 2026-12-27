// The setup page's part on the locks of the encrypted projects (0.112.0): what the first page says about them, and the page /locks, where
// they are chosen.
#include "SetupPage.h"

#include <algorithm>

namespace qbns {

namespace {
QString e(const QString &s) { return s.toHtmlEscaped(); }
QString para(const QString &text, const char *kind = "") // (text: escaped here)
{
    return *kind ? QStringLiteral("<p class=\"%1\">%2</p>\n").arg(QLatin1String(kind), e(text)) : QStringLiteral("<p>%1</p>\n").arg(e(text));
}
// "AB12 CD34 ..." : the start is enough to tell two keys apart
QString shortPrint(const QString &fingerprint)
{
    QString s;
    for (int i = 0; i < 16 && i < fingerprint.size(); i += 4)
        s += (i ? QStringLiteral(" ") : QString()) + fingerprint.mid(i, 4);
    return s;
}
} // namespace

QString SetupPage::fileText(Locks::FileState s) const
{
    switch (s) {
    case Locks::FileState::NotLooked: return t(QT_TR_NOOP("The server is looking for the key file."));
    case Locks::FileState::There: return t(QT_TR_NOOP("The key file is there."));
    case Locks::FileState::OtherFile: return t(QT_TR_NOOP("There is a file, but it is not the key file of these locks."));
    case Locks::FileState::NoAddress: return t(QT_TR_NOOP("This is not an address of a file. Examples: \\\\192.168.1.1\\folder\\quillbinder-key.txt or http://192.168.1.1/quillbinder-key.txt"));
    case Locks::FileState::NotAtHome: return t(QT_TR_NOOP("This address is not in the home network. The key file has to lie on a device of the home network."));
    case Locks::FileState::NotReached: return t(QT_TR_NOOP("The device with the key file does not answer. It may be switched off."));
    case Locks::FileState::NotLetIn: return t(QT_TR_NOOP("The device with the key file does not accept the user name and the password."));
    case Locks::FileState::NoFile: return t(QT_TR_NOOP("The device answers, but the key file is not there."));
    case Locks::FileState::Failed: break;
    }
    return t(QT_TR_NOOP("The key file could not be read."));
}

QString SetupPage::deviceText(const QString &state) const
{
    if (state == QLatin1String("asking"))
        return t(QT_TR_NOOP("asks you, on its screen"));
    if (state == QLatin1String("refused"))
        return t(QT_TR_NOOP("was told not to open the locks"));
    if (state == QLatin1String("locked"))
        return t(QT_TR_NOOP("needs the passphrase of your key first"));
    if (state == QLatin1String("nokey"))
        return t(QT_TR_NOOP("does not have your key"));
    return t(QT_TR_NOOP("answered"));
}

QString SetupPage::locks(const Session &s) const
{
    QString h = QStringLiteral("<section id=\"locks\">\n<h2>%1</h2>\n").arg(e(t(QT_TR_NOOP("Encrypted Projects"))));
    const auto link = [&](const QString &text, bool main) {
        return QStringLiteral("<a class=\"button%1\" href=\"/locks\">%2</a>").arg(main ? QStringLiteral(" main") : QString(), e(text));
    };
    const LockBox &box = m_locks->box();
    const bool devices = box.has(LockBox::kDevices), file = box.has(LockBox::kFile);
    const auto told = [&](bool emergency) {
        QString l;
        for (const auto &[name, state] : m_locks->deviceStates(emergency))
            if (state != QLatin1String("given"))
                l += QStringLiteral("<li>%1: %2</li>\n").arg(e(name), e(deviceText(state)));
        return l.isEmpty() ? l : QStringLiteral("<ul>\n%1</ul>\n").arg(l);
    };
    switch (m_locks->state()) {
    case Locks::State::NotSetUp:
        h += para(t(QT_TR_NOOP("This server can host encrypted projects as well. They need locks first: things outside of this NAS that have to be there before the server can read "
                               "these projects. A stolen NAS then shows nothing of their texts.")));
        h += QStringLiteral("<div class=\"row\">%1</div>\n").arg(link(t(QT_TR_NOOP("Set Up Locks...")), false));
        break;
    case Locks::State::Lost:
        h += para(t(QT_TR_NOOP("The file with the locks is gone or damaged, so the server cannot open the encrypted projects. They lie in the data folder as they were. Your devices "
                               "have their own copies, and you can go on writing there.")),
                  "bad");
        h += para(t(QT_TR_NOOP("If you have a copy of the data folder, stop the container, put the file encrypted/locks.json back, and start it again. If not, set up new locks: the "
                               "folder is then kept under another name. After that, remove this server on each device, pair it again, and put the encrypted projects on the server "
                               "once more.")));
        h += QStringLiteral("<div class=\"row\">%1</div>\n").arg(link(t(QT_TR_NOOP("Set Up New Locks...")), false));
        break;
    case Locks::State::Closing:
        h += para(t(QT_TR_NOOP("They are being closed: the server hands the projects over to your devices and saves.")), "soft");
        break;
    case Locks::State::Closed: {
        h += QStringLiteral("<p class=\"bad\" id=\"closed\">%1</p>\n").arg(e(t(QT_TR_NOOP("Closed. The server cannot read them until every lock is open. On your devices you can go on writing."))));
        h += QStringLiteral("<ul>\n");
        if (devices) {
            h += QStringLiteral("<li><h3>%1</h3>").arg(e(t(QT_TR_NOOP("Your own devices"))));
            if (m_locks->isThere(LockBox::kDevices))
                h += para(t(QT_TR_NOOP("Open")), "good");
            else
                h += para(t(QT_TR_NOOP("The server waits for one of your devices that has your key. Start Quillbinder there, with Live Sync switched on. If nothing happens within a minute, press Start Now "
                                    "there on the page File > Options > Live Sync.")), "soft") + told(false);
            h += QStringLiteral("</li>\n");
        }
        if (file) {
            h += QStringLiteral("<li><h3>%1</h3>").arg(e(t(QT_TR_NOOP("Key file"))));
            if (m_locks->isThere(LockBox::kFile))
                h += para(t(QT_TR_NOOP("Open")), "good");
            else
                h += para(fileText(m_locks->fileState()), "soft") + para(t(QT_TR_NOOP("The server looks for it once a minute: %1")).arg(box.place().address), "soft");
            h += QStringLiteral("</li>\n");
        }
        h += QStringLiteral("</ul>\n");
        if (m_locks->isEmergencyAsked()) {
            h += QStringLiteral("<p id=\"emergency\"><strong>%1</strong></p>\n")
                     .arg(e(t(QT_TR_NOOP("Emergency Opening: go to one of your devices that has your key (or the recovery key), and press Allow there. Quillbinder has to run on it, with Live "
                                             "Sync switched on. If it asks nothing within a minute, press Start Now there on the page File > Options > Live Sync."))));
            h += told(true);
            h += QStringLiteral("<div class=\"row\">%1</div>\n").arg(button(s, "/locks/emergency/stop", t(QT_TR_NOOP("Stop"))));
        } else {
            h += QStringLiteral("<div class=\"row\"><details id=\"emergency-details\"><summary>%1</summary>%2%3</details></div>\n")
                     .arg(e(t(QT_TR_NOOP("Emergency Opening..."))),
                          para(t(QT_TR_NOOP("For the case that a lock is lost: the key file is gone for good, or its device is broken. One of your devices with your key is asked once, and "
                                            "the server then opens the encrypted projects without the locks, until it starts again. Set up new locks in that time."))),
                          button(s, "/locks/emergency", t(QT_TR_NOOP("Ask My Devices"))));
        }
        break;
    }
    case Locks::State::Open:
        if (m_locks->byEmergency()) {
            h += para(t(QT_TR_NOOP("Open, by an Emergency Opening. The locks count again when the server starts the next time. If one of them is lost, set up new locks now.")), "bad");
        } else {
            h += QStringLiteral("<p class=\"good\" id=\"open\">%1</p>\n").arg(e(t(QT_TR_NOOP("Open. The server hosts your encrypted projects."))));
            QStringList l;
            if (devices)
                l << t(QT_TR_NOOP("your own devices"));
            if (file)
                l << t(QT_TR_NOOP("the key file"));
            h += para(t(QT_TR_NOOP("Locks: %1")).arg(l.join(QStringLiteral(" + "))), "soft");
            if (file && m_locks->fileState() != Locks::FileState::There)
                h += para(fileText(m_locks->fileState()) + QLatin1Char(' ')
                              + t(QT_TR_NOOP("Last seen: %1. When it is gone for ten minutes, the server closes the encrypted projects.")).arg(when(m_locks->fileSeen())),
                          "bad");
        }
        if (!Locks::isMemoryKept())
            h += para(t(QT_TR_NOOP("A note on safety: the NAS may write parts of the server's memory to its drive (swap). To rule that out, add the lines \"ulimits\" of the current compose "
                                   "text to yours.")),
                      "soft");
        h += QStringLiteral("<div class=\"row\">%1</div>\n").arg(link(t(QT_TR_NOOP("Change the Locks...")), false));
        break;
    }
    return h + QStringLiteral("</section>\n");
}

// ---------------------------------------------------------------- /locks

QString SetupPage::locksLive(const Session &s) const
{
    QString h;
    m_locks->askForKeys(); // (goes on as long as the page is open)
    const Locks::SetUpResult r = m_locks->setUpResult();
    if (!s.typed.isEmpty()) {
        switch (r) {
        case Locks::SetUpResult::None:
            break;
        case Locks::SetUpResult::Running:
            h += para(t(QT_TR_NOOP("The server is looking for the key file...")), "soft");
            break;
        case Locks::SetUpResult::Done:
            return QStringLiteral("<p class=\"good\" id=\"done\">%1</p>\n<div class=\"row\"><a class=\"button\" href=\"/\">%2</a></div>\n")
                .arg(e(t(QT_TR_NOOP("The locks are set up, and they are open. In Quillbinder, choose Put on the Server... for each encrypted project that this server should host."))),
                     e(t(QT_TR_NOOP("Back to the page"))));
        case Locks::SetUpResult::NoLock:
            h += para(t(QT_TR_NOOP("Choose at least one lock.")), "bad");
            break;
        case Locks::SetUpResult::NoKeys:
            h += para(t(QT_TR_NOOP("Choose your key. If none is listed, see the words below.")), "bad");
            break;
        case Locks::SetUpResult::FileNotRead:
            h += para(fileText(m_locks->setUpFile()), "bad");
            break;
        case Locks::SetUpResult::OtherFile:
            h += para(t(QT_TR_NOOP("There is a file at this address, but it is not a key file of Quillbinder. Download one here, and put it there unchanged.")), "bad");
            break;
        case Locks::SetUpResult::StillOpenOnly:
            h += para(t(QT_TR_NOOP("The locks can be changed only while they are open.")), "bad");
            break;
        case Locks::SetUpResult::Failed:
            h += para(t(QT_TR_NOOP("That did not work. The container's log says why.")), "bad");
            break;
        }
    }
    QList<Locks::Keys> keys = m_locks->keysThere();
    const LockBox &box = m_locks->box();
    if (m_locks->state() == Locks::State::Open
        && std::none_of(keys.begin(), keys.end(), [&](const Locks::Keys &k) { return k.writer.fingerprint == box.writer().fingerprint; }))
        keys.prepend({QString(), box.writer(), box.recovery()});
    h += QStringLiteral("<h2>%1</h2>\n").arg(e(t(QT_TR_NOOP("Your key"))));
    if (keys.isEmpty())
        return h
            + para(t(QT_TR_NOOP("The server asks your devices for the public part of your key. None has answered yet. Start Quillbinder on a device that was let in and has your keys "
                                "(File > Options > Encryption), and look at the page File > Options > Live Sync there: if it has the button Start Now, press it. The device appears here "
                                "by itself.")),
                   "soft");
    h += QStringLiteral("<label for=\"writer\">%1</label><select class=\"long\" id=\"writer\" name=\"writer\" form=\"set\">").arg(e(t(QT_TR_NOOP("The key that opens the locks"))));
    const QString chosen = s.typed.value(QStringLiteral("writer"));
    for (const Locks::Keys &k : std::as_const(keys))
        h += QStringLiteral("<option value=\"%1\"%2>%3</option>")
                 .arg(e(k.writer.fingerprint), k.writer.fingerprint == chosen ? QStringLiteral(" selected") : QString(),
                      e(QStringLiteral("%1, %2%3").arg(k.writer.name, shortPrint(k.writer.fingerprint), k.device.isEmpty() ? QString() : QStringLiteral(" (%1)").arg(k.device))));
    return h + QStringLiteral("</select>\n") + para(t(QT_TR_NOOP("Only the public part of the key is on the server. Your recovery key opens the locks in an emergency, too.")), "soft");
}

QString SetupPage::locksForm(const Session &s) const
{
    const LockBox &box = m_locks->box();
    const bool open = m_locks->state() == Locks::State::Open;
    const auto typed = [&](const char *name, const QString &otherwise) { return s.typed.isEmpty() ? otherwise : s.typed.value(QLatin1String(name)); };
    const QString on = QStringLiteral("1");
    const bool devices = typed("devices", !open || box.has(LockBox::kDevices) ? on : QString()) == on, file = typed("file", open && box.has(LockBox::kFile) ? on : QString()) == on;
    QString h = QStringLiteral("<header><img src=\"/icon.svg\" alt=\"\"><div><h1>%1</h1><span class=\"soft\">%2</span></div><a class=\"button\" href=\"/\">%3</a></header>\n")
                    .arg(e(t(QT_TR_NOOP("Locks for Encrypted Projects"))), e(m_server->config().name), e(t(QT_TR_NOOP("Back to the page"))));
    if (m_locks->state() == Locks::State::Closed || m_locks->state() == Locks::State::Closing)
        return h + QStringLiteral("<section>\n%1</section>\n").arg(para(t(QT_TR_NOOP("The locks can be changed only while they are open."))));
    h += QStringLiteral("<section>\n");
    h += para(t(QT_TR_NOOP("An encrypted project is readable for this server only while its locks are open. Choose what has to be there. If you choose both, both have to be there. "
                           "The locks count for all encrypted projects on this server; projects that are not encrypted go on without them.")));
    h += QStringLiteral("<form id=\"set\" method=\"post\" action=\"/locks/set\"><input type=\"hidden\" name=\"token\" value=\"%1\">\n").arg(QString::fromLatin1(s.token));
    h += QStringLiteral("<label class=\"choice\"><input type=\"checkbox\" name=\"devices\" value=\"1\"%1><span><strong>%2</strong><br>%3</span></label>\n")
             .arg(devices ? QStringLiteral(" checked") : QString(), e(t(QT_TR_NOOP("Your own devices"))),
                  e(t(QT_TR_NOOP("After every start of the server, one of your devices with your key opens this lock. In your home network it does so by itself; from elsewhere it asks you "
                                 "first. One device once is enough: it may be switched off afterward."))));
    h += QStringLiteral("<label class=\"choice\"><input type=\"checkbox\" name=\"file\" value=\"1\"%1><span><strong>%2</strong><br>%3</span></label>\n")
             .arg(file ? QStringLiteral(" checked") : QString(), e(t(QT_TR_NOOP("A key file on another device"))),
                  e(t(QT_TR_NOOP("A small file in a folder of another device in your home network: a router with a USB stick, a second NAS, a PC that is always on. While the server can read "
                                 "it, this lock is open. When it is gone for ten minutes, the server closes the encrypted projects; when it is back, it opens them by itself. Do not put "
                                 "it on this NAS."))));
    const LockBox::Place place = open ? box.place() : LockBox::Place();
    h += QStringLiteral("<div class=\"under\">\n<label for=\"address\">%1</label><input type=\"text\" class=\"long\" id=\"address\" name=\"address\" value=\"%2\" autocomplete=\"off\" "
                        "spellcheck=\"false\" placeholder=\"\\\\192.168.1.1\\folder\\quillbinder-key.txt\">\n")
             .arg(e(t(QT_TR_NOOP("Address of the file"))), e(typed("address", place.address)));
    h += QStringLiteral("<label for=\"user\">%1</label><input type=\"text\" id=\"user\" name=\"user\" value=\"%2\" autocomplete=\"off\" spellcheck=\"false\">\n")
             .arg(e(t(QT_TR_NOOP("User name (if the folder needs one)"))), e(typed("user", place.user)));
    h += QStringLiteral("<label for=\"filepassword\">%1</label><input type=\"password\" id=\"filepassword\" name=\"filepassword\" autocomplete=\"new-password\">\n")
             .arg(e(t(QT_TR_NOOP("Password"))));
    h += para(t(QT_TR_NOOP("The name and the password lie readable in the server's data folder. Best make a user of its own for this folder on the other device, with the right to read only.")), "soft")
        + QStringLiteral("</div>\n</form>\n");
    h += QStringLiteral("<div class=\"under\"><div class=\"row\">%1</div>\n%2</div>\n")
             .arg(button(s, "/locks/keyfile", t(QT_TR_NOOP("Download a New Key File"))),
                  para(t(QT_TR_NOOP("Download it first, and put it into the folder on the other device. Keep a second copy in a safe place, away from the NAS.")), "soft"));
    h += QStringLiteral("</section>\n<section>\n<div id=\"live\" data-from=\"/locks/live\">\n%1</div>\n").arg(locksLive(s));
    h += QStringLiteral("<div class=\"row\"><button class=\"main\" type=\"submit\" form=\"set\">%1</button></div>\n").arg(e(open ? t(QT_TR_NOOP("Change the Locks")) : t(QT_TR_NOOP("Set Up the Locks"))));
    return h + QStringLiteral("</section>\n<footer><p>%1</p></footer>\n")
                   .arg(e(t(QT_TR_NOOP("The locks protect a NAS that is switched off, stolen, or copied. They do not protect against somebody who gets into the running NAS while the locks are "
                                       "open."))));
}

HttpAnswer SetupPage::locksAction(const HttpRequest &r, Session &s)
{
    const auto field = [&](const char *name) { return r.form.value(QString::fromLatin1(name)); };
    if (r.path == "/locks/keyfile") {
        HttpAnswer a;
        a.type = "text/plain; charset=utf-8";
        a.body = LockBox::newKeyFile();
        a.headers.append(qMakePair(QByteArray("Content-Disposition"), QByteArray("attachment; filename=\"quillbinder-key.txt\"")));
        return a;
    }
    if (r.path == "/locks/emergency") {
        m_locks->askForEmergency();
        return go("/");
    }
    if (r.path == "/locks/emergency/stop") {
        m_locks->stopEmergency();
        return go("/");
    }
    if (r.path != "/locks/set")
        return refused(404, QT_TR_NOOP("There is no such page."));
    s.typed.clear();
    for (const char *name : {"devices", "file", "address", "user", "writer"})
        s.typed.insert(QLatin1String(name), field(name).trimmed());
    LockBox::Place place{field("address").trimmed(), field("user").trimmed(), field("filepassword")};
    // (the password is not shown again: when nothing but it is missing, the one that is kept counts)
    if (const LockBox::Place kept = m_locks->box().place(); place.password.isEmpty() && place.user == kept.user && place.address == kept.address)
        place.password = kept.password;
    m_locks->setUp(field("devices") == QLatin1String("1"), field("file") == QLatin1String("1"), place, field("writer"),
                   m_language == QLatin1String("de") ? QStringLiteral("(verschlüsselt)") : QStringLiteral("(encrypted)"));
    return go("/locks");
}

} // namespace qbns
