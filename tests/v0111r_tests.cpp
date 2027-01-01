// 0.111.0 (Live Sync without a constant connection), the calculation alone: which version of a thing is newer (collab/Versions.h), and how
// two copies of a project that were changed apart from each other become one (collab/Reconcile.h). No connection and no drive: each device is a
// project file, a list of files and its versions in memory. The parts:
//
//   versions   the counters, their files, a copy that was set back
//   parts      both changes in one element, and what is in dispute
//   cases      each case by name: new, moved, deleted, trashed, renamed on one side or both; texts, notes, mind maps, snapshots
//   many       random changes on two to four devices that meet in any order: nothing written is lost, all end with the same project
//
//   ./qb_v0111r_tests /tmp/shots            (--seed 17: one random run, with what it does; --runs 5000 --from 400: more of them)
// Exit code = number of failed checks.
#include "core/collab/OpApply.h"
#include "core/collab/PathClass.h"
#include "core/collab/Reconcile.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDomDocument>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRandomGenerator>

#include <algorithm>
#include <limits>
#include <cstdio>
#include <functional>

using namespace qb;
using namespace qb::collab;

static int failures = 0;
static void check(bool ok, const char *what, const QString &detail = QString())
{
    std::printf("%s  %s%s%s\n", ok ? "PASS" : "FAIL", what, ok || detail.isEmpty() ? "" : ": ", ok ? "" : qPrintable(detail));
    std::fflush(stdout);
    if (!ok)
        ++failures;
}

static QString sha(const QByteArray &b) { return QString::fromLatin1(QCryptographicHash::hash(b, QCryptographicHash::Sha256).toHex()); }

// ---------------------------------------------------------------- a device

static qint64 g_now = 1'800'000'000'000;

struct Device {
    QString id, name;
    QByteArray index;
    QMap<QString, QByteArray> files;
    VersionMap versions;
    VersionSite site;
    QHash<QString, QList<std::pair<VersionVector, QString>>> earlier; // what it has written down of items and sections
    QSet<QString> writing, yield;
    bool doubt = false;     // set back as a whole (the image of a drive), and that is noticed (HostSession::inDoubt)
    VersionSite doubtSince;

    void remember(const QString &key, const VersionVector &v, const QString &element)
    {
        for (const auto &e : std::as_const(earlier[key]))
            if (e.first == v)
                return;
        earlier[key].prepend({v, element});
    }
    QString elementOf(const IndexParts &p, const QString &key) const
    {
        return key.startsWith(QLatin1String("i:")) ? p.item(key.mid(2)) : p.section(key.mid(2));
    }
    void dropFilesOf(const QStringList &items)
    {
        for (const QString &id : items)
            files.removeIf([&](std::pair<const QString &, QByteArray &> f) {
                return f.first.startsWith(QStringLiteral("content/%1/").arg(id)) || f.first.startsWith(QStringLiteral("snapshots/%1/").arg(id));
            });
    }
    // a save of this device while it is a host of its own
    bool save(const OpList &ops, const QMap<QString, QByteArray> &puts = {}, const QStringList &removes = {}, QString *error = nullptr)
    {
        const IndexParts before(index);
        QByteArray next = index;
        if (!ops.isEmpty() && !applyToIndex(&next, ops, error))
            return false;
        const IndexParts after(next);
        const QStringList dead = deletedItems(ops, before, after);
        const QStringList keys = keysOf(ops, puts.keys() + removes, before, after, files.keys());
        for (const QString &k : keys)
            if (k.startsWith(QLatin1String("i:")) || k.startsWith(QLatin1String("s:")))
                remember(k, versions.vector(k), elementOf(before, k));
        ++site.tick;
        ++g_now;
        VersionVector gone; // (a deletion knows everything about what it deletes)
        if (!dead.isEmpty())
            for (const QString &k : keys)
                gone.merge(versions.vector(k));
        for (const QString &k : keys) {
            Version v = versions.of(k);
            v.v.merge(gone);
            v.v.set(site.name(), site.tick);
            v.by = id;
            v.at = g_now;
            versions.set(k, v);
        }
        for (auto it = puts.constBegin(); it != puts.constEnd(); ++it)
            files.insert(it.key(), it.value());
        for (const QString &p : removes)
            files.remove(p);
        dropFilesOf(dead);
        index = next;
        for (const QString &k : keys)
            if (k.startsWith(QLatin1String("i:")) || k.startsWith(QLatin1String("s:")))
                remember(k, versions.vector(k), elementOf(after, k));
        return true;
    }
    Manifest manifest() const
    {
        Manifest m;
        for (auto it = files.constBegin(); it != files.constEnd(); ++it)
            m.entries << ManifestEntry{it.key(), it.value().size(), sha(it.value()), 0};
        m.entries << ManifestEntry{QStringLiteral("Novel.qbx"), index.size(), sha(index), 0};
        return m;
    }
    ReconcileInput::Side side(bool host, bool all) const
    {
        ReconcileInput::Side s;
        s.files = manifest();
        s.index = index;
        s.versions = versions;
        s.read = [this, host, all](const QString &path, QByteArray *out) {
            if (host && !all)
                return ReconcileInput::Read::Missing;
            const auto it = files.constFind(path);
            if (it == files.constEnd())
                return ReconcileInput::Read::Failed;
            *out = *it;
            return ReconcileInput::Read::Ok;
        };
        return s;
    }
    QStringList texts() const
    {
        QStringList l;
        for (auto it = files.constBegin(); it != files.constEnd(); ++it)
            if (it.value().startsWith("words"))
                l << QString::fromUtf8(it.value());
        return l;
    }
    QString text(const QString &doc) const { return QString::fromUtf8(files.value(QStringLiteral("content/%1/text.md").arg(doc))); }
    QString titleOf(const QString &doc) const
    {
        QDomDocument d;
        d.setContent(IndexParts(index).item(doc));
        return d.documentElement().firstChildElement(QStringLiteral("Title")).text();
    }
    QList<Conflict> conflicts() const
    {
        QList<Conflict> out;
        for (auto it = files.constBegin(); it != files.constEnd(); ++it)
            if (Conflict c; it.key().startsWith(QLatin1String("conflicts/")) && it.key().endsWith(QLatin1String(".json")) && Conflict::fromFile(it.value(), &c))
                out << c;
        return out;
    }
    QString other(const Conflict &c) const { return QString::fromUtf8(files.value(Conflict::contentPath(c.id))); }
};

static QString itemXml(const QString &id, const QString &title, const QString &more = QString(), const QString &type = QStringLiteral("Text"))
{
    return QStringLiteral("<Item id=\"%1\" type=\"%4\" %3><Title>%2</Title></Item>").arg(id, title, more, type);
}

static Device blank(int n)
{
    Device d;
    d.id = QStringLiteral("0000000%1aaaaaaaaaaaaaaaaaaaaaaaaa").arg(n);
    d.name = QStringList{QStringLiteral("PC"), QStringLiteral("Tablet"), QStringLiteral("NAS"), QStringLiteral("Laptop")}.value(n - 1);
    d.site.device = d.id.left(8);
    d.index = QByteArray("<QuillbinderProject title=\"Novel\"><Binder>"
                         "<Item id=\"draft\" type=\"Draft\"><Title>Draft</Title><Children>"
                         "<Item id=\"one\" type=\"Text\"><Title>One</Title></Item>"
                         "<Item id=\"two\" type=\"Text\"><Title>Two</Title></Item>"
                         "<Item id=\"part\" type=\"Folder\"><Title>Part</Title><Children>"
                         "<Item id=\"three\" type=\"Text\"><Title>Three</Title></Item>"
                         "</Children></Item></Children></Item>"
                         "<Item id=\"trash\" type=\"Trash\"><Title>Trash</Title></Item></Binder>"
                         "<Labels title=\"Label\"><Label id=\"1\" name=\"Red\" color=\"#f00\"/><Label id=\"2\" name=\"Blue\" color=\"#00f\"/></Labels>"
                         "</QuillbinderProject>");
    for (const char *t : {"one", "two", "three"})
        d.files.insert(QStringLiteral("content/%1/text.md").arg(QLatin1String(t)), QByteArray(t) + " at the beginning");
    return d;
}

// two to four devices with the same project, all of whose parts have a version of the first one
static QList<Device> devices(int n)
{
    QList<Device> all;
    for (int i = 1; i <= n; ++i)
        all << blank(i);
    return all;
}

