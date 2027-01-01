#include "core/NameFinder.h"

#include "core/BinderItem.h"
#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "core/Objects.h"
#include "core/Project.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QRegularExpression>

#include <algorithm>

namespace qb {
namespace story {

namespace {

// the words that stand before a name, in English and German (and the other forms of the German ones)
bool isArticle(QStringView w)
{
    static const QSet<QString> all{QStringLiteral("the"), QStringLiteral("a"),   QStringLiteral("an"),   QStringLiteral("der"),  QStringLiteral("die"),
                                   QStringLiteral("das"), QStringLiteral("des"), QStringLiteral("dem"),  QStringLiteral("den"),  QStringLiteral("ein"),
                                   QStringLiteral("eine"), QStringLiteral("einen"), QStringLiteral("einem"), QStringLiteral("einer"), QStringLiteral("eines"),
                                   QStringLiteral("zum"), QStringLiteral("zur"), QStringLiteral("im"), QStringLiteral("am"), QStringLiteral("vom"),
                                   QStringLiteral("beim"), QStringLiteral("ins")};
    return w.size() <= 5 && all.contains(w.toString().toLower());
}

// words of a name that alone do not name anybody
bool isTitle(const QString &w)
{
    static const QSet<QString> all = [] {
        QSet<QString> s;
        for (const char *t : {"dr", "mr", "mrs", "ms", "miss", "mister", "sir", "dame", "lady", "lord", "madam", "captain", "doctor", "professor", "prof", "king",
                              "queen", "prince", "princess", "count", "countess", "duke", "duchess", "baron", "baroness", "emperor", "empress", "father", "mother",
                              "brother", "sister", "uncle", "aunt", "grandfather", "grandmother", "old", "young", "big", "little", "saint", "st", "san", "santa",
                              "junior", "senior", "jr", "sr", "general", "colonel", "major", "lieutenant", "sergeant", "inspector", "detective", "officer",
                              "herr", "frau", "fräulein", "doktor", "kapitän", "könig", "königin", "prinz", "prinzessin", "graf", "gräfin", "herzog",
                              "herzogin", "freiherr", "kaiser", "kaiserin", "vater", "mutter", "bruder", "schwester", "onkel", "tante", "großvater",
                              "großmutter", "opa", "oma", "alte", "alter", "junge", "junger", "kleine", "kleiner", "große", "großer", "sankt", "oberst", "hauptmann",
                              "leutnant", "kommissar", "kommissarin", "von", "van", "vom", "zu", "zur", "zum", "de", "del", "della", "di", "da", "do", "dos",
                              "du", "la", "le", "les", "el", "al", "bin", "ibn", "ben", "of", "and", "und", "y", "mc", "mac", "ten", "ter"})
            s.insert(QString::fromUtf8(t));
        return s;
    }();
    return all.contains(w.toLower()) || isArticle(w);
}

bool isWordChar(QChar c) { return c.isLetterOrNumber() || c.isMark() || c.isSurrogate(); }

// scripts that put no spaces between words
bool withoutSpaces(const QString &s)
{
    for (const QChar c : s) {
        const QChar::Script script = c.script();
        if (script == QChar::Script_Han || script == QChar::Script_Hiragana || script == QChar::Script_Katakana || script == QChar::Script_Thai
            || script == QChar::Script_Lao || script == QChar::Script_Khmer || script == QChar::Script_Myanmar)
            return true;
    }
    return false;
}

struct Span {
    qsizetype at, length;
};

QList<Span> wordsOf(QStringView text)
{
    QList<Span> out;
    const qsizetype n = text.size();
    for (qsizetype i = 0; i < n;) {
        if (!isWordChar(text.at(i))) {
            ++i;
            continue;
        }
        const qsizetype from = i;
        while (i < n && isWordChar(text.at(i)))
            ++i;
        out.append({from, i - from});
    }
    return out;
}

// what may stand between the words of one name: a space, a hyphen, an apostrophe, the period of "Dr."
bool joins(QStringView between)
{
    if (between.isEmpty() || between.size() > 3)
        return false;
    for (const QChar c : between)
        if (!(c == QLatin1Char(' ') || c == QChar(0xa0) || c == QLatin1Char('-') || c == QChar(0x2011) || c == QLatin1Char('\'') || c == QChar(0x2019)
              || c == QLatin1Char('.') || c == QLatin1Char('_')))
            return false;
    return true;
}

QString cleaned(QString name)
{
    static const QRegularExpression brackets(QStringLiteral("\\s*[(\\[][^)\\]]*[)\\]]")), spaces(QStringLiteral("\\s+"));
    name.remove(brackets);
    name.replace(spaces, QStringLiteral(" "));
    while (!name.isEmpty() && !isWordChar(name.at(0)))
        name.remove(0, 1);
    while (!name.isEmpty() && !isWordChar(name.at(name.size() - 1)) && name.at(name.size() - 1) != QLatin1Char('.'))
        name.chop(1);
    return name.trimmed();
}

} // namespace

Kind kindOf(const objects::Category *c)
{
    if (!c)
        return Kind::Thing;
    if (c->id == QLatin1String("characters") || c->field(QStringLiteral("fullName")) || c->field(QStringLiteral("aliases")))
        return Kind::Person;
    if (c->id == QLatin1String("locations") || c->id == QLatin1String("pois"))
        return Kind::Place;
    return Kind::Thing;
}

QHash<QString, ObjectNames> namesOf(const objects::Store *store, const Board &board)
{
    QHash<QString, ObjectNames> out;
    if (!store)
        return out;
    const QString unnamed = objects::Store::tr("Unnamed");
    QHash<QString, QStringList> whole, parts; // small letters -> the objects that have it
    const QList<const objects::Object *> all = store->objects();
    for (const objects::Object *o : all) {
        ObjectNames n;
        n.object = o->id;
        n.kind = kindOf(store->category(o->category));
        const auto add = [&](const QString &text, bool part) {
            if (text.size() < 2 || text == unnamed)
                return;
            for (const Name &x : std::as_const(n.names))
                if (x.text.compare(text, Qt::CaseInsensitive) == 0)
                    return;
            Name x;
            x.text = text;
            x.part = part;
            n.names << x;
            QStringList &owners = (part ? parts : whole)[text.toLower()];
            owners << o->id;
        };
        QStringList full{cleaned(o->name)};
        if (n.kind == Kind::Person) {
            // "Holt, Mara"
            if (const QStringList l = full.first().split(QStringLiteral(", ")); l.size() == 2 && !l.at(0).contains(QLatin1Char(' ')))
                full[0] = l.at(1) + QLatin1Char(' ') + l.at(0);
            full << cleaned(o->text(QStringLiteral("fullName")));
        }
        for (const QString &f : std::as_const(full))
            add(f, false);
        if (n.kind == Kind::Person) {
            static const QRegularExpression separators(QStringLiteral("[,;/\\n]"));
            for (const QString &a : o->text(QStringLiteral("aliases")).split(separators, Qt::SkipEmptyParts))
                add(cleaned(a), false);
            for (const QString &f : std::as_const(full)) {
                const QStringList l = f.split(QLatin1Char(' '), Qt::SkipEmptyParts);
                for (const QString &w : l)
                    if (l.size() > 1 && w.at(0).isUpper() && !isTitle(w.endsWith(QLatin1Char('.')) ? w.chopped(1) : w) && !w.endsWith(QLatin1Char('.')))
                        add(w, true);
            }
        }
        out.insert(o->id, n);
    }
    const auto nameOf = [&](const QString &id) { return store->object(id)->name; };
    for (ObjectNames &n : out) {
        const NameRules rules = board.rules(n.object);
        n.hidden = rules.hidden;
        n.exact = rules.exact;
        const objects::Object *o = store->object(n.object);
        const bool article = isArticle(o->name.section(QLatin1Char(' '), 0, 0)); // ("The Keeper": "Keeper" alone is a word, not a name)
        for (Name &x : n.names) {
            const QString key = x.text.toLower();
            for (const QStringList &owners : {whole.value(key), parts.value(key)})
                for (const QString &id : owners)
                    if (id != n.object && !x.alsoOf.contains(nameOf(id)))
                        x.alsoOf << nameOf(id);
            if (x.part && (!x.alsoOf.isEmpty() || article))
                x.on = false;
            if (rules.more.contains(x.text))
                x.on = true;
            if (rules.off.contains(x.text)) // (switched on once, and off again later)
                x.on = false;
        }
        for (const QString &m : rules.more)
            if (std::none_of(n.names.begin(), n.names.end(), [&](const Name &x) { return x.text == m; })) {
                Name x;
                x.text = m;
                x.added = true;
                x.on = !rules.off.contains(m);
                n.names << x;
            }
    }
    return out;
}

// ---------------------------------------------------------------- the finder

quint64 Finder::keyOf(QStringView word)
{
    if (isArticle(word))
        return 1;
    quint64 key = 0;
    for (qsizetype i = 0; i < qMin<qsizetype>(3, word.size()); ++i)
        key = (key << 16) | word.at(i).toCaseFolded().unicode();
    return key;
}

void Finder::setNames(const QHash<QString, ObjectNames> &names)
{
    m_patterns.clear();
    m_byStart.clear();
    m_wholes.clear();
    QHash<QString, int> seen;
    for (const ObjectNames &n : names) {
        if (n.hidden)
            continue;
        for (const Name &x : n.names) {
            if (!x.on)
                continue;
            const bool person = n.kind == Kind::Person;
            for (const bool small : {false, true}) {
                const QString name = small ? x.text.toLower() : x.text;
                if (small && (person || n.exact || name == x.text || withoutSpaces(name)))
                    break;
                const QString key = name + (person ? QLatin1Char('1') : QLatin1Char('0'));
                if (const auto it = seen.constFind(key); it != seen.constEnd()) {
                    if (!m_patterns.at(*it).objects.contains(n.object))
                        m_patterns[*it].objects << n.object;
                    continue;
                }
                Pattern p;
                p.objects << n.object;
                p.person = person;
                p.small = small;
                if (withoutSpaces(name)) {
                    p.whole = name;
                } else {
                    for (const Span &s : wordsOf(name))
                        p.words << name.mid(s.at, s.length);
                    // "The Lighthouse" is also found as "a lighthouse keeper's Lighthouse": a place or a thing goes without its article
                    if (!p.person && p.words.size() > 1 && isArticle(p.words.first()))
                        p.words.removeFirst();
                    if (p.words.isEmpty())
                        continue;
                }
                seen.insert(key, int(m_patterns.size()));
                if (!p.whole.isEmpty())
                    m_wholes << int(m_patterns.size());
                else
                    m_byStart[keyOf(p.words.first())] << int(m_patterns.size());
                m_patterns << p;
            }
        }
    }
    for (QList<int> &l : m_byStart)
        std::sort(l.begin(), l.end(), [&](int a, int b) {
            return m_patterns.at(a).words.size() != m_patterns.at(b).words.size() ? m_patterns.at(a).words.size() > m_patterns.at(b).words.size() : a < b;
        });
}

// Adjectives of German places and by-names: "Alter Hafen", "im Alten Hafen"
static QStringView stemOf(QStringView w)
{
    for (const char *e : {"es", "en", "em", "er", "e"}) {
        const QLatin1String end(e);
        if (w.size() - end.size() >= 3 && w.endsWith(end))
            return w.chopped(end.size());
    }
    return w;
}

bool Finder::sameWord(const QString &name, QStringView word, bool last, bool person, bool afterArticle) const
{
    if (word == name)
        return true;
    if (isArticle(name))
        return isArticle(word);
    // the whole word in capitals
    if (word.size() == name.size() && word.size() >= 3 && word.compare(name, Qt::CaseInsensitive) == 0) {
        bool capitals = true;
        for (const QChar c : word)
            capitals = capitals && !c.isLower();
        if (capitals || name.at(0).isLower())
            return true;
    }
    // a name given in small letters is also found at the beginning of a sentence
    const bool anyCase = name.at(0).isLower();
    if (word.at(0) != name.at(0) && !(anyCase && word.at(0).toLower() == name.at(0)))
        return false;
    if (last && word.size() > name.size() && word.size() <= name.size() + 2
        && QStringView(word).mid(1, name.size() - 1) == QStringView(name).mid(1)) {
        const QStringView end = word.mid(name.size());
        if (end == QLatin1String("s") || (!person && (end == QLatin1String("es") || end == QLatin1String("n") || end == QLatin1String("en"))))
            return true;
    }
    if (!person || afterArticle) {
        const QStringView a = stemOf(name), b = stemOf(word);
        if (a.size() >= 3 && a.size() == b.size() && (a.size() < name.size() || b.size() < word.size()) && a.mid(1) == b.mid(1)
            && (a.size() < name.size()) == (b.size() < word.size()))
            return true;
    }
    return word.size() == name.size() && QStringView(word).mid(1) == QStringView(name).mid(1);
}

// a text in German (or at least more of it than of English): its nouns have capitals
static bool isGerman(QStringView text, const QList<Span> &words)
{
    static const QSet<QString> german{QStringLiteral("der"), QStringLiteral("die"), QStringLiteral("das"), QStringLiteral("und"), QStringLiteral("nicht"), QStringLiteral("ist"),
                                      QStringLiteral("ein"), QStringLiteral("eine"), QStringLiteral("ich"), QStringLiteral("sie"), QStringLiteral("er"), QStringLiteral("mit"),
                                      QStringLiteral("den"), QStringLiteral("dem"), QStringLiteral("im"), QStringLiteral("zu"), QStringLiteral("auf"), QStringLiteral("sich")};
    static const QSet<QString> english{QStringLiteral("the"), QStringLiteral("and"), QStringLiteral("of"), QStringLiteral("to"), QStringLiteral("was"), QStringLiteral("he"),
                                       QStringLiteral("she"), QStringLiteral("his"), QStringLiteral("her"), QStringLiteral("with"), QStringLiteral("a"), QStringLiteral("it"),
                                       QStringLiteral("is"), QStringLiteral("not"), QStringLiteral("you"), QStringLiteral("on")};
    int g = 0, e = 0;
    for (qsizetype i = 0; i < words.size() && g + e < 60; ++i) {
        if (words.at(i).length > 5)
            continue;
        const QString w = text.mid(words.at(i).at, words.at(i).length).toString().toLower();
        g += german.contains(w) ? 1 : 0;
        e += english.contains(w) ? 1 : 0;
    }
    return g > e;
}

QList<Finder::Hit> Finder::find(const QString &text) const
{
    QList<Hit> out;
    if (m_patterns.isEmpty() || text.isEmpty())
        return out;
    const QStringView all(text);
    if (!m_byStart.isEmpty()) {
        const QList<Span> words = wordsOf(all);
        const bool german = isGerman(all, words);
        for (qsizetype i = 0; i < words.size(); ++i) {
            const auto bucket = m_byStart.constFind(keyOf(all.mid(words.at(i).at, words.at(i).length)));
            if (bucket == m_byStart.constEnd())
                continue;
            qsizetype taken = 0, before = out.size();
            bool exact = false; // ("Jonas" is Jonas, and not one more Jona with an ending)
            for (int index : *bucket) {
                const Pattern &p = m_patterns.at(index);
                const qsizetype n = p.words.size();
                if (taken > 0 && n < taken)
                    break; // (a longer name was found here)
                if (i + n > words.size() || (german && p.small && n == 1))
                    continue;
                bool same = true;
                for (qsizetype k = 0; k < n && same; ++k) {
                    const Span &w = words.at(i + k);
                    if (k > 0) {
                        const Span &b = words.at(i + k - 1);
                        same = joins(all.mid(b.at + b.length, w.at - b.at - b.length));
                    }
                    same = same && sameWord(p.words.at(k), all.mid(w.at, w.length), k == n - 1, p.person, n > 1 && isArticle(p.words.first()));
                }
                if (!same)
                    continue;
                const qsizetype from = words.at(i).at, to = words.at(i + n - 1).at + words.at(i + n - 1).length;
                // "Anna-Lena" is not Anna, and "O'Brien" not Brien
                if (p.person && n == 1) {
                    const auto hyphen = [](QChar c) { return c == QLatin1Char('-') || c == QChar(0x2011); };
                    if (to + 1 < all.size() && hyphen(all.at(to)) && all.at(to + 1).isUpper())
                        continue;
                    if (from >= 2 && (hyphen(all.at(from - 1)) || all.at(from - 1) == QLatin1Char('\'') || all.at(from - 1) == QChar(0x2019)) && all.at(from - 2).isUpper())
                        continue;
                    if (from >= 2 && hyphen(all.at(from - 1)) && all.at(from - 2).isLetter() && i > 0 && all.at(words.at(i - 1).at).isUpper())
                        continue;
                }
                const QStringView last = all.mid(words.at(i + n - 1).at, words.at(i + n - 1).length);
                const bool asWritten = last.size() == p.words.last().size();
                if (asWritten && !exact) {
                    out.resize(before);
                    exact = true;
                } else if (!asWritten && exact) {
                    continue;
                }
                for (const QString &o : p.objects)
                    if (std::none_of(out.cbegin() + before, out.cend(), [&](const Hit &h) { return h.object == o; }))
                        out.append({o, from, to - from});
                taken = n;
            }
            if (taken > 1)
                i += taken - 1;
        }
    }
    for (int index : m_wholes) {
        const Pattern &p = m_patterns.at(index);
        for (qsizetype at = all.indexOf(p.whole); at >= 0; at = all.indexOf(p.whole, at + p.whole.size()))
            for (const QString &o : p.objects)
                out.append({o, at, p.whole.size()});
    }
    return out;
}

// ---------------------------------------------------------------- the table

Appearances::Appearances(Project *project, QObject *parent) : QObject(parent), m_project(project), m_board(Board::of(project))
{
    m_work.setSingleShot(true);
    m_work.setInterval(0);
    connect(&m_work, &QTimer::timeout, this, &Appearances::work);
    m_later.setSingleShot(true);
    m_later.setInterval(300);
    connect(&m_later, &QTimer::timeout, this, [this] {
        if (!m_active)
            return;
        readRows();
        readNames();
    });
    m_editTimer.setSingleShot(true);
    m_editTimer.setInterval(1500); // (read again when the writer pauses)
    connect(&m_editTimer, &QTimer::timeout, this, [this] {
        if (!m_active)
            return;
        const QSet<QString> edited = m_edited;
        m_edited.clear();
        for (const QString &id : edited)
            queue(id);
    });
    if (!project)
        return;
    BinderModel *model = project->model();
    connect(model, &QAbstractItemModel::rowsInserted, this, &Appearances::bookChanged);
    connect(model, &QAbstractItemModel::rowsRemoved, this, &Appearances::bookChanged);
    connect(model, &QAbstractItemModel::rowsMoved, this, &Appearances::bookChanged);
    connect(model, &QAbstractItemModel::modelReset, this, &Appearances::bookChanged);
    connect(model, &QAbstractItemModel::layoutChanged, this, &Appearances::bookChanged);
    connect(project, &Project::itemChanged, this, &Appearances::bookChanged);
    connect(project->docs(), &DocumentStore::textEdited, this, &Appearances::textChanged);
    connect(project->docs(), &DocumentStore::countsUpdated, this, &Appearances::textChanged);
    connect(project->docs(), &DocumentStore::reloaded, this, [this](const QString &id, bool notes) {
        if (!notes)
            textChanged(id);
    });
    objects::Store *store = project->objects();
    connect(store, &objects::Store::objectAdded, this, &Appearances::objectsChanged);
    connect(store, &objects::Store::objectRemoved, this, &Appearances::objectsChanged);
    connect(store, &objects::Store::objectChanged, this, &Appearances::objectsChanged);
    connect(store, &objects::Store::schemaChanged, this, &Appearances::objectsChanged);
    connect(m_board, &Board::changed, this, [this](Part part) {
        if (part != Part::Appears)
            return;
        objectsChanged(); // (the names to look for may be among it)
        emit cellsChanged(QString());
    });
}

void Appearances::setActive(bool on)
{
    if (m_active == on)
        return;
    m_active = on;
    if (!on) {
        m_work.stop();
        m_later.stop();
        m_editTimer.stop();
        return;
    }
    readRows();
    readNames();
    for (const QString &id : QSet<QString>(m_edited))
        queue(id);
    m_edited.clear();
    if (!m_queue.isEmpty())
        m_work.start();
}

void Appearances::bookChanged()
{
    m_rowsOld = true;
    if (m_active)
        m_later.start();
}

void Appearances::objectsChanged()
{
    m_namesOld = true;
    if (m_active)
        m_later.start();
}

void Appearances::textChanged(const QString &id)
{
    m_edited.insert(id);
    if (m_active)
        m_editTimer.start();
}

static bool sameRows(const QList<Row> &a, const QList<Row> &b)
{
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](const Row &x, const Row &y) {
        return x.id == y.id && x.title == y.title && x.depth == y.depth && x.number == y.number && x.head == y.head && x.chapter == y.chapter;
    });
}

