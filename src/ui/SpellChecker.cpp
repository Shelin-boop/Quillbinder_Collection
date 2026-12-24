#include "ui/SpellChecker.h"
#include "core/SafeSave.h"
#include "ui/Theme.h"

#include <QEvent>
#include <QDynamicPropertyChangeEvent>
#include <QTextBlock>
#include <QTextFragment>
#include "core/Addons.h"
#include "core/Launcher.h"
#include "core/Paths.h"
#include "text/PageLayout.h"
#include "text/TextProps.h"
#include "text/TextUtil.h"

#include "AppInfo.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHash>
#include <QFile>
#include <QLockFile>
#include <QRegularExpression>
#include <QScopedValueRollback>
#include <QStandardPaths>
#include <QTextBlock>
#include <QTextDocument>
#include <QPointer>

#ifdef QB_HAVE_HUNSPELL
#include <hunspell/hunspell.h>
#endif

namespace qb {

static bool s_enabled = true;
static SpellChecker::Display s_display;
static QList<QPointer<SpellHighlighter>> s_highlighters;
// suggestions already looked up (0.60.5): a second right-click on the same word does not
// search the dictionary again; emptied when the language or the personal words change
static QHash<QString, QStringList> s_suggested;

static QStringList dictionaryDirs()
{
    // Windows has no system dictionaries: they come with the program (port, W3: English and German),
    // in the program folder (also when a program update runs) and beside a test program
    QStringList dirs = {launcher::appDir() + QLatin1String("/dictionaries"),
                        QCoreApplication::applicationDirPath() + QLatin1String("/dictionaries")};
    dirs.removeDuplicates();
    dirs << addons::contentDirs(QStringLiteral("dictionaries"));
    dirs << dataDir() + QLatin1String("/dictionaries");
    return dirs;
}

// Hunspell opens its files with the C library: on Windows only a path in the ANSI code page works,
// unless it starts with \\?\ and is UTF-8 (Hunspell then opens it with the wide-character call)
static QByteArray hunspellPath(const QString &file)
{
    // (Windows 0.100.0, audit WINwincode-6) a share's path \\server\share becomes \\?\UNC\server\share
    const QString native = QDir::toNativeSeparators(QFileInfo(file).absoluteFilePath());
    if (native.startsWith(QLatin1String("\\\\")) && !native.startsWith(QLatin1String("\\\\?\\")))
        return QByteArray("\\\\?\\UNC\\") + native.mid(2).toUtf8();
    return QByteArray("\\\\?\\") + native.toUtf8();
}

// ISO 8859-2 (the Polish dictionary of LibreOffice): the characters 0xA0 to 0xFF (0.95.0)
static const ushort kLatin2[96] = {
    0x00A0, 0x0104, 0x02D8, 0x0141, 0x00A4, 0x013D, 0x015A, 0x00A7,
    0x00A8, 0x0160, 0x015E, 0x0164, 0x0179, 0x00AD, 0x017D, 0x017B,
    0x00B0, 0x0105, 0x02DB, 0x0142, 0x00B4, 0x013E, 0x015B, 0x02C7,
    0x00B8, 0x0161, 0x015F, 0x0165, 0x017A, 0x02DD, 0x017E, 0x017C,
    0x0154, 0x00C1, 0x00C2, 0x0102, 0x00C4, 0x0139, 0x0106, 0x00C7,
    0x010C, 0x00C9, 0x0118, 0x00CB, 0x011A, 0x00CD, 0x00CE, 0x010E,
    0x0110, 0x0143, 0x0147, 0x00D3, 0x00D4, 0x0150, 0x00D6, 0x00D7,
    0x0158, 0x016E, 0x00DA, 0x0170, 0x00DC, 0x00DD, 0x0162, 0x00DF,
    0x0155, 0x00E1, 0x00E2, 0x0103, 0x00E4, 0x013A, 0x0107, 0x00E7,
    0x010D, 0x00E9, 0x0119, 0x00EB, 0x011B, 0x00ED, 0x00EE, 0x010F,
    0x0111, 0x0144, 0x0148, 0x00F3, 0x00F4, 0x0151, 0x00F6, 0x00F7,
    0x0159, 0x016F, 0x00FA, 0x0171, 0x00FC, 0x00FD, 0x0163, 0x02D9,
};

// Hunspell wants words in the encoding of the loaded dictionary ("SET" in its .aff file): the
// German dictionaries of LibreOffice and Ubuntu are ISO 8859-1, so words with umlauts or ß passed
// as UTF-8 were never found (W3, 2026-11-08). 0 UTF-8, 1 ISO 8859-1, 2 ISO 8859-15, 3 ISO 8859-2 (Polish, 0.95.0); other
// encodings are handed over as UTF-8, as before.
static int s_encoding = 0;

static void takeEncoding(void *handle)
{
#ifdef QB_HAVE_HUNSPELL
    const QByteArray e = QByteArray(Hunspell_get_dic_encoding(static_cast<Hunhandle *>(handle))).toUpper().replace('-', "");
    s_encoding = (e == "ISO88591" || e == "LATIN1") ? 1 : e == "ISO885915" ? 2 : (e == "ISO88592" || e == "LATIN2") ? 3 : 0;
#else
    Q_UNUSED(handle);
#endif
}

// ISO 8859-15 differs from 8859-1 in eight places
static const ushort kLatin9[8][2] = {{0xA4, 0x20AC}, {0xA6, 0x0160}, {0xA8, 0x0161}, {0xB4, 0x017D},
                                     {0xB8, 0x017E}, {0xBC, 0x0152}, {0xBD, 0x0153}, {0xBE, 0x0178}};

static QByteArray toDictionary(const QString &word)
{
    if (s_encoding == 0)
        return word.toUtf8();
    QByteArray out;
    out.reserve(word.size());
    for (const QChar c : word) {
        ushort u = c.unicode();
        if (s_encoding == 3) {
            if (u >= 0xA0) {
                int at = -1;
                for (int k = 0; k < 96; ++k)
                    if (kLatin2[k] == u) {
                        at = k;
                        break;
                    }
                u = at < 0 ? ushort('?') : ushort(0xA0 + at);
            }
            out.append(u < 0x100 ? char(u) : '?');
            continue;
        }
        if (s_encoding == 2) {
            bool mapped = false;
            for (const auto &m : kLatin9) {
                if (u == m[1]) {
                    u = m[0];
                    mapped = true;
                } else if (u == m[0] && !mapped) {
                    u = '?'; // a Latin-1 letter that ISO 8859-15 does not have there
                }
            }
        }
        out.append(u < 0x100 ? char(u) : '?'); // not in the dictionary's letters: cannot be in it
    }
    return out;
}

static QString fromDictionary(const char *text)
{
    if (s_encoding == 0)
        return QString::fromUtf8(text);
    QString out = QString::fromLatin1(text);
    if (s_encoding == 3) {
        for (QChar &c : out)
            if (c.unicode() >= 0xA0 && c.unicode() < 0x100)
                c = QChar(kLatin2[c.unicode() - 0xA0]);
        return out;
    }
    if (s_encoding == 2)
        for (QChar &c : out)
            for (const auto &m : kLatin9)
                if (c.unicode() == m[0]) {
                    c = QChar(m[1]);
                    break;
                }
    return out;
}

SpellChecker &SpellChecker::instance()
{
    static SpellChecker s;
    return s;
}

// Windows 0.109.2: the one form in which words are compared. The same word can be stored in several ways that look alike: an umlaut as one
// character or as the letter with its dots after it (texts from macOS), the apostrophe straight or curly. Before, a name added in
// one of them was still marked in the other.
static QString plainForm(const QString &word)
{
    QString w = word.normalized(QString::NormalizationForm_C);
    w.replace(QChar(0x2019), QLatin1Char('\''));
    return w;
}

SpellChecker::SpellChecker()
{
    // (not usePersonal: it colors the open texts again, which asks for this object before it is there)
    readPersonalFile(&m_personal, &m_personalRaw);
    for (const QString &w : std::as_const(m_personal))
        m_personalPlain.insert(plainForm(w));
    if (!qGuiApp)
        return;
    // the writer goes from one project window to another: this one takes over what was added there; one that is left tries again
    // to save what could not be saved
    QObject::connect(qGuiApp, &QGuiApplication::applicationStateChanged, qGuiApp, [](Qt::ApplicationState state) {
        SpellChecker &s = instance();
        if (state == Qt::ApplicationActive || !s.m_unsavedAdded.isEmpty() || !s.m_unsavedRemoved.isEmpty())
            s.refreshPersonal();
    });
    QObject::connect(qGuiApp, &QCoreApplication::aboutToQuit, qGuiApp, [] {
        SpellChecker &s = instance();
        if (!s.m_unsavedAdded.isEmpty() || !s.m_unsavedRemoved.isEmpty())
            s.savePersonal(true);
    });
}

// Unreadable: the file is there but cannot be read now (another program holds it ...). It is never written over then (item 176: a
// list that could not be read was taken for an empty one, and the next learned word replaced it).
SpellChecker::PersonalFile SpellChecker::readPersonalFile(QSet<QString> *words, QByteArray *raw) const
{
    QFile f(personalFile());
    if (!f.exists())
        return PersonalFile::Missing;
    if (!f.open(QIODevice::ReadOnly))
        return PersonalFile::Unreadable;
    *raw = f.readAll();
    if (f.error() != QFileDevice::NoError)
        return PersonalFile::Unreadable;
    for (const QByteArray &line : raw->split('\n'))
        if (!line.trimmed().isEmpty())
            words->insert(QString::fromUtf8(line.trimmed()));
    return PersonalFile::Read;
}

SpellChecker::~SpellChecker()
{
#ifdef QB_HAVE_HUNSPELL
    if (m_handle)
        Hunspell_destroy(static_cast<Hunhandle *>(m_handle));
#endif
}

QString SpellChecker::personalFile() const
{
    return dataDir() + QLatin1String("/personal-dictionary.txt");
}

// The program's name and the words of its own (the manual and the welcome project use them on every
// page; before 0.15.0 they were all underlined as mistakes).
const QStringList &SpellChecker::programWords()
{
    static const QStringList words = {QStringLiteral(QB_APP_NAME), QStringLiteral("outliner"),
                                      QStringLiteral("outliners"), QStringLiteral("subdocument"), QStringLiteral("subdocuments"),
                                      QStringLiteral("copyholder"), QStringLiteral("copyholders"), QStringLiteral("Ctrl"),
                                      QStringLiteral("Esc")};
    return words;
}

QStringList SpellChecker::availableLanguages() const
{
    return installedDictionaries();
}

QString SpellChecker::firstStartLanguage(const QString &programLanguage, const QString &systemLocale, const QStringList &installed)
{
    const QString lang = programLanguage.section(QLatin1Char('_'), 0, 0).toLower();
    if (lang.isEmpty())
        return QStringLiteral("en_US");
    // the system's own variant when it is of the program's language
    if (systemLocale.startsWith(lang + QLatin1Char('_')) && installed.contains(systemLocale))
        return systemLocale;
    // English outside the United States: British spelling when it is there (as Windows did since W3)
    if (lang == QLatin1String("en") && systemLocale.startsWith(QLatin1String("en_")) && systemLocale != QLatin1String("en_US")
        && installed.contains(QStringLiteral("en_GB")))
        return QStringLiteral("en_GB");
    static const QHash<QString, QString> main = {
        {QStringLiteral("en"), QStringLiteral("en_US")}, {QStringLiteral("de"), QStringLiteral("de_DE")}};
    const QString m = main.value(lang);
    if (!m.isEmpty() && installed.contains(m))
        return m;
    for (const QString &d : installed)
        if (d == lang || d.startsWith(lang + QLatin1Char('_')))
            return d;
    return QStringLiteral("en_US");
}

QStringList SpellChecker::installedDictionaries()
{
    QStringList out;
    for (const QString &d : dictionaryDirs()) {
        for (const QString &f : QDir(d).entryList({QStringLiteral("*.dic")}, QDir::Files)) {
            const QString lang = f.left(f.size() - 4);
            // 0.108.0 (the user, 2026-12-17): English and German only; a dictionary of another language on the system is not offered
            if (!lang.startsWith(QLatin1String("en")) && !lang.startsWith(QLatin1String("de")))
                continue;
            if (QFile::exists(QDir(d).filePath(lang + QLatin1String(".aff"))) && !out.contains(lang))
                out << lang;
        }
    }
    out.sort();
    return out;
}

bool SpellChecker::setLanguage(const QString &lang)
{
#ifdef QB_HAVE_HUNSPELL
    if (lang == m_language && m_handle)
        return true;
    // 0.108.0 (the user, 2026-12-17): English and German only, also for a project that names another language
    if (!lang.startsWith(QLatin1String("en")) && !lang.startsWith(QLatin1String("de")))
        return false;
    s_suggested.clear();
    for (const QString &d : dictionaryDirs()) {
        const QString aff = QDir(d).filePath(lang + QLatin1String(".aff"));
        const QString dic = QDir(d).filePath(lang + QLatin1String(".dic"));
        if (QFile::exists(aff) && QFile::exists(dic)) {
            if (m_handle)
                Hunspell_destroy(static_cast<Hunhandle *>(m_handle));
            m_handle = Hunspell_create(hunspellPath(aff).constData(), hunspellPath(dic).constData());
            takeEncoding(m_handle);
            m_language = lang;
            m_cache.clear();
            for (const QString &w : m_personalPlain)
                Hunspell_add(static_cast<Hunhandle *>(m_handle), toDictionary(w).constData());
            for (const QString &w : programWords())
                Hunspell_add(static_cast<Hunhandle *>(m_handle), toDictionary(w).constData());
            return true;
        }
    }
#else
    Q_UNUSED(lang);
#endif
    return false;
}

bool SpellChecker::isCorrect(const QString &word)
{
#ifdef QB_HAVE_HUNSPELL
    if (!m_handle || word.isEmpty())
        return true;
    auto it = m_cache.constFind(word);
    if (it != m_cache.constEnd())
        return *it;
    const QString w = plainForm(word);
    const bool ok = m_ignored.contains(w) || m_personalPlain.contains(w)
                    || Hunspell_spell(static_cast<Hunhandle *>(m_handle), toDictionary(w).constData()) != 0;
    if (m_cache.size() > 50000)
        m_cache.clear();
    m_cache.insert(word, ok);
    return ok;
#else
    Q_UNUSED(word);
    return true;
#endif
}

QStringList SpellChecker::suggestions(const QString &word)
{
    QStringList out;
#ifdef QB_HAVE_HUNSPELL
    if (!m_handle)
        return out;
    auto known = s_suggested.constFind(word);
    if (known != s_suggested.constEnd())
        return *known;
    char **list = nullptr;
    const int n = Hunspell_suggest(static_cast<Hunhandle *>(m_handle), &list, toDictionary(word.normalized(QString::NormalizationForm_C)).constData());
    for (int i = 0; i < n && i < 8; ++i)
        out << fromDictionary(list[i]);
    Hunspell_free_list(static_cast<Hunhandle *>(m_handle), &list, n);
    if (s_suggested.size() > 500)
        s_suggested.clear();
    s_suggested.insert(word, out);
#else
    Q_UNUSED(word);
#endif
    return out;
}

QStringList SpellChecker::personalWords() const
{
    QStringList out(m_personal.cbegin(), m_personal.cend());
    out.sort(Qt::CaseInsensitive);
    return out;
}

// What was a mistake may be none any more; what was right stays right
void SpellChecker::forgetMistakes()
{
    m_cache.removeIf([](const QHash<QString, bool>::iterator &it) { return !it.value(); });
}

// Takes these words as the list in use. New ones go into the loaded dictionary too, which then knows them in capitals and suggests
// them; when words went, it is loaded again, so that they count as mistakes again (Hunspell cannot forget single added words
// reliably).
void SpellChecker::usePersonal(const QSet<QString> &words)
{
    if (words == m_personal)
        return;
    const bool wordsWent = !(m_personal - words).isEmpty();
    m_personal = words;
    const QSet<QString> before = m_personalPlain;
    m_personalPlain.clear();
    for (const QString &w : m_personal)
        m_personalPlain.insert(plainForm(w));
    s_suggested.clear();
#ifdef QB_HAVE_HUNSPELL
    if (wordsWent && m_handle) {
        const QString lang = m_language;
        Hunspell_destroy(static_cast<Hunhandle *>(m_handle));
        m_handle = nullptr;
        m_language.clear();
        m_cache.clear();
        setLanguage(lang);
    } else {
        for (const QString &w : m_personalPlain)
            if (m_handle && !before.contains(w))
                Hunspell_add(static_cast<Hunhandle *>(m_handle), toDictionary(w).constData());
        forgetMistakes();
    }
#else
    Q_UNUSED(wordsWent);
#endif
    rehighlightAll();
}

void SpellChecker::addToPersonal(const QString &word)
{
    changePersonal({word}, {});
}

void SpellChecker::removePersonalWords(const QStringList &words)
{
    changePersonal({}, QSet<QString>(words.cbegin(), words.cend()));
}

// The change counts in this window at once, also when the file cannot be written now; it is then tried again (see SpellChecker())
bool SpellChecker::changePersonal(const QSet<QString> &add, const QSet<QString> &remove)
{
    m_unsavedAdded.unite(add).subtract(remove);
    m_unsavedRemoved.unite(remove).subtract(add);
    if (savePersonal())
        return true;
    usePersonal((m_personal | add) - remove);
    return false;
}

// Windows 0.109.2: only this window's own changes go into the file, on top of what is in it now. Before, each window wrote the list it had
// read at its start with its own words added, so that the words added in another window since then were lost.
// 0.70.0 (audit A F-09): the whole list into a new file that takes the old one's place only when it is complete.
// lastTry: the program is being closed.
bool SpellChecker::savePersonal(bool lastTry)
{
    QDir().mkpath(QFileInfo(personalFile()).absolutePath());
    // one window at a time: while another one writes, the change stays noted for the next try; where no lock can be made (a file
    // system without them), and at the last try, it is written all the same: better than not saved
    QLockFile lock(personalFile() + QLatin1String(".lock"));
    if (!lock.tryLock(lastTry ? 10000 : 2000) && lock.error() == QLockFile::LockFailedError && !lastTry)
        return false;
    QSet<QString> onDisk;
    QByteArray raw;
    const PersonalFile state = readPersonalFile(&onDisk, &raw);
    if (state == PersonalFile::Unreadable) {
        qWarning("%s: the personal dictionary cannot be read, so it is not written over", QB_APP_NAME);
        return false;
    }
    QSet<QString> words = state == PersonalFile::Missing ? m_personal : onDisk;
    words.unite(m_unsavedAdded).subtract(m_unsavedRemoved);
    if (state == PersonalFile::Missing || words != onDisk) {
        QStringList sorted(words.cbegin(), words.cend());
        sorted.sort(Qt::CaseInsensitive);
        raw.clear();
        for (const QString &w : std::as_const(sorted))
            raw += w.toUtf8() + '\n';
        QString why;
        if (!safesave::writeFile(personalFile(), raw, &why)) {
            qWarning("%s: the personal dictionary could not be saved: %s", QB_APP_NAME, qPrintable(why));
            return false;
        }
    }
    m_unsavedAdded.clear();
    m_unsavedRemoved.clear();
    m_personalRaw = raw;
    usePersonal(words);
    return true;
}

void SpellChecker::refreshPersonal()
{
    if (!m_unsavedAdded.isEmpty() || !m_unsavedRemoved.isEmpty()) {
        savePersonal();
        return;
    }
    QSet<QString> words;
    QByteArray raw;
    if (readPersonalFile(&words, &raw) != PersonalFile::Read || raw == m_personalRaw)
        return;
    m_personalRaw = raw;
    usePersonal(words);
}

void SpellChecker::ignore(const QString &word)
{
    m_ignored.insert(plainForm(word));
    forgetMistakes();
    rehighlightAll();
}

void SpellChecker::attach(QTextDocument *doc)
{
    if (!doc || doc->findChild<SpellHighlighter *>())
        return;
    s_highlighters.removeIf([](const QPointer<SpellHighlighter> &h) { return h.isNull(); });
    auto *h = new SpellHighlighter(doc);
    s_highlighters << h;
    h->pass();
}

void SpellChecker::setEnabled(bool on)
{
    if (s_enabled == on)
        return;
    s_enabled = on;
    rehighlightAll();
}

bool SpellChecker::isEnabled() { return s_enabled; }

void SpellChecker::setDisplay(const Display &d)
{
    s_display = d;
}

SpellChecker::Display SpellChecker::display() { return s_display; }

void SpellChecker::rehighlightAll()
{
    for (auto &h : s_highlighters)
        if (h)
            h->pass();
}

SpellHighlighter::SpellHighlighter(QTextDocument *doc) : QObject(doc), m_doc(doc)
{
    // The layout has to be there first: formats set without one stay noted in the document as a change of the whole text, and the
    // next key typed would be reported (to Live Sync, to a second view) as that change
    doc->documentLayout();
    connect(doc, &QTextDocument::contentsChange, this, &SpellHighlighter::changed);
    connect(doc, &QTextDocument::contentsChanged, this, [this] { // (the end of an edit)
        if (m_afterEdit)
            queuePass();
    });
    doc->installEventFilter(this);
}

void SpellHighlighter::queuePass()
{
    if (m_queued)
        return;
    m_queued = true;
    QMetaObject::invokeMethod(this, &SpellHighlighter::pass, Qt::QueuedConnection);
}

void SpellHighlighter::pass()
{
    m_queued = false;
    if (!m_doc || m_inPass)
        return;
    // (in the middle of an edit: after it, its report of what it changed must not be swallowed)
    m_afterEdit = pagelayout::inEdit(m_doc);
    if (m_afterEdit)
        return;
    const QScopedValueRollback<bool> guard(m_inPass, true);
    m_doc->documentLayout(); // (see the constructor)
    int from = -1, to = -1;
    for (QTextBlock b = m_doc->begin(); b.isValid(); b = b.next()) {
        if (!refresh(b))
            continue;
        if (from < 0)
            from = b.position();
        to = b.position() + b.length();
    }
    if (from >= 0)
        m_doc->markContentsDirty(from, to - from);
}

// The text was changed (typed, pasted, undone ...): the paragraphs it touched. The document lays them out right after this.
void SpellHighlighter::changed(int from, int removed, int added)
{
    if (!m_doc || m_inPass)
        return;
    const QTextBlock last = m_doc->findBlock(from + added + (removed > 0 ? 1 : 0));
    const int end = last.isValid() ? last.position() + last.length() : m_doc->characterCount();
    for (QTextBlock b = m_doc->findBlock(from); b.isValid() && b.position() < end; b = b.next())
        if (refresh(b))
            m_doc->markContentsDirty(b.position(), b.length());
}

bool SpellHighlighter::refresh(const QTextBlock &block)
{
    QTextLayout *layout = block.layout();
    const QList<QTextLayout::FormatRange> before = layout->formats();
    QList<QTextLayout::FormatRange> now = formatsOf(block);
    // A word that is being composed (an input method, an on-screen keyboard) stands in the layout but not yet in the text: its own
    // look stays, and what comes after it moves
    if (const int length = int(layout->preeditAreaText().size()); length > 0) {
        const int start = layout->preeditAreaPosition();
        QList<QTextLayout::FormatRange> composed;
        for (const QTextLayout::FormatRange &r : before)
            if (r.start >= start && r.start + r.length <= start + length)
                composed << r;
        for (QTextLayout::FormatRange &r : now) {
            if (r.start >= start)
                r.start += length;
            else if (r.start + r.length >= start)
                r.length += length;
        }
        now = composed + now;
    }
    if (now == before)
        return false;
    layout->setFormats(now);
    return true;
}

// The document store announces the zoom as a dynamic property of the document.
bool SpellHighlighter::eventFilter(QObject *o, QEvent *e)
{
    if (o == m_doc && e->type() == QEvent::DynamicPropertyChange
        && (static_cast<QDynamicPropertyChangeEvent *>(e)->propertyName() == "qbZoom"
            || static_cast<QDynamicPropertyChangeEvent *>(e)->propertyName() == "qbPaper")
        && !m_doc->isEmpty()) // (0.99.0: a pass over an empty document has nothing to color)
        queuePass();
    return QObject::eventFilter(o, e);
}

namespace {
// words with digits are one word ("Route66"); numbers alone are never checked
const QRegularExpression &spellWordRe()
{
    static const QRegularExpression re(QStringLiteral("[\\p{L}\\p{N}][\\p{L}\\p{M}\\p{N}'\\x{2019}]*"));
    return re;
}

// the word as it is checked: apostrophes at its end taken off; "" when it is not checked
QString checkable(QString w)
{
    while (w.endsWith(QLatin1Char('\'')) || w.endsWith(QChar(0x2019)))
        w.chop(1);
    if (w.size() < 2)
        return QString();
    bool digits = false, letters = false;
    for (const QChar ch : w)
        (ch.isDigit() ? digits : letters) = true;
    if (!letters || (digits && SpellChecker::display().ignoreNumbers))
        return QString();
    return w;
}
} // namespace

QString SpellChecker::checkedWordAt(const QString &paragraph, int pos, int *start)
{
    auto it = spellWordRe().globalMatch(paragraph);
    while (it.hasNext()) {
        const auto m = it.next();
        const int from = int(m.capturedStart());
        if (from > pos)
            break;
        const QString w = checkable(m.captured());
        if (!w.isEmpty() && pos <= from + w.size()) {
            if (start)
                *start = from;
            return w;
        }
    }
    return QString();
}

QList<QTextLayout::FormatRange> SpellHighlighter::formatsOf(const QTextBlock &block)
{
    const QTextDocument *doc = block.document();
    const QString text = block.text();
    QList<QTextCharFormat> look(text.size()); // one for each character
    const auto setFormat = [&look](int start, int count, const QTextCharFormat &f) {
        for (int i = qMax(0, start), end = qMin(int(look.size()), start + count); i < end; ++i)
            look[i] = f;
    };
    // Zoom: the document's default font is scaled by the document store.
    // Text with a font size of its own is scaled here, for display only, so
    // that the stored size stays what the writer chose.
    const double zoom = doc->property("qbZoom").toDouble();
    const bool scale = zoom > 0 && !qFuzzyCompare(zoom, 1.0);
    // Links are stored with one blue; on screen they get the theme's link
    // color (a dark paper needs a lighter blue). Display only as well.
    static const QColor storedLink(30, 90, 200);
    // 0.99.0 (UR-17): the link color that fits the paper of the text area showing this document (TextEditor keeps it in
    // "qbPaper"; the editor's paper where none is set)
    const QVariant paperProp = doc->property("qbPaper");
    const QColor link = theme::linkOn(paperProp.value<QColor>().isValid() ? paperProp.value<QColor>()
                                                                          : theme::color(theme::Role::EditorPaper));
    const bool recolor = link.isValid() && link.rgb() != storedLink.rgb();
    const bool plainNotes = s_display.plainAnnotations;
    // 0.95.0: a highlight is drawn exactly as picked; where the text on it would be below 4.5 : 1, the text is drawn dark
    // or light on screen only (its stored color stays)
    bool highlighted = false;
    for (auto fit = block.begin(); !fit.atEnd() && !highlighted; ++fit)
        highlighted = fit.fragment().isValid() && fit.fragment().charFormat().property(props::Highlight).toBool();
    if (scale || recolor || plainNotes || highlighted) {
        for (auto fit = block.begin(); !fit.atEnd(); ++fit) {
            const QTextFragment f = fit.fragment();
            if (!f.isValid())
                continue;
            const QTextCharFormat cf = f.charFormat();
            QTextCharFormat shown;
            if (scale && cf.hasProperty(QTextFormat::FontPointSize) && cf.fontPointSize() > 0)
                shown.setFontPointSize(cf.fontPointSize() * zoom);
            if (recolor && cf.isAnchor() && cf.foreground().style() == Qt::SolidPattern
                && cf.foreground().color().rgb() == storedLink.rgb())
                shown.setForeground(link);
            if (plainNotes && NoteKind(cf.intProperty(props::NoteKind)) == NoteKind::InlineAnnotation)
                shown.setForeground(theme::color(theme::Role::EditorText));
            if (highlighted && cf.property(props::Highlight).toBool() && cf.background().style() == Qt::SolidPattern) {
                QColor bg = cf.background().color();
                bg.setAlpha(255);
                if (cf.background().color().alpha() != 255)
                    shown.setBackground(bg);
                const QColor fg = cf.foreground().style() == Qt::SolidPattern && cf.hasProperty(QTextFormat::ForegroundBrush)
                                      ? cf.foreground().color()
                                      : theme::color(theme::Role::EditorText);
                if (theme::contrastRatio(fg, bg) < 4.5) {
                    const QColor dark(20, 20, 20), light(250, 250, 250);
                    shown.setForeground(theme::contrastRatio(dark, bg) >= theme::contrastRatio(light, bg) ? dark : light);
                }
            }
            if (!shown.isEmpty())
                setFormat(f.position() - block.position(), f.length(), shown);
        }
    }
    const auto ranges = [&look] {
        QList<QTextLayout::FormatRange> list;
        const QTextCharFormat none;
        for (int i = 0; i < look.size();) {
            const int start = i;
            while (i < look.size() && look.at(i) == look.at(start))
                ++i;
            if (look.at(start) != none)
                list << QTextLayout::FormatRange{start, i - start, look.at(start)};
        }
        return list;
    };
    if (!s_enabled || !SpellChecker::instance().isAvailable())
        return ranges();
    QTextCharFormat err;
    err.setUnderlineStyle(s_display.underline == 1   ? QTextCharFormat::DotLine
                          : s_display.underline == 2 ? QTextCharFormat::SingleUnderline
                                                     : QTextCharFormat::SpellCheckUnderline);
    err.setUnderlineColor(theme::color(theme::Role::SpellingError));
    auto it = spellWordRe().globalMatch(text);
    while (it.hasNext()) {
        const auto m = it.next();
        const QString w = checkable(m.captured());
        if (w.isEmpty())
            continue;
        // skip words inside links
        bool skip = false;
        for (auto fit = block.begin(); !fit.atEnd(); ++fit) {
            const QTextFragment f = fit.fragment();
            const int rel = f.position() - block.position();
            if (m.capturedStart() >= rel && m.capturedStart() < rel + f.length()) {
                if (f.charFormat().isAnchor())
                    skip = true;
                break;
            }
        }
        if (skip)
            continue;
        if (!SpellChecker::instance().isCorrect(w)) {
            // keep a zoomed font size under the underline
            const int start = int(m.capturedStart());
            for (int k = 0; k < w.size(); ++k)
                look[start + k].merge(err);
        }
    }
    return ranges();
}

} // namespace qb