// the host takes a request of another device, as a host does: only when its versions are those the request was made for
static bool take(Device &host, const Device &from, const ReconcilePlan &plan, const ReconcilePlan::Request &r, QString *why)
{
    const IndexParts before(host.index);
    QStringList paths;
    for (const ReconcilePlan::File &f : r.files)
        paths << f.path;
    QByteArray next = host.index;
    if (!r.ops.isEmpty() && !applyToIndex(&next, r.ops, why))
        return false;
    const IndexParts after(next);
    for (const QString &k : keysOf(r.ops, paths, before, after, host.files.keys()))
        if (!r.versions.contains(k)) {
            *why = QStringLiteral("no version for %1").arg(k);
            return false;
        }
    for (auto it = r.versions.constBegin(); it != r.versions.constEnd(); ++it) {
        VersionVector was;
        Version to;
        if (!VersionVector::fromJson(it.value().toObject().value(QStringLiteral("from")), &was) || was != host.versions.vector(it.key())) {
            *why = QStringLiteral("%1 was made for another version").arg(it.key());
            return false;
        }
        if (!Version::fromJson(it.value().toObject().value(QStringLiteral("to")), &to) || !to.v.holds(was) || to.v == was) {
            *why = QStringLiteral("%1 does not go forward").arg(it.key());
            return false;
        }
    }
    for (const ReconcilePlan::File &f : r.files) {
        if (f.what == ReconcilePlan::File::Remove) {
            host.files.remove(f.path);
        } else if (!f.copyOf.isEmpty()) {
            if (!from.files.contains(f.copyOf)) {
                *why = QStringLiteral("%1 is not here").arg(f.copyOf);
                return false;
            }
            host.files.insert(f.path, from.files.value(f.copyOf));
        } else {
            if (!plan.contents.contains(f.made)) {
                *why = QStringLiteral("a content is missing for %1").arg(f.path);
                return false;
            }
            host.files.insert(f.path, plan.contents.value(f.made));
        }
    }
    host.dropFilesOf(deletedItems(r.ops, before, after));
    for (auto it = r.versions.constBegin(); it != r.versions.constEnd(); ++it) {
        Version to;
        Version::fromJson(it.value().toObject().value(QStringLiteral("to")), &to);
        host.versions.set(it.key(), to);
        if (it.key().startsWith(QLatin1String("i:")) || it.key().startsWith(QLatin1String("s:")))
            host.remember(it.key(), to.v, host.elementOf(after, it.key()));
    }
    host.index = next;
    return true;
}

static ReconcilePlan planFor(Device &here, const Device &host, bool allRead = true, bool encrypted = false)
{
    ReconcileInput in;
    in.here = here.side(false, true);
    in.host = host.side(true, allRead);
    in.site = &here.site;
    in.device = here.id;
    in.now = g_now;
    in.writing = here.writing;
    in.yield = here.yield;
    in.encrypted = encrypted;
    in.inDoubt = here.doubt;
    in.doubtSince = here.doubtSince.run == here.site.run ? here.doubtSince : VersionSite{here.site.device, here.site.run, 0};
    in.nameOf = [](const QString &id) { return QStringLiteral("device %1").arg(id.left(8)); };
    in.earlier = [&here](const QString &key) { return here.earlier.value(key); };
    static int n = 0;
    in.newId = [] { return QStringLiteral("c%1").arg(++n, 6, 10, QLatin1Char('0')); };
    return reconcile(in);
}

// one of the two counts less than the other one knows of it (Meeting::begin, and HostSession for the host's own count)
static void lookForSetBack(Device &here, Device &host)
{
    const auto less = [](const Device &d, const Device &other) {
        return other.versions.highest(d.site.name()) > d.site.tick || other.versions.highestRun(d.site.device) > d.site.run;
    };
    const bool meBack = less(here, host), hostBack = less(host, here);
    if ((meBack || hostBack) && !here.doubt) {
        here.doubt = true;
        here.doubtSince = here.site;
    }
    if (meBack)
        here.site = VersionSite::goOn(here.site, {}, host.versions);
    if (hostBack)
        host.site = VersionSite::goOn(host.site, {}, here.versions);
}

// `here` joins `host`: what it has goes there, then it takes everything. `most`: the connection breaks after so many requests (-1 = never)
static bool meet(Device &here, Device &host, QString *why, ReconcilePlan *said = nullptr, int most = -1)
{
    lookForSetBack(here, host);
    const ReconcilePlan plan = planFor(here, host);
    if (said)
        *said = plan;
    if (!plan.error.isEmpty() || !plan.need.isEmpty()) {
        *why = plan.error + plan.need.join(QLatin1Char(' '));
        return false;
    }
    int n = 0;
    for (const ReconcilePlan::Request &r : plan.requests) {
        if (most >= 0 && n++ >= most)
            return true; // (cut off: this device keeps its own copy)
        if (!take(host, here, plan, r, why))
            return false;
    }
    // nothing is left to send (where a drive was put back, the places and the folders can take a second time: Meeting::step goes on until nothing is left)
    ReconcilePlan again = planFor(here, host);
    if (here.doubt && !again.isEmpty()) {
        for (const ReconcilePlan::Request &r : again.requests)
            if (!take(host, here, again, r, why))
                return false;
        again = planFor(here, host);
    }
    if (!again.isEmpty()) {
        *why = QStringLiteral("something is left to send: %1").arg(QString::fromUtf8(QJsonDocument(again.requests.value(0).versions).toJson(QJsonDocument::Compact)));
        return false;
    }
    here.index = host.index;
    here.files = host.files;
    here.versions = host.versions;
    here.doubt = false;
    const IndexParts now(here.index);
    for (const QString &k : here.versions.keys())
        if (k.startsWith(QLatin1String("i:")) || k.startsWith(QLatin1String("s:")))
            here.remember(k, here.versions.vector(k), here.elementOf(now, k));
    return true;
}

// ---------------------------------------------------------------- operations

static Op makeOp(Op::Kind k, const QString &id, const QString &parent = QString(), const QString &after = QString(), const QString &element = QString())
{
    Op op;
    op.kind = k;
    op.id = id;
    op.parent = parent;
    op.after = after;
    op.element = element;
    return op;
}
static Op sectionOp(const QString &name, const QString &element)
{
    Op op;
    op.kind = Op::Section;
    op.name = name;
    op.element = element;
    return op;
}
static QMap<QString, QByteArray> textOf(const QString &doc, const QByteArray &t) { return {{QStringLiteral("content/%1/text.md").arg(doc), t}}; }
static const QString kText = QStringLiteral("content/%1/text.md");

// ---------------------------------------------------------------- the parts

static void versionsPart()
{
    std::printf("== versions\n");
    using Order = VersionVector::Order;
    VersionVector a, b;
    check(a.comparedTo(b) == Order::Equal, "two versions that were never counted are equal");
    a.set(QStringLiteral("00000001.1"), 3);
    check(a.comparedTo(b) == Order::Newer && b.comparedTo(a) == Order::Older, "a change makes a version newer");
    b.set(QStringLiteral("00000002.1"), 1);
    check(a.comparedTo(b) == Order::Apart && b.comparedTo(a) == Order::Apart, "two changes apart from each other: neither is newer");
    VersionVector c = a;
    c.merge(b);
    check(c.comparedTo(a) == Order::Newer && c.holds(b) && !a.holds(c), "both put together are newer than each");
    c.set(QStringLiteral("00000001.1"), 2);
    check(c.at(QStringLiteral("00000001.1")) == 3, "a counter never goes back");
    VersionVector r;
    check(VersionVector::fromJson(c.toJson(), &r) && r == c, "a version comes back from its file as it was");
    check(!VersionVector::fromJson(QJsonObject{{QStringLiteral("nonsense"), 1}}, &r) && !VersionVector::fromJson(QJsonObject{{QStringLiteral("00000001.1"), -1}}, &r)
              && !VersionVector::fromJson(QJsonValue(4), &r),
          "nonsense is no version");
    Version v;
    v.v = c;
    v.by = QStringLiteral("abc");
    v.at = 17;
    VersionMap m, n;
    m.set(QStringLiteral("i:x"), v);
    m.set(QStringLiteral("f:content/x/text.md"), Version());
    check(VersionMap::fromJson(m.toJson(), &n) && n.size() == 2 && n.of(QStringLiteral("i:x")) == v, "the versions of a project come back from their file");
    check(m.highest(QStringLiteral("00000001.1")) == 3 && m.highest(QStringLiteral("00000009.1")) == 0 && m.highestRun(QStringLiteral("00000001")) == 1,
          "the highest count of a device is found");

    VersionSite in, out;
    in.device = out.device = QStringLiteral("00000001");
    in.tick = out.tick = 5;
    check(VersionSite::goOn(in, out, VersionMap()).name() == QLatin1String("00000001.1") && VersionSite::goOn(in, out, VersionMap()).tick == 5,
          "a copy that is as it was left goes on counting");
    out.tick = 9;
    const VersionSite s = VersionSite::goOn(in, out, VersionMap());
    check(s.run == 2 && s.tick == 0, "a copy that was set back counts as a new one: no number is given twice");
    VersionVector later;
    later.set(QStringLiteral("00000001.4"), 2);
    m.set(QStringLiteral("i:y"), Version{later, QString(), 0});
    check(VersionSite::goOn(in, in, m).run == 5, "a later run in the versions is found too");
    check(VersionSite::fromJson(in.toJson(), QStringLiteral("00000002ffff")).tick == 0, "the folder of another device: an own count begins");

    const IndexParts parts(blank(1).index);
    QByteArray without = blank(1).index;
    const OpList deletion{makeOp(Op::ItemDelete, QStringLiteral("part"))};
    applyToIndex(&without, deletion);
    const QStringList keys = keysOf(deletion, {}, parts, IndexParts(without), blank(1).files.keys());
    check(keys.contains(QStringLiteral("i:three")) && keys.contains(QStringLiteral("p:part")) && keys.contains(QStringLiteral("f:content/three/text.md"))
              && !keys.contains(QStringLiteral("f:content/one/text.md")),
          "a deletion is a change of everything in it", keys.join(QLatin1Char(' ')));
    check(keysOf({}, {QStringLiteral("contents-by-title.txt"), QStringLiteral("Novel.qbx"), QStringLiteral("settings/look.json")}, parts, parts, {})
              == QStringList{QStringLiteral("f:settings/look.json")},
          "what the host computes has no version");
    check(parts.order() == QStringList({QStringLiteral("draft"), QStringLiteral("one"), QStringLiteral("two"), QStringLiteral("part"), QStringLiteral("three"), QStringLiteral("trash")})
              && parts.parentOf(QStringLiteral("three")) == QLatin1String("part") && parts.isTrash(QStringLiteral("trash")) && !parts.isInTrash(QStringLiteral("one"))
              && parts.sections() == QStringList({QStringLiteral("@root"), QStringLiteral("Labels")}),
          "the binder in its order", parts.order().join(QLatin1Char(' ')));
}

