#include "core/collab/Authority.h"

#include "core/SafeSave.h"
#include "core/TestSwitches.h"
#include "core/crypto/Vault.h"
#include "core/collab/Election.h"
#include "core/collab/Handover.h"
#include "core/collab/net/DeviceIdentity.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>

namespace qb {
namespace collab {

namespace {
constexpr int kMaxChain = 1000;
constexpr int kMaxVotes = 64;

QString kindName(Proof::Kind k)
{
    return k == Proof::Founding ? QStringLiteral("founding")
           : k == Proof::Handover ? QStringLiteral("handover")
           : k == Proof::Checkpoint ? QStringLiteral("checkpoint")
                                    : QStringLiteral("failover");
}

bool isShortString(const QJsonValue &v, int max = 200) { return v.isString() && v.toString().toUtf8().size() <= max; }
bool isWhole(const QJsonValue &v) { return v.isDouble() && v.toDouble() >= 0 && v.toDouble() < 1e15; }

QByteArray readFile(const QString &path, bool *exists)
{
    // through the vault: in an encrypted project the file was written sealed (safesave)
    *exists = QFileInfo::exists(path);
    QByteArray data;
    if (!*exists || !vault::readFile(path, &data))
        return QByteArray();
    return data;
}
} // namespace

QString authStateName(AuthState s)
{
    switch (s) {
    case AuthState::Follower: return QStringLiteral("follower");
    case AuthState::Active: return QStringLiteral("active");
    case AuthState::Draining: return QStringLiteral("draining");
    case AuthState::Prepared: return QStringLiteral("prepared");
    case AuthState::Retired: return QStringLiteral("retired");
    }
    return QStringLiteral("follower");
}

static bool authStateFromName(const QString &n, AuthState *s)
{
    for (AuthState v : {AuthState::Follower, AuthState::Active, AuthState::Draining, AuthState::Prepared, AuthState::Retired})
        if (authStateName(v) == n) {
            *s = v;
            return true;
        }
    return false;
}

// ---------------------------------------------------------------- proofs

QJsonObject Proof::toJson() const
{
    QJsonArray v;
    for (const Vote &x : votes)
        v.append(QJsonObject{{QStringLiteral("v"), x.voter}, {QStringLiteral("s"), QString::fromLatin1(x.signature.toBase64())}});
    QJsonObject o{{QStringLiteral("k"), kindName(kind)},
                  {QStringLiteral("p"), project},
                  {QStringLiteral("e"), double(epoch)},
                  {QStringLiteral("prev"), double(previous)},
                  {QStringLiteral("host"), host},
                  {QStringLiteral("signer"), signer},
                  {QStringLiteral("bs"), double(baseSeq)},
                  {QStringLiteral("bh"), baseHash},
                  {QStringLiteral("ld"), locksDigest},
                  {QStringLiteral("votes"), v}};
    if (!signature.isEmpty())
        o.insert(QStringLiteral("sig"), QString::fromLatin1(signature.toBase64()));
    return o;
}

bool Proof::fromJson(const QJsonObject &o, Proof *out, QString *why)
{
    auto fail = [&](const QString &w) {
        if (why)
            *why = w;
        return false;
    };
    Proof p;
    const QString k = o.value(QStringLiteral("k")).toString();
    if (k == QLatin1String("founding"))
        p.kind = Founding;
    else if (k == QLatin1String("handover"))
        p.kind = Handover;
    else if (k == QLatin1String("failover"))
        p.kind = Failover;
    else if (k == QLatin1String("checkpoint"))
        p.kind = Checkpoint;
    else
        return fail(QStringLiteral("unknown kind"));
    for (const char *f : {"p", "host", "signer", "bh", "ld"})
        if (!isShortString(o.value(QLatin1String(f)), 200))
            return fail(QStringLiteral("a field is no short string"));
    for (const char *f : {"e", "prev", "bs"})
        if (!isWhole(o.value(QLatin1String(f))))
            return fail(QStringLiteral("a number is wrong"));
    p.project = o.value(QStringLiteral("p")).toString();
    p.epoch = qint64(o.value(QStringLiteral("e")).toDouble());
    p.previous = qint64(o.value(QStringLiteral("prev")).toDouble());
    p.host = o.value(QStringLiteral("host")).toString();
    p.signer = o.value(QStringLiteral("signer")).toString();
    p.baseSeq = qint64(o.value(QStringLiteral("bs")).toDouble());
    p.baseHash = o.value(QStringLiteral("bh")).toString();
    p.locksDigest = o.value(QStringLiteral("ld")).toString();
    const QJsonValue vs = o.value(QStringLiteral("votes"));
    if (!vs.isArray() || vs.toArray().size() > kMaxVotes)
        return fail(QStringLiteral("votes are wrong"));
    for (const QJsonValue &v : vs.toArray()) {
        if (!v.isObject() || !isShortString(v.toObject().value(QStringLiteral("v")), 64) || !isShortString(v.toObject().value(QStringLiteral("s")), 400))
            return fail(QStringLiteral("a vote is wrong"));
        p.votes.append({v.toObject().value(QStringLiteral("v")).toString(), QByteArray::fromBase64(v.toObject().value(QStringLiteral("s")).toString().toLatin1())});
    }
    if (!isShortString(o.value(QStringLiteral("sig")), 400))
        return fail(QStringLiteral("no signature"));
    p.signature = QByteArray::fromBase64(o.value(QStringLiteral("sig")).toString().toLatin1());
    *out = p;
    return true;
}

QByteArray Proof::signingBytes() const
{
    QJsonObject o = toJson();
    o.remove(QStringLiteral("sig"));
    return QByteArrayLiteral("QB-LS-PROOF1\n") + QJsonDocument(o).toJson(QJsonDocument::Compact);
}

QByteArray voteBytes(const QString &project, qint64 epoch, const QString &candidate, qint64 baseSeq, const QString &baseHash, const QString &voter)
{
    const QJsonObject o{{QStringLiteral("k"), QStringLiteral("vote")}, {QStringLiteral("p"), project},     {QStringLiteral("e"), double(epoch)},
                        {QStringLiteral("c"), candidate},              {QStringLiteral("bs"), double(baseSeq)}, {QStringLiteral("bh"), baseHash},
                        {QStringLiteral("v"), voter}};
    return QByteArrayLiteral("QB-LS-VOTE1\n") + QJsonDocument(o).toJson(QJsonDocument::Compact);
}

int votesNeeded(int n) { return n <= 2 ? 0 : n / 2 + 1; }
int fewestVotes(int n) { return n <= 2 ? 0 : 2; }

QString locksDigestOf(const QJsonArray &locks)
{
    return QString::fromLatin1(QCryptographicHash::hash(QJsonDocument(locks).toJson(QJsonDocument::Compact), QCryptographicHash::Sha256).toHex());
}

static Proof signedProof(Proof p, const net::DeviceIdentity &who)
{
    p.signer = who.deviceId();
    p.signature = who.sign(p.signingBytes());
    return p;
}

Proof makeFounding(const QString &project, qint64 epoch, const net::DeviceIdentity &host)
{
    Proof p;
    p.kind = Proof::Founding;
    p.project = project;
    p.epoch = epoch;
    p.host = host.deviceId();
    return signedProof(p, host);
}

Proof makeHandover(const QString &project, qint64 previous, qint64 epoch, const QString &target, qint64 seq, const QString &hash,
                   const QString &locksDigest, const net::DeviceIdentity &oldHost)
{
    Proof p;
    p.kind = Proof::Handover;
    p.project = project;
    p.previous = previous;
    p.epoch = epoch;
    p.host = target;
    p.baseSeq = seq;
    p.baseHash = hash;
    p.locksDigest = locksDigest;
    return signedProof(p, oldHost);
}

Proof makeFailover(const QString &project, qint64 previous, qint64 epoch, qint64 baseSeq, const QString &baseHash, const QList<Vote> &votes,
                   const net::DeviceIdentity &newHost)
{
    Proof p;
    p.kind = Proof::Failover;
    p.project = project;
    p.previous = previous;
    p.epoch = epoch;
    p.host = newHost.deviceId();
    p.baseSeq = baseSeq;
    p.baseHash = baseHash;
    p.votes = votes;
    return signedProof(p, newHost);
}

QList<QByteArray> chainDigests(const QList<Proof> &chain)
{
    QList<QByteArray> out;
    QByteArray prev;
    for (const Proof &p : chain) {
        if (p.kind == Proof::Checkpoint)
            prev = QByteArray::fromHex(p.locksDigest.toLatin1());
        else
            prev = QCryptographicHash::hash(prev + QJsonDocument(p.toJson()).toJson(QJsonDocument::Compact), QCryptographicHash::Sha256);
        out << prev;
    }
    return out;
}

QList<Proof> compactedChain(const QList<Proof> &chain, const net::DeviceIdentity &who, int keep)
{
    const int cut = int(chain.size()) - keep;
    if (keep < 1 || cut < 2) // (one step alone is not made shorter by a checkpoint)
        return chain;
    const QList<QByteArray> digests = chainDigests(chain);
    const Proof &last = chain.at(cut - 1);
    Proof cp;
    cp.kind = Proof::Checkpoint;
    cp.project = last.project;
    cp.epoch = last.epoch;
    cp.previous = 0;
    cp.host = last.host;
    cp.baseSeq = last.baseSeq;
    cp.baseHash = last.baseHash;
    cp.locksDigest = QString::fromLatin1(digests.at(cut - 1).toHex());
    cp = signedProof(cp, who);
    QList<Proof> out{cp};
    out.append(chain.mid(cut));
    return out;
}

ChainResult verifyChain(const QList<Proof> &chain, const Membership &members, const QList<Proof> &trusted)
{
    ChainResult r;
    auto fail = [&](const QString &w) {
        r.ok = false;
        r.why = w;
        return r;
    };
    if (chain.isEmpty() || chain.size() > kMaxChain)
        return fail(QStringLiteral("no chain"));
    const QList<QByteArray> digests = chainDigests(chain);
    // the history this chain shares with the trusted one: at the oldest step that both have, the digests must be the same;
    // steps after it may differ (a fork that is being healed); steps with the same digest are those checked before
    QSet<qint64> knownAt;
    if (!trusted.isEmpty()) {
        const QList<QByteArray> td = chainDigests(trusted);
        QHash<qint64, QByteArray> trustedAt;
        QHash<qint64, const Proof *> trustedStep;
        for (int j = 0; j < trusted.size(); ++j) {
            trustedAt.insert(trusted.at(j).epoch, td.at(j));
            trustedStep.insert(trusted.at(j).epoch, &trusted.at(j));
        }
        bool anchored = false;
        for (int i = 0; i < chain.size(); ++i) {
            const auto t = trustedAt.constFind(chain.at(i).epoch);
            if (t == trustedAt.constEnd())
                continue;
            if (!anchored) {
                if (t.value() != digests.at(i))
                    return fail(QStringLiteral("another founding"));
                anchored = true;
            }
            if (t.value() == digests.at(i)) {
                // LIVESYNC-4: a checkpoint's digest does not cover its own fields, so they must be those of the trusted step of
                // that epoch (and the other way round when the trusted one is a checkpoint); else it is a forged record
                const Proof &ts = *trustedStep.value(chain.at(i).epoch);
                const Proof &cs = chain.at(i);
                if ((cs.kind == Proof::Checkpoint || ts.kind == Proof::Checkpoint) && (cs.host != ts.host || cs.baseSeq != ts.baseSeq || cs.baseHash != ts.baseHash))
                    return fail(QStringLiteral("a checkpoint that differs from the trusted step"));
                knownAt.insert(chain.at(i).epoch);
            }
        }
        if (!anchored)
            return fail(QStringLiteral("another founding"));
    }
    qint64 curEpoch = 0;
    QString curHost;
    qint64 curSeq = 0;
    QString curHash;
    for (int i = 0; i < chain.size(); ++i) {
        const Proof &p = chain.at(i);
        if (p.project != members.project)
            return fail(QStringLiteral("another project"));
        const bool known = knownAt.contains(p.epoch);
        if (known && p.kind == Proof::Checkpoint) {
            // LIVESYNC-4: a checkpoint is always signed by a member, even where its digest is the trusted one
            const Member *cps = members.find(p.signer);
            if (!cps || p.signature.isEmpty() || !net::DeviceIdentity::verify(cps->key, p.signingBytes(), p.signature))
                return fail(QStringLiteral("a signature does not fit"));
        }
        if (i == 0) {
            if (p.kind == Proof::Checkpoint) {
                if (p.signer.isEmpty() || p.previous != 0 || QByteArray::fromHex(p.locksDigest.toLatin1()).size() != 32)
                    return fail(QStringLiteral("the checkpoint is not whole"));
            } else if (p.kind != Proof::Founding || p.signer != p.host) {
                return fail(QStringLiteral("the chain does not start with a founding"));
            }
        } else {
            if (p.kind == Proof::Founding)
                return fail(QStringLiteral("a second founding"));
            if (p.kind == Proof::Checkpoint)
                return fail(QStringLiteral("a checkpoint after the first step"));
            if (p.previous != curEpoch || p.epoch <= p.previous)
                return fail(QStringLiteral("the steps do not follow each other"));
        }
        if (!known) {
            const Member *signer = members.find(p.signer);
            const Member *host = members.find(p.host);
            if (!signer || !host)
                return fail(QStringLiteral("a device of the chain is no member"));
            if (!p.host.isEmpty() && !members.mayHost(p.host))
                return fail(QStringLiteral("the host may not host"));
            if (p.signature.isEmpty() || !net::DeviceIdentity::verify(signer->key, p.signingBytes(), p.signature))
                return fail(QStringLiteral("a signature does not fit"));
            if (p.kind == Proof::Handover) {
                if (p.signer != curHost || p.epoch != p.previous + 1 || p.host == curHost)
                    return fail(QStringLiteral("a handover that is not the host's"));
            } else if (p.kind == Proof::Failover) {
                if (p.signer != p.host || p.host == curHost)
                    return fail(QStringLiteral("a failover that is not the candidate's"));
                const int need = fewestVotes(members.count());
                QSet<QString> voters;
                for (const Vote &v : p.votes) {
                    const Member *vm = members.find(v.voter);
                    if (!vm || v.voter == curHost || voters.contains(v.voter))
                        continue;
                    if (!net::DeviceIdentity::verify(vm->key, voteBytes(p.project, p.epoch, p.host, p.baseSeq, p.baseHash, v.voter), v.signature))
                        continue;
                    voters.insert(v.voter);
                }
                if (need > 0 && (voters.size() < need || !voters.contains(p.host)))
                    return fail(QStringLiteral("not enough valid votes"));
            }
        }
        curEpoch = p.epoch;
        curHost = p.host;
        curSeq = p.baseSeq;
        curHash = p.baseHash;
    }
    r.ok = true;
    r.epoch = curEpoch;
    r.host = curHost;
    r.baseSeq = curSeq;
    r.baseHash = curHash;
    return r;
}

// ---------------------------------------------------------------- the record

QJsonObject AuthorityRecord::toJson() const
{
    QJsonArray c;
    for (const Proof &p : chain)
        c.append(p.toJson());
    QJsonObject v;
    for (auto it = votes.constBegin(); it != votes.constEnd(); ++it)
        v.insert(QString::number(it.key()), it.value());
    QJsonObject o{{QStringLiteral("v"), 1},
                  {QStringLiteral("p"), project},
                  {QStringLiteral("epoch"), double(epoch)},
                  {QStringLiteral("host"), host},
                  {QStringLiteral("state"), authStateName(state)},
                  {QStringLiteral("highest"), double(highest)},
                  {QStringLiteral("chain"), c},
                  {QStringLiteral("votes"), v},
                  {QStringLiteral("hoTarget"), hoTarget},
                  {QStringLiteral("hoEpoch"), double(hoEpoch)},
                  {QStringLiteral("hoSeq"), double(hoSeq)},
                  {QStringLiteral("hoHash"), hoHash},
                  {QStringLiteral("pendEpoch"), double(pendEpoch)},
                  {QStringLiteral("pendSeq"), double(pendSeq)},
                  {QStringLiteral("pendFrom"), pendFrom},
                  {QStringLiteral("pendHash"), pendHash},
                  {QStringLiteral("saves"), double(saves)}};
    if (hoHasProof)
        o.insert(QStringLiteral("hoProof"), hoProof.toJson());
    if (!hoLocks.isEmpty())
        o.insert(QStringLiteral("hoLocks"), hoLocks);
    if (hasBack)
        o.insert(QStringLiteral("back"), back.toJson());
    return o;
}

bool AuthorityRecord::fromJson(const QJsonObject &o, AuthorityRecord *out, QString *why)
{
    auto fail = [&](const QString &w) {
        if (why)
            *why = w;
        return false;
    };
    AuthorityRecord r;
    r.project = o.value(QStringLiteral("p")).toString();
    r.epoch = qint64(o.value(QStringLiteral("epoch")).toDouble());
    r.host = o.value(QStringLiteral("host")).toString();
    if (!authStateFromName(o.value(QStringLiteral("state")).toString(), &r.state))
        return fail(QStringLiteral("unknown state"));
    r.highest = qint64(o.value(QStringLiteral("highest")).toDouble());
    for (const QJsonValue &v : o.value(QStringLiteral("chain")).toArray()) {
        Proof p;
        if (!Proof::fromJson(v.toObject(), &p, why))
            return false;
        r.chain << p;
    }
    const QJsonObject votes = o.value(QStringLiteral("votes")).toObject();
    for (auto it = votes.constBegin(); it != votes.constEnd(); ++it)
        r.votes.insert(it.key().toLongLong(), it.value().toString());
    r.hoTarget = o.value(QStringLiteral("hoTarget")).toString();
    r.hoEpoch = qint64(o.value(QStringLiteral("hoEpoch")).toDouble());
    r.hoSeq = qint64(o.value(QStringLiteral("hoSeq")).toDouble());
    r.hoHash = o.value(QStringLiteral("hoHash")).toString();
    r.pendEpoch = qint64(o.value(QStringLiteral("pendEpoch")).toDouble());
    r.pendSeq = qint64(o.value(QStringLiteral("pendSeq")).toDouble());
    r.pendFrom = o.value(QStringLiteral("pendFrom")).toString();
    r.pendHash = o.value(QStringLiteral("pendHash")).toString();
    if (o.contains(QStringLiteral("hoProof"))) {
        if (!Proof::fromJson(o.value(QStringLiteral("hoProof")).toObject(), &r.hoProof, why))
            return false;
        r.hoHasProof = true;
    }
    r.hoLocks = o.value(QStringLiteral("hoLocks")).toArray();
    r.hasBack = Proof::fromJson(o.value(QStringLiteral("back")).toObject(), &r.back);
    r.saves = qint64(o.value(QStringLiteral("saves")).toDouble());
    if (r.state == AuthState::Retired && !r.hoHasProof)
        return fail(QStringLiteral("retired without its proof"));
    *out = r;
    return true;
}

// ---------------------------------------------------------------- the controller

Authority::Authority(const Config &config, QObject *parent)
    : QObject(parent), m_cfg(config), m_drafts(config.localRoot), m_election(new Election(*this)), m_handover(new Handover(*this))
{
    m_rec.project = config.project;
    if (m_cfg.clock)
        connect(m_cfg.clock, &Clock::ticked, this, &Authority::tick);
}

Authority::~Authority() = default;

QString Authority::selfId() const { return m_cfg.identity ? m_cfg.identity->deviceId() : QString(); }

bool Authority::handoverRunning() const { return m_handover->running(); }

QString Authority::unknownDeviceWarning() const
{
    return QCoreApplication::translate("qb::collab", "An unknown device tried to take over hosting of '%1'. It was refused.").arg(m_cfg.title);
}

bool Authority::persist()
{
    // AU-21: a chain that grew long is shortened here, where every change of it is written (the shorter chain must verify
    // against the old one and the membership, or the chain is left as it is)
    if (m_cfg.identity && m_rec.chain.size() > kChainCompactAbove) {
        const QList<Proof> shorter = compactedChain(m_rec.chain, *m_cfg.identity);
        if (shorter.size() < m_rec.chain.size() && verifyChain(shorter, m_members, m_rec.chain).ok)
            m_rec.chain = shorter;
    }
    ++m_rec.saves;
    const QString path = m_cfg.folder + QStringLiteral("/livesync/authority.json");
    QDir().mkpath(QFileInfo(path).absolutePath());
    QString err;
    if (!safesave::writeFile(path, QJsonDocument(m_rec.toJson()).toJson(QJsonDocument::Compact), &err)) {
        writeFailed(err);
        return false;
    }
    keepSecond();
    return true;
}

// (0.111.0) A project folder that is put back to an old state takes this device's knowledge of who hosts back with it: a device that had
// become the host meanwhile held another one for the host, the others held it for the host, and none of them could write any more.
void Authority::keepSecond()
{
    if (m_cfg.keepFile.isEmpty())
        return;
    QString err; // (it is a second place: nothing depends on it as long as the folder's own files are the newest)
    safesave::writeFile(m_cfg.keepFile,
                        QJsonDocument(QJsonObject{{QStringLiteral("v"), 1}, {QStringLiteral("authority"), m_rec.toJson()}, {QStringLiteral("membership"), m_members.toJson()}})
                            .toJson(QJsonDocument::Compact),
                        &err);
}

void Authority::readSecond()
{
    bool exists = false;
    const QByteArray b = m_cfg.keepFile.isEmpty() ? QByteArray() : readFile(m_cfg.keepFile, &exists);
    const QJsonObject o = exists ? QJsonDocument::fromJson(b).object() : QJsonObject();
    AuthorityRecord r;
    Membership members;
    if (!o.contains(QStringLiteral("authority")) || !AuthorityRecord::fromJson(o.value(QStringLiteral("authority")).toObject(), &r) || r.project != m_cfg.project
        || !Membership::fromJson(o.value(QStringLiteral("membership")).toObject(), &members))
        return;
    // (a record without a count was written by an older version, which may have gone on after this one)
    if (m_rec.saves > 0 ? r.saves <= m_rec.saves : r.epoch <= m_rec.epoch)
        return;
    m_members = members;
    if (m_rec.epoch == 0 || r.epoch == m_rec.epoch || r.host == selfId()) {
        m_rec = r;
        return;
    }
    // The folder is from an epoch before this one: what was written in it then may be in nobody's history. It is treated like a device
    // that was away since: the newer chain is taken in a moment later (tick), and what it leaves behind becomes recovery drafts.
    m_rec.saves = r.saves;
    m_rec.highest = qMax(m_rec.highest, r.highest);
    for (auto it = r.votes.constBegin(); it != r.votes.constEnd(); ++it)
        m_rec.votes.insert(it.key(), it.value());
    QJsonArray chain;
    for (const Proof &p : std::as_const(r.chain))
        chain.append(p.toJson());
    m_adoptFrom = r.host;
    m_adoptMessage = QJsonObject{{QStringLiteral("chain"), chain}};
    m_adoptAgain = 1;
}

void Authority::writeFailed(const QString &why)
{
    m_unwritten = true;
    m_writeAgain = (m_cfg.clock ? m_cfg.clock->now() : 0) + kWriteAgainMs;
    emit failed(why);
}


bool Authority::persistMembership()
{
    const QString path = m_cfg.folder + QStringLiteral("/livesync/membership.json");
    QDir().mkpath(QFileInfo(path).absolutePath());
    QString err;
    if (!safesave::writeFile(path, QJsonDocument(m_members.toJson()).toJson(QJsonDocument::Compact), &err)) {
        writeFailed(err);
        return false;
    }
    keepSecond();
    return true;
}

bool Authority::load(QString *error)
{
    auto fail = [&](const QString &w) {
        if (error)
            *error = w;
        return false;
    };
    // 0.113.0: a file in the folder that cannot be read keeps nobody from the project any more: this device has the same outside the folder (keepSecond).
    // Not while the project's keys are locked: then nothing of it can be read, and that is what the writer has to know.
    const auto unreadable = [&](const QString &w) {
        m_rec = AuthorityRecord();
        m_rec.project = m_cfg.project;
        m_members = Membership();
        if (!m_cfg.locked)
            readSecond();
        if (m_rec.chain.isEmpty())
            return fail(w);
        m_unwritten = true; // (the folder gets its two files again: tick)
        m_writeAgain = 0;
        m_loaded = true;
        return true;
    };
    bool exists = false;
    QByteArray b = readFile(m_cfg.folder + QStringLiteral("/livesync/membership.json"), &exists);
    if (exists) {
        QJsonParseError pe;
        const QJsonDocument d = QJsonDocument::fromJson(b, &pe);
        QString why;
        if (pe.error != QJsonParseError::NoError || !d.isObject() || !Membership::fromJson(d.object(), &m_members, &why))
            return unreadable(QStringLiteral("membership.json is damaged"));
    }
    b = readFile(m_cfg.folder + QStringLiteral("/livesync/authority.json"), &exists);
    if (exists) {
        QJsonParseError pe;
        const QJsonDocument d = QJsonDocument::fromJson(b, &pe);
        QString why;
        if (pe.error != QJsonParseError::NoError || !d.isObject() || !AuthorityRecord::fromJson(d.object(), &m_rec, &why))
            return unreadable(QStringLiteral("authority.json is damaged"));
        if (m_rec.project != m_cfg.project)
            return fail(QStringLiteral("authority.json belongs to another project"));
    }
    readSecond();
    m_loaded = true;
    return true;
}

bool Authority::found(const Membership &signedMembership, qint64 epoch, QString *error)
{
    auto fail = [&](const QString &w) {
        if (error)
            *error = w;
        return false;
    };
    if (m_dead || !m_cfg.identity)
        return fail(QStringLiteral("no identity"));
    if (!m_rec.chain.isEmpty())
        return fail(QStringLiteral("the project is shared already"));
    QString why;
    if (signedMembership.project != m_cfg.project || !signedMembership.signatureValid(&why) || !signedMembership.isMember(selfId()))
        return fail(QStringLiteral("the membership does not fit: ") + why);
    m_members = signedMembership;
    const Proof p = makeFounding(m_cfg.project, epoch, *m_cfg.identity);
    m_rec.epoch = epoch;
    m_rec.host = selfId();
    m_rec.highest = epoch;
    m_rec.chain = {p};
    m_rec.state = AuthState::Active;
    if (!persistMembership() || !persist())
        return fail(QStringLiteral("the files of Live Sync cannot be written"));
    m_started = true;
    m_startedAt = m_cfg.clock ? m_cfg.clock->now() : 0;
    resetHostContact();
    QString e;
    if (!m_cfg.backend->startHosting(epoch, QJsonArray(), &e))
        return fail(e);
    emit hostChanged(m_rec.host, m_rec.epoch);
    return true;
}

bool Authority::joinWith(const QList<Proof> &chain, const Membership &signedMembership, QString *error)
{
    auto fail = [&](const QString &w) {
        if (error)
            *error = w;
        return false;
    };
    QString why;
    if (signedMembership.project != m_cfg.project || !signedMembership.signatureValid(&why) || !signedMembership.isMember(selfId()))
        return fail(QStringLiteral("the membership does not fit: ") + why);
    const ChainResult r = verifyChain(chain, signedMembership);
    if (!r.ok)
        return fail(r.why);
    m_members = signedMembership;
    m_rec.epoch = r.epoch;
    m_rec.host = r.host;
    m_rec.highest = r.epoch;
    m_rec.chain = chain;
    m_rec.state = AuthState::Follower;
    if (!persistMembership() || !persist())
        return fail(QStringLiteral("the files of Live Sync cannot be written"));
    return true;
}

void Authority::resetHostContact() { m_lastHostContact = m_cfg.clock ? m_cfg.clock->now() : 0; }

void Authority::start()
{
    if (m_dead || m_rec.chain.isEmpty() || m_started) // (found() has started already)
        return;
    m_started = true;
    m_startedAt = m_cfg.clock ? m_cfg.clock->now() : 0;
    resetHostContact();
    const bool self = m_rec.host == selfId();
    switch (m_rec.state) {
    case AuthState::Active:
    case AuthState::Draining:
    case AuthState::Prepared:
        if (self) {
            // a host that was handing over comes back as the host (the handover is aborted); the target answers for itself
            m_rec.state = AuthState::Active;
            m_rec.hoTarget.clear();
            m_rec.hoEpoch = m_rec.hoSeq = 0;
            m_rec.hoHash.clear();
            m_rec.hoLocks = QJsonArray();
            if (!persist())
                return;
            QString e;
            m_cfg.backend->lockTableLost(); // (the table was in memory only: the editors ask for their locks again)
            if (!m_cfg.backend->startHosting(m_rec.epoch, QJsonArray(), &e))
                emit failed(e);
            return;
        }
        // PREPARED as a target without its proof: FOLLOWER (the old host resends the proof if it retired)
        m_rec.state = AuthState::Follower;
        m_rec.pendEpoch = m_rec.pendSeq = 0;
        m_rec.pendFrom.clear();
        m_rec.pendHash.clear();
        persist();
        m_cfg.backend->followHost(m_rec.host, m_rec.epoch);
        return;
    case AuthState::Retired:
        // never hosts this epoch again; the tick resends the proof until the target says it is done
        m_cfg.backend->followHost(m_rec.hoProof.host, m_rec.hoProof.epoch);
        return;
    case AuthState::Follower:
        if (m_rec.pendEpoch) {
            m_rec.pendEpoch = m_rec.pendSeq = 0;
            m_rec.pendFrom.clear();
            m_rec.pendHash.clear();
            persist();
        }
        m_cfg.backend->followHost(m_rec.host, m_rec.epoch);
        return;
    }
}

void Authority::setState(AuthState s)
{
    if (m_rec.state == s)
        return;
    m_rec.state = s;
    emit stateChanged(s);
}

qint64 Authority::floorEpoch() const { return qMax(qMax(m_rec.epoch, m_rec.pendEpoch), m_rec.hoEpoch); }

bool Authority::killed(const char *point)
{
    if (m_dead)
        return true;
    if (m_kill && m_kill(QLatin1String(point))) {
        m_dead = true;
        return true;
    }
    return false;
}

bool Authority::sendTo(const QString &deviceId, const QJsonObject &m)
{
    if (m_dead || !m_cfg.send)
        return false;
    return m_cfg.send(deviceId, m);
}

void Authority::sendAuthorityTo(const QString &deviceId)
{
    if (m_rec.chain.isEmpty())
        return;
    QJsonArray c;
    for (const Proof &p : m_rec.chain)
        c.append(p.toJson());
    QJsonObject o{{QStringLiteral("chain"), c}, {QStringLiteral("membership"), m_members.toJson()}};
    if (const QJsonObject back = deviceId == mainServer() ? signedBack() : QJsonObject(); !back.isEmpty())
        o.insert(QStringLiteral("back"), back);
    sendTo(deviceId, proto::make(proto::T::AUTHORITY, m_cfg.project, o));
}

void Authority::broadcastAuthority()
{
    for (const QString &d : m_online)
        sendAuthorityTo(d);
}

bool Authority::refuse(const QString &from, const QJsonObject &m, const QString &code, const QString &reason, bool unknown)
{
    sendTo(from, proto::errorMessage(code, m.value(QStringLiteral("id")).toString(), reason, m_cfg.project));
    if (unknown)
        emit unknownDeviceRefused(from, reason);
    else
        emit hostingClaimRefused(from, code);
    return true;
}

void Authority::peerConnected(const QString &deviceId)
{
    if (m_dead)
        return;
    m_online.insert(deviceId);
    if (deviceId == m_rec.host)
        resetHostContact();
    else if (deviceId == mainServer())
        m_handbackBlockedUntil = m_handbackTries = 0;
    if (m_inSync.contains(deviceId) && !m_syncSince.contains(deviceId) && m_cfg.clock)
        m_syncSince.insert(deviceId, m_cfg.clock->now());
    if (m_members.isMember(deviceId))
        sendAuthorityTo(deviceId);
}

void Authority::peerDisconnected(const QString &deviceId)
{
    m_online.remove(deviceId);
    m_syncSince.remove(deviceId);
}

void Authority::heardFrom(const QString &deviceId)
{
    if (m_dead)
        return;
    if (deviceId == m_rec.host && m_cfg.clock)
        m_lastHostContact = m_cfg.clock->now();
}

void Authority::setPeerInSync(const QString &deviceId, bool inSync)
{
    if (inSync) {
        m_inSync.insert(deviceId);
        if (m_online.contains(deviceId) && !m_syncSince.contains(deviceId) && m_cfg.clock)
            m_syncSince.insert(deviceId, m_cfg.clock->now());
    } else {
        m_inSync.remove(deviceId);
        m_syncSince.remove(deviceId);
    }
}

bool Authority::handleMessage(const QString &from, const QJsonObject &m)
{
    const QString type = m.value(QStringLiteral("t")).toString();
    const bool ours = proto::is(type, proto::T::AUTHORITY) || proto::is(type, proto::T::MEMBERSHIP) || proto::is(type, proto::T::ELECTION_REQUEST) ||
                      proto::is(type, proto::T::VOTE) || proto::is(type, proto::T::HANDOVER_PREPARE) || proto::is(type, proto::T::HANDOVER_READY) ||
                      proto::is(type, proto::T::HANDOVER_COMMIT) || proto::is(type, proto::T::HANDOVER_DONE) || proto::is(type, proto::T::HANDOVER_ABORT);
    if (!ours)
        return false;
    if (m_dead)
        return true;
    if (m.value(QStringLiteral("p")).toString() != m_cfg.project)
        return false;
    heardFrom(from);
    // only members take part in the hosting of a project; a device that is none claims something it has no right to
    if (!m_members.isMember(from))
        return refuse(from, m, QStringLiteral("UNKNOWN_DEVICE"), QStringLiteral("not a member"), true);
    if (proto::is(type, proto::T::AUTHORITY)) {
        onAuthority(from, m);
        takeBack(from, m);
    }
    else if (proto::is(type, proto::T::MEMBERSHIP))
        onMembership(from, m);
    else if (proto::is(type, proto::T::ELECTION_REQUEST))
        m_election->onRequest(from, m);
    else if (proto::is(type, proto::T::VOTE))
        m_election->onVote(from, m);
    else if (proto::is(type, proto::T::HANDOVER_PREPARE))
        m_handover->onPrepare(from, m);
    else if (proto::is(type, proto::T::HANDOVER_READY))
        m_handover->onReady(from, m);
    else if (proto::is(type, proto::T::HANDOVER_COMMIT))
        m_handover->onCommit(from, m);
    else if (proto::is(type, proto::T::HANDOVER_DONE)) {
        m_handover->onDone(from, m);
        takeBack(from, m);
    }
    else
        m_handover->onAbort(from, m);
    return true;
}

void Authority::onMembership(const QString &from, const QJsonObject &m)
{
    Membership next;
    QString why;
    if (!Membership::fromJson(m.value(QStringLiteral("membership")).toObject(), &next, &why)) {
        refuse(from, m, QStringLiteral("BAD_OP"), why, false);
        return;
    }
    if (next.version <= m_members.version)
        return;
    if (!m_members.acceptsSuccessor(next, m_rec.host, &why)) {
        refuse(from, m, QStringLiteral("UNKNOWN_DEVICE"), why, true);
        return;
    }
    m_members = next;
    if (persistMembership())
        emit membershipChanged();
    if (!m_members.isMember(selfId())) {
        m_election->cancel();
        emit sharingEnded();
    }
}

void Authority::onAuthority(const QString &from, const QJsonObject &m)
{
    const QJsonArray arr = m.value(QStringLiteral("chain")).toArray();
    if (arr.isEmpty() || arr.size() > kMaxChain) {
        refuse(from, m, QStringLiteral("BAD_OP"), QStringLiteral("no chain"), false);
        return;
    }
    QList<Proof> chain;
    for (const QJsonValue &v : arr) {
        Proof p;
        QString why;
        if (!Proof::fromJson(v.toObject(), &p, &why)) {
            refuse(from, m, QStringLiteral("BAD_OP"), why, false);
            return;
        }
        chain << p;
    }
    // A newer membership that comes with the announcement. The chain is verified against the membership this device holds first:
    // a list of devices is taken only when the host of that verified chain or the current host signed it. (Before, a member, a
    // reader too, could send a chain that it extended itself together with a list signed by itself in which it may host: the list
    // was taken first and the chain then checked against it.)
    Membership next;
    bool hasNext = false;
    if (m.contains(QStringLiteral("membership"))) {
        QString why;
        hasNext = Membership::fromJson(m.value(QStringLiteral("membership")).toObject(), &next, &why) && next.version >= m_members.version;
    }
    bool took = false;
    auto take = [&](const QString &signer, bool tie = false) {
        QString why;
        Membership mine = m_members;
        mine.version -= tie ? 1 : 0;
        if (!hasNext || signer.isEmpty() || !mine.acceptsSuccessor(next, signer, &why))
            return false;
        took = true;
        m_members = next;
        if (persistMembership())
            emit membershipChanged();
        return true;
    };
    ChainResult r = verifyChain(chain, m_members, m_rec.chain);
    if (r.ok) {
        // 0.116.0: ... or a host in between, from the last step on that both chains have. (The writer chose another main device while this one was off, and the
        // device that hosted then gave the hosting on. Without its list, two hosts with the same epoch each went by their own order, and stayed hosts for good.)
        int common = -1;
        for (int i = 0; i < chain.size(); ++i)
            if (m_rec.chain.contains(chain.at(i)))
                common = i;
        QStringList signers{r.host, m_rec.host};
        for (int i = common; common >= 0 && i < chain.size(); ++i)
            signers << chain.at(i).host;
        // Two such hosts, each with a list of its own that has the same number: both take the same one of the two
        const auto digest = [](const Membership &x) { return QCryptographicHash::hash(QJsonDocument(x.toJson()).toJson(QJsonDocument::Compact), QCryptographicHash::Sha256); };
        const bool tie = hasNext && r.epoch == m_rec.epoch && r.host != m_rec.host && next.version == m_members.version && digest(next) < digest(m_members);
        for (int i = 0; i < signers.size() && !took; ++i)
            take(signers.at(i), tie);
    } else if (take(m_rec.host)) {
        // the current host's own new list may name the device the chain hands on to
        r = verifyChain(chain, m_members, m_rec.chain);
    }
    if (took && !m_members.isMember(selfId())) { // (a verified list without this device: as in onMembership)
        m_election->cancel();
        emit sharingEnded();
        return;
    }
    if (!r.ok) {
        // LIVESYNC-12: the chain was shortened to a checkpoint that lies beyond the newest step this device knows: not a forgery
        // that is refused, but a device that was away for long (the checkpoint's signature is checked first)
        if (chain.first().kind == Proof::Checkpoint && !m_rec.chain.isEmpty() && m_rec.chain.last().epoch < chain.first().epoch &&
            m_members.isMember(chain.first().signer) && verifyChain(chain, m_members).ok) {
            emit rejoinNeeded();
            return;
        }
        refuse(from, m, QStringLiteral("UNKNOWN_DEVICE"), r.why, true);
        return;
    }
    if (r.epoch > m_rec.epoch) {
        if (!adopt(chain, r, from))
            adoptLater(from, m);
        return;
    }
    if (r.epoch == m_rec.epoch && r.host != m_rec.host) {
        // two groups of devices that did not see each other each made a new host: the order of the devices decides (0.111.0)
        emit epochConflict(m_rec.host, r.host);
        if (m_members.priorityIndex(r.host) < m_members.priorityIndex(m_rec.host)) {
            if (!adopt(chain, r, from))
                adoptLater(from, m);
            return;
        }
    }
    if (r.epoch < m_rec.epoch || (r.epoch == m_rec.epoch && r.host != m_rec.host)) {
        const QString key = from + QLatin1Char('|') + QString::number(m_rec.epoch);
        if (!m_answeredAt.contains(key)) {
            m_answeredAt.insert(key, 1);
            sendAuthorityTo(from);
        }
    }
}

void Authority::adoptLater(const QString &from, const QJsonObject &m)
{
    if (m_dead)
        return;
    m_adoptFrom = from;
    m_adoptMessage = m;
    m_adoptAgain = (m_cfg.clock ? m_cfg.clock->now() : 0) + kWriteAgainMs;
}

bool Authority::adopt(const QList<Proof> &chain, const ChainResult &r, const QString &from)
{
    Q_UNUSED(from);
    const bool wasHost = isHost();
    const qint64 oldEpoch = m_rec.epoch;
    // (0.111.0) with several changes of the host since the epoch this device knows, the earliest state that one of them went on from:
    // a commit after it is in nobody's history any more. (Before, the last one alone counted, and such a text was gone without a draft.)
    qint64 forkSeq = r.baseSeq;
    for (const Proof &p : chain)
        if (p.epoch > oldEpoch && p.kind != Proof::Founding)
            forkSeq = qMin(forkSeq, p.baseSeq);
    HostingBackend *b = m_cfg.backend;
    if (wasHost) {
        b->setAcceptingCommits(false);
        b->setAcceptingLocks(false);
        QString e;
        if (m_savedBefore != r.epoch && !b->backupBeforeRejoin(&e)) // the drafts below protect the edits; a missing backup is told
            emit failed(e.isEmpty() ? QStringLiteral("the backup before rejoining failed") : e);
        else
            m_savedBefore = r.epoch;
    }
    // everything this device authored after the fork becomes a draft, one per document, before anything is replaced
    QString err;
    const qint64 now = m_cfg.clock ? m_cfg.clock->wallMs() : 0;
    int made = makeSplitDrafts(m_drafts, m_cfg.folder, m_cfg.project, selfId(), b->authoredCommits(forkSeq, r.epoch), oldEpoch, forkSeq,
                               QStringLiteral("split"), now, &err);
    if (made < 0) {
        emit failed(err);
        if (wasHost) { // the drafts could not be kept: keep hosting what we have, nothing was lost
            b->setAcceptingCommits(true);
            b->setAcceptingLocks(true);
        }
        return false;
    }
    if (wasHost)
        made += b->outboxToDrafts(QStringLiteral("split"));
    if (killed("adopt-drafted"))
        return false;
    AuthorityRecord next = m_rec;
    next.epoch = r.epoch;
    next.host = r.host;
    next.highest = qMax(next.highest, r.epoch);
    next.chain = chain;
    next.state = AuthState::Follower;
    next.hoTarget.clear();
    next.hoEpoch = next.hoSeq = 0;
    next.hoHash.clear();
    next.hoHasProof = false;
    next.hoLocks = QJsonArray();
    next.hasBack = false;
    next.pendEpoch = next.pendSeq = 0;
    next.pendFrom.clear();
    next.pendHash.clear();
    const AuthorityRecord before = m_rec;
    m_rec = next;
    if (!persist()) {
        m_rec = before;
        if (wasHost) {
            b->setAcceptingCommits(true);
            b->setAcceptingLocks(true);
        }
        return false;
    }
    if (killed("adopt-persisted"))
        return false;
    if (wasHost)
        b->stopHosting();
    m_election->cancel();
    m_handover->reset();
    resetHostContact();
    m_handbackBlockedUntil = 0;
    m_handbackTries = 0;
    b->followHost(r.host, r.epoch);
    b->resyncFromHost();
    b->reunionDone(forkSeq, r.epoch);
    emit stateChanged(m_rec.state);
    emit hostChanged(r.host, r.epoch);
    if (made > 0 || wasHost)
        emit reunited(made, r.host);
    broadcastAuthority();
    return true;
}

int Authority::keepBeforeOlder(qint64 seq, const QStringList &paths, const QJsonArray &ops)
{
    QString err;
    AuthoredCommit all;
    all.seq = seq + 1;
    all.epoch = m_rec.epoch;
    all.paths = paths;
    all.ops = ops;
    const int made = makeSplitDrafts(m_drafts, m_cfg.folder, m_cfg.project, selfId(), {all}, m_rec.epoch, seq, QStringLiteral("older"),
                                     m_cfg.clock ? m_cfg.clock->wallMs() : 0, &err);
    if (made < 0)
        emit failed(err);
    return made;
}

bool Authority::publishMembership(QList<Member> members, QString *error)
{
    auto fail = [&](const QString &w) {
        if (error)
            *error = w;
        return false;
    };
    if (!isHost() || !m_cfg.identity)
        return fail(QStringLiteral("only the host writes the membership"));
    Membership next;
    next.project = m_cfg.project;
    next.version = m_members.version + 1;
    next.members = members;
    next.signWith(*m_cfg.identity);
    QString why;
    if (!next.signatureValid(&why) || !m_members.acceptsSuccessor(next, selfId(), &why))
        return fail(why);
    const Membership before = m_members;
    const QString server = mainServer();
    m_members = next;
    if (!persistMembership()) {
        m_members = before;
        return fail(QStringLiteral("the membership cannot be written"));
    }
    for (const QString &d : m_online)
        if (m_members.isMember(d))
            sendTo(d, proto::make(proto::T::MEMBERSHIP, m_cfg.project, {{QStringLiteral("membership"), m_members.toJson()}}));
    if (const QString now = mainServer(); now != server && m_online.contains(now))
        sendAuthorityTo(now); // (with the hand-over back to it)
    emit membershipChanged();
    return true;
}

bool Authority::endSharing(QString *error)
{
    auto fail = [&](const QString &w) {
        if (error)
            *error = w;
        return false;
    };
    const Member *self = m_members.find(selfId());
    if (!isHost() || !m_cfg.identity || !self)
        return fail(QStringLiteral("only the host ends the sharing"));
    const QList<Member> before = m_members.members;
    Membership last;
    last.project = m_cfg.project;
    last.version = m_members.version + 1;
    last.members = {*self};
    last.signWith(*m_cfg.identity);
    QString why;
    if (!last.signatureValid(&why) || !m_members.acceptsSuccessor(last, selfId(), &why))
        return fail(why);
    m_members = last;
    persistMembership(); // (the service removes the authority's files right after)
    for (const Member &mb : before)
        if (mb.id != selfId())
            sendTo(mb.id, proto::make(proto::T::MEMBERSHIP, m_cfg.project, {{QStringLiteral("membership"), m_members.toJson()}}));
    emit membershipChanged();
    return true;
}

bool Authority::takeOut(const QString &device, QString *error)
{
    QList<Member> stay = m_members.members;
    if (device == selfId() || stay.removeIf([&](const Member &m) { return m.id == device; }) == 0)
        return false;
    if (!publishMembership(stay, error))
        return false;
    sendTo(device, proto::make(proto::T::MEMBERSHIP, m_cfg.project, {{QStringLiteral("membership"), m_members.toJson()}}));
    return true;
}

bool Authority::transferHosting(const QString &target, QString *why) { return m_handover->start(target, why); }
void Authority::abortHandover(const QString &reason) { m_handover->abort(reason, true); }

void Authority::tick()
{
    if (m_dead || !m_started || !m_cfg.clock)
        return;
    if (m_unwritten && m_cfg.clock->now() >= m_writeAgain) { // (0.111.0) a full drive: tried again, and the note about it goes
        if (!persistMembership() || !persist())
            return;
        m_unwritten = false;
        emit stored();
    }
    if (m_adoptAgain > 0 && m_cfg.clock->now() >= m_adoptAgain) {
        const QJsonObject m = m_adoptMessage;
        m_adoptAgain = 0;
        m_adoptMessage = QJsonObject();
        onAuthority(m_adoptFrom, m); // (it verifies all of it again; an older one than what is known now changes nothing)
        if (m_dead)
            return;
    }
    m_handover->tick();
    if (m_dead)
        return;
    m_election->tick();
    if (m_dead)
        return;
    checkTakeBack();
    if (m_dead)
        return;
    checkHandback();
    // (0.111.0) a member that is connected and does not follow this host has not heard of it (a message was lost): told again
    if (isHost() && m_cfg.clock->now() - m_announced >= 60 * 1000) {
        m_announced = m_cfg.clock->now();
        for (const QString &d : std::as_const(m_online))
            if (!m_inSync.contains(d))
                sendAuthorityTo(d);
    }
}

QString Authority::mainServer() const
{
    const QStringList cands = m_members.hostCandidates();
    return !cands.isEmpty() && m_cfg.isServer && m_cfg.isServer(cands.first()) ? cands.first() : QString();
}

void Authority::blockHandback()
{
    const bool server = !mainServer().isEmpty();
    m_handbackBlockedUntil = m_cfg.clock->now() + (server ? qMin(kHandbackMs, kServerAgainMs << qMin(m_handbackTries, 8)) : kHandbackMs);
    ++m_handbackTries;
}

void Authority::checkHandback()
{
    if (m_rec.state != AuthState::Active || m_rec.host != selfId() || m_handover->running())
        return;
    const qint64 now = m_cfg.clock->now();
    if (const qint64 s = m_cfg.backend->seq(); s != m_seqSeen) {
        m_seqSeen = s;
        m_seqSince = now;
    }
    if (now < m_handbackBlockedUntil)
        return;
    const QStringList cands = m_members.hostCandidates();
    if (cands.isEmpty() || cands.first() == selfId())
        return;
    const QString top = cands.first();
    if (!m_online.contains(top) || !m_syncSince.contains(top))
        return;
    const qint64 there = now - qMax(m_syncSince.value(top), m_hostSince);
    bool set = false;
    const int testMs = QB_TEST_ENV_INT("QB_TEST_HANDBACK_MS", &set);
    if (set && testMs > 0) {
        if (there < testMs)
            return;
    } else if (top == mainServer()) { // (0.116.0: at the next pause in writing. Who writes without one is not waited for longer than before)
        if (!m_cfg.backend->holdsAll(top) || (qMin(there, now - m_seqSince) < kServerQuietMs && there < kHandbackMs))
            return;
    } else if (there < kHandbackMs) {
        return;
    }
    if (m_cfg.backend->busy())
        return;
    QString why;
    if (!m_handover->start(top, &why)) {
        blockHandback();
        emit handoverFinished(false, why); // (0.116.0: before, nobody was told)
    }
}

// ---------------------------------------------------------------- the main server and the device that stands in for it (0.116.0)

// It is the same signed step as in any hand-over, so devices of earlier versions take it like one (a host that only its own vote made is refused by them). It names
// the state at the time of signing; what was written later is found when the two meet, as after every time without a connection. One is enough for each epoch.
// When this device gives the hosting to a third one with the same number, and the server uses this one meanwhile, the order of the devices decides (onAuthority).
QJsonObject Authority::signedBack()
{
    const QString server = mainServer();
    if (server.isEmpty() || server == selfId() || !isHost() || !m_cfg.identity || !m_cfg.backend)
        return QJsonObject();
    if (m_back.host != server || m_back.previous != m_rec.epoch)
        m_back = makeHandover(m_cfg.project, m_rec.epoch, m_rec.epoch + 1, server, m_cfg.backend->seq(), m_cfg.backend->stateHash(), locksDigestOf(QJsonArray()), *m_cfg.identity);
    return m_back.toJson();
}

void Authority::takeBack(const QString &from, const QJsonObject &m)
{
    Proof p;
    if (m_dead || !m.contains(QStringLiteral("back")) || !Proof::fromJson(m.value(QStringLiteral("back")).toObject(), &p))
        return;
    if (m_rec.state != AuthState::Follower || from != m_rec.host || p.kind != Proof::Handover || p.signer != from || p.host != selfId() || p.previous != m_rec.epoch ||
        mainServer() != selfId() || (m_rec.hasBack && m_rec.back.previous == p.previous && m_rec.back.signer == p.signer))
        return;
    if (!verifyChain(QList<Proof>(m_rec.chain) << p, m_members, m_rec.chain).ok)
        return;
    const AuthorityRecord before = m_rec;
    m_rec.hasBack = true;
    m_rec.back = p;
    if (!persist())
        m_rec = before;
}

void Authority::checkTakeBack()
{
    if (!m_rec.hasBack || m_rec.state != AuthState::Follower || m_rec.back.previous != m_rec.epoch || m_rec.back.signer != m_rec.host || m_election->candidateActive())
        return;
    bool set = false;
    const int testMs = QB_TEST_ENV_INT("QB_TEST_ALONE_MS", &set);
    if (m_cfg.clock->now() - m_lastHostContact < (set && testMs > 0 ? testMs : kServerAloneMs))
        return;
    if (mainServer() != selfId() || m_election->voteStands() || !m_cfg.backend->replicaReady() || !m_cfg.backend->canHost(nullptr))
        return;
    const Proof p = m_rec.back;
    if (verifyChain(QList<Proof>(m_rec.chain) << p, m_members, m_rec.chain).ok && hostFrom(p, "back-persisted"))
        broadcastAuthority();
}

bool Authority::hostFrom(const Proof &proof, const char *point)
{
    const AuthorityRecord before = m_rec;
    m_rec.chain.append(proof);
    m_rec.epoch = proof.epoch;
    m_rec.host = selfId();
    m_rec.highest = qMax(m_rec.highest, proof.epoch);
    m_rec.state = AuthState::Active;
    m_rec.hoTarget.clear();
    m_rec.hoEpoch = m_rec.hoSeq = 0;
    m_rec.hoHasProof = false;
    m_rec.hasBack = false;
    if (!persist()) {
        m_rec = before;
        return false;
    }
    if (killed(point))
        return false;
    QString err;
    resetHostContact();
    m_hostSince = m_cfg.clock->now();
    m_cfg.backend->lockTableLost();
    if (!m_cfg.backend->startHosting(proof.epoch, QJsonArray(), &err))
        emit failed(err);
    emit stateChanged(m_rec.state);
    emit hostChanged(m_rec.host, proof.epoch);
    return true;
}

} // namespace collab
} // namespace qb