void Appearances::readRows()
{
    if (!m_rowsOld || !m_project)
        return;
    m_rowsOld = false;
    const QList<Row> rows = bookRows(m_project);
    if (sameRows(rows, m_rows))
        return;
    m_rows = rows;
    QSet<QString> there;
    for (const Row &r : rows)
        if (r.number > 0) {
            there.insert(r.id);
            if (!m_found.contains(r.id))
                queue(r.id);
        }
    for (const QString &id : m_found.keys())
        if (!there.contains(id))
            m_found.remove(id);
    emit rowsChanged();
}

void Appearances::readLinks()
{
    m_links.clear();
    const objects::Store *store = m_project->objects();
    for (const objects::Object *o : store->objects())
        if (const objects::Category *c = store->category(o->category))
            for (const objects::FieldDef &f : c->fields)
                if (f.type == objects::FieldType::Documents)
                    for (const QString &id : o->ids(f.id))
                        m_links[o->id].insert(id);
}

void Appearances::readNames()
{
    if (!m_namesOld || !m_project)
        return;
    m_namesOld = false;
    readLinks();
    const QHash<QString, ObjectNames> names = namesOf(m_project->objects(), *m_board);
    const auto lookFor = [](const QHash<QString, ObjectNames> &all) {
        QStringList l;
        for (const ObjectNames &n : all)
            for (const Name &x : n.names)
                if (x.on && !n.hidden)
                    l << n.object + QLatin1Char(' ') + QString::number(int(n.kind)) + (n.exact ? QLatin1Char('=') : QLatin1Char('~')) + x.text;
        l.sort();
        return l;
    };
    const bool other = lookFor(names) != lookFor(m_names);
    m_names = names;
    if (other) {
        m_finder.setNames(m_names);
        for (const Row &r : std::as_const(m_rows))
            if (r.number > 0)
                queue(r.id);
    }
    emit namesChanged();
}