static void partsPart()
{
    std::printf("== parts\n");
    const QString base = QStringLiteral("<Item id=\"a\" label=\"1\"><Title>T</Title><Custom><F id=\"x\">1</F><F id=\"y\">1</F></Custom></Item>");
    QString mine = base, theirs = base, out;
    mine.replace(QStringLiteral("label=\"1\""), QStringLiteral("label=\"2\""));
    theirs.replace(QStringLiteral("<Title>T"), QStringLiteral("<Title>U"));
    QStringList names;
    check(mergeParts(base, mine, theirs, &out, Prefer::Theirs, &names) && out.contains(QLatin1String("label=\"2\"")) && out.contains(QLatin1String(">U<")) && names.isEmpty(),
          "two changes of different fields: both", out);
    mine.replace(QStringLiteral("<Title>T"), QStringLiteral("<Title>M")).replace(QStringLiteral("id=\"x\">1"), QStringLiteral("id=\"x\">M"));
    theirs.replace(QStringLiteral("id=\"x\">1"), QStringLiteral("id=\"x\">U"));
    check(mergeParts(base, mine, theirs, &out, Prefer::Theirs, &names) && out.contains(QLatin1String("label=\"2\"")) && out.contains(QLatin1String("<Title>U<"))
              && names == QStringList({QStringLiteral("Title"), QStringLiteral("Custom/F#x")}),
          "the same field in two ways: theirs stands, and its name is told", out + names.join(QLatin1Char(' ')));
    check(mergeParts(base, mine, theirs, &out, Prefer::Mine) && out.contains(QLatin1String("<Title>M<")) && out.contains(QLatin1String("id=\"x\">M<")), "or this side's", out);
    check(!mergeParts(base, mine, theirs, &out), "without a rule the call says no, as before");
}

