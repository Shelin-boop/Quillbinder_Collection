// The setup page's part on the locks of the encrypted projects (0.112.0): what the first page says about them, and the page /locks, where
// they are chosen.
#include "SetupPage.h"

#include <algorithm>

namespace qbns {

namespace {
const QString kDevice = QStringLiteral("device-"); // the names of the ticks: this and the device's id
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

QString SetupPage::tokenText() const
{
    switch (m_locks->tokenState()) {
    case Locks::TokenState::NotLooked: return t(QT_TR_NOOP("The server is looking for the token."));
    case Locks::TokenState::There: return t(QT_TR_NOOP("The token is there."));
    case Locks::TokenState::Other: return t(QT_TR_NOOP("The token answers, but it does not fit these locks any more. It may have been reset."));
    case Locks::TokenState::NotThere: break;
    }
    return t(QT_TR_NOOP("The token does not answer. It may have no power or no Wi-Fi."));
}

QString SetupPage::deviceText(const QString &state) const
{
    if (state == QLatin1String("asking"))
        return t(QT_TR_NOOP("asks you, on its screen"));
    if (state == QLatin1String("refused"))
        return t(QT_TR_NOOP("was told not to open the locks"));
    if (state == QLatin1String("locked"))
        return t(QT_TR_NOOP("needs the passphrase of its key first"));
    if (state == QLatin1String("nokey"))
        return t(QT_TR_NOOP("does not have the key that these locks know"));
    if (state == QLatin1String("old")) // 0.115.0
        return t(QT_TR_NOOP("has a version of Quillbinder that does not know this question. Update it to version 0.115 or later."));
    if (state.isEmpty())
        return t(QT_TR_NOOP("has not answered yet"));
    return t(QT_TR_NOOP("answered"));
}

// 0.115.0: the allowed devices are asked whether the locks may be changed. Whoever has the page open sees it, not only the one who asked for it.
QString SetupPage::changeAsked(const Session &s) const
{
    if (m_locks->setUpResult() != Locks::SetUpResult::Asking)
        return QString();
    QString h = QStringLiteral("<p id=\"change\"><strong>%1</strong></p>\n")
                    .arg(e(t(QT_TR_NOOP("Other locks were chosen, and nothing is changed yet: go to one of these devices, and press Allow there. Quillbinder has to run on it, with Live Sync "
                                        "switched on. If it asks nothing within a minute, press Start Now there on the page File > Options > Live Sync."))));
    if (const QStringList l = m_locks->changeAdds(); !l.isEmpty())
        h += para(t(QT_TR_NOOP("New devices that could open the locks then: %1")).arg(l.join(QStringLiteral(", "))));
    h += QStringLiteral("<ul>\n");
    for (const auto &[name, state] : m_locks->changeStates())
        h += QStringLiteral("<li>%1: %2</li>\n").arg(e(name), e(deviceText(state)));
    return h + QStringLiteral("</ul>\n<div class=\"row\">%1</div>\n").arg(button(s, "/locks/change/stop", t(QT_TR_NOOP("Do Not Change the Locks"))));
}

// 0.115.0: what helps when nobody can say yes, or open the locks, any more
QString SetupPage::startOver(const Session &s, const QStringList &names) const
{
    return QStringLiteral("<div class=\"row\"><details id=\"startover\"><summary>%1</summary>%2%3%4</details></div>\n")
        .arg(e(t(QT_TR_NOOP("No Allowed Device Is Left..."))),
             para((names.isEmpty() ? t(QT_TR_NOOP("Only for the case that every device that the locks allow is lost, broken, or was set up anew."))
                                   : t(QT_TR_NOOP("Only for the case that every device that the locks allow is lost, broken, or was set up anew: %1.")).arg(names.join(QStringLiteral(", "))))
                  + QLatin1Char(' ')
                  + t(QT_TR_NOOP("The server then closes the encrypted projects and sets them aside, with their locks, in a folder beside them. Nothing is deleted, and nobody can read them there. "
                                 "After that, set up new locks with the devices that you have now."))),
             para(t(QT_TR_NOOP("Then, on each of your devices, remove this server from the devices of Live Sync, pair it again, and put the encrypted projects on it once more. For a project "
                               "that is on none of your devices any more, restore its newest backup in Quillbinder: its six recovery words open it."))),
             button(s, "/locks/startover", t(QT_TR_NOOP("Set the Projects Aside"))));
}

QString SetupPage::locks(const Session &s) const
{
    QString h = QStringLiteral("<section id=\"locks\">\n<h2>%1</h2>\n").arg(e(t(QT_TR_NOOP("Encrypted Projects"))));
    const auto link = [&](const QString &text, bool main) {
        return QStringLiteral("<a class=\"button%1\" href=\"/locks\">%2</a>").arg(main ? QStringLiteral(" main") : QString(), e(text));
    };
    const LockBox &box = m_locks->box();
    const bool token = box.has(LockBox::kToken), devices = box.has(LockBox::kDevices), file = box.has(LockBox::kFile);
    QStringList names; // of the allowed devices
    for (const LockBox::Allowed &a : box.allowed())
        if (const QStringList l = m_locks->namesOf(a); !l.isEmpty())
            names << l;
        else if (box.namesDevices())
            names << t(QT_TR_NOOP("a device with the key %1")).arg(shortPrint(a.key().fingerprint));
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
        if (token) {
            h += QStringLiteral("<li><h3>%1</h3>").arg(e(t(QT_TR_NOOP("Token (ESP32)"))));
            if (m_locks->isThere(LockBox::kToken))
                h += para(t(QT_TR_NOOP("Open")), "good");
            else
                h += para(tokenText(), "soft") + para(t(QT_TR_NOOP("The server asks it once a minute.")), "soft");
            h += QStringLiteral("</li>\n");
        }
        if (devices) {
            h += QStringLiteral("<li><h3>%1</h3>").arg(e(t(QT_TR_NOOP("Your own devices"))));
            if (m_locks->isThere(LockBox::kDevices))
                h += para(t(QT_TR_NOOP("Open")), "good");
            else
                h += para(names.isEmpty() ? t(QT_TR_NOOP("The server waits for one of your devices that has your key.")) : t(QT_TR_NOOP("The server waits for one of these devices: %1.")).arg(names.join(QStringLiteral(", "))), "soft")
                    + para(t(QT_TR_NOOP("Any one of them is enough, and only this once: it may be switched off afterward. Start Quillbinder there, with Live Sync switched on. If nothing "
                                        "happens within a minute, press Start Now there on the page File > Options > Live Sync.")),
                           "soft")
                    + told(false);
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
                     .arg(e(t(QT_TR_NOOP("Emergency Opening: go to one of the devices that you allowed, and press Allow there. Quillbinder has to run on it, with Live Sync "
                                         "switched on. If it asks nothing within a minute, press Start Now there on the page File > Options > Live Sync."))));
            h += told(true);
            h += QStringLiteral("<div class=\"row\">%1</div>\n").arg(button(s, "/locks/emergency/stop", t(QT_TR_NOOP("Stop"))));
        } else {
            h += QStringLiteral("<div class=\"row\"><details id=\"emergency-details\"><summary>%1</summary>%2%3</details></div>\n")
                     .arg(e(t(QT_TR_NOOP("Emergency Opening..."))),
                          para(t(QT_TR_NOOP("For the case that a lock is lost: the token is broken, or the key file is gone for good. One of the devices that you allowed is asked once, and "
                                            "the server then opens the encrypted projects without the locks, until it starts again. Set up new locks in that time."))),
                          button(s, "/locks/emergency", t(QT_TR_NOOP("Ask My Devices"))));
            h += startOver(s, names);
        }
        break;
    }
    case Locks::State::Open:
        if (m_locks->byEmergency()) {
            h += para(t(QT_TR_NOOP("Open, by an Emergency Opening. The locks count again when the server starts the next time. If one of them is lost, set up new locks now.")), "bad");
        } else {
            h += QStringLiteral("<p class=\"good\" id=\"open\">%1</p>\n").arg(e(t(QT_TR_NOOP("Open. The server can read and host your encrypted projects."))));
            QStringList l;
            if (token)
                l << t(QT_TR_NOOP("the token"));
            if (devices)
                l << t(QT_TR_NOOP("your own devices"));
            if (file)
                l << t(QT_TR_NOOP("the key file"));
            h += para(t(QT_TR_NOOP("Locks: %1")).arg(l.join(QStringLiteral(" + "))), "soft");
            if (!box.namesDevices())
                h += para(t(QT_TR_NOOP("New: you can allow each of your devices with its own key, for example a tablet beside your PC. Press Change the Locks..., and tick the devices.")));
            else if (!names.isEmpty())
                h += para(t(QT_TR_NOOP("Allowed devices: %1. None of them has to stay on.")).arg(names.join(QStringLiteral(", "))), "soft");
            if (const QStringList gone = m_locks->removedButAllowed(); !gone.isEmpty())
                h += para(t(QT_TR_NOOP("Removed from this server, but the locks still know its key: %1. Press Change the Locks..., and then Change the Locks at the end of that page.")).arg(gone.join(QStringLiteral(", "))),
                          "bad");
            if (token && m_locks->tokenState() != Locks::TokenState::There && m_locks->tokenState() != Locks::TokenState::NotLooked)
                h += para(tokenText() + QLatin1Char(' ')
                              + t(QT_TR_NOOP("Last seen: %1. When it is gone for ten minutes, the server closes the encrypted projects.")).arg(when(m_locks->tokenSeen())),
                          "bad");
            if (file && m_locks->fileState() != Locks::FileState::There)
                h += para(fileText(m_locks->fileState()) + QLatin1Char(' ')
                              + t(QT_TR_NOOP("Last seen: %1. When it is gone for ten minutes, the server closes the encrypted projects.")).arg(when(m_locks->fileSeen())),
                          "bad");
        }
        if (!Locks::isMemoryKept())
            h += para(t(QT_TR_NOOP("A note on safety: the NAS may write parts of the server's memory to its drive (swap). To rule that out, add the lines \"ulimits\" of the current compose "
                                   "text to yours.")),
                      "soft");
        h += changeAsked(s);
        h += QStringLiteral("<div class=\"row\">%1</div>\n").arg(link(t(QT_TR_NOOP("Change the Locks...")), false));
        h += startOver(s, names);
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
    h += changeAsked(s);
    if (!s.typed.isEmpty()) {
        switch (r) {
        case Locks::SetUpResult::None:
        case Locks::SetUpResult::Asking:
            break;
        case Locks::SetUpResult::Running:
            h += para(s.typed.value(QStringLiteral("file")).isEmpty() ? t(QT_TR_NOOP("The server asks the token...")) : t(QT_TR_NOOP("The server is looking for the locks...")), "soft");
            break;
        case Locks::SetUpResult::Done:
            return QStringLiteral("<p class=\"good\" id=\"done\">%1</p>\n<div class=\"row\"><a class=\"button\" href=\"/\">%2</a></div>\n")
                .arg(e(t(QT_TR_NOOP("The locks are set up, and they are open. In Quillbinder, choose Put on the Server... for each encrypted project that this server should host."))),
                     e(t(QT_TR_NOOP("Back to the page"))));
        case Locks::SetUpResult::NoLock:
            h += para(t(QT_TR_NOOP("Choose at least one lock.")), "bad");
            break;
        case Locks::SetUpResult::NoKeys:
            h += para(t(QT_TR_NOOP("Tick at least one of your devices. If none can be ticked, see the words below.")), "bad");
            break;
        case Locks::SetUpResult::NoToken:
            h += para(t(QT_TR_NOOP("No token is paired yet. Press Look for a Token above.")), "bad");
            break;
        case Locks::SetUpResult::TokenNotThere:
            h += para(t(QT_TR_NOOP("The token does not answer. Nothing was changed. Is it plugged in, and is its light off?")), "bad");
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
        case Locks::SetUpResult::NobodyToAsk:
            h += para(t(QT_TR_NOOP("Nothing was changed. A change needs a yes on one of the devices that the locks allow so far, and none of them is paired with this server any more. Go back to "
                                   "the page: No Allowed Device Is Left... there says what you can do.")),
                      "bad");
            break;
        case Locks::SetUpResult::Refused:
            h += para(t(QT_TR_NOOP("\"%1\" said no. The locks are as they were.")).arg(m_locks->refusedBy()), "bad");
            break;
        case Locks::SetUpResult::NoAnswer:
            h += para(t(QT_TR_NOOP("None of the allowed devices has said yes in time. The locks are as they were. Try it again when one of them is at hand.")), "bad");
            break;
        case Locks::SetUpResult::Failed:
            h += para(t(QT_TR_NOOP("That did not work. The container's log says why.")), "bad");
            break;
        }
    }
    h += QStringLiteral("<h2>%1</h2>\n").arg(e(t(QT_TR_NOOP("Your devices"))));
    const QList<Locks::Device> all = m_locks->devices();
    if (all.isEmpty())
        return h + para(t(QT_TR_NOOP("No device was let in yet. Go back to the page, and press Let a Device In.")), "soft");
    h += para(t(QT_TR_NOOP("Tick every device that may open the locks. Each one does it with its own key."))
              + QLatin1Char(' ')
              + t(QT_TR_NOOP("None of them has to stay on. If you chose that lock, any one of them is needed once after a start of the server, and that can be the tablet in your hand.")));
    h += QStringLiteral("<div id=\"allowed\">\n");
    for (const Locks::Device &d : all) {
        const QString key = t(QT_TR_NOOP("Its key: %1")).arg(shortPrint(d.key().fingerprint));
        QString text = d.name.isEmpty() ? t(QT_TR_NOOP("The locks know this key already, but its device has not answered yet. To see which one it is, start Quillbinder there. Without "
                                                       "this tick, that device cannot open the locks any more."))
            : d.newKey               ? key + QStringLiteral(". ") + t(QT_TR_NOOP("This is a new key. It counts as soon as you press Change the Locks."))
            : d.canBeAllowed()       ? key
            : d.keyless              ? t(QT_TR_NOOP("It has no key, so it cannot be ticked. Update Quillbinder there to version 0.113 or later: it then makes a key by itself."))
                                     : t(QT_TR_NOOP("It has not told its key yet, so it cannot be ticked. Start Quillbinder there, and look at the page File > Options > Live Sync: if it has "
                                                    "the button Start Now, press it."));
        const QString name = d.name.isEmpty() ? QStringLiteral("%1, %2").arg(d.writer.name, shortPrint(d.writer.fingerprint)) : d.name;
        const bool on = s.typed.isEmpty() ? d.allowed : s.typed.value(kDevice + d.id) == QLatin1String("1");
        h += QStringLiteral("<label class=\"choice%1\"><input type=\"checkbox\" form=\"set\" id=\"%2\" name=\"%2\" value=\"1\"%3><span><strong>%4</strong><br>%5</span></label>\n")
                 .arg(d.canBeAllowed() ? QString() : QStringLiteral(" soft"), e(kDevice + d.id), !d.canBeAllowed() ? QStringLiteral(" disabled") : on ? QStringLiteral(" checked") : QString(),
                      e(name), e(text));
    }
    return h + QStringLiteral("</div>\n")
        + para(t(QT_TR_NOOP("A device without a tick cannot open the locks. It can still write in an encrypted project, when one of your devices lets it in "
                            "there. Only projects that were encrypted before version 0.113, and that have not been changed over since, are for the ticked "
                            "devices alone. Only the public parts of the keys are on the server.")),
               "soft");
}

// The tokens: a part of the page of its own that is asked for again, like the keys. Its buttons send the whole form, so that nothing typed is lost.
QString SetupPage::tokensLive(const Session &) const
{
    const auto press = [&](const char *path, const char *id, const QString &text, const QString &value = QString()) {
        return QStringLiteral("<button type=\"submit\" form=\"set\" formaction=\"%1\" id=\"%2\" name=\"which\" value=\"%3\">%4</button>")
            .arg(QLatin1String(path), QLatin1String(id) + value, e(value), e(text));
    };
    QString h, l;
    bool news = false;
    for (const Locks::TokenView &v : m_locks->tokens()) {
        const QString name = v.token.name();
        news = news || v.isNew || v.off;
        QString state = t(QT_TR_NOOP("The server has not asked it yet."));
        if (v.off)
            state = t(QT_TR_NOOP("Comes off the list."));
        else if (v.state == Locks::TokenState::There)
            state = t(QT_TR_NOOP("It is there."));
        else if (v.state == Locks::TokenState::NotThere)
            state = v.seen.isValid() ? t(QT_TR_NOOP("It does not answer. Last seen: %1")).arg(when(v.seen)) : t(QT_TR_NOOP("It does not answer."));
        else if (v.state == Locks::TokenState::Other)
            state = t(QT_TR_NOOP("It answers, but it does not fit these locks any more. Take it off the list, or pair it again."));
        l += QStringLiteral("<li><h3>%1</h3><p class=\"%2\">%3</p><div class=\"row\">%4</div></li>\n")
                 .arg(e(t(QT_TR_NOOP("Token %1")).arg(name)), v.state == Locks::TokenState::There && !v.off ? QStringLiteral("good") : QStringLiteral("soft"), e(state),
                      v.off ? press("/locks/token/keep", "keep", t(QT_TR_NOOP("Keep It")), name) : press("/locks/token/off", "off", t(QT_TR_NOOP("Take Off the List")), name));
    }
    if (!l.isEmpty())
        h += QStringLiteral("<ul id=\"tokens\">\n%1</ul>\n").arg(l);
    if (news && m_locks->state() == Locks::State::Open)
        h += para(t(QT_TR_NOOP("This counts as soon as you press Change the Locks at the end of the page.")), "bad");
    switch (m_locks->pairing()) {
    case TokenLink::Pairing::Looking:
        return h
            + QStringLiteral("<p id=\"looking\"><strong>%1</strong></p>\n<div class=\"row\">%2</div>\n")
                  .arg(e(t(QT_TR_NOOP("Now press the button BOOT on the token, briefly. Its light then blinks quickly, and the server finds it within a few seconds."))),
                       press("/locks/token/stop", "stop", t(QT_TR_NOOP("Stop"))));
    case TokenLink::Pairing::Done:
        if (!m_locks->pairedNow().isEmpty())
            h += QStringLiteral("<p class=\"good\" id=\"paired\">%1</p>\n").arg(e(t(QT_TR_NOOP("The token %1 is paired. Its light stays on for five seconds.")).arg(m_locks->pairedNow())));
        break;
    case TokenLink::Pairing::Several:
        h += para(t(QT_TR_NOOP("More than one token answered, so none was taken. Look once more, and press the button on one token only. If you did that, somebody else is answering in your "
                               "network: do not go on then.")),
                  "bad");
        break;
    case TokenLink::Pairing::NotFound:
        h += para(t(QT_TR_NOOP("No token answered within two minutes. Is its light off or blinking slowly? If it flashes twice a second, it has no Wi-Fi: look at the name and the "
                               "password in its program. A guest Wi-Fi does not work, because the token cannot be reached from the NAS there.")),
                  "bad");
        break;
    case TokenLink::Pairing::NoNetwork:
        h += para(t(QT_TR_NOOP("The server cannot send anything into the network at the moment.")), "bad");
        break;
    case TokenLink::Pairing::None:
        break;
    }
    return h
        + QStringLiteral("<div class=\"row\">%1</div>\n")
              .arg(press("/locks/token/look", "look", l.isEmpty() ? t(QT_TR_NOOP("Look for a Token")) : t(QT_TR_NOOP("Look for a Spare Token"))));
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
    h += para(t(QT_TR_NOOP("An encrypted project is readable for this server only while its locks are open. Choose what has to be there. If you choose more than one, all of them have to be there. "
                           "The locks count for all encrypted projects on this server; projects that are not encrypted go on without them.")));
    h += QStringLiteral("<form id=\"set\" method=\"post\" action=\"/locks/set\"><input type=\"hidden\" name=\"token\" value=\"%1\">\n").arg(QString::fromLatin1(s.token));
    const bool token = typed("board", open && box.has(LockBox::kToken) ? on : QString()) == on;
    h += QStringLiteral("<label class=\"choice\"><input type=\"checkbox\" name=\"board\" value=\"1\"%1><span><strong>%2</strong><br>%3</span></label>\n")
             .arg(token ? QStringLiteral(" checked") : QString(), e(t(QT_TR_NOOP("A token (ESP32)"))),
                  e(t(QT_TR_NOOP("A small board with a chip, on a USB charger anywhere in your home network. While it answers, this lock is open. When it is gone for ten minutes, the server "
                                 "closes the encrypted projects; when it is back, it opens them by itself. Do not leave it beside this NAS. With more than one token, one of them is "
                                 "enough: the others are spare ones."))));
    h += QStringLiteral("<div class=\"under\">\n<div class=\"live\" id=\"live-tokens\" data-from=\"/locks/tokens\">\n%1</div>\n").arg(tokensLive(s));
    h += QStringLiteral("<label for=\"tokenaddress\">%1</label><input type=\"text\" id=\"tokenaddress\" name=\"tokenaddress\" value=\"%2\" autocomplete=\"off\" "
                        "spellcheck=\"false\" placeholder=\"192.168.1.50\">\n</div>\n")
             .arg(e(t(QT_TR_NOOP("Address of the token (only if it is not found by itself)"))), e(typed("tokenaddress", QString())));
    h += QStringLiteral("<label class=\"choice\"><input type=\"checkbox\" name=\"devices\" value=\"1\"%1><span><strong>%2</strong><br>%3</span></label>\n")
             .arg(devices ? QStringLiteral(" checked") : QString(), e(t(QT_TR_NOOP("Your own devices"))),
                  e(t(QT_TR_NOOP("After every start of the server, any one of the devices that you tick below opens this lock. In your home network it does so by itself; from elsewhere it asks "
                                 "you first. One device once is enough: it may be switched off afterward."))));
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
    if (open)
        h += para(t(QT_TR_NOOP("A change needs a yes: press the button, then Allow on one of the devices that the locks allow so far. The password of this page alone changes nothing.")), "soft");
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
    if (r.path == "/locks/change/stop") {
        m_locks->stopChange();
        return go("/locks");
    }
    if (r.path == "/locks/startover") {
        m_locks->startOver();
        return go("/");
    }
    const bool tokens = r.path.startsWith("/locks/token/");
    if (r.path != "/locks/set" && !tokens)
        return refused(404, QT_TR_NOOP("There is no such page."));
    s.typed.clear();
    for (const char *name : {"board", "tokenaddress", "devices", "file", "address", "user"})
        s.typed.insert(QLatin1String(name), field(name).trimmed());
    QStringList allowed;
    for (auto it = r.form.constBegin(); it != r.form.constEnd(); ++it)
        if (it.key().startsWith(kDevice) && it.value() == QLatin1String("1")) {
            s.typed.insert(it.key(), it.value());
            allowed << it.key().mid(kDevice.size());
        }
    if (tokens) {
        if (r.path == "/locks/token/look") {
            s.typed.insert(QStringLiteral("board"), QStringLiteral("1"));
            m_locks->pairToken(field("tokenaddress").trimmed());
        } else if (r.path == "/locks/token/stop") {
            m_locks->stopPairing();
        } else if (r.path == "/locks/token/off" || r.path == "/locks/token/keep") {
            m_locks->takeOff(field("which"), r.path == "/locks/token/off");
        } else {
            return refused(404, QT_TR_NOOP("There is no such page."));
        }
        return go("/locks");
    }
    LockBox::Place place{field("address").trimmed(), field("user").trimmed(), field("filepassword")};
    // (the password is not shown again: when nothing but it is missing, the one that is kept counts)
    if (const LockBox::Place kept = m_locks->box().place(); place.password.isEmpty() && place.user == kept.user && place.address == kept.address)
        place.password = kept.password;
    m_locks->setUp(field("board") == QLatin1String("1"), field("devices") == QLatin1String("1"), field("file") == QLatin1String("1"), place, allowed,
                   m_language == QLatin1String("de") ? QStringLiteral("(verschlüsselt)") : QStringLiteral("(encrypted)"));
    return go("/locks");
}

} // namespace qbns