void Appearances::queue(const QString &scene)
{
    if (m_queued.contains(scene))
        return;
    if (m_queue.isEmpty())
        m_queueTotal = 0;
    m_queued.insert(scene);
    m_queue << scene;
    ++m_queueTotal;
    if (m_active && !m_work.isActive())
        m_work.start();
}

void Appearances::scan(const QString &scene)
{
    m_queued.remove(scene);
    const BinderItem *item = m_project ? m_project->item(scene) : nullptr;
    if (!item || !item->hasText())
        return;
    Found f;
    if (!m_finder.isEmpty()) {
        ++m_scans;
        const QString text = m_project->docs()->plainText(scene);
        for (const Finder::Hit &h : m_finder.find(text))
            ++f.words[h.object][text.mid(h.at, h.length)];
    }
    m_found.insert(scene, f);
}

void Appearances::work()
{
    if (!m_project)
        return;
    QElapsedTimer t;
    t.start();
    QString only;
    int n = 0;
    while (!m_queue.isEmpty() && t.elapsed() < 12) { // (the window stays free: at most one text longer than that)
        only = m_queue.takeFirst();
        scan(only);
        ++n;
    }
    if (n > 0)
        emit cellsChanged(n == 1 ? only : QString());
    emit progress(m_queueTotal - int(m_queue.size()), m_queueTotal);
    if (!m_queue.isEmpty())
        m_work.start(4);
}