static void cases()
{
    std::printf("== cases\n");
    QString why;
    {
        QList<Device> d = devices(2);
        check(planFor(d[1], d[0]).isEmpty(), "two equal copies: nothing to do");
        d[1].save({}, textOf(QStringLiteral("one"), "written on the way"));
        d[0].save({}, textOf(QStringLiteral("two"), "written at home"));
        ReconcilePlan p;
        check(meet(d[1], d[0], &why, &p) && d[1].text(QStringLiteral("one")) == QLatin1String("written on the way")
                  && d[1].text(QStringLiteral("two")) == QLatin1String("written at home") && d[0].files == d[1].files && p.conflicts.isEmpty(),
              "two texts written apart: both are there, no question", why);
        check(p.bothChanged && p.requests.size() == 1, "and it is said that both sides had something");
    }
    {
        QList<Device> d = devices(2);
        d[1].save({}, textOf(QStringLiteral("one"), "tablet"));
        d[0].save({}, textOf(QStringLiteral("one"), "home"));
        ReconcilePlan p;
        const bool ok = meet(d[1], d[0], &why, &p);
        const QList<Conflict> c = d[0].conflicts();
        check(ok && d[0].text(QStringLiteral("one")) == QLatin1String("home") && c.size() == 1 && d[0].other(c.value(0)) == QLatin1String("tablet"),
              "the same text changed on both: one stands, the other is kept, a question", why);
        check(c.value(0).kind == Conflict::Text && c.value(0).doc == QLatin1String("one") && c.value(0).title == QLatin1String("One")
                  && c.value(0).standing.device == d[0].id && c.value(0).other.device == d[1].id && c.value(0).other.name == QLatin1String("device 00000002")
                  && c.value(0).other.at > 0,
              "the question names both devices and times", QString::fromUtf8(c.value(0).toFile()));
        check(planFor(d[1], d[0]).isEmpty() && planFor(d[0], d[1]).isEmpty(), "and is asked once only");
        // solved: the files of the question go
        d[1].save({}, textOf(QStringLiteral("one"), "tablet"), {Conflict::recordPath(c.value(0).id), Conflict::contentPath(c.value(0).id)});
        check(meet(d[1], d[0], &why) && d[0].conflicts().isEmpty() && d[0].text(QStringLiteral("one")) == QLatin1String("tablet"), "an answer goes to the other device", why);
    }
    {
        QList<Device> d = devices(2);
        d[1].writing << QStringLiteral("one");
        d[1].save({}, textOf(QStringLiteral("one"), "tablet"));
        d[0].save({}, textOf(QStringLiteral("one"), "home"));
        const ReconcilePlan first = planFor(d[1], d[0], false);
        check(first.need == QStringList{kText.arg(QStringLiteral("one"))} && first.requests.isEmpty(), "what the host has is fetched first when it is needed",
              first.need.join(QLatin1Char(' ')));
        check(meet(d[1], d[0], &why) && d[0].text(QStringLiteral("one")) == QLatin1String("tablet") && d[0].conflicts().size() == 1
                  && d[0].other(d[0].conflicts().first()) == QLatin1String("home"),
              "a text that is being written in stands on that device", why);
    }
    {
        // written in on both devices for a long time: the host does not take this device's version then, so that one becomes the question
        QList<Device> d = devices(2);
        d[1].writing << QStringLiteral("one");
        d[1].yield << QStringLiteral("one");
        const auto titled = [](const QString &title) { return QList<Op>{makeOp(Op::ItemFields, QStringLiteral("one"), {}, {}, itemXml(QStringLiteral("one"), title))}; };
        d[1].save(titled(QStringLiteral("One, tablet")), textOf(QStringLiteral("one"), "tablet"));
        d[0].save(titled(QStringLiteral("One, home")), textOf(QStringLiteral("one"), "home"));
        const bool ok = meet(d[1], d[0], &why);
        const QList<Conflict> c = d[0].conflicts();
        check(ok && d[0].text(QStringLiteral("one")) == QLatin1String("home") && d[0].index.contains("One, home") && c.size() == 2
                  && std::any_of(c.begin(), c.end(), [&](const Conflict &q) { return q.kind == Conflict::Text && d[0].other(q) == QLatin1String("tablet"); }),
              "... but not when it gives way to the device that writes there, too", QStringLiteral("%1 %2 %3").arg(why, d[0].text(QStringLiteral("one"))).arg(c.size()));
    }
    {
        // only this device changed the document, but somebody has it open there: what is typed there goes on from the older text, so the text is a question.
        // The title and the place are not (two devices that did this to each other waited for each other without end)
        QList<Device> d = devices(2);
        d[1].yield << QStringLiteral("one");
        d[1].save({makeOp(Op::ItemFields, QStringLiteral("one"), {}, {}, itemXml(QStringLiteral("one"), QStringLiteral("One, tablet"))),
                   makeOp(Op::ItemMove, QStringLiteral("one"), QStringLiteral("part"), QString())},
                  textOf(QStringLiteral("one"), "tablet"));
        const bool ok = meet(d[1], d[0], &why);
        const QList<Conflict> c = d[0].conflicts();
        check(ok && d[0].index.contains("One, tablet") && IndexParts(d[0].index).parentOf(QStringLiteral("one")) == QLatin1String("part") && c.size() == 1
                  && c.first().kind == Conflict::Text && d[0].other(c.first()) == QLatin1String("tablet"),
              "a document that is open there takes the title and the place from here, and only the text is a question", QStringLiteral("%1 %2").arg(why).arg(c.size()));
        d[1].yield.clear();
        check(planFor(d[1], d[0]).isEmpty(), "that is settled then, too");
    }
    {
        QList<Device> d = devices(2);
        d[1].save({}, textOf(QStringLiteral("one"), "the same"));
        d[0].save({}, textOf(QStringLiteral("one"), "the same"));
        check(meet(d[1], d[0], &why) && d[0].conflicts().isEmpty(), "the same words on both: no question", why);
        d[1].save({}, textOf(QStringLiteral("one"), "later"));
        check(meet(d[1], d[0], &why) && d[0].text(QStringLiteral("one")) == QLatin1String("later") && d[0].conflicts().isEmpty(), "and what comes after it is newer than both", why);
    }
    {
        QList<Device> d = devices(2);
        d[1].save({makeOp(Op::ItemCreate, QStringLiteral("f"), QStringLiteral("draft"), QStringLiteral("one"), itemXml(QStringLiteral("f"), QStringLiteral("Folder"), {}, QStringLiteral("Folder"))),
                   makeOp(Op::ItemCreate, QStringLiteral("n1"), QStringLiteral("f"), QString(), itemXml(QStringLiteral("n1"), QStringLiteral("New 1"))),
                   makeOp(Op::ItemMove, QStringLiteral("two"), QStringLiteral("f"), QStringLiteral("n1"))},
                  textOf(QStringLiteral("n1"), "new on the way"));
        d[0].save({makeOp(Op::ItemCreate, QStringLiteral("n2"), QStringLiteral("draft"), QStringLiteral("one"), itemXml(QStringLiteral("n2"), QStringLiteral("New 2")))},
                  textOf(QStringLiteral("n2"), "new at home"));
        check(meet(d[1], d[0], &why) && IndexParts(d[0].index).childrenOf(QStringLiteral("draft")).size() == 4
                  && IndexParts(d[0].index).childrenOf(QStringLiteral("f")) == QStringList({QStringLiteral("n1"), QStringLiteral("two")})
                  && d[1].text(QStringLiteral("n2")) == QLatin1String("new at home") && d[0].text(QStringLiteral("n1")) == QLatin1String("new on the way"),
              "new documents and folders of both sides are all there", why + QString::fromUtf8(d[0].index));
    }
    {
        QList<Device> d = devices(2);
        d[1].save({makeOp(Op::ItemMove, QStringLiteral("one"), QStringLiteral("part"), QString())});
        d[0].save({makeOp(Op::ItemMove, QStringLiteral("one"), QString(), QStringLiteral("draft"))});
        ReconcilePlan p;
        check(meet(d[1], d[0], &why, &p) && IndexParts(d[0].index).parentOf(QStringLiteral("one")).isEmpty() && p.notes.size() == 1
                  && p.notes.first().what == ReconcilePlan::Note::PlaceOfHost && p.notes.first().title == QLatin1String("One"),
              "moved to two places: the host's place, and a note", why);
        check(planFor(d[1], d[0]).isEmpty(), "that is settled then");
    }
    {
        QList<Device> d = devices(2);
        d[1].save({makeOp(Op::ItemCreate, QStringLiteral("x"), QString(), QStringLiteral("draft"), itemXml(QStringLiteral("x"), QStringLiteral("X"), {}, QStringLiteral("Folder"))),
                   makeOp(Op::ItemMove, QStringLiteral("part"), QStringLiteral("x"), QString())});
        check(meet(d[1], d[0], &why), "(a second folder)", why);
        d[1].save({makeOp(Op::ItemMove, QStringLiteral("x"), QStringLiteral("draft"), QString())});
        d[0].save({makeOp(Op::ItemMove, QStringLiteral("part"), QStringLiteral("draft"), QString()), makeOp(Op::ItemMove, QStringLiteral("x"), QStringLiteral("part"), QString())});
        check(meet(d[1], d[0], &why) && IndexParts(d[0].index).order().size() == 7, "two folders moved into each other: nothing is lost", why + QString::fromUtf8(d[0].index));
    }
    {
        QList<Device> d = devices(2);
        const QString one = QStringLiteral("one");
        d[1].save({makeOp(Op::ItemFields, one, {}, {}, itemXml(one, QStringLiteral("Uno")))});
        d[0].save({makeOp(Op::ItemFields, one, {}, {}, itemXml(one, QStringLiteral("One"), QStringLiteral("label=\"2\"")))});
        check(meet(d[1], d[0], &why) && d[0].titleOf(one) == QLatin1String("Uno") && IndexParts(d[0].index).item(one).contains(QLatin1String("label=\"2\"")) && d[0].conflicts().isEmpty(),
              "a title here and a label there: both", why + IndexParts(d[0].index).item(one));
        d[1].save({makeOp(Op::ItemFields, one, {}, {}, itemXml(one, QStringLiteral("Tablet"), QStringLiteral("label=\"2\" status=\"1\"")))});
        d[0].save({makeOp(Op::ItemFields, one, {}, {}, itemXml(one, QStringLiteral("Home"), QStringLiteral("label=\"2\"")))});
        const bool ok = meet(d[1], d[0], &why);
        const Conflict c = d[0].conflicts().value(0);
        check(ok && d[0].titleOf(one) == QLatin1String("Home") && IndexParts(d[0].index).item(one).contains(QLatin1String("status=\"1\"")) && c.kind == Conflict::Fields
                  && c.names == QStringList{QStringLiteral("Title")} && c.element.contains(QLatin1String("Tablet")) && c.element.contains(QLatin1String("status=\"1\"")),
              "the title in two ways: a question about the title alone", why + QString::fromUtf8(c.toFile()));
    }
    {
        QList<Device> d = devices(2);
        const QString red = QStringLiteral("<Labels title=\"Label\"><Label id=\"1\" name=\"%1\" color=\"#f00\"/><Label id=\"2\" name=\"Blue\" color=\"#00f\"/>%2</Labels>");
        d[1].save({sectionOp(QStringLiteral("Labels"), red.arg(QStringLiteral("Red"), QStringLiteral("<Label id=\"3\" name=\"Green\" color=\"#0f0\"/>")))});
        d[0].save({sectionOp(QStringLiteral("Labels"), red.arg(QStringLiteral("Dark red"), QString()))});
        const bool ok = meet(d[1], d[0], &why);
        const QString labels = IndexParts(d[0].index).section(QStringLiteral("Labels"));
        check(ok && labels.contains(QLatin1String("Green")) && labels.contains(QLatin1String("Dark red")) && d[0].conflicts().isEmpty(), "a label renamed there, a new one here: both", why + labels);
    }
    {
        QList<Device> d = devices(2);
        const QString one = QStringLiteral("one");
        d[1].save({makeOp(Op::ItemTrash, one, QStringLiteral("trash"))});
        d[1].save({makeOp(Op::ItemDelete, one)});
        check(meet(d[1], d[0], &why) && !IndexParts(d[0].index).has(one) && !d[0].files.contains(kText.arg(one)), "deleted here, untouched there: gone on both", why);
        check(meet(d[0], d[1], &why) && !IndexParts(d[1].index).has(one), "and it does not come back the other way round", why);
    }
    {
        QList<Device> d = devices(2);
        const QString one = QStringLiteral("one");
        d[1].save({makeOp(Op::ItemDelete, one)});
        d[0].save({}, textOf(one, "still being written"));
        ReconcilePlan p;
        check(meet(d[1], d[0], &why, &p) && d[1].text(one) == QLatin1String("still being written") && p.notes.value(0).what == ReconcilePlan::Note::Kept,
              "deleted here, written in there: it stays, with a note", why);
        check(meet(d[0], d[1], &why) && d[1].text(one) == QLatin1String("still being written"), "for good", why);
    }
    {
        QList<Device> d = devices(2);
        const QString one = QStringLiteral("one");
        d[0].save({makeOp(Op::ItemDelete, one)});
        d[1].save({}, textOf(one, "written on the way"));
        ReconcilePlan p;
        check(meet(d[1], d[0], &why, &p) && d[0].text(one) == QLatin1String("written on the way") && IndexParts(d[0].index).has(one) && p.notes.value(0).what == ReconcilePlan::Note::Kept,
              "deleted there, written in here: it comes back", why);
    }
    {
        QList<Device> d = devices(2);
        d[0].save({makeOp(Op::ItemDelete, QStringLiteral("part"))});
        d[1].save({makeOp(Op::ItemCreate, QStringLiteral("n"), QStringLiteral("part"), QStringLiteral("three"), itemXml(QStringLiteral("n"), QStringLiteral("New")))},
                  textOf(QStringLiteral("n"), "in a folder that is gone"));
        check(meet(d[1], d[0], &why) && IndexParts(d[0].index).childrenOf(QStringLiteral("part")) == QStringList{QStringLiteral("n")}
                  && d[0].text(QStringLiteral("n")) == QLatin1String("in a folder that is gone"),
              "a new document in a folder that was deleted there: the folder comes back with it alone", why + QString::fromUtf8(d[0].index));
    }
    {
        QList<Device> d = devices(2);
        d[1].save({makeOp(Op::ItemDelete, QStringLiteral("part"))});
        d[0].save({makeOp(Op::ItemCreate, QStringLiteral("n"), QStringLiteral("part"), QStringLiteral("three"), itemXml(QStringLiteral("n"), QStringLiteral("New")))},
                  textOf(QStringLiteral("n"), "new"));
        check(meet(d[1], d[0], &why) && IndexParts(d[0].index).childrenOf(QStringLiteral("part")) == QStringList{QStringLiteral("n")}, "the other way round the same",
              why + QString::fromUtf8(d[0].index));
        d[1].save({makeOp(Op::ItemMove, QStringLiteral("two"), QStringLiteral("part"), QString())});
        d[0].save({makeOp(Op::ItemDelete, QStringLiteral("part"))});
        check(meet(d[1], d[0], &why) && IndexParts(d[0].index).has(QStringLiteral("two")) && d[0].text(QStringLiteral("two")) == QLatin1String("two at the beginning"),
              "a document moved into a folder that was deleted there", why + QString::fromUtf8(d[0].index));
    }
    {
        QList<Device> d = devices(2);
        const QString one = QStringLiteral("one");
        d[0].save({makeOp(Op::ItemTrash, one, QStringLiteral("trash"))});
        d[1].save({}, textOf(one, "written on the way"));
        ReconcilePlan p;
        check(meet(d[1], d[0], &why, &p) && d[0].text(one) == QLatin1String("written on the way") && IndexParts(d[0].index).isInTrash(one)
                  && p.notes.value(0).what == ReconcilePlan::Note::InTrash,
              "put into the Trash there, written in here: the text arrives, and it is said where it lies", why);
        d[0].save({makeOp(Op::ItemMove, one, QStringLiteral("draft"))});
        d[1].save({makeOp(Op::ItemMove, one, QStringLiteral("draft"), QStringLiteral("part"))});
        d[0].save({makeOp(Op::ItemTrash, one, QStringLiteral("trash"))});
        check(meet(d[1], d[0], &why) && !IndexParts(d[0].index).isInTrash(one), "taken out of the Trash on one device: it is out", why);
    }
    {
        QList<Device> d = devices(2);
        const QString dir = QStringLiteral("snapshots/one/");
        d[1].save({}, {{dir + QStringLiteral("20261226-100000.md"), "a"}, {dir + QStringLiteral("index.json"), "{\"20261226-100000.md\": \"Tablet\"}"}});
        d[0].save({}, {{dir + QStringLiteral("20261226-110000.md"), "b"}, {dir + QStringLiteral("index.json"), "{\"20261226-110000.md\": \"Home\"}"}});
        const bool ok = meet(d[1], d[0], &why);
        QJsonObject o = QJsonDocument::fromJson(d[0].files.value(dir + QStringLiteral("index.json"))).object();
        check(ok && o.size() == 2 && d[0].files.contains(dir + QStringLiteral("20261226-100000.md")) && d[0].conflicts().isEmpty(), "a snapshot on each device: both, with their titles", why);
        d[1].save({}, {{dir + QStringLiteral("20261226-120000.md"), "a"}, {dir + QStringLiteral("index.json"), "{\"20261226-120000.md\": \"Tablet\"}"}});
        d[0].save({}, {{dir + QStringLiteral("20261226-120000.md"), "b"}, {dir + QStringLiteral("index.json"), "{\"20261226-120000.md\": \"Home\"}"}});
        const bool ok2 = meet(d[1], d[0], &why);
        o = QJsonDocument::fromJson(d[0].files.value(dir + QStringLiteral("index.json"))).object();
        check(ok2 && d[0].files.value(dir + QStringLiteral("20261226-120001.md")) == "a" && d[0].files.value(dir + QStringLiteral("20261226-120000.md")) == "b"
                  && o.value(QStringLiteral("20261226-120001.md")).toString() == QLatin1String("Tablet") && o.value(QStringLiteral("20261226-120000.md")).toString() == QLatin1String("Home"),
              "two snapshots of the same second: both", why + QString::fromUtf8(d[0].files.value(dir + QStringLiteral("index.json"))));
        // 0.115.0: ... and with the same text: one file, and only one of the two titles was left
        d[1].save({}, {{dir + QStringLiteral("20261226-130000.md"), "same"}, {dir + QStringLiteral("index.json"), "{\"20261226-130000.md\": \"Tablet\"}"}});
        d[0].save({}, {{dir + QStringLiteral("20261226-130000.md"), "same"}, {dir + QStringLiteral("index.json"), "{\"20261226-130000.md\": \"Home\"}"}});
        const bool ok3 = meet(d[1], d[0], &why);
        o = QJsonDocument::fromJson(d[0].files.value(dir + QStringLiteral("index.json"))).object();
        check(ok3 && d[0].files.value(dir + QStringLiteral("20261226-130001.md")) == "same" && d[0].files.value(dir + QStringLiteral("20261226-130000.md")) == "same"
                  && o.value(QStringLiteral("20261226-130001.md")).toString() == QLatin1String("Tablet") && o.value(QStringLiteral("20261226-130000.md")).toString() == QLatin1String("Home"),
              "two snapshots of the same second with the same text: both, each with its title", why + QString::fromUtf8(d[0].files.value(dir + QStringLiteral("index.json"))));
        check(d[1].files.value(dir + QStringLiteral("20261226-130001.md")) == "same" && d[1].files.value(dir + QStringLiteral("index.json")) == d[0].files.value(dir + QStringLiteral("index.json")),
              "... on the other device, too", QString::fromUtf8(d[1].files.value(dir + QStringLiteral("index.json"))));
        d[1].save({}, {{dir + QStringLiteral("20261226-140000.md"), "same"}, {dir + QStringLiteral("index.json"), "{\"20261226-140000.md\": \"Both\"}"}});
        d[0].save({}, {{dir + QStringLiteral("20261226-140000.md"), "same"}, {dir + QStringLiteral("index.json"), "{\"20261226-140000.md\": \"Both\"}"}});
        check(meet(d[1], d[0], &why) && !d[0].files.contains(dir + QStringLiteral("20261226-140001.md")), "... with the same title as well: one snapshot", why);
    }
    {
        QList<Device> d = devices(2);
        const QString pic = QStringLiteral("content/one/pic.png");
        d[0].save({}, {{pic, "picture"}, {kText.arg(QStringLiteral("one")), "with a picture"}});
        check(meet(d[1], d[0], &why), "(a picture)", why);
        d[0].save({}, textOf(QStringLiteral("one"), "without it"), {pic});
        d[1].save({}, textOf(QStringLiteral("one"), "still with the picture"));
        check(meet(d[1], d[0], &why) && d[0].files.contains(pic) && d[0].conflicts().size() == 1, "both versions of a text keep their pictures", why);
        d[1].save({}, textOf(QStringLiteral("one"), "none here"), {pic});
        d[0].save({}, textOf(QStringLiteral("one"), "one there"));
        check(meet(d[1], d[0], &why) && d[0].files.contains(pic), "the other way round as well", why);
    }
    for (const bool encrypted : {false, true}) {
        // (the same content, sealed twice, is two files)
        QList<Device> d = devices(2);
        d[1].save({}, textOf(QStringLiteral("one"), "same"));
        d[0].save({}, textOf(QStringLiteral("one"), "same"));
        ReconcileInput in;
        in.here = d[1].side(false, true);
        in.host = d[0].side(true, true);
        for (ManifestEntry &e : in.host.files.entries)
            if (e.path == kText.arg(QStringLiteral("one")))
                e.sha256 = QStringLiteral("other");
        in.site = &d[1].site;
        in.device = d[1].id;
        in.encrypted = encrypted;
        check(reconcile(in).conflicts.size() == (encrypted ? 0 : 1), encrypted ? "encrypted: the contents are compared, not the files" : "not encrypted: the files are compared");
    }
    {
        // a project that was shared with 0.110.0: no versions yet
        QList<Device> d = devices(2);
        d[1].files[kText.arg(QStringLiteral("one"))] = "written by 0.110.0";
        d[1].files[kText.arg(QStringLiteral("two"))] = "an old state";
        ReconcileInput in;
        in.here = d[1].side(false, true);
        in.host = d[0].side(true, true);
        in.site = &d[1].site;
        in.device = d[1].id;
        in.changedHere = {{fileKey(kText.arg(QStringLiteral("one"))), VersionSite()}};
        const ReconcilePlan p = reconcile(in);
        check(p.conflicts.size() == 1 && p.conflicts.first().doc == QLatin1String("one") && p.conflicts.first().other.device == d[1].id,
              "a project of 0.110.0: what this device wrote since they parted is a question, the rest is the host's");
        in.changedHere.clear();
        in.inDoubt = true;
        check(reconcile(in).conflicts.size() == 2, "a copy that was set back without its noticing: everything that differs is a question");
    }
    for (const bool hostBack : {false, true}) {
        // the image of a whole drive is put back: everything that differs is a question, but only once (found by the random test: the device asked again
        // after each answer of the host, without end, and every time the questions came into the project once more)
        QList<Device> d = devices(2);
        d[1].save({}, textOf(QStringLiteral("one"), "of the image"));
        d[1].save({makeOp(Op::ItemFields, QStringLiteral("two"), {}, {}, itemXml(QStringLiteral("two"), QStringLiteral("Title of the image")))});
        check(meet(d[1], d[0], &why), "(a state of both)", why);
        const Device image = d[1];
        d[1].save({}, textOf(QStringLiteral("one"), "written after it"));
        d[1].save({makeOp(Op::ItemFields, QStringLiteral("two"), {}, {}, itemXml(QStringLiteral("two"), QStringLiteral("Title after it")))});
        d[1].save({sectionOp(QStringLiteral("Labels"), QStringLiteral("<Labels title=\"Label\"><Label id=\"1\" name=\"After it\" color=\"#f00\"/></Labels>"))});
        d[1].save({}, textOf(QStringLiteral("three"), "also after it"));
        check(meet(d[1], d[0], &why), "(... and a later one)", why);
        d[1] = image;
        d[1].save({}, textOf(QStringLiteral("three"), "after the image was put back")); // (under a number that was given before)
        Device &here = d[hostBack ? 0 : 1], &host = d[hostBack ? 1 : 0];
        const bool ok = meet(here, host, &why);
        const auto asked = host.conflicts();
        const auto about = [&](const char *doc) { return std::count_if(asked.begin(), asked.end(), [&](const Conflict &c) { return c.doc == QLatin1String(doc); }); };
        if (hostBack) // (what the other device has is newer; only what was written on the host after that is not to be lost)
            check(ok && asked.size() == 1 && about("three") == 1 && host.text(QStringLiteral("one")) == QLatin1String("written after it"),
                  "the drive of the host is put back: a question for the text that was written there afterwards", why + QStringLiteral(" %1 questions").arg(asked.size()));
        else
            check(ok && asked.size() == 3 && about("one") == 1 && about("three") == 1, "a drive is put back: one question for each text that differs",
                  why + QStringLiteral(" %1 questions").arg(asked.size()));
        check(here.files == host.files && !planFor(here, host).requests.size() && meet(here, host, &why) && host.conflicts().size() == asked.size(), "... and none more at the next meeting", why);
    }
    {
        // three devices, one after the other
        QList<Device> d = devices(3);
        d[1].save({}, textOf(QStringLiteral("one"), "tablet"));
        d[2].save({}, textOf(QStringLiteral("two"), "nas"));
        const bool ok = meet(d[1], d[2], &why) && meet(d[0], d[1], &why) && meet(d[2], d[0], &why);
        check(ok && d[0].files == d[1].files && d[0].files == d[2].files && d[0].text(QStringLiteral("one")) == QLatin1String("tablet") && d[0].conflicts().isEmpty(),
              "what is passed on by a third device is no question", why);
    }
    {
        QList<Device> d = devices(2);
        OpList many;
        QMap<QString, QByteArray> texts;
        for (int i = 0; i < 3000; ++i) {
            const QString id = QStringLiteral("m%1").arg(i);
            many << makeOp(Op::ItemCreate, id, QStringLiteral("draft"), i ? QStringLiteral("m%1").arg(i - 1) : QString(), itemXml(id, QStringLiteral("Many %1").arg(i)));
            texts.insert(kText.arg(id), "text " + QByteArray::number(i));
        }
        d[1].save(many, texts);
        ReconcilePlan p;
        const bool ok = meet(d[1], d[0], &why, &p);
        qsizetype most = 0;
        for (const ReconcilePlan::Request &r : p.requests)
            most = qMax(most, QJsonDocument(r.versions).toJson(QJsonDocument::Compact).size());
        check(ok && p.requests.size() > 3 && most < 400 * 1024 && IndexParts(d[0].index).order() == IndexParts(d[1].index).order(), "3,000 new documents: several requests, the right order",
              why + QStringLiteral(" %1 requests, %2 bytes").arg(p.requests.size()).arg(most));
        d[1].save({makeOp(Op::ItemMove, QStringLiteral("m1"), QStringLiteral("m0"), QString())});
        check(planFor(d[1], d[0]).requests.value(0).ops.size() == 1, "one move is one operation");
    }
}

