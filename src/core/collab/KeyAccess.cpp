#include "core/collab/KeyAccess.h"

#include "core/SafeSave.h"
#include "core/collab/ClientSession.h"
#include "core/collab/HostSession.h"
#include "core/collab/ServerKeys.h"
#include "core/collab/Service.h"
#include "core/collab/net/PeerStore.h"
#include "core/crypto/ProjectCrypto.h"
#include "core/crypto/Vault.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>

namespace qb {
namespace collab {

namespace pk = crypto::projectkeys;
using crypto::ServerKey;
using net::DeviceIdentity;
using Right = pk::Right;
constexpr const char *KEYS = proto::T::KEYS;

namespace {
constexpr qsizetype kMostFile = 256 * 1024;   // one of the files with keys
constexpr int kMostFiles = 400;               // in one change (two for each device)
constexpr int kMostQuestions = 50;            // that wait at one project
constexpr qint64 kAskAgainMs = 30000;
constexpr int kKeyBusyMs = 250; // the key store is asked for the device's key just now: this often it is looked whether it has answered

QJsonObject toJson(const ServerKey &k)
{
    return {{QStringLiteral("device"), k.device}, {QStringLiteral("name"), k.name}, {QStringLiteral("fingerprint"), k.fingerprint},
            {QStringLiteral("publicKey"), QString::fromLatin1(k.publicKey)}, {QStringLiteral("proof"), QString::fromLatin1(k.proof.toBase64())}};
}
ServerKey cardOf(const QJsonValue &v)
{
    const QJsonObject o = v.toObject();
    ServerKey k;
    k.device = o.value(QStringLiteral("device")).toString().left(64);
    k.name = o.value(QStringLiteral("name")).toString().left(64).simplified();
    k.fingerprint = o.value(QStringLiteral("fingerprint")).toString().left(64).toUpper();
    k.publicKey = o.value(QStringLiteral("publicKey")).toString().left(16384).toLatin1();
    k.proof = QByteArray::fromBase64(o.value(QStringLiteral("proof")).toString().left(1024).toLatin1());
    return k;
}
QString b64(const QByteArray &b) { return QString::fromLatin1(b.toBase64()); }
QByteArray unb64(const QJsonValue &v)
{
    const QString s = v.toString();
    return s.size() > kMostFile * 2 ? QByteArray() : QByteArray::fromBase64(s.toLatin1());
}
QJsonObject toJson(const pk::Files &files)
{
    QJsonObject o; // (the second copy of each file is the same: it is made again on the other side)
    for (auto it = files.begin(); it != files.end(); ++it)
        if (!it.key().startsWith(QLatin1String("keys/copy/")))
            o.insert(it.key(), it.value().isNull() ? QJsonValue() : QJsonValue(b64(it.value())));
    return o;
}
bool filesOf(const QJsonValue &v, pk::Files *files)
{
    const QJsonObject o = v.toObject();
    if (o.isEmpty() || o.size() * 2 > kMostFiles)
        return false;
    for (auto it = o.begin(); it != o.end(); ++it) {
        if (!pk::isKeyFile(it.key()) || it.key().startsWith(QLatin1String("keys/copy/")))
            return false;
        QByteArray b;
        if (!it.value().isNull()) {
            b = unb64(it.value());
            if (b.isEmpty() || b.size() > kMostFile)
                return false;
        }
        files->insert(it.key(), b);
        files->insert(QStringLiteral("keys/copy/") + it.key().mid(5), b);
    }
    return true;
}
// what a device needs to take its access: the file, the project's own file, and who made it
QJsonObject accessJson(const pk::Info &info, const QString &folder, const QString &fingerprint)
{
    const QByteArray access = pk::accessFile(folder, fingerprint);
    if (access.isEmpty())
        return {};
    QJsonObject o{{QStringLiteral("set"), info.set}, {QStringLiteral("access"), b64(access)}, {QStringLiteral("project"), b64(pk::projectFileOf(folder))}};
    if (const pk::Device *by = info.find(pk::sealerOf(access)))
        o.insert(QStringLiteral("by"), toJson(by->card));
    return o;
}
} // namespace

// ================================================================== a link by way of the host

MeetLink::MeetLink(DeviceIdentity *self, const QByteArray &peerPublicKey, const QString &id, Post post, QObject *parent)
    : net::Link(parent), m_self(self), m_id(id), m_post(std::move(post))
{
    m_peer.publicKey = peerPublicKey;
    m_peer.pin = DeviceIdentity::pinOfPublicKey(peerPublicKey);
    m_peer.deviceId = DeviceIdentity::deviceIdOfPin(m_peer.pin);
    m_peer.trust = net::PeerInfo::Trust::Pairing;
}

QByteArray MeetLink::signedText(const QByteArray &frame, qint64 n, const QByteArray &from) const
{
    return "Quillbinder meeting 1\n" + m_id.toLatin1() + '\n' + from.toHex() + '\n' + QByteArray::number(n) + '\n' + frame;
}

bool MeetLink::send(const net::Frame &frame)
{
    bool ok = false;
    const QJsonObject o = frame.kind == net::Frame::Json ? frame.object(&ok) : QJsonObject();
    if (m_state != State::Ready || !ok)
        return false;
    const QByteArray bytes = QJsonDocument(o).toJson(QJsonDocument::Compact);
    QJsonObject m{{QStringLiteral("meet"), m_id}, {QStringLiteral("n"), double(++m_sent)}, {QStringLiteral("frame"), b64(bytes)},
                  {QStringLiteral("sig"), b64(m_self->sign(signedText(bytes, m_sent, m_self->pin())))}};
    if (m_sent == 1)
        m.insert(QStringLiteral("key"), b64(m_self->publicKeyDer()));
    return m_post(m);
}

void MeetLink::take(const QJsonObject &m)
{
    if (m_state != State::Ready || m.value(QStringLiteral("meet")).toString() != m_id)
        return;
    if (m.contains(QStringLiteral("end"))) { // (not signed: whoever carries the messages can end the connection anyway)
        code = m.value(QStringLiteral("end")).toString().left(40);
        m_state = State::Closed;
        emit stateChanged(m_state);
        emit closed(code);
        return;
    }
    const QByteArray bytes = unb64(m.value(QStringLiteral("frame")));
    const qint64 n = qint64(m.value(QStringLiteral("n")).toDouble());
    if (n != m_got + 1 || !DeviceIdentity::verify(m_peer.publicKey, signedText(bytes, n, m_peer.pin), unb64(m.value(QStringLiteral("sig"))))) {
        close(QStringLiteral("BAD_FRAME"));
        return;
    }
    m_got = n;
    emit frameReceived(net::Frame::json(QJsonDocument::fromJson(bytes).object()));
}

void MeetLink::close(const QString &c)
{
    if (m_state == State::Closed)
        return;
    code = c;
    m_state = State::Closed;
    m_post(QJsonObject{{QStringLiteral("meet"), m_id}, {QStringLiteral("end"), c}});
    emit stateChanged(m_state);
    emit closed(c);
}

// ================================================================== the class

KeyAccess::KeyAccess(Service *service) : QObject(service), s(service) {}

KeyAccess::~KeyAccess() = default;

QString KeyAccess::deviceName() const { return s->m_cfg.deviceName.isEmpty() ? s->m_id->name() : s->m_cfg.deviceName; }

QString KeyAccess::folderOf(const QString &uuid) const
{
    RegistryEntry e;
    return s->m_registry && s->m_registry->find(uuid, &e) ? e.folder : QString();
}

void KeyAccess::start()
{
    if (!crypto::available() || !s->m_cfg.keys)
        return;
    DeviceIdentity *id = s->m_id;
    pk::setOwnCard(id->deviceId(), deviceName(), [id, device = id->deviceId()](const QString &fingerprint) { return id->sign(serverkeys::proofText(device, fingerprint)); });
}

void KeyAccess::stop()
{
    while (!m_talks.empty())
        endTalk(m_talks.begin()->first);
    if (crypto::available() && s->m_cfg.keys && s->m_id && pk::ownCard().device == s->m_id->deviceId()) // (the identity goes with the service)
        pk::setOwnCard(s->m_id->deviceId(), deviceName(), [proof = pk::ownCard().proof, f = pk::deviceKey().fingerprint](const QString &x) { return x == f ? proof : QByteArray(); });
    m_questions.clear();
    m_asks.clear();
    m_waits.clear();
    m_needs.clear();
    m_sent.clear();
    m_talked.clear();
    m_cards.clear();
    m_expected.clear();
    m_tries.clear();
}

void KeyAccess::forget(const QString &uuid)
{
    for (auto it = m_talks.begin(); it != m_talks.end();) {
        const Key k = (it++)->first;
        if (k.first == uuid)
            endTalk(k);
    }
    m_questions.remove(uuid);
    m_expected.remove(uuid);
    m_needs.remove(uuid);
    m_cards.remove(uuid);
    m_tries.remove(uuid);
    m_talked.remove(uuid);
    if (m_asks.remove(uuid))
        emit asksChanged();
    if (m_waits.remove(uuid))
        emit waitChanged(uuid);
}

// a device that this one was paired with, by a person: not a server, which brings the messages of others
bool KeyAccess::isPaired(const QString &device, const QByteArray &identity, QByteArray *key) const
{
    for (const net::PeerRecord &r : s->m_peers->peers())
        if (r.deviceId() == device && !r.server && r.vaultOf.isEmpty() && !r.publicKey.isEmpty() && (identity.isEmpty() || identity == r.publicKey)) {
            if (key)
                *key = r.publicKey;
            return true;
        }
    return false;
}

bool KeyAccess::isOwnElsewhere(const QString &fingerprint) const
{
    for (const pk::Kept &k : pk::kept())
        if (k.right == Right::Own && !k.folder.isEmpty() && crypto::settingsOf(k.folder).keySet == k.set)
            if (const pk::Info i = pk::read(k.folder); i.ok)
                if (const pk::Device *d = i.find(fingerprint); d && d->right == Right::Own)
                    return true;
    return false;
}

bool KeyAccess::isMine(const QString &device) const
{
    for (const pk::Kept &k : pk::kept())
        if (k.right == Right::Own && !k.folder.isEmpty() && crypto::settingsOf(k.folder).keySet == k.set)
            if (const pk::Info i = pk::read(k.folder); i.ok)
                if (const pk::Device *d = i.byDevice(device); d && d->right == Right::Own)
                    return true;
    return false;
}

bool KeyAccess::hasOwnKeys(const QString &uuid) const
{
    const QString folder = folderOf(uuid);
    return !folder.isEmpty() && !crypto::settingsOf(folder).keySet.isEmpty();
}

KeyAccess::Right KeyAccess::rightHere(const QString &uuid) const { return hasOwnKeys(uuid) ? pk::read(folderOf(uuid)).here : Right::None; }

// ================================================================== the host

void KeyAccess::wireHost(HostSession *host, const QString &uuid)
{
    host->setKeyCheck([this, uuid](const QString &device, const QJsonObject &join) { return check(uuid, device, join); });
    host->setKeyGift([this, uuid](const QString &device) { return gift(uuid, device); });
}

// A device wants to join: does it have access?
QJsonObject KeyAccess::check(const QString &uuid, const QString &device, const QJsonObject &join)
{
    const QString folder = folderOf(uuid);
    const crypto::ProjectSettings settings = crypto::settingsOf(folder);
    if (device == s->m_id->deviceId() || !settings.encryptedProject || settings.keySet.isEmpty())
        return {};
    const pk::Info info = pk::read(folder);
    const QJsonObject keys = join.value(QStringLiteral("keys")).toObject();
    const ServerKey card = cardOf(keys.value(QStringLiteral("card")));
    const bool proven = card.device == device && serverkeys::isProven(card, s->identityOf(uuid, device));
    const pk::Device *d = proven ? info.find(card.fingerprint) : nullptr;
    if (proven)
        m_cards[uuid].insert(device, card);
    if (d && keys.value(QStringLiteral("set")).toString() == info.set)
        return {};
    QJsonObject need{{QStringLiteral("set"), settings.keySet}, {QStringLiteral("sheet"), info.sheet}};
    if (!info.ok) {
        need.insert(QStringLiteral("problem"), info.why);
        return need;
    }
    // (for a device on which the six words are typed: what they open. It is the same as in every backup, and locked by them.)
    need.insert(QStringLiteral("marker"), b64(crypto::markerContent(settings)));
    need.insert(QStringLiteral("project"), b64(pk::projectFileOf(folder)));
    if (d) {
        const QJsonObject access = accessJson(info, folder, card.fingerprint);
        for (auto it = access.begin(); it != access.end(); ++it)
            need.insert(it.key(), it.value());
    }
    return need;
}

QJsonObject KeyAccess::gift(const QString &uuid, const QString &device) const
{
    const QString folder = folderOf(uuid), card = m_cards.value(uuid).value(device).fingerprint;
    const crypto::ProjectSettings settings = crypto::settingsOf(folder);
    // 0.115.0: a project of before 0.113 on a server. A device that has a copy of it from before it was allowed can take in nothing without the public keys
    // in the marker, and so not the marker either (takeMarker)
    if (QFile f(folder + QLatin1Char('/') + crypto::markerName()); settings.encryptedProject && settings.keySet.isEmpty() && !settings.recipients.servers.isEmpty() && f.open(QIODevice::ReadOnly))
        return {{QStringLiteral("marker"), b64(f.read(kMostFile))}};
    if (card.isEmpty() || settings.keySet.isEmpty())
        return {};
    return accessJson(pk::read(folder), folder, card);
}

static Right rightOf(const pk::Info &info, const ServerKey &card)
{
    const pk::Device *d = card.fingerprint.isEmpty() ? nullptr : info.find(card.fingerprint);
    return d ? d->right : Right::None;
}
static bool answers(Right r) { return r == Right::Own || r == Right::LetsIn; }

QJsonArray KeyAccess::asksJson(const QString &uuid, bool own) const
{
    QJsonArray l;
    const QHash<QString, Question> all = m_questions.value(uuid);
    for (auto it = all.begin(); it != all.end(); ++it)
        if (!it->refused && !it->server && (own || !it->removed))
            l.append(QJsonObject{{QStringLiteral("device"), it.key()}, {QStringLiteral("name"), it->name}, {QStringLiteral("card"), toJson(it->card)},
                                 {QStringLiteral("identity"), b64(it->identity)}, {QStringLiteral("there"), !it->link.isNull()}, {QStringLiteral("removed"), it->removed}});
    return l;
}

// the questions that wait, to every device that may answer them
void KeyAccess::tellAsks(const QString &uuid, const QString &onlyTo)
{
    HostSession *h = s->servingHost(uuid);
    if (!h)
        return;
    const pk::Info info = pk::read(folderOf(uuid));
    const auto cards = m_cards.value(uuid);
    for (const HostSession::PeerSummary &p : h->joinedPeers())
        if (p.deviceId != s->m_id->deviceId() && (onlyTo.isEmpty() || p.deviceId == onlyTo))
            if (const Right r = rightOf(info, cards.value(p.deviceId)); answers(r) && (onlyTo.isEmpty() || !m_questions.value(uuid).isEmpty()))
                h->sendToDevice(p.deviceId, proto::make(QLatin1String(KEYS), uuid, {{QStringLiteral("what"), QStringLiteral("asks")}, {QStringLiteral("list"), asksJson(uuid, r == Right::Own)}}));
    if (onlyTo.isEmpty())
        setAsks(uuid, answers(info.here) ? asksJson(uuid, info.here == Right::Own) : QJsonArray());
}

void KeyAccess::peerJoined(const QString &uuid, const QString &device)
{
    if (m_questions.contains(uuid) && device != s->m_id->deviceId())
        tellAsks(uuid, device);
}

void KeyAccess::expect(const QString &uuid, const QString &device, Right right)
{
    if (right == Right::None)
        return;
    m_expected[uuid].insert(device, right);
    if (const Question q = m_questions.value(uuid).value(device); !q.card.fingerprint.isEmpty() && giveNow(uuid, q.card, right, nullptr))
        m_expected[uuid].remove(device);
}

bool KeyAccess::onHostMessage(const QString &uuid, const QString &device, net::Link *link, const QJsonObject &m)
{
    HostSession *h = s->servingHost(uuid);
    if (!h || h->roleOf(device) == Role::None)
        return true;
    const QString what = m.value(QStringLiteral("what")).toString(), folder = folderOf(uuid);
    const auto reply = [&](QJsonObject body) {
        if (link)
            link->sendJson(proto::replyTo(m, QLatin1String(KEYS), body));
    };
    if (what == QLatin1String("ask")) {
        const ServerKey card = cardOf(m.value(QStringLiteral("card")));
        const QByteArray identity = link ? link->peer().publicKey : QByteArray();
        const pk::Info info = pk::read(folder);
        if (!info.ok || card.device != device || !serverkeys::isProven(card, identity))
            return true;
        m_cards[uuid].insert(device, card);
        if (info.find(card.fingerprint)) {
            QJsonObject given = accessJson(info, folder, card.fingerprint);
            given.insert(QStringLiteral("what"), QStringLiteral("given"));
            reply(given);
            return true;
        }
        QHash<QString, Question> &all = m_questions[uuid];
        const qint64 now = s->m_clock ? s->m_clock->now() : 0;
        Question q = all.value(device);
        if (q.refused && !(m.value(QStringLiteral("again")).toBool() && now - q.at >= kAskAgainMs)) {
            all[device].link = link;
            reply({{QStringLiteral("what"), QStringLiteral("refused")}});
            return true;
        }
        if (!all.contains(device) && all.size() >= kMostQuestions)
            return true;
        q.card = card;
        q.identity = identity;
        q.name = h->nameOf(link).isEmpty() ? card.name : h->nameOf(link);
        q.link = link;
        q.refused = false;
        q.removed = info.removed.contains(card.fingerprint);
        q.server = m.value(QStringLiteral("server")).toBool();
        q.at = now;
        all.insert(device, q);
        if (link)
            connect(link, &net::Link::closed, this, [this, uuid, device, link] {
                if (const auto it = m_questions.find(uuid); it != m_questions.end() && it->contains(device) && (it->value(device).link == link || !it->value(device).link)) {
                    (*it)[device].link = nullptr;
                    tellAsks(uuid);
                }
            });
        if (const Right r = m_expected.value(uuid).value(device, Right::None); r != Right::None) {
            m_expected[uuid].remove(device);
            if (giveNow(uuid, card, r, nullptr))
                return true;
        }
        tellAsks(uuid);
        return true;
    }
    if (what == QLatin1String("put")) {
        pk::Files files;
        crypto::Recipients marker;
        const QJsonObject keys = m.value(QStringLiteral("marker")).toObject();
        marker.writer = keys.value(QStringLiteral("writer")).toString();
        marker.recovery = keys.value(QStringLiteral("recovery")).toString();
        const QString over = m.value(QStringLiteral("over")).toString();
        if (const ServerKey card = cardOf(m.value(QStringLiteral("card"))); !over.isEmpty() && card.device == device && serverkeys::isProven(card, s->identityOf(uuid, device)))
            m_cards[uuid].insert(device, card);
        QString why;
        const bool ok = filesOf(m.value(QStringLiteral("files")), &files)
            && hostPut(uuid, files, keys.isEmpty() ? nullptr : &marker, m_cards.value(uuid).value(device).fingerprint, &why, over);
        reply({{QStringLiteral("what"), QStringLiteral("done")}, {QStringLiteral("ok"), ok}, {QStringLiteral("why"), why}});
        return true;
    }
    if (what == QLatin1String("no")) {
        if (answers(rightOf(pk::read(folder), m_cards.value(uuid).value(device))))
            hostRefuse(uuid, m.value(QStringLiteral("device")).toString());
        return true;
    }
    if (what == QLatin1String("to")) {
        // (only between a device that asks and one that may answer)
        const QString to = m.value(QStringLiteral("device")).toString();
        const pk::Info info = pk::read(folder);
        const auto mayAnswer = [&](const QString &d) { return answers(d == s->m_id->deviceId() ? info.here : rightOf(info, m_cards.value(uuid).value(d))); };
        const auto &asked = m_questions[uuid];
        const QJsonObject body = m.value(QStringLiteral("body")).toObject();
        if (body.contains(QStringLiteral("over"))) { // (between any two devices of a project that is changed over)
            if (to == s->m_id->deviceId())
                onOver(uuid, device, body);
            else if (h->roleOf(to) != Role::None)
                passOn(uuid, device, to, body);
            return true;
        }
        if (!(asked.contains(device) && mayAnswer(to)) && !(asked.contains(to) && mayAnswer(device)))
            return true;
        m_talked.insert(uuid, s->m_clock ? s->m_clock->now() : 0);
        if (to == s->m_id->deviceId())
            onTalk(uuid, device, body);
        else
            passOn(uuid, device, to, body);
        return true;
    }
    return true;
}

void KeyAccess::passOn(const QString &uuid, const QString &from, const QString &to, const QJsonObject &body)
{
    HostSession *h = s->servingHost(uuid);
    const QJsonObject m = proto::make(QLatin1String(KEYS), uuid, {{QStringLiteral("what"), QStringLiteral("to")}, {QStringLiteral("from"), from}, {QStringLiteral("body"), body}});
    if (const QPointer<net::Link> link = m_questions.value(uuid).value(to).link; link && link->state() == net::Link::State::Ready)
        link->sendJson(m);
    else if (h)
        h->sendToDevice(to, m);
}

void KeyAccess::hostRefuse(const QString &uuid, const QString &device)
{
    const auto it = m_questions.find(uuid);
    if (it == m_questions.end() || !it->contains(device) || it->value(device).refused)
        return;
    Question &q = (*it)[device];
    q.refused = true;
    q.at = s->m_clock ? s->m_clock->now() : 0;
    if (q.link)
        q.link->sendJson(proto::make(QLatin1String(KEYS), uuid, {{QStringLiteral("what"), QStringLiteral("refused")}}));
    tellAsks(uuid);
}

// What a device decided about the keys goes into the project: looked at, and one commit.
bool KeyAccess::hostPut(const QString &uuid, const pk::Files &files, const crypto::Recipients *marker, const QString &sender, QString *why, const QString &over)
{
    const auto fail = [&](const QString &w) {
        if (why)
            *why = w;
        return false;
    };
    HostSession *h = s->servingHost(uuid);
    const QString folder = folderOf(uuid);
    if (!h)
        return fail(tr("This device does not host the project just now."));
    const pk::Info before = pk::read(folder);
    if (!over.isEmpty()) {
        const QString old = crypto::settingsOf(folder).recipients.writer;
        if (!marker || !pk::mayChangeOver(folder, files, *marker, over, sender))
            return fail(tr("The keys of the project have been changed meanwhile, or this device may not change them. Try again."));
        // (this device goes on hosting it: it has to have access as well)
        RegistryEntry e;
        s->m_registry->find(uuid, &e);
        if (QString problem; !pk::acceptChangeOver(old, files.value(pk::deviceFileName(pk::deviceKey().fingerprint)), files.value(QStringLiteral("keys/project.json")), e.title, &problem))
            return fail(problem);
    } else if (pk::mayPut(folder, files, marker, sender) == pk::Put::No) {
        return fail(tr("The keys of the project have been changed meanwhile, or this device may not change them. Try again."));
    }
    QMap<QString, QByteArray> all = files;
    if (marker) {
        crypto::ProjectSettings settings = crypto::settingsOf(folder);
        settings.recipients = *marker;
        if (!over.isEmpty())
            settings.keySet = over;
        all.insert(crypto::markerName(), crypto::markerContent(settings));
    }
    {
        ServiceScope scope;
        QString problem;
        if (marker)
            s->noteReseal(folder); // (first: when the program ends before all files are encrypted again, it goes on at the next start)
        if (!h->changePlain(all, &problem))
            return fail(problem);
    }
    const pk::Info after = pk::read(folder);
    s->keysChanged(uuid);
    // the devices whose question is answered with it
    for (const QString &device : m_questions.value(uuid).keys()) {
        const Question q = m_questions.value(uuid).value(device);
        if (!after.find(q.card.fingerprint))
            continue;
        m_questions[uuid].remove(device);
        QJsonObject given = accessJson(after, folder, q.card.fingerprint);
        given.insert(QStringLiteral("what"), QStringLiteral("given"));
        if (q.link)
            q.link->sendJson(proto::make(QLatin1String(KEYS), uuid, given));
    }
    if (m_questions.value(uuid).isEmpty())
        m_questions.remove(uuid);
    tellAsks(uuid);
    if (HostSession *now = s->servingHost(uuid)) // (what the six words open is another file now: a device that waits has the old one)
        now->tellNeeds([&](const QString &device) { return !after.find(m_cards.value(uuid).value(device).fingerprint); });
    // ... and those that have no access any more
    QStringList out;
    for (const pk::Device &d : before.devices)
        if (!after.find(d.card.fingerprint) && !d.card.device.isEmpty() && !after.byDevice(d.card.device) && d.card.device != s->m_id->deviceId())
            out << d.card.device;
    for (const QString &d : std::as_const(out)) {
        m_cards[uuid].remove(d);
        s->setAccess(uuid, d, Role::None);
    }
    return true;
}

// ================================================================== a device that lets others in

QList<KeyAccess::Ask> KeyAccess::asks() const
{
    QList<Ask> l;
    for (const QList<Ask> &a : m_asks)
        l << a;
    return l;
}

void KeyAccess::setAsks(const QString &uuid, const QJsonArray &list)
{
    QList<Ask> now;
    const QList<Ask> before = m_asks.value(uuid);
    RegistryEntry e;
    if (!s->m_registry || !s->m_registry->find(uuid, &e))
        return;
    QStringList fresh;
    for (const QJsonValue &v : list) {
        const QJsonObject o = v.toObject();
        Ask a;
        a.uuid = uuid;
        a.title = e.title;
        a.card = cardOf(o.value(QStringLiteral("card")));
        a.device = o.value(QStringLiteral("device")).toString();
        a.identity = unb64(o.value(QStringLiteral("identity")));
        a.name = o.value(QStringLiteral("name")).toString().left(64).simplified();
        a.there = o.value(QStringLiteral("there")).toBool();
        a.removed = o.value(QStringLiteral("removed")).toBool();
        if (now.size() >= kMostQuestions || a.device.isEmpty() || a.card.device != a.device || !serverkeys::isProven(a.card, a.identity))
            continue;
        a.paired = isPaired(a.device, a.identity);
        if (a.paired)
            for (const net::PeerRecord &r : s->m_peers->peers())
                if (r.deviceId() == a.device)
                    a.name = r.name; // (the name that this device knows it by)
        a.mine = isOwnElsewhere(a.card.fingerprint);
        now << a;
        if (std::none_of(before.begin(), before.end(), [&](const Ask &x) { return x.device == a.device; }))
            fresh << a.device;
    }
    if (now.isEmpty())
        m_asks.remove(uuid);
    else
        m_asks.insert(uuid, now);
    if (!now.isEmpty() || !before.isEmpty())
        emit asksChanged();
    for (const QString &d : std::as_const(fresh))
        emit asked(uuid, d);
}

bool KeyAccess::canChange(const QString &uuid, QString *why) const
{
    const auto fail = [&](const QString &w) {
        if (why)
            *why = w;
        return false;
    };
    if (s->servingHost(uuid))
        return true;
    const ClientSession *c = s->remoteSession(uuid);
    if (!c || c->state() != ClientSession::State::Ready || s->worksAlone(uuid))
        return fail(tr("This device is not connected to the device that hosts the project. Try again when it is."));
    return true;
}

bool KeyAccess::letIn(const QString &uuid, const QString &device, Right right, QString *why)
{
    const auto fail = [&](const QString &w) {
        if (why)
            *why = w;
        return false;
    };
    const QList<Ask> list = m_asks.value(uuid);
    const auto a = std::find_if(list.begin(), list.end(), [&](const Ask &x) { return x.device == device; });
    if (a == list.end())
        return fail(tr("This question has been answered already."));
    if (!canChange(uuid, why))
        return false;
    if (isPaired(device, a->identity))
        return giveNow(uuid, a->card, right, why);
    if (!a->there)
        return fail(tr("\"%1\" is not connected now. The two devices do not know each other yet, so both have to be there to compare six digits.").arg(a->name));
    Talk *t = startTalk(uuid, device, a->identity, proto::newId(), true, a->name);
    if (t)
        t->right = right;
    return t != nullptr;
}

bool KeyAccess::giveNow(const QString &uuid, const ServerKey &card, Right right, QString *why)
{
    const auto fail = [&](const QString &w) {
        if (why)
            *why = w;
        return false;
    };
    QByteArray identity;
    if (!isPaired(card.device, {}, &identity) || !serverkeys::isProven(card, identity))
        return fail(tr("The key that came is not the one of that device."));
    QString problem;
    const pk::Files files = pk::letIn(folderOf(uuid), card, right, &problem);
    if (files.isEmpty())
        return fail(problem);
    return send(uuid, files, nullptr, card.device, why);
}

void KeyAccess::refuse(const QString &uuid, const QString &device)
{
    for (auto it = m_talks.begin(); it != m_talks.end();) {
        const Key k = (it++)->first;
        if (k == Key(uuid, device))
            endTalk(k);
    }
    if (s->servingHost(uuid))
        hostRefuse(uuid, device);
    else
        sendToHost(uuid, {{QStringLiteral("what"), QStringLiteral("no")}, {QStringLiteral("device"), device}});
}

// ---- changes of the keys

bool KeyAccess::put(const QString &uuid, const pk::Files &files, const crypto::Recipients *marker, QString *why) { return send(uuid, files, marker, QString(), why); }

bool KeyAccess::send(const QString &uuid, const pk::Files &files, const crypto::Recipients *marker, const QString &device, QString *why)
{
    if (s->servingHost(uuid)) {
        QString problem;
        const bool ok = hostPut(uuid, files, marker, pk::deviceKey().fingerprint, &problem);
        if (!ok && why)
            *why = problem;
        if (ok)
            QMetaObject::invokeMethod(this, [this, uuid, device] {
                if (device.isEmpty())
                    emit changed(uuid, true, QString());
                else
                    emit decided(uuid, device, true, QString());
            }, Qt::QueuedConnection);
        return ok;
    }
    QJsonObject body{{QStringLiteral("what"), QStringLiteral("put")}, {QStringLiteral("files"), toJson(files)}};
    if (marker)
        body.insert(QStringLiteral("marker"), QJsonObject{{QStringLiteral("writer"), marker->writer}, {QStringLiteral("recovery"), marker->recovery}});
    const QString id = proto::newId();
    m_sent.insert(id, {uuid, device});
    if (sendToHost(uuid, body, id))
        return true;
    m_sent.remove(id);
    if (why)
        canChange(uuid, why);
    return false;
}

bool KeyAccess::sendToHost(const QString &uuid, const QJsonObject &body, const QString &id)
{
    ClientSession *c = s->remoteSession(uuid);
    if (!c)
        return false;
    QJsonObject m = proto::make(QLatin1String(KEYS), uuid, body);
    if (!id.isEmpty())
        m.insert(QStringLiteral("id"), id);
    return c->sendMessage(m);
}

bool KeyAccess::takeAway(const QString &uuid, const QStringList &fingerprints, QString *why)
{
    if (!canChange(uuid, why))
        return false;
    const QString folder = folderOf(uuid);
    RegistryEntry e;
    const pk::Info info = pk::read(folder);
    if (!s->servingHost(uuid) && s->m_registry->find(uuid, &e))
        for (const QString &f : fingerprints)
            if (const pk::Device *d = info.find(f); d && d->card.device == e.hostDeviceId) {
                if (why)
                    *why = tr("\"%1\" hosts the project now. Give the hosting to another device first (Live Sync > Hosted Projects...), then take the access away.").arg(d->card.name);
                return false;
            }
    QString problem;
    const pk::Changed c = pk::takeAway(folder, fingerprints, &problem);
    if (!c.ok) {
        if (why)
            *why = problem;
        return false;
    }
    return put(uuid, c.files, &c.recipients, why);
}

void KeyAccess::takeAwayFrom(const QString &uuid, const QString &device)
{
    if (!s->servingHost(uuid) || crypto::settingsOf(folderOf(uuid)).keySet.isEmpty())
        return;
    const pk::Info info = pk::read(folderOf(uuid));
    if (const pk::Device *d = info.byDevice(device); d && !d->here && info.here == Right::Own)
        takeAway(uuid, {d->card.fingerprint});
}

bool KeyAccess::setRight(const QString &uuid, const QString &fingerprint, Right right, QString *why)
{
    if (!canChange(uuid, why))
        return false;
    QString problem;
    const pk::Files files = pk::setRight(folderOf(uuid), fingerprint, right, &problem);
    if (files.isEmpty()) {
        if (why)
            *why = problem;
        return false;
    }
    return put(uuid, files, nullptr, why);
}

bool KeyAccess::letServerIn(const QString &uuid, const ServerKey &key, QString *why)
{
    const QString folder = folderOf(uuid);
    if (const pk::Device *d = pk::read(folder).find(key.fingerprint); d && d->right == Right::Server && d->card.device == key.device)
        return true;
    QString problem;
    const pk::Files files = pk::letIn(folder, key, Right::Server, &problem);
    if (files.isEmpty()) {
        if (why)
            *why = problem;
        return false;
    }
    return hostPut(uuid, files, nullptr, pk::deviceKey().fingerprint, why);
}

// ================================================================== a project from before 0.113 is changed over

namespace {
constexpr qint64 kSaidMs = 12000; // what a device said of itself counts this long
}

QList<KeyAccess::Member> KeyAccess::members(const QString &uuid)
{
    QList<Member> out;
    const QString self = s->m_id->deviceId();
    const qint64 now = s->m_clock ? s->m_clock->now() : 0;
    for (const ParticipantStatus &d : s->statusModel()->project(uuid).participants) {
        if (d.deviceId.isEmpty() || d.deviceId == self)
            continue;
        sendTo(uuid, d.deviceId, {{QStringLiteral("over"), QStringLiteral("who")}});
        Member m;
        m.device = d.deviceId;
        m.name = d.name;
        m.there = d.online;
        m.reader = d.reader;
        m.host = d.isHost;
        if (const Said said = m_said.value(uuid).value(d.deviceId); said.at && now - said.at <= kSaidMs) {
            m.there = true;
            m.answers = true;
            m.unsent = said.body.value(QStringLiteral("unsent")).toBool();
            m.server = said.body.value(QStringLiteral("server")).toBool();
            m.card = cardOf(said.body.value(QStringLiteral("card")));
        }
        out << m;
    }
    return out;
}

bool KeyAccess::isSent(const QString &uuid) const
{
    if (s->servingHost(uuid))
        return true;
    const ClientSession *c = s->remoteSession(uuid);
    return c && c->state() == ClientSession::State::Ready && !c->hasPending();
}

bool KeyAccess::keepOldVersion(const QString &uuid, const QString &server, QString *why)
{
    if (!canChange(uuid, why))
        return false;
    sendTo(uuid, server, {{QStringLiteral("over"), QStringLiteral("keep")}});
    return true;
}

// Between the device on which a project is changed over and the others: "who" asks for the card, "here" is the answer; "keep" asks a server for a copy of
// the old version, "kept" says how it went.
void KeyAccess::onOver(const QString &uuid, const QString &from, const QJsonObject &body)
{
    const QString kind = body.value(QStringLiteral("over")).toString(), folder = folderOf(uuid);
    const crypto::ProjectSettings settings = crypto::settingsOf(folder);
    if (from.isEmpty() || folder.isEmpty())
        return;
    if (kind == QLatin1String("who")) {
        if (!s->m_cfg.keys || !settings.encryptedProject || !settings.keySet.isEmpty() || !pk::readyDeviceKey())
            return;
        const ClientSession *c = s->remoteSession(uuid);
        sendTo(uuid, from, {{QStringLiteral("over"), QStringLiteral("here")}, {QStringLiteral("card"), toJson(pk::ownCard())}, {QStringLiteral("server"), s->m_cfg.server},
                            {QStringLiteral("unsent"), c && c->hasPending()}});
    } else if (kind == QLatin1String("here")) {
        const ServerKey card = cardOf(body.value(QStringLiteral("card")));
        if (card.device != from || !serverkeys::isProven(card, s->identityOf(uuid, from)))
            return;
        const Said had = m_said.value(uuid).value(from);
        m_said[uuid].insert(from, {body, s->m_clock ? s->m_clock->now() : 0});
        if (had.body != body)
            emit membersChanged(uuid);
    } else if (kind == QLatin1String("keep")) {
        if (!m_keeper || !settings.encryptedProject || !settings.keySet.isEmpty()) {
            sendTo(uuid, from, {{QStringLiteral("over"), QStringLiteral("kept")}, {QStringLiteral("why"), tr("This device keeps no old version.")}});
            return;
        }
        m_keeper(uuid, [this, self = QPointer<KeyAccess>(this), uuid, from](const QString &why) {
            if (self)
                sendTo(uuid, from, {{QStringLiteral("over"), QStringLiteral("kept")}, {QStringLiteral("why"), why}});
        });
    } else if (kind == QLatin1String("kept")) {
        const QString why = body.value(QStringLiteral("why")).toString().left(500);
        emit oldVersionKept(uuid, from, why.isEmpty(), why);
    }
}

bool KeyAccess::changeOver(const QString &uuid, const pk::Created &keys, QString *why)
{
    if (!canChange(uuid, why))
        return false;
    if (s->servingHost(uuid)) {
        QString problem;
        const bool ok = hostPut(uuid, keys.files, &keys.recipients, pk::deviceKey().fingerprint, &problem, keys.set);
        if (!ok && why)
            *why = problem;
        if (ok)
            QMetaObject::invokeMethod(this, [this, uuid] { emit changed(uuid, true, QString()); }, Qt::QueuedConnection);
        return ok;
    }
    const QString id = proto::newId();
    m_sent.insert(id, {uuid, QString()});
    if (sendToHost(uuid, {{QStringLiteral("what"), QStringLiteral("put")}, {QStringLiteral("files"), toJson(keys.files)}, {QStringLiteral("over"), keys.set},
                          {QStringLiteral("card"), toJson(pk::ownCard())},
                          {QStringLiteral("marker"), QJsonObject{{QStringLiteral("writer"), keys.recipients.writer}, {QStringLiteral("recovery"), keys.recipients.recovery}}}}, id))
        return true;
    m_sent.remove(id);
    if (why)
        canChange(uuid, why);
    return false;
}

// This device hosts the project, or is connected to the host, and the files with the keys may have changed
void KeyAccess::ready(const QString &uuid)
{
    const QString folder = folderOf(uuid);
    const crypto::ProjectSettings settings = crypto::settingsOf(folder);
    if (folder.isEmpty() || !settings.encryptedProject || settings.keySet.isEmpty() || m_busy)
        return;
    if (RegistryEntry e; pk::hasAccess(settings.keySet) && s->m_registry->find(uuid, &e))
        pk::setPlace(settings.keySet, e.title, folder);
    if (!canChange(uuid))
        return;
    m_busy = true; // (what is changed here ends in this function once more)
    if (!s->m_cfg.server && pk::hasAccess(settings.keySet)) {
        // a change that this device began and that did not get to the host
        if (!pk::isSettled(folder))
            if (const pk::Changed c = pk::settle(folder); c.ok && !c.files.isEmpty())
                put(uuid, c.files, &c.recipients);
        if (const pk::Files own = pk::renewOwnCard(folder); !own.isEmpty())
            put(uuid, own, nullptr);
    }
    m_busy = false;
    tellAsks(uuid);
}

// ================================================================== a device that waits

QJsonObject KeyAccess::keysHere(const QString &uuid) const
{
    const QString folder = folderOf(uuid);
    if (folder.isEmpty() || !crypto::available())
        return {};
    QString set;
    const bool marked = QFileInfo::exists(crypto::markerPath(folder));
    if (marked)
        set = crypto::settingsOf(folder).keySet;
    // (a new copy: nothing of the project is there yet; or it was changed over meanwhile, and this device has got its access just now)
    const QString before = set.isEmpty() ? s->keyBefore(folder) : QString();
    if (marked ? !before.isEmpty() : !QFileInfo::exists(folder + QStringLiteral("/project.qbx")))
        for (const pk::Kept &k : pk::kept())
            if (!k.folder.isEmpty() && QDir::cleanPath(k.folder) == QDir::cleanPath(folder))
                set = k.set;
    if (set.isEmpty() && !before.isEmpty() && s->m_cfg.keys && pk::readyDeviceKey())
        return {{QStringLiteral("card"), toJson(pk::ownCard())}}; // (a project from before 0.113: it may have been changed over meanwhile, and this device let in with it)
    if (set.isEmpty() || !pk::hasAccess(set))
        return {};
    return {{QStringLiteral("set"), set}, {QStringLiteral("card"), toJson(pk::ownCard())}};
}

// The access that came: from a device that this one knows, or for a project that it has access to already.
bool KeyAccess::take(const QString &uuid, const QJsonObject &keys, QString *stranger, QString *why)
{
    const QByteArray access = unb64(keys.value(QStringLiteral("access"))), project = unb64(keys.value(QStringLiteral("project")));
    const QString set = keys.value(QStringLiteral("set")).toString();
    if (access.isEmpty() || project.isEmpty())
        return false;
    RegistryEntry e;
    s->m_registry->find(uuid, &e);
    if (pk::hasAccess(set)) {
        if (!pk::accept(access, project, QString(), e.title, why))
            return false;
        pk::setPlace(set, e.title, e.folder);
        return true;
    }
    // changed over since this copy met the host last, by somebody who had the key that it is encrypted with
    if (const QString old = s->keyBefore(e.folder); !old.isEmpty() && pk::acceptChangeOver(old, access, project, e.title)) {
        pk::setPlace(set, e.title, e.folder);
        return true;
    }
    const ServerKey by = cardOf(keys.value(QStringLiteral("by")));
    QByteArray identity;
    if (by.fingerprint != pk::sealerOf(access) || !isPaired(by.device, {}, &identity) || !serverkeys::isProven(by, identity)) {
        if (stranger)
            *stranger = by.name.isEmpty() ? tr("another device") : by.name;
        return false;
    }
    if (!pk::accept(access, project, by.fingerprint, e.title, why))
        return false;
    pk::setPlace(set, e.title, e.folder);
    return true;
}

void KeyAccess::takeKeys(const QString &uuid, const QJsonObject &keys)
{
    m_tries.remove(uuid);
    m_needs.remove(uuid);
    if (m_waits.remove(uuid))
        emit waitChanged(uuid);
    if (const QByteArray marker = unb64(keys.value(QStringLiteral("marker"))); !marker.isEmpty() && !keys.contains(QStringLiteral("set")))
        takeMarker(uuid, marker);
    else if (!keys.isEmpty())
        take(uuid, keys, nullptr, nullptr);
}

// 0.115.0: This device joined a project of before 0.113 while nobody had allowed it to read it, and now the server encrypts the project to its key as well. Its
// copy could take in nothing: what comes is encrypted for the copy's own marker, and this device does not have the owner's public keys. (The server ended such
// a copy after three tries, and the device had to join the project anew.) The new marker names this device and has these keys, so it goes into the copy first.
void KeyAccess::takeMarker(const QString &uuid, const QByteArray &marker)
{
    const QString folder = folderOf(uuid), place = s->m_cfg.dir + QStringLiteral("/waiting/") + uuid;
    const crypto::ProjectSettings here = crypto::settingsOf(folder);
    const auto has = [](const QStringList &keys, bool secret) {
        std::lock_guard<std::recursive_mutex> g(crypto::deviceRingLock());
        const crypto::KeyRing &ring = crypto::KeyRing::device();
        return secret ? std::any_of(keys.begin(), keys.end(), [&](const QString &f) { return ring.hasSecret(f); }) : std::all_of(keys.begin(), keys.end(), [&](const QString &f) { return ring.contains(f); });
    };
    // (a copy that has no marker yet gets it with its files, and one that works gets it as every other change)
    if (!here.encryptedProject || !here.keySet.isEmpty() || !here.recipients.isComplete() || has(here.recipients.owners(), false))
        return;
    QDir(place).removeRecursively();
    QDir().mkpath(place);
    ServiceScope scope;
    crypto::ProjectSettings there;
    if (safesave::writeFile(place + QLatin1Char('/') + crypto::markerName(), marker, nullptr))
        there = crypto::settingsOf(place);
    QDir(place).removeRecursively();
    if (!there.encryptedProject || there.unreadable || !there.keySet.isEmpty() || !there.recipients.isComplete() || !has(there.recipients.list(), true))
        return;
    if (safesave::writeFile(folder + QLatin1Char('/') + crypto::markerName(), marker, nullptr))
        if (auto *p = s->m_projects.value(uuid))
            s->refreshKeys(p);
}

void KeyAccess::wireClient(ClientSession *c, const QString &uuid)
{
    connect(c, &ClientSession::keyNeeded, this, [this, uuid](const QJsonObject &keys) { need(uuid, keys); });
}

// the host: this device has no access
void KeyAccess::need(const QString &uuid, const QJsonObject &keys)
{
    if (!s->remoteSession(uuid))
        return;
    m_needs.insert(uuid, keys);
    // (not in the middle of the session's work: what follows may wait for the key store of the system, with an event loop)
    QMetaObject::invokeMethod(this, [this, uuid] { needNow(uuid); }, Qt::QueuedConnection);
}

void KeyAccess::needNow(const QString &uuid)
{
    if (pk::deviceKeyBusy()) {
        QTimer::singleShot(kKeyBusyMs, this, [this, uuid] { needNow(uuid); });
        return;
    }
    RegistryEntry e;
    const ClientSession *c = s->remoteSession(uuid);
    if (!c || !c->needsKey() || !m_needs.contains(uuid) || !s->m_registry->find(uuid, &e))
        return;
    const QJsonObject keys = m_needs.value(uuid);
    Wait w;
    w.uuid = uuid;
    w.title = e.title;
    w.sheet = keys.value(QStringLiteral("sheet")).toString().left(20);
    w.text = keys.value(QStringLiteral("problem")).toString().left(500);
    QString stranger, why;
    if (!w.text.isEmpty()) {
        w.state = Wait::Problem;
    } else if (m_tries.value(uuid) < 3 && take(uuid, keys, &stranger, &why)) {
        ++m_tries[uuid];
        QMetaObject::invokeMethod(this, [this, uuid] {
            if (ClientSession *q = s->remoteSession(uuid))
                q->joinAgain();
        }, Qt::QueuedConnection);
        return;
    } else if (!stranger.isEmpty()) {
        w.state = Wait::Stranger;
        w.text = stranger;
    } else if (!why.isEmpty()) {
        w.state = Wait::Problem;
        w.text = why;
    } else if (m_waits.value(uuid).state == Wait::Refused) {
        w.state = Wait::Refused;
    }
    if (!m_needs.contains(uuid)) // (it was let in, or the project is not shared any more, while this waited)
        return;
    m_waits.insert(uuid, w);
    emit waitChanged(uuid);
    if (w.state == Wait::Asking || w.state == Wait::Refused)
        ask(uuid, false);
}

void KeyAccess::ask(const QString &uuid, bool again)
{
    if (pk::deviceKeyBusy()) {
        QTimer::singleShot(kKeyBusyMs, this, [this, uuid, again] {
            if (m_waits.contains(uuid))
                ask(uuid, again);
        });
        return;
    }
    QString why;
    if (!pk::readyDeviceKey(&why)) {
        Wait &w = m_waits[uuid];
        w.state = Wait::Problem;
        w.text = why;
        emit waitChanged(uuid);
        return;
    }
    sendToHost(uuid, {{QStringLiteral("what"), QStringLiteral("ask")}, {QStringLiteral("card"), toJson(pk::ownCard())}, {QStringLiteral("again"), again},
                      {QStringLiteral("server"), s->m_cfg.server}});
}

QList<KeyAccess::Wait> KeyAccess::waits() const { return m_waits.values(); }

void KeyAccess::askAgain(const QString &uuid)
{
    if (!m_waits.contains(uuid))
        return;
    Wait &w = m_waits[uuid];
    w.state = Wait::Asking;
    w.text.clear();
    emit waitChanged(uuid);
    ask(uuid, true);
}

bool KeyAccess::typeWords(const QString &uuid, const QString &words, QString *why)
{
    const auto fail = [&](const QString &w) {
        if (why)
            *why = w;
        return false;
    };
    const QJsonObject keys = m_needs.value(uuid);
    const QByteArray marker = unb64(keys.value(QStringLiteral("marker"))), project = unb64(keys.value(QStringLiteral("project")));
    ClientSession *c = s->remoteSession(uuid);
    RegistryEntry e;
    if (marker.isEmpty() || project.isEmpty() || !s->m_registry->find(uuid, &e))
        return fail(tr("The device that hosts the project cannot be reached now."));
    if (!c || !c->needsKey())
        return fail(tr("The device that hosts the project cannot be reached now."));
    // (what the words open lies in a folder of its own for this moment; the project's copy begins when this device is let in)
    const QString place = s->m_cfg.dir + QStringLiteral("/waiting/") + uuid;
    QDir(place).removeRecursively();
    QDir().mkpath(place);
    QString problem;
    pk::Files first{{pk::projectFileName(), project}, {QStringLiteral("keys/copy/project.json"), project}};
    pk::Opened o;
    {
        ServiceScope scope;
        if (safesave::writeFile(place + QLatin1Char('/') + crypto::markerName(), marker, &problem) && pk::writeFiles(place, first, &problem))
            o = pk::openWithWords(place, words, e.title);
        else
            o.error = problem;
    }
    QDir(place).removeRecursively();
    if (!o.ok || o.session)
        return fail(o.error);
    pk::setPlace(keys.value(QStringLiteral("set")).toString(), e.title, e.folder);
    return send(uuid, o.files, nullptr, QString(), why);
}

bool KeyAccess::onClientMessage(const QString &uuid, const QJsonObject &m)
{
    const QString what = m.value(QStringLiteral("what")).toString();
    if (what == QLatin1String("asks")) {
        setAsks(uuid, m.value(QStringLiteral("list")).toArray());
    } else if (what == QLatin1String("given")) {
        if (m_waits.contains(uuid)) {
            QJsonObject keys = m_needs.value(uuid);
            for (const char *k : {"set", "access", "project", "by"})
                keys.insert(QLatin1String(k), m.value(QLatin1String(k)));
            need(uuid, keys);
        }
    } else if (what == QLatin1String("refused")) {
        if (m_waits.contains(uuid)) {
            m_waits[uuid].state = Wait::Refused;
            emit waitChanged(uuid);
        }
    } else if (what == QLatin1String("done")) {
        const QString id = m.value(QStringLiteral("re")).toString();
        if (!m_sent.contains(id))
            return true;
        const Sent put = m_sent.take(id);
        const bool ok = m.value(QStringLiteral("ok")).toBool();
        const QString why = m.value(QStringLiteral("why")).toString().left(500);
        if (!put.device.isEmpty())
            emit decided(uuid, put.device, ok, why);
        else
            emit changed(uuid, ok, why);
        if (ok && m_waits.contains(uuid)) // (the words were typed here: this device is in)
            if (ClientSession *c = s->remoteSession(uuid))
                c->joinAgain();
    } else if (what == QLatin1String("to")) {
        const QString from = m.value(QStringLiteral("from")).toString();
        const QJsonObject body = m.value(QStringLiteral("body")).toObject();
        body.contains(QStringLiteral("over")) ? onOver(uuid, from, body) : onTalk(uuid, from, body);
    }
    return true;
}

void KeyAccess::clientState(const QString &uuid)
{
    const ClientSession *c = s->remoteSession(uuid);
    if (c && (c->state() == ClientSession::State::Ready || c->state() == ClientSession::State::Joining))
        return;
    // not connected: nobody asks here, and what was sent gets no answer any more
    for (const QString &id : m_sent.keys())
        if (m_sent.value(id).uuid == uuid) {
            const Sent put = m_sent.take(id);
            const QString why = tr("The connection to the device that hosts the project ended before it answered. Look whether the change is there when it is connected again.");
            if (put.device.isEmpty())
                emit changed(uuid, false, why);
            else
                emit decided(uuid, put.device, false, why);
        }
    if (!s->servingHost(uuid) && m_asks.remove(uuid))
        emit asksChanged();
    for (auto it = m_talks.begin(); it != m_talks.end();) {
        const Key k = (it++)->first;
        if (k.first == uuid && !s->servingHost(uuid)) {
            endTalk(k);
            emit codeEnded(k.first, k.second, false, QStringLiteral("LINK"));
        }
    }
}

// ================================================================== the six digits

void KeyAccess::sendTo(const QString &uuid, const QString &device, const QJsonObject &body)
{
    if (s->servingHost(uuid)) {
        m_talked.insert(uuid, s->m_clock ? s->m_clock->now() : 0);
        passOn(uuid, s->m_id->deviceId(), device, body);
    } else {
        sendToHost(uuid, {{QStringLiteral("what"), QStringLiteral("to")}, {QStringLiteral("device"), device}, {QStringLiteral("body"), body}});
    }
}

bool KeyAccess::talksThrough(const QString &uuid) const
{
    return s->m_clock && !m_questions.value(uuid).isEmpty() && m_talked.contains(uuid) && s->m_clock->now() - m_talked.value(uuid) < net::PairingWindow::kWindowMs;
}

KeyAccess::Talk *KeyAccess::startTalk(const QString &uuid, const QString &device, const QByteArray &identity, const QString &id, bool asked, const QString &name)
{
    const Key key(uuid, device);
    endTalk(key);
    if (DeviceIdentity::deviceIdOfPin(DeviceIdentity::pinOfPublicKey(identity)) != device)
        return nullptr;
    Talk &t = m_talks[key];
    t.asked = asked;
    t.name = name;
    t.link = new MeetLink(s->m_id, identity, id, [this, uuid, device](const QJsonObject &m) {
        sendTo(uuid, device, m);
        return true;
    }, this);
    if (asked) {
        t.window = std::make_unique<net::PairingWindow>();
        t.window->open();
    }
    t.session = new net::PairingSession(asked ? net::PairingSession::Role::Host : net::PairingSession::Role::Guest, t.link, s->m_id, s->m_peers.get(), t.window.get(), t.link, deviceName());
    connect(t.session, &net::PairingSession::codeReady, this, [this, key](const QString &code) {
        const auto it = m_talks.find(key);
        if (it == m_talks.end())
            return;
        it->second.code = code;
        if (it->second.name.isEmpty())
            it->second.name = it->second.session->peerName();
        emit codeReady(key.first, key.second);
    });
    connect(t.session, &net::PairingSession::finished, this, [this, key](bool paired, const QString &reason) {
        // (later: this is the middle of the session's work)
        QMetaObject::invokeMethod(this, [this, key, paired, reason] {
            const auto it = m_talks.find(key);
            if (it == m_talks.end())
                return;
            const bool asked = it->second.asked;
            const Right right = it->second.right;
            endTalk(key);
            emit codeEnded(key.first, key.second, paired, reason);
            if (!paired)
                return;
            QString why;
            if (asked) {
                for (const Ask &a : m_asks.value(key.first))
                    if (a.device == key.second) {
                        const ServerKey card = a.card;
                        if (!giveNow(key.first, card, right, &why))
                            emit decided(key.first, key.second, false, why);
                        return;
                    }
            } else if (m_waits.contains(key.first) && m_needs.contains(key.first)) {
                need(key.first, m_needs.value(key.first)); // (an access of that device may be here already)
            }
        }, Qt::QueuedConnection);
    });
    return &t;
}

void KeyAccess::endTalk(const Key &key)
{
    const auto it = m_talks.find(key);
    if (it == m_talks.end())
        return;
    MeetLink *link = it->second.link;
    const std::shared_ptr<net::PairingWindow> window(std::move(it->second.window));
    disconnect(it->second.session, nullptr, this, nullptr);
    m_talks.erase(it);
    link->close();
    connect(link, &QObject::destroyed, this, [window] { Q_UNUSED(window); }); // (the session uses it until it goes)
    link->deleteLater();
}

void KeyAccess::onTalk(const QString &uuid, const QString &from, const QJsonObject &m)
{
    const QString id = m.value(QStringLiteral("meet")).toString();
    const Key key(uuid, from);
    auto it = m_talks.find(key);
    if (it == m_talks.end() || it->second.link->id() != id) {
        // a device that wants to let this one in, and does not know it yet
        const QByteArray identity = unb64(m.value(QStringLiteral("key")));
        if (!m_waits.contains(uuid) || id.isEmpty() || id.size() > 64 || identity.isEmpty() || qint64(m.value(QStringLiteral("n")).toDouble()) != 1)
            return;
        if (!startTalk(uuid, from, identity, id, false, QString()))
            return;
        it = m_talks.find(key);
    }
    it->second.link->take(m);
}

QList<KeyAccess::Code> KeyAccess::codes() const
{
    QList<Code> l;
    for (const auto &[key, t] : m_talks)
        if (!t.code.isEmpty())
            l.append({key.first, key.second, t.name, t.code, t.asked});
    return l;
}

void KeyAccess::answerCode(const QString &uuid, const QString &device, bool match)
{
    if (const auto it = m_talks.find(Key(uuid, device)); it != m_talks.end())
        it->second.session->confirm(match);
}

} // namespace collab
} // namespace qb