void Appearances::finishNow()
{
    readRows();
    readNames();
    for (const QString &id : QSet<QString>(m_edited))
        queue(id);
    m_edited.clear();
    while (!m_queue.isEmpty())
        scan(m_queue.takeFirst());
    m_work.stop();
    emit cellsChanged(QString());
    emit progress(m_queueTotal, m_queueTotal);
}

static int sum(const QHash<QString, int> &words)
{
    int n = 0;
    for (int x : words)
        n += x;
    return n;
}

Cell Appearances::cell(const QString &scene, const QString &object) const
{
    Cell c;
    if (const auto it = m_found.constFind(scene); it != m_found.constEnd())
        if (const auto w = it->words.constFind(object); w != it->words.constEnd())
            c.count = sum(*w);
    switch (m_board->mark(scene, object)) {
    case Mark::Here:
        c.presence = c.count > 0 ? Presence::Named : Presence::Here;
        break;
    case Mark::Mentioned:
        c.presence = Presence::Mentioned;
        break;
    case Mark::Not:
        c.presence = Presence::None;
        break;
    case Mark::None:
        if (const auto n = m_names.constFind(object); n != m_names.constEnd() && n->hidden)
            c.count = 0;
        if (c.count > 0)
            c.presence = Presence::Named;
        else if (const auto l = m_links.constFind(object); l != m_links.constEnd() && l->contains(scene))
            c.presence = Presence::Linked;
        break;
    }
    return c;
}