// ---------------------------------------------------------------- random

struct Many {
    QRandomGenerator rnd;
    bool tell = false;
    bool images = false;
    int next = 0, saves = 0, meetings = 0, questions = 0;
    QStringList story;
    QHash<QString, VersionVector> written; // every text that was ever written -> its version
    QString why;

    void say(const QString &s)
    {
        story << s;
        if (tell)
            std::printf("  %s\n", qPrintable(s));
    }
    QString anyItem(const IndexParts &p, bool folders)
    {
        QStringList all;
        for (const QString &id : p.order())
            if (id != QLatin1String("draft") && id != QLatin1String("trash") && (!folders || !p.item(id).contains(QLatin1String("type=\"Text\""))))
                all << id;
        return all.isEmpty() ? QString() : all.at(rnd.bounded(int(all.size())));
    }
    QString anyFolder(const IndexParts &p)
    {
        const QString f = rnd.bounded(3) ? anyItem(p, true) : QString();
        return f.isEmpty() ? QStringLiteral("draft") : f;
    }
    QString anySibling(const IndexParts &p, const QString &folder)
    {
        const QStringList kids = p.childrenOf(folder);
        const int i = rnd.bounded(int(kids.size()) + 1);
        return kids.value(i - 1);
    }
    void change(Device &d)
    {
        const IndexParts p(d.index);
        const QString id = anyItem(p, false);
        const int what = rnd.bounded(12);
        ++saves;
        if (what <= 3 && !id.isEmpty()) {
            const QByteArray words = "words " + QByteArray::number(++next) + " of " + d.name.toUtf8();
            d.save({}, textOf(id, words));
            written.insert(QString::fromUtf8(words), d.versions.vector(fileKey(kText.arg(id))));
            say(QStringLiteral("%1 writes %2 in %3").arg(d.name, QString::fromUtf8(words), id));
        } else if (what <= 5) {
            const QString n = QStringLiteral("n%1").arg(++next), folder = anyFolder(p);
            const bool isFolder = rnd.bounded(3) == 0;
            const QByteArray words = "words " + QByteArray::number(++next) + " of " + d.name.toUtf8();
            d.save({makeOp(Op::ItemCreate, n, folder, anySibling(p, folder), itemXml(n, QStringLiteral("New %1").arg(n), {}, isFolder ? QStringLiteral("Folder") : QStringLiteral("Text")))},
                   isFolder ? QMap<QString, QByteArray>() : textOf(n, words));
            if (!isFolder)
                written.insert(QString::fromUtf8(words), d.versions.vector(fileKey(kText.arg(n))));
            say(QStringLiteral("%1 makes %2 in %3 (%4)").arg(d.name, n, folder, QString::fromUtf8(words)));
        } else if (what <= 7 && !id.isEmpty()) {
            QString folder = anyFolder(p);
            if (rnd.bounded(4) == 0)
                folder = QStringLiteral("trash");
            if (p.below(id).contains(folder))
                return;
            QString after = anySibling(p, folder);
            if (after == id)
                after.clear();
            const bool trash = folder == QLatin1String("trash") && !p.isInTrash(id);
            d.save({makeOp(trash ? Op::ItemTrash : Op::ItemMove, id, folder, after)});
            say(QStringLiteral("%1 moves %2 to %3 after %4").arg(d.name, id, folder, after));
        } else if (what == 8 && !id.isEmpty()) {
            d.save({makeOp(Op::ItemFields, id, {}, {},
                           itemXml(id, QStringLiteral("Title %1").arg(++next), rnd.bounded(2) ? QStringLiteral("label=\"%1\"").arg(rnd.bounded(3)) : QString(),
                                   p.item(id).contains(QLatin1String("type=\"Folder\"")) ? QStringLiteral("Folder") : QStringLiteral("Text")))});
            say(QStringLiteral("%1 renames %2").arg(d.name, id));
        } else if (what == 9) {
            const QStringList inTrash = p.childrenOf(QStringLiteral("trash"));
            const QString gone = inTrash.isEmpty() ? id : inTrash.at(rnd.bounded(int(inTrash.size())));
            if (gone.isEmpty())
                return;
            for (const QString &below : p.below(gone)) // (what a writer deletes for good is meant to go)
                written.remove(d.text(below));
            d.save({makeOp(Op::ItemDelete, gone)});
            say(QStringLiteral("%1 deletes %2").arg(d.name, gone));
        } else if (what == 10) {
            const int n = rnd.bounded(4);
            d.save({sectionOp(QStringLiteral("Labels"), QStringLiteral("<Labels title=\"Label\"><Label id=\"%1\" name=\"L%2\" color=\"#fff\"/></Labels>").arg(n).arg(++next))});
            say(QStringLiteral("%1 changes the labels").arg(d.name));
        } else {
            const QList<Conflict> open = d.conflicts();
            if (open.isEmpty())
                return;
            const Conflict c = open.at(rnd.bounded(int(open.size())));
            QMap<QString, QByteArray> puts;
            if (c.kind == Conflict::Text && d.files.contains(c.path)) {
                const QByteArray other = d.files.value(Conflict::contentPath(c.id));
                if (rnd.bounded(2)) {
                    written.remove(d.text(c.doc));
                    puts.insert(c.path, other);
                } else {
                    written.remove(QString::fromUtf8(other));
                }
            } else {
                written.remove(QString::fromUtf8(d.files.value(Conflict::contentPath(c.id))));
            }
            d.save({}, puts, {Conflict::recordPath(c.id), Conflict::contentPath(c.id)});
            if (!puts.isEmpty()) {
                const QString text = QString::fromUtf8(puts.first());
                if (!m_chosen[d.name].contains(text))
                    m_chosen[d.name].insert(text, written.contains(text) ? QList<VersionVector>{written.value(text)} : QList<VersionVector>());
                written.insert(text, d.versions.vector(fileKey(c.path)));
            }
            say(QStringLiteral("%1 answers the question %2 about %3").arg(d.name, c.id, c.doc));
        }
    }
    // every text that somebody wrote is in the project, or in a question, or an answer or a later text took its place
    bool nothingLost(const Device &d)
    {
        QSet<QString> there;
        for (const QByteArray &b : d.files)
            there.insert(QString::fromUtf8(b));
        QList<VersionVector> standing;
        for (auto it = written.constBegin(); it != written.constEnd(); ++it) {
            if (there.contains(it.key()))
                continue;
            bool followed = false;
            for (const auto &all : std::as_const(m_all))
                if (all.first != it.key() && all.second.comparedTo(it.value()) == VersionVector::Order::Newer)
                    followed = true;
            if (!followed) {
                why = QStringLiteral("\"%1\" is nowhere").arg(it.key());
                return false;
            }
        }
        return true;
    }
    QList<std::pair<QString, VersionVector>> m_all;
    // Texts that a device chose in the answer to a question since its image was made, with what was known of them before (nothing: another device's
    // answer had dropped them already). When its drive is put back, its answer never was
    QHash<QString, QHash<QString, QList<VersionVector>>> m_chosen;
    // the count of a device that every other one knows of (whichever it meets first has to notice that it was put back)
    static qint64 known(const QList<Device> &d, const Device &x)
    {
        qint64 least = std::numeric_limits<qint64>::max();
        for (const Device &one : d)
            if (one.id != x.id)
                least = qMin(least, one.versions.highest(x.site.name()));
        return least;
    }

    bool run(quint32 seed)
    {
        rnd.seed(seed);
        const int n = 2 + rnd.bounded(3);
        QList<Device> d = devices(n);
        QList<Device> image(n);
        QList<VersionSite> lost(n, VersionSite{QString(), 0, 0});
        const int steps = 10 + rnd.bounded(50);
        for (int i = 0; i < steps; ++i) {
            if (images && rnd.bounded(12) == 0) { // the image of a whole drive is made, or put back
                const int x = rnd.bounded(n);
                if (!image[x].id.isEmpty() && rnd.bounded(2)) {
                    // (nor when the only device that knows what the first one had counted is put back as well)
                    QList<Device> then = d;
                    then[x] = image[x];
                    bool noticed = true;
                    for (int y = 0; y < n; ++y)
                        if (y != x && lost[y].run == d[y].site.run && d[y].site.tick >= known(then, d[y]))
                            noticed = false;
                    if (!noticed)
                        continue;
                    say(QStringLiteral("%1 is put back").arg(d[x].name));
                    lost[x] = d[x].site;
                    d[x] = image[x];
                    const QHash<QString, QList<VersionVector>> chosen = m_chosen.take(d[x].name);
                    for (auto it = chosen.begin(); it != chosen.end(); ++it) {
                        written.remove(it.key());
                        if (!it.value().isEmpty())
                            written.insert(it.key(), it.value().first());
                    }
                    for (auto it = written.begin(); it != written.end();) // (what nobody else has by now is gone with the drive)
                        it = std::any_of(d.begin(), d.end(), [&](const Device &one) { return one.files.values().contains(it.key().toUtf8()); }) ? std::next(it) : written.erase(it);
                } else {
                    say(QStringLiteral("an image of %1").arg(d[x].name));
                    image[x] = d[x];
                    m_chosen.remove(d[x].name);
                }
            } else if (rnd.bounded(5)) {
                const int who = rnd.bounded(n);
                Device &x = d[who];
                // (a drive that was put back shows by its count: one that has counted as far again as the others know of it, before it met them, is not told
                // from the one that was lost. A known limit, docs/dev-notes/live-sync.md)
                if (lost[who].run == x.site.run && x.site.tick + 1 >= known(d, x))
                    continue;
                const auto before = written;
                change(x);
                for (auto it = written.constBegin(); it != written.constEnd(); ++it)
                    if (!before.contains(it.key()) || before.value(it.key()) != it.value())
                        m_all << std::pair<QString, VersionVector>{it.key(), it.value()};
                if (!IndexParts(x.index).isValid())
                    return false;
            } else {
                const int a = rnd.bounded(n);
                int b = rnd.bounded(n);
                if (a == b)
                    continue;
                const int cut = rnd.bounded(6) == 0 ? rnd.bounded(2) : -1;
                say(QStringLiteral("%1 meets %2%3").arg(d[a].name, d[b].name, cut >= 0 ? QStringLiteral(" (cut off)") : QString()));
                ++meetings;
                if (!meet(d[a], d[b], &why, nullptr, cut))
                    return false;
            }
        }
        // the end: everybody meets the first one, twice
        say(QStringLiteral("the end"));
        for (int round = 0; round < (images ? 3 : 2); ++round) // (a device that was put back is noticed by the others one after the other)
            for (int i = 1; i < n; ++i) {
                QStringList before = d[0].texts();
                if (!meet(d[i], d[0], &why))
                    return false;
                for (const QString &t : std::as_const(before))
                    if (!d[0].texts().contains(t))
                        say(QStringLiteral("  after %1 met %2 this is gone: %3").arg(d[i].name, d[0].name, t));
            }
        for (int i = 1; i < n; ++i)
            if (d[i].files != d[0].files || canonicalIndex(d[i].index) != canonicalIndex(d[0].index)) {
                why = QStringLiteral("%1 and %2 have different projects").arg(d[i].name, d[0].name);
                return false;
            }
        questions += int(d[0].conflicts().size());
        // every text belongs to an item
        const IndexParts p(d[0].index);
        for (const QString &f : d[0].files.keys())
            if (const PathInfo info = classify(f); info.kind == PathKind::Text && !p.has(info.id)) {
                why = QStringLiteral("%1 has no item").arg(f);
                return false;
            }
        return nothingLost(d[0]);
    }
};