Cell Appearances::cell(const QStringList &scenes, const QString &object) const
{
    Cell all;
    for (const QString &s : scenes) {
        const Cell c = cell(s, object);
        if (c.isHere())
            all.count += c.count;
        const auto rank = [](Presence p) { return p == Presence::Named ? 4 : p == Presence::Linked ? 3 : p == Presence::Here ? 2 : p == Presence::Mentioned ? 1 : 0; };
        if (rank(c.presence) > rank(all.presence))
            all.presence = c.presence;
    }
    return all;
}

int Appearances::total(const QString &object) const
{
    int n = 0;
    for (const Row &r : m_rows)
        if (r.number > 0 && cell(r.id, object).isHere())
            ++n;
    return n;
}

QHash<QString, int> Appearances::wordsIn(const QString &scene, const QString &object) const
{
    const auto it = m_found.constFind(scene);
    return it == m_found.constEnd() ? QHash<QString, int>() : it->words.value(object);
}

QList<Passage> Appearances::passages(const QString &scene, const QString &object, int max) const
{
    QList<Passage> out;
    if (!m_project || !m_project->item(scene))
        return out;
    const QString text = m_project->docs()->plainText(scene);
    const auto flat = [](QString s) {
        for (QChar &c : s)
            if (c == QLatin1Char('\n') || c == QChar(0x2028) || c == QChar(0x2029) || c == QLatin1Char('\t'))
                c = QLatin1Char(' ');
        return s;
    };
    for (const Finder::Hit &h : m_finder.find(text)) {
        if (h.object != object || out.size() >= max)
            continue;
        Passage p;
        p.at = h.at;
        p.hit = text.mid(h.at, h.length);
        qsizetype from = qMax<qsizetype>(0, h.at - 45), to = qMin(text.size(), h.at + h.length + 45);
        while (from > 0 && from < h.at && isWordChar(text.at(from)))
            ++from;
        while (to < text.size() && to > h.at + h.length && isWordChar(text.at(to - 1)))
            --to;
        p.before = flat(text.mid(from, h.at - from));
        p.after = flat(text.mid(h.at + h.length, to - h.at - h.length));
        if (from > 0)
            p.before = QStringLiteral("... ") + p.before.trimmed() + (p.before.endsWith(QLatin1Char(' ')) ? QStringLiteral(" ") : QString());
        if (to < text.size())
            p.after = (p.after.startsWith(QLatin1Char(' ')) ? QStringLiteral(" ") : QString()) + p.after.trimmed() + QStringLiteral(" ...");
        out << p;
    }
    return out;
}