// 0.116.0: the files of a series and of its objects, changed on two devices that knew nothing of each other
static void seriesPart()
{
    std::printf("== the world of a series\n");
    QString why;
    const QString sheet = QStringLiteral("tooldata/series/mara.json"), object = QStringLiteral("objects/characters/mara.json");
    const auto value = [](const QString &line, const QString &v, const QJsonObject &knows = {}) {
        QJsonObject o{{QStringLiteral("mark"), line + QStringLiteral(":1")}, {QStringLiteral("value"), v}, {QStringLiteral("book"), QStringLiteral("b")}, {QStringLiteral("at"), QStringLiteral("2027-01-01T10:00:00Z")}};
        if (!knows.isEmpty())
            o.insert(QStringLiteral("knows"), knows);
        return o;
    };
    const auto sheetOf = [](const QMap<QString, QJsonObject> &entries) {
        QJsonObject es;
        for (auto it = entries.cbegin(); it != entries.cend(); ++it)
            es.insert(it.key(), QJsonObject{{QStringLiteral("now"), QJsonArray{*it}}});
        return QJsonDocument(QJsonObject{{QStringLiteral("format"), 1}, {QStringLiteral("id"), QStringLiteral("mara")}, {QStringLiteral("category"), QStringLiteral("characters")}, {QStringLiteral("entries"), es},
                                         {QStringLiteral("local"), QJsonObject{{QStringLiteral("object"), QStringLiteral("mara")}}}}).toJson(QJsonDocument::Compact);
    };
    const auto objectOf = [](const QString &hair, const QString &eyes, const QString &folder = QString()) {
        QJsonObject o{{QStringLiteral("format"), 1}, {QStringLiteral("id"), QStringLiteral("mara")}, {QStringLiteral("category"), QStringLiteral("characters")}, {QStringLiteral("name"), QStringLiteral("Mara Venn")},
                      {QStringLiteral("modified"), hair + eyes}, {QStringLiteral("fields"), QJsonObject{{QStringLiteral("hair"), hair}, {QStringLiteral("eyes"), eyes}}}};
        if (!folder.isEmpty())
            o.insert(QStringLiteral("folder"), folder);
        return QJsonDocument(o).toJson();
    };
    const QString L0 = QStringLiteral("0000000000000001"), L1 = QStringLiteral("0000000000000002"), L2 = QStringLiteral("0000000000000003");
    const QJsonObject knows{{L0, 1}};
    const auto start = [&] {
        QList<Device> d = devices(2);
        d[0].save({}, {{sheet, sheetOf({{QStringLiteral("f:hair"), value(L0, QStringLiteral("black"))}, {QStringLiteral("f:eyes"), value(L0, QStringLiteral("gray"))}})}, {object, objectOf(QStringLiteral("black"), QStringLiteral("gray"))}});
        meet(d[1], d[0], &why);
        return d;
    };
    {
        QList<Device> d = start();
        d[0].save({}, {{sheet, sheetOf({{QStringLiteral("f:hair"), value(L1, QStringLiteral("white"), knows)}, {QStringLiteral("f:eyes"), value(L0, QStringLiteral("gray"))}})}, {object, objectOf(QStringLiteral("white"), QStringLiteral("gray"))}});
        d[1].save({}, {{sheet, sheetOf({{QStringLiteral("f:hair"), value(L2, QStringLiteral("red"), knows)}, {QStringLiteral("f:eyes"), value(L2, QStringLiteral("green"), knows)}})}, {object, objectOf(QStringLiteral("red"), QStringLiteral("green"))}});
        ReconcilePlan asksFirst = planFor(d[1], d[0], false);
        check(asksFirst.need.contains(sheet) && asksFirst.need.contains(object) && asksFirst.requests.isEmpty(), "the host's two files are fetched first", asksFirst.need.join(QLatin1Char(' ')));
        ReconcilePlan p;
        check(meet(d[1], d[0], &why, &p) && p.conflicts.isEmpty() && d[0].conflicts().isEmpty(), "a shared character changed on both devices: no question of Live Sync", why);
        const QString both = QString::fromUtf8(d[0].files.value(sheet));
        check(both.contains(QLatin1String("white")) && both.contains(QLatin1String("red")) && both.contains(QLatin1String("green")) && !both.contains(QLatin1String("damaged")) && d[0].files == d[1].files,
              "the sheet of the series has what both wrote, on both devices", both);
        check(d[0].files.value(object).contains("white"), "the object stands as the host has it");
        check(planFor(d[1], d[0]).isEmpty() && planFor(d[0], d[1]).isEmpty(), "... and nothing is left to send");
    }
    {
        QList<Device> d = start();
        d[0].save({}, {{object, objectOf(QStringLiteral("white"), QStringLiteral("gray"))}});
        d[1].save({}, {{object, objectOf(QStringLiteral("red"), QStringLiteral("gray"))}}); // (a program of 0.115: the sheet knows nothing of it)
        check(meet(d[1], d[0], &why) && d[0].conflicts().size() == 1 && d[0].other(d[0].conflicts().value(0)).contains(QLatin1String("red")), "what the sheet does not have is a question, as before", why);
    }
    {
        QList<Device> d = start();
        d[0].save({}, {{sheet, sheetOf({{QStringLiteral("f:hair"), value(L1, QStringLiteral("white"), knows)}})}, {object, objectOf(QStringLiteral("white"), QStringLiteral("gray"))}});
        d[1].save({}, {{sheet, QByteArray("{")}, {object, objectOf(QStringLiteral("red"), QStringLiteral("gray"))}});
        check(meet(d[1], d[0], &why) && d[0].conflicts().size() == 2 && d[0].files.value(sheet).contains("white"), "a damaged sheet on one device: questions, and the whole one stands", why);
    }
}

// 0.116.0: who appears where, the plot grid, and the timeline of the story, changed on two devices that knew nothing of each other
static void storyPart()
{
    std::printf("== the tables of the story\n");
    QString why;
    const auto json = [](const QJsonObject &o) { return QJsonDocument(o).toJson(QJsonDocument::Compact); };
    const auto at = [](const Device &d, const QString &path) { return QJsonDocument::fromJson(d.files.value(path)).object(); };
    const auto apart = [&](const QString &path, const QJsonObject &first, const QJsonObject &host, const QJsonObject &mine) {
        QList<Device> d = devices(2);
        if (!first.isEmpty())
            d[0].save({}, {{path, json(first)}});
        meet(d[1], d[0], &why);
        d[0].save({}, {{path, json(host)}});
        d[1].save({}, {{path, json(mine)}});
        return d;
    };
    const QString notes = QStringLiteral("tooldata/plot-grid/s-one.json");
    const auto notesOf = [](const QJsonObject &n) { return QJsonObject{{QStringLiteral("format"), 1}, {QStringLiteral("scene"), QStringLiteral("one")}, {QStringLiteral("notes"), n}}; };
    {
        QList<Device> d = apart(notes, notesOf({{QStringLiteral("rope"), QStringLiteral("found")}, {QStringLiteral("feud"), QStringLiteral("old")}}),
                                notesOf({{QStringLiteral("rope"), QStringLiteral("found by Edda")}, {QStringLiteral("feud"), QStringLiteral("the letter")}}),
                                notesOf({{QStringLiteral("rope"), QStringLiteral("found")}, {QStringLiteral("feud"), QStringLiteral("the knife")}, {QStringLiteral("map"), QStringLiteral("torn")}}));
        const ReconcilePlan asksFirst = planFor(d[1], d[0], false);
        check(asksFirst.need.contains(notes) && asksFirst.requests.isEmpty(), "the host's notes are fetched first", asksFirst.need.join(QLatin1Char(' ')));
        check(meet(d[1], d[0], &why) && d[0].conflicts().isEmpty() && d[0].files == d[1].files, "notes of one scene, written on both devices: no question, and both have the same", why);
        const QJsonObject n = at(d[0], notes).value(QStringLiteral("notes")).toObject();
        check(n.value(QStringLiteral("rope")).toString() == QLatin1String("found by Edda") && n.value(QStringLiteral("map")).toString() == QLatin1String("torn")
                  && n.value(QStringLiteral("feud")).toString() == QLatin1String("the letter\nthe knife"),
              "... everything that both wrote is there, two notes of one cell one below the other", QString::fromUtf8(d[0].files.value(notes)));
        check(planFor(d[1], d[0]).isEmpty() && planFor(d[0], d[1]).isEmpty(), "... and nothing is left to send");
    }
    const QString rope = QStringLiteral("tooldata/plot-grid/l-rope.json");
    const auto lineOf = [](const QString &name, const QString &color, double order) {
        return QJsonObject{{QStringLiteral("format"), 1}, {QStringLiteral("line"), QStringLiteral("rope")}, {QStringLiteral("name"), name}, {QStringLiteral("color"), color}, {QStringLiteral("order"), order}};
    };
    {
        QList<Device> d = apart(rope, lineOf(QStringLiteral("The rope"), QStringLiteral("#2a78d6"), 1), lineOf(QStringLiteral("The rope"), QStringLiteral("#eb6834"), 3), lineOf(QStringLiteral("The rope"), QStringLiteral("#1baf7a"), 2));
        check(meet(d[1], d[0], &why) && d[0].conflicts().isEmpty() && at(d[0], rope).value(QStringLiteral("color")).toString() == QLatin1String("#eb6834") && d[0].files == d[1].files,
              "another color and another place of a plot line on both devices: no question, the host's stands", why);
    }
    {
        QList<Device> d = apart(rope, lineOf(QStringLiteral("The rope"), QStringLiteral("#2a78d6"), 1), lineOf(QStringLiteral("The long rope"), QStringLiteral("#2a78d6"), 1), lineOf(QStringLiteral("The noose"), QStringLiteral("#2a78d6"), 1));
        check(meet(d[1], d[0], &why) && d[0].conflicts().size() == 1 && at(d[0], rope).value(QStringLiteral("name")).toString() == QLatin1String("The long rope")
                  && d[0].other(d[0].conflicts().value(0)).contains(QLatin1String("The noose")),
              "two names of one plot line: a question, and the other name is kept", why);
    }
    const QString time = QStringLiteral("tooldata/story-timeline/s-one.json");
    const auto timeOf = [](int month, int day, int lasts, const QString &unit, const QStringList &fine = {}) {
        QJsonObject o{{QStringLiteral("format"), 1}, {QStringLiteral("scene"), QStringLiteral("one")}, {QStringLiteral("when"), QJsonObject{{QStringLiteral("year"), 1923}, {QStringLiteral("month"), month}, {QStringLiteral("day"), day}}}};
        if (lasts) {
            o.insert(QStringLiteral("lasts"), lasts);
            o.insert(QStringLiteral("unit"), unit);
        }
        if (!fine.isEmpty())
            o.insert(QStringLiteral("fine"), QJsonArray::fromStringList(fine));
        return o;
    };
    {
        QList<Device> d = apart(time, timeOf(3, 4, 0, {}), timeOf(3, 4, 2, QStringLiteral("h"), {QStringLiteral("two edda")}), timeOf(3, 4, 0, {}, {QStringLiteral("three ned")}));
        check(meet(d[1], d[0], &why) && d[0].conflicts().isEmpty() && at(d[0], time).value(QStringLiteral("lasts")).toInt() == 2 && at(d[0], time).value(QStringLiteral("fine")).toArray().size() == 2,
              "how long a scene lasts from one, what is right about two places from both", QString::fromUtf8(d[0].files.value(time)));
    }
    {
        QList<Device> d = apart(time, timeOf(3, 4, 0, {}), timeOf(5, 4, 0, {}), timeOf(3, 9, 0, {}));
        check(meet(d[1], d[0], &why) && d[0].conflicts().size() == 1 && at(d[0], time).value(QStringLiteral("when")) == timeOf(5, 4, 0, {}).value(QStringLiteral("when")),
              "another month on one and another day on the other: a question, never a date that nobody wrote", QString::fromUtf8(d[0].files.value(time)));
        d = apart(time, timeOf(3, 4, 1, QStringLiteral("h")), timeOf(3, 4, 2, QStringLiteral("h")), timeOf(3, 4, 30, QStringLiteral("min")));
        check(meet(d[1], d[0], &why) && d[0].conflicts().size() == 1 && at(d[0], time).value(QStringLiteral("unit")).toString() == QLatin1String("h"),
              "two hours on one and 30 minutes on the other: a question, never 2 minutes", QString::fromUtf8(d[0].files.value(time)));
    }
    const QString marks = QStringLiteral("tooldata/who-appears/s-one.json");
    const auto marksOf = [](const QJsonObject &m) { return QJsonObject{{QStringLiteral("format"), 1}, {QStringLiteral("scene"), QStringLiteral("one")}, {QStringLiteral("marks"), m}}; };
    {
        QList<Device> d = apart(marks, {}, marksOf({{QStringLiteral("edda"), QStringLiteral("here")}, {QStringLiteral("ned"), QStringLiteral("not")}}), marksOf({{QStringLiteral("edda"), QStringLiteral("not")}, {QStringLiteral("inn"), QStringLiteral("here")}}));
        const bool met = meet(d[1], d[0], &why);
        const QJsonObject m = at(d[0], marks).value(QStringLiteral("marks")).toObject();
        check(met && d[0].conflicts().isEmpty() && m.size() == 3 && m.value(QStringLiteral("edda")).toString() == QLatin1String("here"), "marks of one scene, set on both devices for the first time: all of them, and the host's where both set one",
              QString::fromUtf8(d[0].files.value(marks)));
    }
    {
        QList<Device> d = devices(2);
        d[0].save({}, {{notes, json(notesOf({{QStringLiteral("rope"), QStringLiteral("found")}}))}});
        d[1].save({}, {{notes, QByteArray("{")}});
        check(meet(d[1], d[0], &why) && d[0].conflicts().size() == 1 && d[0].files.value(notes).contains("found"), "a damaged file on one device: a question, and the whole one stands", why);
    }
}

static void many(int runs, int from, bool images)
{
    std::printf(images ? "== many, with drives that are put back\n" : "== many\n");
    int bad = 0, saves = 0, meetings = 0, questions = 0;
    QString first;
    for (int seed = from; seed < from + runs; ++seed) {
        Many m;
        m.images = images;
        if (!m.run(quint32(seed)) && ++bad <= 5)
            first += QStringLiteral("seed %1: %2; ").arg(seed).arg(m.why);
        saves += m.saves;
        meetings += m.meetings;
        questions += m.questions;
    }
    std::printf("(%d runs, %d changes, %d meetings, %d questions left)\n", runs, saves, meetings, questions);
    check(bad == 0, images ? "... also when the drive of a device is put back" : "random changes on two to four devices that meet in any order: nothing written is lost, all end with the same project",
          QStringLiteral("%1 of %2 runs: %3").arg(bad).arg(runs).arg(first));
    check(questions > runs / 20 && meetings > runs, "(there was something to put together)");
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const QStringList args = app.arguments();
    if (const qsizetype i = args.indexOf(QStringLiteral("--seed")); i > 0) {
        Many m;
        m.tell = true;
        m.images = args.contains(QStringLiteral("--images"));
        const bool ok = m.run(args.value(i + 1).toUInt());
        std::printf("%s %s\n", ok ? "fine" : "WRONG", qPrintable(m.why));
        return ok ? 0 : 1;
    }
    const qsizetype r = args.indexOf(QStringLiteral("--runs"));
    const qsizetype from = args.indexOf(QStringLiteral("--from"));
    versionsPart();
    partsPart();
    cases();
    seriesPart();
    storyPart();
    for (const bool images : {false, true})
        many(r > 0 ? args.value(r + 1).toInt() : 400, from > 0 ? args.value(from + 1).toInt() : 1, images);
    std::printf("%d failure(s)\n", failures);
    return failures;
}