QStringList Appearances::present(const QString &scene, Kind kind) const
{
    QList<std::pair<int, QString>> l;
    for (const ObjectNames &n : m_names)
        if (n.kind == kind)
            if (const Cell c = cell(scene, n.object); c.isHere())
                l.append({c.count, n.object});
    std::sort(l.begin(), l.end(), [](const auto &a, const auto &b) { return a.first != b.first ? a.first > b.first : a.second < b.second; });
    QStringList out;
    for (const auto &x : std::as_const(l))
        out << x.second;
    return out;
}

bool Appearances::near(const QString &a, const QString &b) const
{
    if (a == b)
        return true;
    const objects::Store *store = m_project ? m_project->objects() : nullptr;
    if (!store)
        return false;
    const auto inside = [&](const QString &what, const QString &in) { // `what` lies in `in`
        QStringList open{what};
        QSet<QString> seen{what};
        while (!open.isEmpty() && seen.size() < 200) {
            const objects::Object *o = store->object(open.takeFirst());
            if (!o)
                continue;
            for (const char *field : {"partOf", "locatedIn"})
                for (const QString &id : o->ids(QLatin1String(field))) {
                    if (id == in)
                        return true;
                    if (!seen.contains(id)) {
                        seen.insert(id);
                        open << id;
                    }
                }
        }
        const objects::Object *around = store->object(in);
        return around && around->ids(QStringLiteral("places")).contains(what);
    };
    return inside(a, b) || inside(b, a);
}

void Appearances::setPresence(const QString &scene, const QString &object, Presence presence)
{
    const Cell now = cell(scene, object);
    const bool linked = m_links.value(object).contains(scene);
    if (presence == Presence::Mentioned)
        m_board->setMark(scene, object, Mark::Mentioned);
    else if (presence == Presence::None)
        m_board->setMark(scene, object, now.count > 0 || linked ? Mark::Not : Mark::None);
    else
        m_board->setMark(scene, object, now.count > 0 || linked ? Mark::None : Mark::Here);
}

} // namespace story
} // namespace qb
