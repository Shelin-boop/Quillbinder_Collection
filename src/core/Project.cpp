#include "core/Project.h"
#include "core/RevisionMarks.h"
#include "core/ProjectPapers.h"
#include <QSet>
#include <QDirIterator>
#include <limits>
#include "core/FailureKind.h"
#include "core/SafeSave.h"
#include "core/SaveBatch.h"
#include "core/crypto/ProjectCrypto.h"
#include "core/crypto/ProjectKeys.h"
#include "core/MindMap.h"
#include "core/crypto/Vault.h"
#include "core/PathSafety.h"
#include "core/Paths.h"
#include "core/Timing.h"
#include "core/Objects.h"
#include "core/Series.h"
#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "import/ScrivenerFormat.h"
#include "text/DisplayFormat.h"
#include "text/Script.h"
#include "text/Styles.h"
#include "text/TextProps.h"
#include "text/TextUtil.h"

#include "AppInfo.h"

#include <QCryptographicHash>
#include <QDir>
#include <QDateTime>
#include <QDomDocument>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTextCursor>
#include <QTextDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTextStream>
#include <QEventLoop>
#include <QThread>
#include <QTimer>
#include <QXmlStreamReader>
#include <cmath>

namespace qb {
namespace {
// 0.99.0 (encryption review M1): the folders of projects with plain files and encrypted backups that were added to the
// vault only to read a late encrypted file (not written encrypted); removed with their project
QHash<const Project *, QString> &strayVault()
{
    static QHash<const Project *, QString> h;
    return h;
}
} // namespace
} // namespace qb

namespace qb {

// ---------------------------------------------------------------- types

QString itemTypeToString(ItemType t)
{
    switch (t) {
    case ItemType::Draft: return QStringLiteral("Draft");
    case ItemType::Research: return QStringLiteral("Research");
    case ItemType::Trash: return QStringLiteral("Trash");
    case ItemType::Folder: return QStringLiteral("Folder");
    case ItemType::Text: return QStringLiteral("Text");
    case ItemType::Image: return QStringLiteral("Image");
    case ItemType::Pdf: return QStringLiteral("PDF");
    case ItemType::Media: return QStringLiteral("Media");
    case ItemType::WebPage: return QStringLiteral("WebPage");
    case ItemType::File: return QStringLiteral("File");
    }
    return QStringLiteral("Text");
}

ItemType itemTypeFromString(const QString &s)
{
    static const QHash<QString, ItemType> map = {
        {QStringLiteral("Draft"), ItemType::Draft},     {QStringLiteral("Research"), ItemType::Research},
        {QStringLiteral("Trash"), ItemType::Trash},     {QStringLiteral("Folder"), ItemType::Folder},
        {QStringLiteral("Text"), ItemType::Text},       {QStringLiteral("Image"), ItemType::Image},
        {QStringLiteral("PDF"), ItemType::Pdf},         {QStringLiteral("Media"), ItemType::Media},
        {QStringLiteral("WebPage"), ItemType::WebPage}, {QStringLiteral("File"), ItemType::File}};
    return map.value(s, ItemType::Text);
}

bool isFolderType(ItemType t)
{
    return t == ItemType::Draft || t == ItemType::Research || t == ItemType::Trash || t == ItemType::Folder;
}

bool isTextType(ItemType t) { return isFolderType(t) || t == ItemType::Text; }

bool isMediaType(ItemType t)
{
    return t == ItemType::Image || t == ItemType::Pdf || t == ItemType::Media || t == ItemType::WebPage
           || t == ItemType::File;
}

const QStringList &mediaSuffixes()
{
    static const QStringList list = {
        QStringLiteral("mp3"),  QStringLiteral("wav"),  QStringLiteral("ogg"),  QStringLiteral("oga"),  QStringLiteral("opus"),
        QStringLiteral("flac"), QStringLiteral("m4a"),  QStringLiteral("aac"),  QStringLiteral("wma"),  QStringLiteral("aif"),
        QStringLiteral("aiff"), QStringLiteral("amr"),  QStringLiteral("mka"),  QStringLiteral("ac3"),  QStringLiteral("mp4"),
        QStringLiteral("m4v"),  QStringLiteral("mov"),  QStringLiteral("mkv"),  QStringLiteral("webm"), QStringLiteral("avi"),
        QStringLiteral("mpg"),  QStringLiteral("mpeg"), QStringLiteral("mts"),  QStringLiteral("m2ts"), QStringLiteral("wmv"),
        QStringLiteral("flv"),  QStringLiteral("3gp"),  QStringLiteral("ogv")};
    return list;
}

bool isAudioSuffix(const QString &suffix)
{
    static const QStringList audio = {QStringLiteral("mp3"),  QStringLiteral("wav"), QStringLiteral("ogg"),
                                      QStringLiteral("oga"),  QStringLiteral("opus"), QStringLiteral("flac"),
                                      QStringLiteral("m4a"),  QStringLiteral("aac"), QStringLiteral("wma"),
                                      QStringLiteral("aif"),  QStringLiteral("aiff"), QStringLiteral("amr"),
                                      QStringLiteral("mka"),  QStringLiteral("ac3")};
    return audio.contains(suffix.toLower());
}

// ---------------------------------------------------------------- project

// the write of an automatic save that runs in a thread of its own (design decision 10)
struct Project::WriteJob {
    std::unique_ptr<savebatch::Batch> batch;
    QThread *thread = nullptr;
    timing::Laps laps;
    bool writersChanges = false;
    quint64 serial = 0; // m_changeSerial when the bytes were made
};

// F1 (item 155): the writes of a quick .scriv sync, after the working copy's (scrivener::SyncPlan)
struct Project::ScrivWriteJob {
    std::shared_ptr<scrivener::SyncPlan> plan;
    QThread *thread = nullptr;
    timing::Laps laps;
    bool writersChanges = false;
};

Project::Project(QObject *parent) : QObject(parent)
{
    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(2000);
    connect(&m_saveTimer, &QTimer::timeout, this, [this] { autosaveFromTimer(); });
    // 0.64: changes that keep coming are saved at their first short gap after 5 s
    m_gapTimer.setSingleShot(true);
    m_gapTimer.setInterval(300);
    connect(&m_gapTimer, &QTimer::timeout, this, [this] {
        if (!hasUnsavedChanges())
            return;
        autosaveFromTimer();
    });
}

Project::~Project()
{
    // a write of the automatic save that still runs ends first (its files are its own; nothing is told any more)
    if (m_write) {
        savebatch::removeWriter(this);
        m_write->thread->wait();
        delete m_write->thread;
        m_write.reset();
    }
    if (m_scrivWrite) {
        savebatch::removeWriter(&m_scrivWrite);
        m_scrivWrite->thread->wait();
        delete m_scrivWrite->thread;
        m_scrivWrite.reset();
    }
    if (m_follower)
        collab::gate().detach(m_follower);
    delete m_docs;
    m_docs = nullptr;
    delete m_model;
    m_model = nullptr;
    delete m_root;
    // 0.99.0: an encrypted project's folder leaves the vault (and the decrypted copies of its media go)
    if (!m_vaultFolder.isEmpty())
        vault::remove(m_vaultFolder);
    {
        const auto stray = strayVault().take(this);
        if (!stray.isEmpty())
            vault::remove(stray);
    }
}

QString Project::nameOf(const QString &projectFile)
{
    const QFileInfo fi(projectFile);
    const QString name = fi.completeBaseName();
    if (name != QLatin1String("project"))
        return name;
    QString folder = fi.absoluteDir().dirName(); // (a period in the name is no ending: "Dr. Smith")
    for (const QLatin1String ending : {QLatin1String(QB_PROJECT_SUFFIX), QLatin1String(".scriv")})
        if (folder.size() > ending.size() && folder.endsWith(ending, Qt::CaseInsensitive)) {
            folder.chop(ending.size());
            break;
        }
    return folder.isEmpty() ? name : folder;
}

QString Project::resolveProjectFile(const QString &path)
{
    QFileInfo fi(path);
    if (fi.isDir()) {
        const QStringList files = QDir(path).entryList({QStringLiteral("*") + QLatin1String(QB_PROJECT_FILE_SUFFIX)},
                                                       QDir::Files);
        if (files.isEmpty())
            return QString();
        // 0.70.0 (audit B F-2): with several project files (a sync program's conflict copy "My Novel (conflicted
        // copy ...).qbx" beside "My Novel.qbx") the one named like the folder is opened, else the newest; before,
        // the first by name, which was the copy (opening tells about the others, see open())
        const QString folderName = QDir(path).dirName();
        for (const QString &f : files)
            if (QFileInfo(f).completeBaseName() == folderName)
                return QDir(path).filePath(f);
        QString newest;
        QDateTime newestTime;
        const QStringList own = syncsafe::withoutCopies(files); // (0.114.0: a copy is often the newer one of the two)
        for (const QString &f : own) {
            const QDateTime t = QFileInfo(QDir(path).filePath(f)).lastModified();
            if (newest.isEmpty() || t > newestTime) {
                newest = f;
                newestTime = t;
            }
        }
        return QDir(path).filePath(newest);
    }
    if (fi.suffix() == QLatin1String(QB_PROJECT_FILE_SUFFIX).mid(1)) {
        // 0.64.2: the spare copy in a project's settings folder names the project itself (opened as a project
        // of its own it showed every text empty, and a backup made then held only the settings folder)
        // (0.81.0: also the older copies, spare-copy-2 and spare-copy-3)
        static const QRegularExpression spareName(QStringLiteral("^spare-copy(-[23])?\\") + QLatin1String(QB_PROJECT_FILE_SUFFIX) + QLatin1Char('$'));
        if (spareName.match(fi.fileName()).hasMatch() && fi.absoluteDir().dirName() == QLatin1String("settings")) {
            QDir projectDir = fi.absoluteDir();
            projectDir.cdUp();
            const QStringList own = projectDir.entryList({QStringLiteral("*") + QLatin1String(QB_PROJECT_FILE_SUFFIX)}, QDir::Files);
            if (!own.isEmpty())
                return projectDir.filePath(own.first());
        }
        return fi.absoluteFilePath();
    }
    return QString();
}

std::unique_ptr<Project> Project::create(const QString &parentDir, const QString &name, QString *error)
{
    const QString safe = text::safeFileName(name);
    QDir d(parentDir);
    const QString folder = d.filePath(safe + QLatin1String(QB_PROJECT_SUFFIX));
    if (QFileInfo::exists(folder)) {
        if (error)
            *error = QObject::tr("A project called \"%1\" already exists in this folder.").arg(name);
        return nullptr;
    }
    if (!QDir().mkpath(folder + QLatin1String("/content")) || !QDir().mkpath(folder + QLatin1String("/snapshots"))
        || !QDir().mkpath(folder + QLatin1String("/settings"))) {
        if (error)
            *error = QObject::tr("Could not create the project folder:\n%1").arg(folder);
        return nullptr;
    }
    std::unique_ptr<Project> p(new Project);
    p->m_folder = QFileInfo(folder).absoluteFilePath();
    p->m_indexFile = QDir(p->m_folder).filePath(safe + QLatin1String(QB_PROJECT_FILE_SUFFIX));
    p->m_title = name;
    p->m_root = new BinderItem;
    p->m_root->id = QStringLiteral("ROOT");
    p->m_root->type = ItemType::Folder;
    p->setupDefaults();
    p->ensureSpecialFolders();
    p->m_model = new BinderModel(p.get());
    p->m_docs = new DocumentStore(p.get());
    p->startSession(true);
    if (!p->saveIndex(error))
        return nullptr;
    savebatch::probeFolderSync(p->folderPath()); // 0.93.0: as at the opening
    return p;
}

std::unique_ptr<Project> Project::open(const QString &path, QString *error, collab::Follower *follower)
{
    const QString file = resolveProjectFile(path);
    if (file.isEmpty()) {
        if (error)
            *error = QObject::tr("No %1 project was found at:\n%2").arg(QLatin1String(QB_APP_NAME), path);
        return nullptr;
    }
    std::unique_ptr<Project> p(new Project);
    p->m_indexFile = file;
    p->m_folder = QFileInfo(file).absolutePath();
    // 0.99.0 (Live Sync): a follower's window never writes the shared files; attached before anything is read or written
    if (follower)
        p->setFollower(follower);
    // 0.99.0 (item 113): an encrypted project opens only when this device can decrypt it; before anything is read or
    // written (a refusal changes nothing in the folder). Its folder is then in the vault (core/crypto/Vault.h): every
    // read decrypts, every write encrypts.
    {
        const crypto::ProjectSettings cs = crypto::settingsOf(p->m_folder);
        // (0.99.0, encryption review H3 and M3: also refused when a public key is missing, when the marker is damaged, and
        // when it is missing beside an encrypted project file)
        QString more; // (0.113.0)
        const crypto::Access a = crypto::accessFor(p->m_folder, nullptr, &more);
        if (a != crypto::Access::Plain && a != crypto::Access::Ready) {
            if (error)
                *error = a == crypto::Access::NeedsPassphrase ? crypto::errorText(crypto::Error::Locked)
                                                              : crypto::accessText(a, p->m_folder) + (more.isEmpty() ? QString() : QStringLiteral("\n\n") + more);
            return nullptr;
        }
        if (a == crypto::Access::Ready && cs.isEncryptedFolder()) {
            vault::add(p->m_folder, cs.recipients.list(), vault::projectPlainNames(),
                       cs.converting != QLatin1String("decrypt"));
            p->m_vaultFolder = p->m_folder;
            p->m_vaultRecipients = cs.recipients.list();
            if (!cs.converting.isEmpty()) {
                const QString told = cs.converting == QLatin1String("encrypt")
                                         ? tr("The encryption of this project's files was not finished; some files are still "
                                              "plain. It is finished at the next opening.")
                                     : cs.converting == QLatin1String("renew")
                                         ? tr("This project got new keys, and some of its files still have the old ones. This is finished at the next "
                                              "opening.")
                                         : tr("The decryption of this project's files was not finished; some files are still "
                                              "encrypted. It is finished at the next opening.");
                p->openNotice = p->openNotice.isEmpty() ? told : p->openNotice + QStringLiteral("\n\n") + told;
            }
        } else if (cs.encryptedBackups && cs.recipients.isComplete() && crypto::unlockedHere(cs.recipients)) {
            // 0.99.0 (encryption review M1): a project whose files are plain but whose backups are encrypted (switch 1 only,
            // or its encryption was just turned off): a late encrypted file that another computer wrote is read decrypted;
            // what is written stays plain
            vault::add(p->m_folder, cs.recipients.list(), vault::projectPlainNames(), false);
            strayVault().insert(p.get(), p->m_folder);
        }
    }
    // 0.65.0 (audit F19): a save that was cut off is finished, or dropped as a whole, before anything is read
    // (0.99.0: not by a follower: only the authority finishes or drops a save, and removes what a cut-off write left)
    if (!follower) {
        const savebatch::Recovery r = savebatch::recover(p->m_folder, p->journalFile(), p->settingsDir());
        if (r.any())
            p->m_saveRecovery = r.text();
        p->m_keptFailedTold = r.keptFailed; // (told by the opening: the saves' retries do not tell it again)
        // 0.93.0: the temporary files of a plain write that was cut off (Qt's QSaveFile: "<file>.XXXXXX") are removed
        // once they are ten minutes old
        savebatch::removeSaveLeftovers(p->m_folder);
    }
    if (!p->loadIndex(error))
        return nullptr;
    // 0.70.0 (audit B F-2): other project files beside this one are most likely copies a sync program made
    {
        QStringList others = QDir(p->m_folder).entryList({QStringLiteral("*") + QLatin1String(QB_PROJECT_FILE_SUFFIX)}, QDir::Files);
        others.removeAll(QFileInfo(file).fileName());
        if (!others.isEmpty()) {
            const QString told = tr("This project's folder holds other project files beside \"%1\", which was opened: %2. "
                                    "A sync program may have made them (a copy from another computer kept beside "
                                    "yours). Compare them before you go on, and open another one with File > Open "
                                    "Project if it holds your latest work.")
                                     .arg(QFileInfo(file).fileName(), others.join(QLatin1String(", ")));
            p->openNotice = p->openNotice.isEmpty() ? told : p->openNotice + QStringLiteral("\n\n") + told;
        }
    }
    QDir().mkpath(p->m_folder + QLatin1String("/content"));
    QDir().mkpath(p->m_folder + QLatin1String("/snapshots"));
    QDir().mkpath(p->m_folder + QLatin1String("/settings"));
    // the project file that just opened: the spare copy if it is ever damaged (0.20); written only
    // when it differs, so opening alone changes no file a sync program would carry (0.64)
    if (!p->m_loadedIndex.isEmpty() && follower)
        p->m_loadedIndex.clear(); // (0.99.0: the spare copy is the authority's)
    if (!p->m_loadedIndex.isEmpty()) {
        // (0.99.0: the texts compared, an encrypted copy decrypted)
        QByteArray spareNow;
        const bool same = vault::readFile(spareCopyOf(file), &spareNow) && spareNow == p->m_loadedIndex;
        // 0.81.0 (audit of 0.80.0, U-02): the copies of the two openings before stay as spare-copy-2 and
        // spare-copy-3, so that a project file that reads well but is wrong (an older version a sync program brought)
        // does not take the only way back
        if (!same && QFile::exists(spareCopyOf(file))) {
            const QString base = QFileInfo(spareCopyOf(file)).absolutePath() + QLatin1String("/spare-copy");
            const QString sfx = QLatin1String(QB_PROJECT_FILE_SUFFIX);
            if (QFile::exists(base + QLatin1String("-2") + sfx)) {
                QFile::remove(base + QLatin1String("-3") + sfx);
                QFile::rename(base + QLatin1String("-2") + sfx, base + QLatin1String("-3") + sfx);
            }
            safesave::copyFile(spareCopyOf(file), base + QLatin1String("-2") + sfx);
        }
        QSaveFile spare(spareCopyOf(file));
        if (!same && spare.open(QIODevice::WriteOnly) && safesave::write(spare, p->m_loadedIndex) == p->m_loadedIndex.size())
            safesave::commit(spare);
        p->m_loadedIndex.clear();
    }
    p->ensureSpecialFolders();
    p->m_model = new BinderModel(p.get());
    // ui state (before the document store, which takes zoom and page view from it): this
    // computer's own file, else the one of versions before 0.64
    // (0.81.0: by the computer's key; 0.64 to 0.80 by its name)
    // (Android 0.114.0: up to 0.113.0 all tablets had one key; that file stays, another tablet may still need it)
    const QString allTablets = QDir(p->settingsDir()).filePath(QStringLiteral("ui-%1.json").arg(syncsafe::sharedMachineKey()));
    const QString uiFile = QFileInfo::exists(p->uiStateFile())      ? p->uiStateFile()
                           : QFileInfo::exists(p->oldUiStateFile()) ? p->oldUiStateFile()
                           : QFileInfo::exists(allTablets)          ? allTablets
                                                                     : QDir(p->settingsDir()).filePath(QStringLiteral("ui.json"));
    QByteArray uiBytes;
    if (vault::readFile(uiFile, &uiBytes))
        p->uiState = QJsonDocument::fromJson(uiBytes).toVariant().toMap();
    p->m_docs = new DocumentStore(p.get());
    ProjectPapers::completeCompileSheet(p.get());
    // snapshots flags
    for (BinderItem *it : p->allItems()) {
        QDir sd(p->snapshotsDir(it->id));
        it->hasSnapshots = sd.exists() && !sd.entryList({QStringLiteral("*.md"), QStringLiteral("*.rtf")}, QDir::Files).isEmpty();
    }
    const QString reset = p->targets.sessionReset;
    bool newSession = reset == QLatin1String("open") || !p->targets.sessionStart.isValid();
    if (reset == QLatin1String("midnight") && p->targets.sessionStart.date() != QDate::currentDate())
        newSession = true;
    // 0.94.0 (item 73): the first opening of a project counts its text once, so that the words it holds are the
    // start of the session and not words written in it
    if (!p->targets.sessionStart.isValid())
        p->m_docs->recountAll();
    p->startSession(newSession);
    // 0.81.0 (audit of 0.80.0, S-12): counts found different from the project file at the opening (after a session
    // that ended without closing, the texts were saved but the project file's counts not yet) go with the next full
    // save or a minute after the opening, like any new count; before, the first autosave wrote the project file at
    // once, and on a full disk "Your latest changes could not be saved" appeared before the writer had done anything
    p->m_lastIndexWrite.start();
    // 0.93.0: one checked sync of the project folder: a file system that answers it with an error (a FUSE file system
    // that does not implement it) is remembered, so that no save of the session says "the drive reported an error"
    savebatch::probeFolderSync(p->folderPath());
    return p;
}

static QList<Label> &standardLabelList()
{
    static QList<Label> list;
    return list;
}

QList<Label> Project::builtInLabels()
{
    return {{0, tr("Red"), QColor(214, 69, 65)},     {1, tr("Orange"), QColor(235, 140, 50)},
            {2, tr("Yellow"), QColor(230, 200, 40)}, {3, tr("Green"), QColor(80, 170, 80)},
            {4, tr("Blue"), QColor(70, 130, 210)},   {5, tr("Purple"), QColor(150, 90, 190)}};
}

void Project::setStandardLabels(const QList<Label> &labels) { standardLabelList() = labels; }

QList<Label> Project::standardLabels() { return standardLabelList().isEmpty() ? builtInLabels() : standardLabelList(); }

void Project::setupDefaults()
{
    labels = standardLabels();
    statuses = {{0, tr("To Do")},         {1, tr("In Progress")}, {2, tr("First Draft")},
                {3, tr("Revised Draft")}, {4, tr("Final Draft")}, {5, tr("Done")}};
    const QString heading = newId();
    const QString text = newId();
    sectionTypes = {{heading, tr("Heading")}, {text, tr("Text")}};
    structureDefaults.folders = {heading};
    structureDefaults.fileGroups = {text};
    structureDefaults.files = {text};
}

void Project::ensureSpecialFolders()
{
    auto findOrCreate = [this](ItemType type, const QString &title) -> BinderItem * {
        for (BinderItem *c : m_root->children)
            if (c->type == type)
                return c;
        auto *it = new BinderItem;
        it->id = newId();
        it->type = type;
        it->title = title;
        it->parent = m_root;
        it->created = it->modified = QDateTime::currentDateTime();
        int pos = m_root->children.size();
        if (type == ItemType::Draft)
            pos = 0;
        m_root->children.insert(pos, it);
        registerItem(it);
        return it;
    };
    m_draft = findOrCreate(ItemType::Draft, tr("Draft"));
    m_research = findOrCreate(ItemType::Research, tr("Research"));
    m_trash = findOrCreate(ItemType::Trash, tr("Trash"));
    // trash is always last
    m_root->children.removeAll(m_trash);
    m_root->children.append(m_trash);
    m_items.insert(m_root->id, m_root);
}

QList<BinderItem *> Project::allItems() const
{
    return m_root ? m_root->descendants() : QList<BinderItem *>();
}

void Project::registerItem(BinderItem *it)
{
    m_items.insert(it->id, it);
    for (BinderItem *c : it->children)
        registerItem(c);
}

void Project::unregisterItem(BinderItem *it)
{
    for (BinderItem *c : it->children)
        unregisterItem(c);
    m_items.remove(it->id);
}

void Project::setTitle(const QString &t)
{
    if (t == m_title)
        return;
    m_title = t;
    markIndexDirty();
    emit titleChanged();
}

// 0.64.1 (audit S-1), the second line of defense: an id that is no safe folder name never leaves the
// project's folder (ids are checked when read; this catches any other way in)
static QString folderNameFor(const QString &id)
{
    if (pathsafety::isSafeId(id))
        return id;
    return QStringLiteral("_invalid-") + QString::fromLatin1(QCryptographicHash::hash(id.toUtf8(), QCryptographicHash::Sha1).toHex().left(16));
}

QString Project::contentDir(const QString &id) const
{
    return m_folder + QLatin1String("/content/") + folderNameFor(id);
}

QString Project::contentDirIn(const QString &folder, const QString &id)
{
    return folder + QLatin1String("/content/") + folderNameFor(id);
}

QString Project::snapshotsDir(const QString &id) const
{
    return id.isEmpty() ? m_folder + QLatin1String("/snapshots/") : m_folder + QLatin1String("/snapshots/") + folderNameFor(id);
}

QString Project::settingsDir() const { return m_folder + QLatin1String("/settings"); }

QString Project::mediaFilePath(const BinderItem *item) const
{
    if (!item)
        return QString();
    // the extension comes from the project file too (0.64.1, audit S-1)
    return contentDir(item->id) + QLatin1String("/file.") + (pathsafety::isSafeExtension(item->fileExt) ? item->fileExt : QStringLiteral("bin"));
}

const Label *Project::labelById(int id) const
{
    for (const Label &l : labels)
        if (l.id == id)
            return &l;
    return nullptr;
}

const Status *Project::statusById(int id) const
{
    for (const Status &s : statuses)
        if (s.id == id)
            return &s;
    return nullptr;
}

const Keyword *Project::keywordById(const QString &id) const
{
    for (const Keyword &k : keywords)
        if (k.id == id)
            return &k;
    return nullptr;
}

const CustomField *Project::customFieldById(const QString &id) const
{
    for (const CustomField &f : customFields)
        if (f.id == id)
            return &f;
    return nullptr;
}

const SectionType *Project::sectionTypeById(const QString &id) const
{
    for (const SectionType &s : sectionTypes)
        if (s.id == id)
            return &s;
    return nullptr;
}

int Project::nextLabelId() const
{
    int m = -1;
    for (const Label &l : labels)
        m = qMax(m, l.id);
    return m + 1;
}

int Project::nextStatusId() const
{
    int m = -1;
    for (const Status &s : statuses)
        m = qMax(m, s.id);
    return m + 1;
}

QString Project::effectiveSectionType(const BinderItem *item, const BinderItem *compileRoot) const
{
    if (!item)
        return QString();
    if (!item->sectionType.isEmpty() && sectionTypeById(item->sectionType))
        return item->sectionType;
    // level relative to the compile root (or the top-level folder)
    const BinderItem *rootItem = compileRoot;
    if (!rootItem || !(item == rootItem || item->isDescendantOf(rootItem))) {
        rootItem = item;
        while (rootItem->parent && rootItem->parent != m_root)
            rootItem = rootItem->parent;
    }
    int level = 0;
    for (const BinderItem *p = item; p && p != rootItem; p = p->parent)
        ++level;
    const QStringList *list = &structureDefaults.files;
    if (item->isFolder())
        list = &structureDefaults.folders;
    else if (!item->children.isEmpty())
        list = &structureDefaults.fileGroups;
    if (list->isEmpty())
        return sectionTypes.isEmpty() ? QString() : sectionTypes.last().id;
    return list->value(qMin(level, int(list->size()) - 1));
}

bool Project::isInDraft(const BinderItem *item) const
{
    return item && m_draft && (item == m_draft || item->isDescendantOf(m_draft));
}

bool Project::isInTrash(const BinderItem *item) const
{
    return item && m_trash && (item == m_trash || item->isDescendantOf(m_trash));
}

bool Project::isTemplate(const BinderItem *item) const
{
    if (!item || templatesFolderId.isEmpty())
        return false;
    const BinderItem *tf = this->item(templatesFolderId);
    return tf && item->isDescendantOf(tf);
}

int Project::draftWordCount() const
{
    qint64 n = 0; // 0.70.0 (audit B L-1): 64 bits, at most INT_MAX
    if (m_draft)
        m_draft->forEach([&](BinderItem *i) { n += qMax(0, i->wordCount); });
    return int(qMin<qint64>(n, std::numeric_limits<int>::max()));
}

int Project::draftCharCount() const
{
    qint64 n = 0; // 0.70.0 (audit B L-1): 64 bits, at most INT_MAX
    if (m_draft)
        m_draft->forEach([&](BinderItem *i) { n += qMax(0, i->charCount); });
    return int(qMin<qint64>(n, std::numeric_limits<int>::max()));
}

int Project::totalWordCount() const
{
    qint64 n = 0; // 0.70.0 (audit B L-1): 64 bits, at most INT_MAX
    for (BinderItem *i : allItems())
        if (!isInTrash(i))
            n += qMax(0, i->wordCount);
    return int(qMin<qint64>(n, std::numeric_limits<int>::max()));
}

int Project::totalCharCount() const
{
    int n = 0;
    for (BinderItem *i : allItems())
        if (!isInTrash(i))
            n += i->charCount;
    return n;
}

void Project::startSession(bool force)
{
    if (!force)
        return;
    targets.sessionStart = QDateTime::currentDateTime();
    targets.sessionStartDraft = draftWordCount();
    targets.sessionStartTotal = totalWordCount();
    targets.sessionStartDraftChars = draftCharCount();
    targets.sessionStartTotalChars = totalCharCount();
    markIndexDirty();
    emit countsChanged(); // the displays of the session count follow at once (0.94.0)
}

Project::CountSnapshot Project::countSnapshot() const
{
    return {draftWordCount(), totalWordCount(), draftCharCount(), totalCharCount()};
}

Project::CountSnapshot Project::beginSessionExclusion()
{
    if (m_sessionExcludeDepth++ > 0)
        return {};
    if (m_docs)
        m_docs->flushCounts();
    return countSnapshot();
}

void Project::endSessionExclusion(const CountSnapshot &before)
{
    if (--m_sessionExcludeDepth == 0)
        excludeFromSession(before);
}

void Project::excludeFromSession(const CountSnapshot &before)
{
    if (m_docs)
        m_docs->flushCounts();
    const CountSnapshot now = countSnapshot();
    targets.sessionStartDraft += now.draftW - before.draftW;
    targets.sessionStartTotal += now.totalW - before.totalW;
    targets.sessionStartDraftChars += now.draftC - before.draftC;
    targets.sessionStartTotalChars += now.totalC - before.totalC;
    markIndexDirty();
}

void Project::excludeFromSession(const BinderItem *item, int dWords, int dChars)
{
    if (!item || isInTrash(item))
        return;
    targets.sessionStartTotal += dWords;
    targets.sessionStartTotalChars += dChars;
    if (isInDraft(item)) {
        targets.sessionStartDraft += dWords;
        targets.sessionStartDraftChars += dChars;
    }
    markIndexDirty();
}

int Project::sessionWords() const
{
    const int now = targets.countAnywhere ? totalWordCount() : draftWordCount();
    const int start = targets.countAnywhere ? targets.sessionStartTotal : targets.sessionStartDraft;
    // 0.95.0: with a negative (cutting) session target the count is net, below 0 when words were removed
    return sessionTargetToday() < 0 ? now - start : qMax(0, now - start);
}

int Project::sessionChars() const
{
    const int now = targets.countAnywhere ? totalCharCount() : draftCharCount();
    const int start = targets.countAnywhere ? targets.sessionStartTotalChars : targets.sessionStartDraftChars;
    return sessionTargetToday() < 0 ? now - start : qMax(0, now - start);
}

int Project::sessionTargetToday() const
{
    if (!targets.autoFromDeadline || !targets.deadline.isValid() || targets.draftTarget <= 0)
        return targets.sessionTarget;
    const int written = targets.draftChars ? targets.sessionStartDraftChars : targets.sessionStartDraft;
    const int remaining = qMax(0, targets.draftTarget - written);
    int days = 0;
    for (QDate d = QDate::currentDate(); d <= targets.deadline; d = d.addDays(1)) {
        const int dow = d.dayOfWeek() - 1; // 0 = Monday
        if (targets.writingDays.size() > dow && targets.writingDays.at(dow) == QLatin1Char('1'))
            ++days;
    }
    if (days <= 0)
        return remaining;
    return int(std::ceil(double(remaining) / days));
}

void Project::updateDocumentCounts(BinderItem *item, int words, int chars)
{
    const QDate today = QDate::currentDate();
    if (uiState.value(QStringLiteral("dayStartDate")).toDate() != today) {
        // The baseline is device-local, while the saved daily totals travel with the project.
        // Recover the start of the day before applying this document's first change.
        const CountSnapshot before = countSnapshot();
        const WritingDay prior = !history.isEmpty() && history.last().date == today ? history.last() : WritingDay{};
        uiState[QStringLiteral("dayStartDate")] = today;
        uiState[QStringLiteral("dayStartDraft")] = qint64(before.draftW) - prior.draftWords;
        uiState[QStringLiteral("dayStartTotal")] = qint64(before.totalW) - prior.draftWords - prior.otherWords;
        uiState[QStringLiteral("dayStartDraftChars")] = qint64(before.draftC) - prior.draftChars;
        uiState[QStringLiteral("dayStartTotalChars")] = qint64(before.totalC) - prior.draftChars - prior.otherChars;
    }
    item->wordCount = words;
    item->charCount = chars;
    const CountSnapshot after = countSnapshot();
    const auto delta = [&](int value, const QString &key) -> qint64 {
        return qint64(value) - uiState.value(key).toLongLong();
    };
    const auto bounded = [](qint64 value) {
        return int(qBound(qint64(std::numeric_limits<int>::min()), value, qint64(std::numeric_limits<int>::max())));
    };
    const qint64 draftWords = delta(after.draftW, QStringLiteral("dayStartDraft"));
    const qint64 draftChars = delta(after.draftC, QStringLiteral("dayStartDraftChars"));
    WritingDay day;
    day.date = today;
    day.draftWords = bounded(draftWords);
    day.otherWords = bounded(delta(after.totalW, QStringLiteral("dayStartTotal")) - draftWords);
    day.draftChars = bounded(draftChars);
    day.otherChars = bounded(delta(after.totalC, QStringLiteral("dayStartTotalChars")) - draftChars);
    if (!history.isEmpty() && history.last().date == today)
        history.last() = day;
    else
        history.append(day);
}

void Project::notifyItemChanged(BinderItem *item, bool touchModified)
{
    if (touchModified)
        item->modified = QDateTime::currentDateTime();
    markIndexDirty();
    emit itemChanged(item);
}

void Project::notifyItemCounted(BinderItem *item)
{
    item->modified = QDateTime::currentDateTime();
    m_countsDirty = true;
    scheduleSave();
    emit itemChanged(item);
}

bool Project::setStyleSheet(const StyleSheet &sheet, const QHash<QString, QString> &renamed,
                            const std::function<bool(int, int)> &progress, QString *error)
{
    StyleSheet s = sheet;
    // former names keep working (snapshots, backups, text pasted from them)
    for (auto it = s.aliases.begin(); it != s.aliases.end(); ++it)
        if (renamed.contains(it.value()))
            it.value() = renamed.value(it.value());
    for (auto it = renamed.constBegin(); it != renamed.constEnd(); ++it)
        s.aliases.insert(it.key(), it.value());
    for (auto it = s.aliases.begin(); it != s.aliases.end();) {
        if (s.indexOf(it.key()) >= 0 || s.indexOf(it.value()) < 0)
            it = s.aliases.erase(it);
        else
            ++it;
    }
    const Formatting oldF = formatting;
    const Formatting newF = styles::withSheet(oldF, s);
    styles::Changes changes;
    changes.renamed = renamed;
    const bool ok = m_docs->restyleAll(oldF, newF, changes, progress, error);
    formatting = newF;
    markIndexDirty();
    scheduleSave();
    emit stylesChanged();
    return ok;
}

// "0.10.0" against "0.9.1": numbers part by part (an empty text is the smallest)
int Project::compareVersionText(const QString &a, const QString &b)
{
    const QStringList pa = a.split(QLatin1Char('.'), Qt::SkipEmptyParts), pb = b.split(QLatin1Char('.'), Qt::SkipEmptyParts);
    for (int i = 0; i < qMax(pa.size(), pb.size()); ++i) {
        const int x = i < pa.size() ? pa.at(i).toInt() : 0, y = i < pb.size() ? pb.at(i).toInt() : 0;
        if (x != y)
            return x < y ? -1 : 1;
    }
    return 0;
}

QString Project::neededVersion(const QString &projectFile)
{
    // (0.99.0: an encrypted project file is read through the vault: a folder that is not in it gives "")
    QByteArray bytes;
    if (!vault::readFile(projectFile, &bytes))
        return QString();
    QXmlStreamReader xml(bytes);
    while (!xml.atEnd())
        if (xml.readNext() == QXmlStreamReader::StartElement)
            return xml.attributes().value(QLatin1String("needs")).toString(); // the root element
    return QString();
}

bool Project::setScriptFormat(const script::Format &format, const QHash<QString, QString> &renamedElements,
                              const std::function<bool(int, int)> &progress, QString *error)
{
    const Formatting oldF = formatting;
    const Formatting newF = script::withFormat(oldF, format);
    styles::Changes changes;
    changes.renamed = script::renamedStyles(script::format(oldF), format, renamedElements);
    const bool ok = m_docs->restyleAll(oldF, newF, changes, progress, error);
    formatting = newF;
    markIndexDirty();
    scheduleSave();
    emit scriptFormatChanged();
    return ok;
}

void Project::setScriptMode(BinderItem *item, bool on)
{
    if (!item || !item->hasText() || item->scriptMode == on)
        return;
    item->scriptMode = on;
    if (on) {
        // an empty script starts with the first element of the format
        const script::Element *first = script::format(formatting).first();
        QTextDocument *doc = m_docs->text(item->id);
        if (first && doc && doc->isEmpty()) {
            const QString style = script::styleName(first->name);
            const bool undo = doc->isUndoRedoEnabled();
            doc->setUndoRedoEnabled(false);
            QTextCursor c(doc);
            const QTextCharFormat cf = display::charFormatFor(formatting, style);
            c.setBlockFormat(display::blockFormatFor(formatting, style));
            c.setBlockCharFormat(cf);
            c.setCharFormat(cf);
            doc->setUndoRedoEnabled(undo);
        }
    }
    notifyItemChanged(item, false);
}

void Project::notifyBookmarksChanged()
{
    markIndexDirty();
    emit bookmarksChanged();
}

void Project::setPronunciations(const pronunciation::List &list)
{
    const pronunciation::List n = pronunciation::normalized(list);
    if (n == pronunciations)
        return;
    pronunciations = n;
    notifySettingsChanged();
}

void Project::notifySettingsChanged()
{
    markIndexDirty();
    emit settingsChanged();
}

void Project::markIndexDirty()
{
    if (m_remoteApply > 0)
        return; // (0.99.0: a remote commit applied to the window is no change of the writer's)
    m_indexDirty = true;
    binderChangedSinceSync = true;
    scheduleSave();
}

void Project::scheduleSave()
{
    ++m_changeSerial; // (a write of the automatic save that runs now does not mark what it wrote as saved)
    if (!m_dirtySince.isValid())
        m_dirtySince.start();
    const qint64 age = m_dirtySince.elapsed();
    // 0.70.0 (audit A S-09): the latest save stays at m_maxSaveWait (30 s) whatever the autosave delay
    if (age >= m_maxSaveWait) {
        // the changes go on without a pause: save now (from the event loop) instead of waiting
        if (!m_forcedSave) {
            m_forcedSave = true;
            QTimer::singleShot(0, this, [this] {
                m_forcedSave = false;
                if (!hasUnsavedChanges())
                    return;
                autosaveFromTimer();
            });
        }
        return;
    }
    m_saveTimer.start(int(qMin<qint64>(m_saveDelay, qMax<qint64>(1, m_maxSaveWait - age))));
    // 0.64: unsaved for about 5 s (or the autosave delay when that is longer): the next short gap saves
    if (m_gapTimer.interval() > 0 && age + m_gapTimer.interval() >= qMin<qint64>(qMax<qint64>(m_gapSaveAfter, m_saveDelay), m_maxSaveWait))
        m_gapTimer.start();
}

QString Project::uiStateFile() const
{
    // 0.81.0 (audit of 0.80.0, S-06): named by this computer's anonymous key, not by its name: the file goes into
    // backups and is carried by sync programs
    return QDir(settingsDir()).filePath(QStringLiteral("ui-%1.json").arg(syncsafe::machineKey()));
}

QString Project::oldUiStateFile() const
{
    // 0.64 to 0.80: named by the computer's name
    QString dev = syncsafe::deviceName();
    for (QChar &c : dev)
        if (!c.isLetterOrNumber() && c != QLatin1Char('-') && c != QLatin1Char('_') && c != QLatin1Char('.'))
            c = QLatin1Char('_');
    return QDir(settingsDir()).filePath(QStringLiteral("ui-%1.json").arg(dev));
}

// Why a failure here does not turn the save red: docs/design-decisions.md, entry 3.
bool Project::writeUiState()
{
    const QByteArray data = QJsonDocument::fromVariant(uiState).toJson();
    QByteArray before;
    if (vault::readFile(uiStateFile(), &before) && before == data) {
        m_uiDirty = false;
        return true; // the same as before: nothing for a sync program to carry
    }
    // 0.65.0 (audit F16): the mark is cleared only once the file is written, so a failed write is tried again
    QSaveFile ui(uiStateFile());
    const bool ok = ui.open(QIODevice::WriteOnly) && safesave::write(ui, data) == data.size() && safesave::commit(ui);
    if (ok) {
        m_uiDirty = false;
        // 0.81.0 (audit of 0.80.0, S-06): this computer's file of 0.64 to 0.80, which carries its name, goes
        if (oldUiStateFile() != uiStateFile())
            QFile::remove(oldUiStateFile());
    }
    return ok;
}

QString Project::journalFile() const { return settingsDir() + QStringLiteral("/journal.json"); }

// Why the journal has one fixed name: docs/design-decisions.md, entry 1.
bool Project::finishInterruptedSave(QString *error)
{
    if (m_follower || !QFile::exists(journalFile()))
        return true;
    const savebatch::Recovery r = savebatch::recover(m_folder, journalFile(), settingsDir());
    // 0.93.0: a journal that cannot be read and could not be set aside is tried again at every save, and told once
    if (r.any() && !(r.keptFailed && m_keptFailedTold))
        m_saveRecovery = r.text();
    m_keptFailedTold = r.keptFailed;
    // 0.93.0: while an unreadable journal could not be set aside, no save writes a journal over it (this save's journal
    // has the same name): the save waits, and says which file is in the way
    if (r.keptFailed && QFile::exists(journalFile())) {
        failure::note(failure::Kind::JournalInTheWay);
        if (error)
            *error = tr("Not saved yet: the journal of an earlier save, %1, cannot be read and could not be moved aside, so "
                        "this save would overwrite it. Nothing was written; your changes are kept while the project stays "
                        "open. Make the folder %2 writable (the files of that save, named *.qbstage in the project folder, "
                        "are kept as they are); the program then sets the journal aside and saves by itself.")
                         .arg(QDir::toNativeSeparators(journalFile()),
                              QDir::toNativeSeparators(settingsDir() + QStringLiteral("/conflicts")));
        return false;
    }
    // 0.81.1 (audit of 0.81.0, F-03): the journal of another computer's save that may still be running or arriving is
    // not written over (this save's journal has the same name) and its files are not replaced: this save waits
    // 0.93.0: every file of the journal is in place, but a folder's sync still fails: nothing is saved over it unchecked
    if (!r.syncFailed.isEmpty()) {
        failure::note(failure::Kind::DriveError);
        if (error)
            *error = tr("Not saved yet: the drive reported an error. %1 The journal of the last save is kept and the program "
                        "tries again by itself.")
                         .arg(r.syncFailed);
        return false;
    }
    if (r.waiting()) {
        if (error)
            *error = tr("Not saved yet: %1 began a save of this project at %2, and that save is not complete here yet (its "
                        "files may still be arriving through the sync folder). This computer saves once it is complete, at "
                        "the latest 15 minutes after it began; it tries again by itself.")
                         .arg(r.otherDevice.isEmpty() ? tr("another computer") : r.otherDevice, r.otherSince);
        return false;
    }
    return true;
}

QString Project::titleListFile() const { return m_folder + QStringLiteral("/contents-by-title.txt"); }

QString Project::titleListText() const
{
    QStringList lines;
    lines << tr("%1: the documents of this project and their files").arg(m_title)
          << tr("Written by %1 with each save that changes it, so that a document's files can be found outside the "
                "program. The program itself never reads this file.")
                 .arg(QLatin1String(QB_APP_NAME))
          << QString();
    const QDir root(m_folder);
    std::function<void(const BinderItem *, int)> walk = [&](const BinderItem *it, int depth) {
        QStringList files;
        const QString dir = contentDir(it->id);
        // the files there now, and those this save puts there
        const savebatch::Batch *b = savebatch::current();
        for (const QString &f : {QStringLiteral("text.md"), QStringLiteral("text.rtf"), QStringLiteral("notes.md"),
                                 QStringLiteral("notes.rtf")}) {
            const QString path = dir + QLatin1Char('/') + f;
            if (QFileInfo::exists(path) || (b && b->contains(path)))
                files << root.relativeFilePath(path);
        }
        if (isMediaType(it->type)) {
            const QString m = mediaFilePath(it);
            if (QFileInfo::exists(m))
                files << root.relativeFilePath(m);
        }
        const QString title = it->title.isEmpty() ? tr("(untitled)") : it->title;
        lines << QString(depth * 2, QLatin1Char(' ')) + title + (files.isEmpty() ? QString() : QStringLiteral("    ") + files.join(QStringLiteral(", ")));
        for (const BinderItem *c : it->children)
            walk(c, depth + 1);
    };
    for (const BinderItem *c : m_root->children)
        walk(c, 0);
    return lines.join(QLatin1Char('\n')) + QLatin1Char('\n');
}

bool Project::needsEmergencyCopy() const
{
    // 0.93.0: also a change of the binder alone or of the objects (before: only texts, notes and boards)
    // 0.111.0: also what a shared project's window saved and its Live Sync service could not take (a full disk)
    return m_indexDirty || (m_docs && m_docs->hasDirty()) || (m_objects && m_objects->isDirty()) || !m_unsavedExtra.isEmpty()
           || (m_follower && m_follower->hasUnsent());
}

EmergencyReport Project::makeEmergencyCopy(const QString &parent)
{
    EmergencyReport rep;
    if (!needsEmergencyCopy()) {
        rep.reason = tr("nothing to write");
        rep.nothingToWrite = true;
        rep.scrivenerWaits = scrivenerPath;
        return rep;
    }
    const QString base = parent.isEmpty() ? dataDir() + QStringLiteral("/Emergency") : parent;
    // 0.93.0: a folder that is there is never used again (its files would be replaced): the new one gets a number
    // 0.99.0: an encrypted project's emergency copy hides the titles: the folder is named by its date, the files by the
    // documents' numbers, and the README names no title
    const bool hide = isEncrypted();
    const QString name = (hide ? QString() : text::safeFileName(m_title) + QStringLiteral(" "))
                         + QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH-mm-ss"));
    QString dir;
    if (QDir().mkpath(base)) {
        for (int n = 1; n < 1000 && dir.isEmpty(); ++n) {
            const QString candidate = QDir(base).filePath(n == 1 ? name : QStringLiteral("%1 (%2)").arg(name).arg(n));
            if (QDir(base).mkdir(QFileInfo(candidate).fileName()))
                dir = candidate;
            else if (!QFileInfo::exists(candidate))
                break; // cannot be made for another reason
        }
    }
    if (dir.isEmpty()) {
        rep.reason = tr("Cannot create a folder in %1").arg(QDir::toNativeSeparators(base));
        return rep;
    }
    rep.dir = dir;
    // 0.99.0: the emergency copy of an encrypted project is encrypted too (to the same keys), all but its README
    struct VaultScope {
        QString dir;
        ~VaultScope()
        {
            if (!dir.isEmpty())
                vault::remove(dir);
        }
    } emergencyVault;
    if (!m_vaultRecipients.isEmpty()) {
        vault::add(dir, m_vaultRecipients, {QStringLiteral("README.txt")});
        emergencyVault.dir = dir;
    }
    QString firstError;
    if (m_follower) // (first: a file that was saved, and changed again since, is written in its last state)
        m_follower->writeUnsent(dir, &rep.tally);
    if (m_docs)
        m_docs->writeUnsaved(dir, &firstError, &rep.tally);
    if (emergencyExtra) // 0.70.0: mind map boards not saved
        emergencyExtra(dir, &firstError, &rep.tally);
    if (m_objects)
        m_objects->writeUnsaved(dir, &rep.tally);
    if (m_revision)
        m_revision->writeUnsaved(dir, &rep.tally); // (0.116.0)
    // 0.93.0: the project file as it is in memory (binder, titles, labels): when the real one cannot be written, the
    // changes of the binder are not lost
    // The copy must not open as a project (and must never share the original's backup ID): the file's name ends in ".copy"
    const QString indexName = QFileInfo(m_indexFile).fileName();
    const QString copyName = (hide ? QStringLiteral("project-file") : indexName) + QStringLiteral(".copy");
    {
        QString why;
        const bool ok = safesave::writeFile(QDir(dir).filePath(copyName), indexBytes(), &why);
        rep.tally.add(copyName, ok, why);
    }
    if (rep.tally.written == 0) {
        qb::pathsafety::removeTree(dir);
        rep.reason = rep.tally.missing.isEmpty() ? tr("nothing to write") : rep.tally.missing.first();
        rep.dir.clear();
        return rep;
    }
    QString readme;
    if (hide)
        readme = tr("The project could not be saved. This folder holds what was not saved yet: texts and notes as RTF files "
                    "(named by the number of the document: the folder content/<number> of the project holds the "
                    "document), mind map boards, changed objects (in the folder \"objects\") and the project file as it was "
                    "in memory (the binder, titles and labels), as %1. Copy what you need back into the project. (Titles and "
                    "names are left out of this note and of the names in this folder, because the project is encrypted.)\n\n")
                     .arg(copyName);
    else
        readme = tr("The project \"%1\" (%2) could not be saved. This folder holds what was not saved yet: texts and "
                    "notes as RTF files (Word, LibreOffice and %3 open them), mind map boards, changed objects (in the "
                    "folder \"objects\") and the project file as it was in memory (the binder, titles and labels), as "
                    "%4. Copy what you need back into the project.\n\n")
                     .arg(m_title, QDir::toNativeSeparators(displayFile()), QLatin1String(QB_APP_NAME), copyName);
    if (scrivenerPath.isEmpty()) {
        if (hide)
            readme += tr("To put the project file back: close the project, rename the project file in the project folder (so "
                         "that it is kept), copy the file %1 of this folder there and give it the old file's name. Then "
                         "open the project again. (The copy's name ends in .copy so that this folder is not taken for a "
                         "project.)\n\n")
                          .arg(copyName);
        else
            readme += tr("To put the project file back: close the project, rename the project file %1 in the project folder "
                         "%2 (so that it is kept), copy the file %3 of this folder there and rename it to %1. Then open the "
                         "project again. (The copy's name ends in .copy so that this folder is not taken for a project.)\n\n")
                          .arg(indexName, QDir::toNativeSeparators(m_folder), copyName);
    } else {
        readme += tr("The project is in Scrivener format: the file %1 belongs to its working copy (%2), not to the .scriv "
                     "folder. The binder is written into the .scriv with the next save that works; do not copy this file "
                     "over anything by hand.\n\n")
                      .arg(copyName, QDir::toNativeSeparators(m_folder));
    }
    if (!m_vaultRecipients.isEmpty())
        readme += tr("The project is encrypted, and so are the files of this copy (OpenPGP; only this note is plain). Kleopatra, "
                     "Gpg4win, or GnuPG decrypt them with the project's recovery key: import it first, the file %1 in every "
                     "encrypted backup of the project. When a window asks for a password or a passphrase, type the six words of "
                     "the recovery sheet: all in one line, in small letters, with one space between them. (A project from before "
                     "version 0.113 has your own key instead, with the passphrase that you chose.)\n\n")
                      .arg(crypto::projectkeys::recoveryKeyName());
    if (rep.complete())
        readme += tr("This copy is complete: all %1 files were written.\n").arg(rep.tally.wanted);
    else
        readme = tr("THIS COPY IS INCOMPLETE: %1 of %2 files were written. Not written:\n%3\n\n")
                     .arg(rep.tally.written).arg(rep.tally.wanted).arg(rep.tally.missing.join(QLatin1Char('\n')))
                 + readme;
    safesave::writeFile(QDir(dir).filePath(QStringLiteral("README.txt")), readme.toUtf8());
    return rep;
}

QString Project::emergencyText(const EmergencyReport &r)
{
    if (r.nothingToWrite) {
        // (not "everything is saved": a project in Scrivener format may still wait for its .scriv)
        QString t = tr("No copy was needed: nothing was waiting to be written into the project's own folder.");
        if (!r.scrivenerWaits.isEmpty())
            t += QLatin1Char(' ') + tr("The .scriv gets the changes with the next save that works.");
        return t;
    }
    if (r.dir.isEmpty())
        return tr("No copy could be written: %1").arg(r.reason.isEmpty() ? tr("nothing to write") : r.reason);
    if (r.complete())
        return tr("The texts not saved are in:\n%1\n\nThe copy is complete: %2 of %2 files were written, with the project "
                  "file as it is in memory, named *.copy (the README in that folder says how to put it back).")
            .arg(QDir::toNativeSeparators(r.dir)).arg(r.tally.wanted);
    return tr("This copy is INCOMPLETE: %1 of %2 files were written, in:\n%3\n\nNot written:\n%4")
        .arg(r.tally.written).arg(r.tally.wanted).arg(QDir::toNativeSeparators(r.dir), r.tally.missing.join(QLatin1Char('\n')));
}

QString Project::writeEmergencyCopy(const QString &parent, QString *error)
{
    const EmergencyReport r = makeEmergencyCopy(parent);
    if (error)
        *error = r.dir.isEmpty() ? r.reason : (r.complete() ? QString() : emergencyText(r));
    return r.dir;
}

QString Project::spareCopyOf(const QString &projectFile)
{
    return QFileInfo(projectFile).absolutePath() + QLatin1String("/settings/spare-copy") + QLatin1String(QB_PROJECT_FILE_SUFFIX);
}

bool Project::restoreSpareCopy(const QString &projectFile, QString *keptAs, QString *error)
{
    const QString spare = spareCopyOf(projectFile);
    if (!QFile::exists(spare)) {
        if (error)
            *error = QObject::tr("There is no spare copy of the project file.");
        return false;
    }
    const QString damaged = projectFile + QStringLiteral(".damaged-%1").arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss")));
    if (QFile::exists(projectFile) && !QFile::rename(projectFile, damaged)) {
        if (error)
            *error = QObject::tr("Cannot rename %1").arg(projectFile);
        return false;
    }
    if (!QFile::copy(spare, projectFile)) {
        QFile::rename(damaged, projectFile);
        if (error)
            *error = QObject::tr("Cannot write %1").arg(projectFile);
        return false;
    }
    if (keptAs)
        *keptAs = damaged;
    return true;
}

int Project::recoverUnlistedDocuments(QString *folderTitle)
{
    if (m_follower)
        return 0; // (0.99.0: a follower writes nothing of its own; the authority's opening does this)
    QDir content(m_folder + QLatin1String("/content"));
    BinderItem *folder = nullptr;
    int n = 0;
    for (const QString &id : content.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        if (item(id) || !pathsafety::isSafeId(id))
            continue;
        const QStringList texts = QDir(content.filePath(id)).entryList({QStringLiteral("text.*")}, QDir::Files);
        if (texts.isEmpty())
            continue; // pictures or media alone: left where they are
        if (!folder) {
            folder = m_model->createItem(m_research, -1, ItemType::Folder, QObject::tr("Recovered Documents"));
            if (folderTitle)
                *folderTitle = folder->title;
        }
        auto *it = new BinderItem;
        it->id = id;
        it->type = ItemType::Text;
        it->title = QObject::tr("Recovered document");
        it->created = it->modified = QFileInfo(content.filePath(id + QLatin1Char('/') + texts.first())).lastModified();
        m_model->insertExisting(folder, -1, it);
        // the title: the first line of its text
        const QString first = docs()->text(id)->toPlainText().section(QLatin1Char('\n'), 0, 0).simplified();
        if (!first.isEmpty())
            it->title = first.length() > 60 ? first.left(60).trimmed() + QLatin1String("...") : first;
        ++n;
    }
    if (n > 0)
        markIndexDirty();
    return n;
}

bool Project::writeUnsavedInto(const QString &folder, const QString &indexFileName, QString *error)
{
    waitForWrite();
    // 0.99.0: the copy of an encrypted project's folder is encrypted (its marker came with the copy)
    vault::Scope encrypted(folder);
    bool ok = true;
    QString first;
    if (m_docs && !m_docs->writeDirtyInto(folder, &first))
        ok = false;
    if (m_objects && m_objects->isDirty()) {
        CopyTally tally;
        m_objects->writeUnsaved(folder, &tally);
        m_objects->removeLeftoversIn(folder);
        if (!tally.missing.isEmpty()) {
            ok = false;
            if (first.isEmpty())
                first = tally.missing.first();
        }
    }
    if (m_revision) { // 0.116.0: the marks of the revision pass
        CopyTally tally;
        m_revision->writeUnsaved(folder, &tally);
        if (!tally.missing.isEmpty()) {
            ok = false;
            if (first.isEmpty())
                first = tally.missing.first();
        }
    }
    // the project file as it is in memory (binder, titles, labels, counts)
    QString why;
    if (!safesave::writeFile(QDir(folder).filePath(indexFileName.isEmpty() ? QFileInfo(m_indexFile).fileName() : indexFileName), indexBytes(), &why)) {
        ok = false;
        if (first.isEmpty())
            first = why;
    }
    if (!ok && error)
        *error = first;
    return ok;
}

void Project::setLeaving(bool leaving)
{
    waitForWrite();
    m_leaving = leaving;
    if (!leaving && hasUnsavedChanges())
        scheduleSave();
}

bool Project::hasUnsavedChanges() const
{
    return m_indexDirty || (m_docs && m_docs->hasDirty()) || (m_objects && m_objects->isDirty()) || !m_unsavedExtra.isEmpty();
}

void Project::setUnsavedExtra(const QString &key, const QString &title, bool unsaved)
{
    if (unsaved)
        m_unsavedExtra.insert(key, title);
    else
        m_unsavedExtra.remove(key);
}

QStringList Project::unsavedTitles(int max) const
{
    QStringList out = m_docs ? m_docs->dirtyTitles(max) : QStringList();
    for (auto it = m_unsavedExtra.cbegin(); it != m_unsavedExtra.cend() && out.size() < max; ++it)
        if (!out.contains(it.value()))
            out << it.value();
    return out;
}

objects::Store *Project::objects()
{
    if (!m_objects) {
        m_objects = new objects::Store(m_folder, this);
        // (not the project as the service of a shared one holds it, m_timedSave: that one only keeps what the windows send)
        m_objects->world()->mayChange = [this](const QString &resource) { return !m_timedSave && !liveReadOnly() && canChange(resource); };
        m_objects->load();
        connect(m_objects, &objects::Store::dirtied, this, &Project::scheduleSave);
        if (m_objects->isDirty()) // 0.116.0: an object of a series that was changed by a program that knows no series
            scheduleSave();
    }
    return m_objects;
}

revision::Marks *Project::revisionMarks()
{
    if (!m_revision)
        m_revision = new revision::Marks(this);
    return m_revision;
}

bool Project::autosave(QString *error) { return saveImpl(error, true); }

bool Project::save(QString *error)
{
    QString why;
    const bool ok = saveImpl(&why, false);
    if (m_revision)
        m_revision->flush(); // (0.116.0; a failure is told by its own signal and counts as unsaved)
    if (error)
        *error = why;
    else if (!ok)
        // 0.81.0 (audit of 0.80.0, F-06): a caller that does not look at the result (File > Compile, a project-wide
        // replace, the boards ...): the failure goes the way of the autosave's (the window's sign, notice and retries);
        // before, nothing was told and nothing tried again until the next change
        emit saveFailed(why);
    return ok;
}

bool Project::saveInThread(QString *error)
{
    QCoreApplication *app = QCoreApplication::instance();
    // (a project in Scrivener format: its .scriv's full sync stays in this thread, as for save())
    if (!app || QThread::currentThread() != app->thread() || writing() || !scrivenerPath.isEmpty())
        return save(error);
    QString why;
    QString failed;
    bool wasFailure = false;
    const QMetaObject::Connection told = connect(this, &Project::saveFailed, this, [&](const QString &e) {
        wasFailure = true;
        failed = e;
    });
    bool ok = saveImpl(&why, false, true);
    if (ok && m_write) {
        // the writer thread runs; finishWrite() follows its end (the "Saved" steps, the failure's signal)
        QEventLoop loop;
        connect(m_write->thread, &QThread::finished, &loop, &QEventLoop::quit, Qt::QueuedConnection);
        if (!m_write->thread->isFinished())
            loop.exec(QEventLoop::ExcludeUserInputEvents);
        waitForWrite();
        ok = !wasFailure && !m_lastSaveFailed;
        why = failed;
    }
    disconnect(told);
    if (error)
        *error = why;
    else if (!ok && !wasFailure)   // (as save(): a failure is told once)
        emit saveFailed(why);
    return ok;
}

// Where a save runs: docs/design-decisions.md, entry 10. `background`: the automatic save of the timers, whose files are
// written by a thread of its own (finishWrite() then does the rest here)
bool Project::saveImpl(QString *error, bool quick, bool background)
{
    waitForWrite();     // a save waits for the write of the automatic save that runs, and then takes the newest state
    failure::clear();   // 0.92.0: the kind of a failure belongs to the save it happens in (FailureKind.h)
    if (m_leaving) {    // 0.93.0 (File > Save As): the changes went into the new project; this one stays as it was
        m_saveTimer.stop();
        m_gapTimer.stop();
        return true;
    }
    timing::Laps laps;
    m_saveTimer.stop();
    m_gapTimer.stop();
    m_dirtySince.invalidate();
    if (quick)
        ++m_autosaves;
    // 0.64.2: a project folder that is gone (renamed, moved, its drive not connected) is not made anew piece by
    // piece: a new folder held only what changed since, and its name kept the project from being put back. The
    // changes stay in memory; the next save after the folder is back writes them.
    if (!m_folder.isEmpty() && !QFileInfo::exists(m_folder)) {
        const QString why = tr("The project folder is no longer at %1 (renamed, moved, or its drive is not connected). "
                               "Nothing was written; your changes are kept while the project stays open. Put the folder "
                               "back and save again.")
                                .arg(QDir::toNativeSeparators(m_folder));
        failure::note(failure::Kind::FolderGone);   // 0.92.0
        if (error)
            *error = why;
        m_lastSaveFailed = true;
        return false;
    }
    // 0.65.0 (audit F19): a save of this session that could not put all its files in place is finished first
    if (!finishInterruptedSave(error)) {
        m_lastSaveFailed = true;
        return false;
    }
    // 0.81.0 (S-12): a save with nothing of the writer's to write (new counts only) is told differently when it fails
    const bool writersChanges = hasUnsavedChanges();
    // 0.65.0 (audit F19): every file of this save lands together (see core/SaveBatch.h); a file that cannot be
    // written stops the whole save, and everything stays unsaved in memory for the next try
    bool ok = true;
    auto batch = std::make_unique<savebatch::Batch>(m_folder, journalFile());
    if (background)
        batch->setInMemory(true);
    {
        savebatch::Scope scope(batch.get());
        if (m_docs && !m_docs->saveDirty(error))
            ok = false;
        laps.lap("texts");
        if (ok && m_objects && m_objects->isDirty() && !m_objects->save(error))
            ok = false;
        // the project file: every change of the binder at once; new counts alone (while typing)
        // with the next full save or a minute after the last write at the latest (0.60.5)
        constexpr qint64 kCountsWait = 60000;
        const qint64 since = m_lastIndexWrite.isValid() ? m_lastIndexWrite.elapsed() : kCountsWait;
        // (0.81.0: and after a save that failed, so that an autosave that leaves the counts out does not count as the
        // save that worked again)
        const bool countsDue = m_countsDirty && (!quick || (!m_indexStaged && (since >= kCountsWait || m_lastSaveFailed)));
        if (ok && (m_indexDirty || countsDue || !QFileInfo::exists(m_indexFile))) {
            const bool binderChanged = m_indexDirty || !QFileInfo::exists(m_indexFile);
            if (!saveIndex(error))
                ok = false;
            // the list of documents with their titles and files (0.65.0): only when it changed
            if (ok && binderChanged && scrivenerPath.isEmpty() && !m_follower) { // (0.99.0: the host computes the list)
                const QByteArray list = titleListText().toUtf8();
                QByteArray cur;
                if (!(vault::readFile(titleListFile(), &cur) && cur == list)) {
                    QString why;
                    if (!savebatch::put(titleListFile(), list, &why, tr("list of documents")) && error)
                        *error = why; // not a reason to stop the save: the program never reads it
                }
            }
        } else if (ok && m_countsDirty && !m_indexStaged) {
            QTimer::singleShot(int(kCountsWait - since) + 100, this, [this] {
                if (m_countsDirty && m_lastIndexWrite.isValid() && m_lastIndexWrite.elapsed() >= kCountsWait)
                    scheduleSave();
            });
        }
        // 0.99.0 (Live Sync): the authority's own files of this commit (its state and log) go into the same batch
        if (ok && extraBatchFiles && !extraBatchFiles(*batch, error))
            ok = false;
    }
    if (!ok) {
        batch->drop();
    } else if (background && batch->canWriteElsewhere() && batch->size() > 0) {
        // the writing leaves the window's thread (design decision 10): the rest follows in finishWrite()
        laps.lap("bytes");
        auto job = std::make_unique<WriteJob>();
        job->laps = laps;
        job->writersChanges = writersChanges;
        job->serial = m_changeSerial;
        savebatch::Batch *b = batch.get();
        job->batch = std::move(batch);
        job->thread = QThread::create([b] {
            failure::clear();
            b->writeFiles();
        });
        job->thread->setObjectName(QStringLiteral("qb-save-writer"));
        connect(job->thread, &QThread::finished, this, [this] { finishWrite(); });
        m_write = std::move(job);
        m_saveAgain = false;
        savebatch::addWriter(this, m_folder, [this] { waitForWrite(); });
        m_write->thread->start();
        return true;
    } else if (!batch->commit(error)) {
        ok = false;
    }
    return afterCommit(ok, quick, writersChanges, laps, error);
}

bool Project::afterCommit(bool ok, bool quick, bool writersChanges, timing::Laps &laps, QString *error, bool deferScriv)
{
    for (const QString &kept : savebatch::takeKeptAside())
        emit conflictKept(QString(), tr("temporary file of an earlier save"), kept, false);
    if (m_uiDirty)
        writeUiState();
    laps.lap("project file");
    // a project in Scrivener format: the .scriv gets what changed (the autosave: quickly)
    if (ok && !scrivenerPath.isEmpty()) {
        if (deferScriv && quick) {
            // F1 (item 155): decided and made into bytes here; its files are written by a thread of their own, and
            // finishScrivWrite() ends the save ("Saved" or the failure)
            std::shared_ptr<scrivener::SyncPlan> plan;
            if (!scrivener::planSync(this, error, &plan)) {
                ok = false;
            } else if (plan) {
                laps.lap("scrivener decided");
                auto job = std::make_unique<ScrivWriteJob>();
                job->plan = plan;
                job->laps = laps;
                job->writersChanges = writersChanges;
                scrivener::SyncPlan *pl = plan.get();
                job->thread = QThread::create([pl] {
                    failure::clear();
                    scrivener::runPlan(*pl);
                });
                job->thread->setObjectName(QStringLiteral("qb-scriv-writer"));
                connect(job->thread, &QThread::finished, this, [this] { finishScrivWrite(); });
                m_scrivWrite = std::move(job);
                savebatch::addWriter(&m_scrivWrite, scrivenerPath, [this] { waitForWrite(); });
                m_scrivWrite->thread->start();
                return true;
            }
        } else if (!scrivener::sync(this, error, quick)) {
            ok = false;
        }
    }
    laps.lap("scrivener");
    laps.print(quick ? "autosave" : "save");
    m_failedWithoutChanges = !ok && !writersChanges;
    m_lastSaveFailed = !ok;
    if (ok)
        emit saved();
    return ok;
}

void Project::setBackgroundWrites(bool on)
{
    if (!on)
        waitForWrite();
    m_backgroundWrites = on;
}

void Project::waitForWrite()
{
    if (m_write)
        finishWrite();
    if (m_scrivWrite)
        finishScrivWrite();
}

void Project::finishScrivWrite()
{
    if (!m_scrivWrite)
        return;
    std::unique_ptr<ScrivWriteJob> job = std::move(m_scrivWrite);
    savebatch::removeWriter(&m_scrivWrite);
    job->thread->wait();
    job->thread->deleteLater();
    job->laps.lap("scrivener written");
    job->laps.print("autosave");
    const bool ok = job->plan->ok;
    if (!ok)
        binderChangedSinceSync = true;   // (the .scrivx too, at the next save)
    m_failedWithoutChanges = !ok && !job->writersChanges;
    m_lastSaveFailed = !ok;
    if (ok)
        emit saved();
    else
        emit saveFailed(job->plan->error);
    if (m_saveAgain) {
        m_saveAgain = false;
        QTimer::singleShot(0, this, [this] {
            if (hasUnsavedChanges())
                autosaveFromTimer();
        });
    }
}

void Project::autosaveFromTimer()
{
    if (m_timedSave) {
        m_saveTimer.stop();
        m_gapTimer.stop();
        m_timedSave();
        return;
    }
    if (writing()) {
        // a save came due while the last one still writes: it follows that one with the newest state
        m_saveAgain = true;
        m_saveTimer.stop();
        m_gapTimer.stop();
        return;
    }
    // not for a shared project (its files are the service's) or one whose journal would be encrypted (the writer thread writes
    // it plain). F1 (item 155): a project in Scrivener format too; its .scriv follows when the working copy's write is done
    // (finishWrite, afterCommit), in the window's thread
    const bool background = m_backgroundWrites && !m_follower && m_remoteApply == 0 && !m_leaving
                            && !collab::gate().active() && !vault::seals(journalFile());
    QString err;
    if (!saveImpl(&err, true, background))
        emit saveFailed(err);
}

void Project::finishWrite()
{
    if (!m_write)
        return;
    std::unique_ptr<WriteJob> job = std::move(m_write);
    savebatch::removeWriter(this);
    job->thread->wait();
    job->thread->deleteLater();
    job->laps.lap("written");
    // what was written counts as saved only when nothing changed while it was written (else its marks stay, and the next
    // save writes the newest state; what it finds on the disk unchanged it marks as saved without writing it again)
    const bool counts = job->serial == m_changeSerial;
    QString err;
    const bool ok = afterCommit(job->batch->finishCommit(&err, counts), true, job->writersChanges, job->laps, &err, true);
    job.reset();
    if (!ok) {
        emit saveFailed(err);
        return;
    }
    if (m_saveAgain) {
        m_saveAgain = false;
        QTimer::singleShot(0, this, [this] {
            if (hasUnsavedChanges())
                autosaveFromTimer();
        });
    }
}

QString Project::displayFile() const
{
    return scrivenerPath.isEmpty() ? m_indexFile : scrivener::scrivxIn(scrivenerPath);
}

QString Project::displayFolder() const { return scrivenerPath.isEmpty() ? m_folder : scrivenerPath; }

// ---------------------------------------------------------------- XML

static QString colorStr(const QColor &c) { return c.isValid() ? c.name() : QString(); }

static void writeBookmarks(QDomDocument &dom, QDomElement &parent, const QList<Bookmark> &list, const QString &tag)
{
    if (list.isEmpty())
        return;
    QDomElement e = dom.createElement(tag);
    for (const Bookmark &b : list) {
        QDomElement be = dom.createElement(QStringLiteral("B"));
        be.setAttribute(QStringLiteral("title"), b.title);
        be.setAttribute(QStringLiteral("target"), b.target);
        e.appendChild(be);
    }
    parent.appendChild(e);
}

static QList<Bookmark> readBookmarks(const QDomElement &e)
{
    QList<Bookmark> list;
    for (QDomElement b = e.firstChildElement(QStringLiteral("B")); !b.isNull(); b = b.nextSiblingElement(QStringLiteral("B")))
        list.append({b.attribute(QStringLiteral("title")), b.attribute(QStringLiteral("target"))});
    return list;
}

static void writeQuery(QDomElement &e, const SearchQuery &q)
{
    e.setAttribute(QStringLiteral("text"), q.text);
    QString flags;
    auto f = [&](bool v, QChar c) { if (v) flags += c; };
    f(q.inTitle, QLatin1Char('t'));
    f(q.inText, QLatin1Char('x'));
    f(q.inSynopsis, QLatin1Char('s'));
    f(q.inNotes, QLatin1Char('n'));
    f(q.inKeywords, QLatin1Char('k'));
    f(q.inLabel, QLatin1Char('l'));
    f(q.inStatus, QLatin1Char('u'));
    f(q.inCustom, QLatin1Char('c'));
    f(q.wholeWord, QLatin1Char('w'));
    f(q.caseSensitive, QLatin1Char('C'));
    f(q.exactPhrase, QLatin1Char('p'));
    f(q.includeTrash, QLatin1Char('T'));
    f(q.anyWord, QLatin1Char('a'));
    f(q.regex, QLatin1Char('r'));
    f(q.draftOnly, QLatin1Char('D'));
    f(q.compile == 1, QLatin1Char('I'));
    f(q.compile == 2, QLatin1Char('E'));
    f(q.invert, QLatin1Char('V'));
    e.setAttribute(QStringLiteral("flags"), flags);
    if (!q.scopeIds.isEmpty())
        e.setAttribute(QStringLiteral("scope"), q.scopeIds.join(QLatin1Char(' ')));
}

static SearchQuery readQuery(const QDomElement &e)
{
    SearchQuery q;
    q.text = e.attribute(QStringLiteral("text"));
    const QString flags = e.attribute(QStringLiteral("flags"), QStringLiteral("txsnkc"));
    q.inTitle = flags.contains(QLatin1Char('t'));
    q.inText = flags.contains(QLatin1Char('x'));
    q.inSynopsis = flags.contains(QLatin1Char('s'));
    q.inNotes = flags.contains(QLatin1Char('n'));
    q.inKeywords = flags.contains(QLatin1Char('k'));
    q.inLabel = flags.contains(QLatin1Char('l'));
    q.inStatus = flags.contains(QLatin1Char('u'));
    q.inCustom = flags.contains(QLatin1Char('c'));
    q.wholeWord = flags.contains(QLatin1Char('w'));
    q.caseSensitive = flags.contains(QLatin1Char('C'));
    q.exactPhrase = flags.contains(QLatin1Char('p'));
    q.allWords = !q.exactPhrase;
    q.includeTrash = flags.contains(QLatin1Char('T'));
    q.anyWord = flags.contains(QLatin1Char('a')) && !q.exactPhrase;
    q.regex = flags.contains(QLatin1Char('r'));
    q.draftOnly = flags.contains(QLatin1Char('D'));
    q.compile = flags.contains(QLatin1Char('I')) ? 1 : flags.contains(QLatin1Char('E')) ? 2 : 0;
    q.invert = flags.contains(QLatin1Char('V'));
    q.scopeIds = e.attribute(QStringLiteral("scope")).split(QLatin1Char(' '), Qt::SkipEmptyParts);
    return q;
}

static void writeItem(QDomDocument &dom, QDomElement &parent, const BinderItem *it)
{
    QDomElement e = dom.createElement(QStringLiteral("Item"));
    e.setAttribute(QStringLiteral("id"), it->id);
    e.setAttribute(QStringLiteral("type"), itemTypeToString(it->type));
    e.setAttribute(QStringLiteral("created"), it->created.toString(Qt::ISODate));
    e.setAttribute(QStringLiteral("modified"), it->modified.toString(Qt::ISODate));
    if (it->label >= 0)
        e.setAttribute(QStringLiteral("label"), it->label);
    if (it->status >= 0)
        e.setAttribute(QStringLiteral("status"), it->status);
    if (!it->includeInCompile)
        e.setAttribute(QStringLiteral("compile"), 0);
    if (!it->sectionType.isEmpty())
        e.setAttribute(QStringLiteral("section"), it->sectionType);
    if (!it->icon.isEmpty())
        e.setAttribute(QStringLiteral("icon"), it->icon);
    if (!it->fileExt.isEmpty())
        e.setAttribute(QStringLiteral("ext"), it->fileExt);
    if (!it->originalFileName.isEmpty())
        e.setAttribute(QStringLiteral("original"), it->originalFileName);
    if (!it->sourceUrl.isEmpty())
        e.setAttribute(QStringLiteral("url"), it->sourceUrl); // 0.81.3
    if (!it->synopsisImage.isEmpty())
        e.setAttribute(QStringLiteral("synopsisImage"), it->synopsisImage);
    if (it->target != 0) {
        e.setAttribute(QStringLiteral("target"), it->target);
        if (it->targetChars)
            e.setAttribute(QStringLiteral("targetChars"), 1);
    }
    if (!it->defaultTemplate.isEmpty())
        e.setAttribute(QStringLiteral("template"), it->defaultTemplate);
    if (it->scriptMode)
        e.setAttribute(QStringLiteral("script"), 1);
    if (it->autoTitle)
        e.setAttribute(QStringLiteral("autoTitle"), 1);
    if (!it->corkboardPos.isEmpty())
        e.setAttribute(QStringLiteral("cork"), it->corkboardPos);
    if (!it->corkArrangement.isEmpty())
        e.setAttribute(QStringLiteral("corkArrangement"), it->corkArrangement);
    e.setAttribute(QStringLiteral("words"), it->wordCount);
    e.setAttribute(QStringLiteral("chars"), it->charCount);

    QDomElement title = dom.createElement(QStringLiteral("Title"));
    title.appendChild(dom.createTextNode(it->title));
    e.appendChild(title);
    if (!it->synopsis.isEmpty()) {
        QDomElement syn = dom.createElement(QStringLiteral("Synopsis"));
        syn.appendChild(dom.createTextNode(it->synopsis));
        e.appendChild(syn);
    }
    if (!it->keywords.isEmpty()) {
        QDomElement kw = dom.createElement(QStringLiteral("Keywords"));
        for (const QString &k : it->keywords) {
            QDomElement ke = dom.createElement(QStringLiteral("K"));
            ke.appendChild(dom.createTextNode(k));
            kw.appendChild(ke);
        }
        e.appendChild(kw);
    }
    if (!it->custom.isEmpty()) {
        QDomElement cm = dom.createElement(QStringLiteral("Custom"));
        for (auto i = it->custom.cbegin(); i != it->custom.cend(); ++i) {
            QDomElement fe = dom.createElement(QStringLiteral("F"));
            fe.setAttribute(QStringLiteral("id"), i.key());
            fe.appendChild(dom.createTextNode(i.value()));
            cm.appendChild(fe);
        }
        e.appendChild(cm);
    }
    writeBookmarks(dom, e, it->bookmarks, QStringLiteral("Bookmarks"));
    if (!it->children.isEmpty()) {
        QDomElement ch = dom.createElement(QStringLiteral("Children"));
        for (const BinderItem *c : it->children)
            writeItem(dom, ch, c);
        e.appendChild(ch);
    }
    parent.appendChild(e);
}

// 0.70.0 (audit A F-08): a binder deeper than this is flattened when it is read (its deeper items become siblings
// at this depth); deeper than kRefusedDepth the file is refused. No writer nests so deep; a damaged or hostile
// file ended the program at its first save (the walks of the binder call themselves once per level).
constexpr int kMaxBinderDepth = 200;
constexpr int kRefusedDepth = 5000;

static BinderItem *readOneItem(const QDomElement &e, BinderItem *parent);

// Reads an item and everything inside it without calling itself (any depth of the file).
static BinderItem *readItem(const QDomElement &top, BinderItem *topParent, int *flattened = nullptr)
{
    struct Work {
        QDomElement e;
        BinderItem *parent;
        int depth;
    };
    BinderItem *first = nullptr;
    QList<Work> stack{{top, topParent, 1}};
    while (!stack.isEmpty()) {
        const Work w = stack.takeLast();
        BinderItem *it = readOneItem(w.e, w.parent);
        if (!first)
            first = it;
        else
            w.parent->children.append(it);
        QList<QDomElement> kids;
        const QDomElement ch = w.e.firstChildElement(QStringLiteral("Children"));
        for (QDomElement c = ch.firstChildElement(QStringLiteral("Item")); !c.isNull(); c = c.nextSiblingElement(QStringLiteral("Item")))
            kids << c;
        const bool tooDeep = w.depth >= kMaxBinderDepth;
        if (tooDeep && flattened)
            *flattened += int(kids.size());
        for (int i = int(kids.size()) - 1; i >= 0; --i)
            stack.append({kids.at(i), tooDeep ? w.parent : it, tooDeep ? w.depth : w.depth + 1});
    }
    return first;
}

static BinderItem *readOneItem(const QDomElement &e, BinderItem *parent)
{
    auto *it = new BinderItem;
    it->parent = parent;
    it->id = e.attribute(QStringLiteral("id"));
    // 0.64.1 (audit S-1): an id becomes a folder name (content/<id>, snapshots/<id>); one that could
    // point out of the project ("../x") is replaced
    if (it->id.isEmpty() || !pathsafety::isSafeId(it->id))
        it->id = newId();
    it->type = itemTypeFromString(e.attribute(QStringLiteral("type")));
    it->created = QDateTime::fromString(e.attribute(QStringLiteral("created")), Qt::ISODate);
    it->modified = QDateTime::fromString(e.attribute(QStringLiteral("modified")), Qt::ISODate);
    if (!it->created.isValid())
        it->created = QDateTime::currentDateTime();
    if (!it->modified.isValid())
        it->modified = it->created;
    it->label = e.attribute(QStringLiteral("label"), QStringLiteral("-1")).toInt();
    it->status = e.attribute(QStringLiteral("status"), QStringLiteral("-1")).toInt();
    it->includeInCompile = e.attribute(QStringLiteral("compile"), QStringLiteral("1")) != QLatin1String("0");
    it->sectionType = e.attribute(QStringLiteral("section"));
    it->icon = e.attribute(QStringLiteral("icon"));
    it->fileExt = e.attribute(QStringLiteral("ext"));
    it->originalFileName = e.attribute(QStringLiteral("original"));
    it->sourceUrl = e.attribute(QStringLiteral("url"));
    it->synopsisImage = e.attribute(QStringLiteral("synopsisImage"));
    it->target = e.attribute(QStringLiteral("target"), QStringLiteral("0")).toInt();
    it->targetChars = e.attribute(QStringLiteral("targetChars")) == QLatin1String("1");
    it->defaultTemplate = e.attribute(QStringLiteral("template"));
    it->scriptMode = e.attribute(QStringLiteral("script")) == QLatin1String("1");
    it->autoTitle = e.attribute(QStringLiteral("autoTitle")) == QLatin1String("1");
    it->corkboardPos = e.attribute(QStringLiteral("cork"));
    it->corkArrangement = e.attribute(QStringLiteral("corkArrangement"));
    if (it->corkArrangement != QLatin1String("freeform") && it->corkArrangement != QLatin1String("grid"))
        it->corkArrangement.clear();
    // 0.70.0 (audit B L-1): counts from the file within sane bounds
    it->wordCount = qBound(0, e.attribute(QStringLiteral("words"), QStringLiteral("0")).toInt(), 100000000);
    it->charCount = qBound(0, e.attribute(QStringLiteral("chars"), QStringLiteral("0")).toInt(), 1000000000);
    it->title = e.firstChildElement(QStringLiteral("Title")).text();
    it->synopsis = e.firstChildElement(QStringLiteral("Synopsis")).text();
    const QDomElement kw = e.firstChildElement(QStringLiteral("Keywords"));
    for (QDomElement k = kw.firstChildElement(QStringLiteral("K")); !k.isNull(); k = k.nextSiblingElement(QStringLiteral("K")))
        it->keywords << k.text();
    const QDomElement cm = e.firstChildElement(QStringLiteral("Custom"));
    for (QDomElement f = cm.firstChildElement(QStringLiteral("F")); !f.isNull(); f = f.nextSiblingElement(QStringLiteral("F")))
        it->custom.insert(f.attribute(QStringLiteral("id")), f.text());
    it->bookmarks = readBookmarks(e.firstChildElement(QStringLiteral("Bookmarks")));
    return it;
}

QByteArray Project::indexBytes()
{
    QDomDocument dom;
    dom.appendChild(dom.createProcessingInstruction(QStringLiteral("xml"),
                                                    QStringLiteral("version=\"1.0\" encoding=\"UTF-8\"")));
    QDomElement rootEl = dom.createElement(QStringLiteral("QuillbinderProject"));
    rootEl.setAttribute(QStringLiteral("version"), 1);
    rootEl.setAttribute(QStringLiteral("app"), QStringLiteral(QB_APP_NAME " " QB_APP_VERSION));
    rootEl.setAttribute(QStringLiteral("title"), m_title);
    {
        // scripts need version 0.10: older versions take the elements away when they save a script
        bool scripts = formatting.script != nullptr;
        for (auto it = m_items.constBegin(); it != m_items.constEnd() && !scripts; ++it)
            scripts = it.value() && it.value()->scriptMode;
        QString needs = scripts ? QStringLiteral("0.10.0") : QString();
        if (!pronunciations.isEmpty() && compareVersionText(QStringLiteral("0.100.0"), needs) > 0)
            needs = QStringLiteral("0.100.0");   // the pronunciation list: older versions take the section away
        if (!needsVersion.isEmpty() && compareVersionText(needsVersion, needs) > 0)
            needs = needsVersion; // set by a newer version for something this one does not know
        if (!needs.isEmpty())
            rootEl.setAttribute(QStringLiteral("needs"), needs);
    }
    rootEl.setAttribute(QStringLiteral("storage"),
                        storage == StorageFormat::Rtf ? QStringLiteral("rtf") : QStringLiteral("markdown"));
    if (!scrivenerPath.isEmpty())
        rootEl.setAttribute(QStringLiteral("scrivener"), scrivenerPath);
    dom.appendChild(rootEl);

    QDomElement binder = dom.createElement(QStringLiteral("Binder"));
    for (const BinderItem *c : m_root->children)
        writeItem(dom, binder, c);
    rootEl.appendChild(binder);

    QDomElement lab = dom.createElement(QStringLiteral("Labels"));
    lab.setAttribute(QStringLiteral("title"), labelTitle);
    for (const Label &l : labels) {
        QDomElement le = dom.createElement(QStringLiteral("Label"));
        le.setAttribute(QStringLiteral("id"), l.id);
        le.setAttribute(QStringLiteral("color"), colorStr(l.color));
        le.appendChild(dom.createTextNode(l.name));
        lab.appendChild(le);
    }
    rootEl.appendChild(lab);

    QDomElement st = dom.createElement(QStringLiteral("Statuses"));
    st.setAttribute(QStringLiteral("title"), statusTitle);
    for (const Status &s : statuses) {
        QDomElement se = dom.createElement(QStringLiteral("Status"));
        se.setAttribute(QStringLiteral("id"), s.id);
        se.appendChild(dom.createTextNode(s.name));
        st.appendChild(se);
    }
    rootEl.appendChild(st);

    QDomElement kws = dom.createElement(QStringLiteral("Keywords"));
    for (const Keyword &k : keywords) {
        QDomElement ke = dom.createElement(QStringLiteral("Keyword"));
        ke.setAttribute(QStringLiteral("id"), k.id);
        ke.setAttribute(QStringLiteral("color"), colorStr(k.color));
        if (!k.parentId.isEmpty())
            ke.setAttribute(QStringLiteral("parent"), k.parentId);
        ke.appendChild(dom.createTextNode(k.name));
        kws.appendChild(ke);
    }
    rootEl.appendChild(kws);

    QDomElement cfs = dom.createElement(QStringLiteral("CustomFields"));
    for (const CustomField &f : customFields) {
        QDomElement fe = dom.createElement(QStringLiteral("Field"));
        fe.setAttribute(QStringLiteral("id"), f.id);
        fe.setAttribute(QStringLiteral("title"), f.title);
        const char *t = "text";
        switch (f.type) {
        case CustomFieldType::Checkbox: t = "checkbox"; break;
        case CustomFieldType::List: t = "list"; break;
        case CustomFieldType::Date: t = "date"; break;
        default: break;
        }
        fe.setAttribute(QStringLiteral("type"), QString::fromLatin1(t));
        fe.setAttribute(QStringLiteral("default"), f.defaultValue);
        if (!f.wrap)
            fe.setAttribute(QStringLiteral("wrap"), QStringLiteral("0")); // 0.81.2 (it was not kept before)
        for (const QString &o : f.options) {
            QDomElement oe = dom.createElement(QStringLiteral("Option"));
            oe.appendChild(dom.createTextNode(o));
            fe.appendChild(oe);
        }
        cfs.appendChild(fe);
    }
    rootEl.appendChild(cfs);

    QDomElement sts = dom.createElement(QStringLiteral("SectionTypes"));
    for (const SectionType &s : sectionTypes) {
        QDomElement se = dom.createElement(QStringLiteral("Type"));
        se.setAttribute(QStringLiteral("id"), s.id);
        se.appendChild(dom.createTextNode(s.name));
        sts.appendChild(se);
    }
    auto writeList = [&](const QString &tag, const QStringList &l) {
        QDomElement e = dom.createElement(tag);
        for (const QString &id : l) {
            QDomElement le = dom.createElement(QStringLiteral("Level"));
            le.appendChild(dom.createTextNode(id));
            e.appendChild(le);
        }
        sts.appendChild(e);
    };
    writeList(QStringLiteral("Folders"), structureDefaults.folders);
    writeList(QStringLiteral("FileGroups"), structureDefaults.fileGroups);
    writeList(QStringLiteral("Files"), structureDefaults.files);
    rootEl.appendChild(sts);

    QDomElement fm = dom.createElement(QStringLiteral("Formatting"));
    fm.setAttribute(QStringLiteral("font"), formatting.fontFamily);
    fm.setAttribute(QStringLiteral("size"), formatting.fontSize);
    fm.setAttribute(QStringLiteral("lineSpacing"), formatting.lineSpacing);
    fm.setAttribute(QStringLiteral("indent"), formatting.firstLineIndent);
    fm.setAttribute(QStringLiteral("spacing"), formatting.paragraphSpacing);
    // "justify" for versions before 0.40.3, which know only justified or not
    fm.setAttribute(QStringLiteral("justify"), formatting.align == Qt::AlignJustify ? 1 : 0);
    fm.setAttribute(QStringLiteral("align"), alignmentName(formatting.align));
    rootEl.appendChild(fm);
    // the chosen style list (0.40.3; older versions ignore the element)
    if (!styleListOrder.isEmpty() || !styleListHidden.isEmpty()) {
        QDomElement sl = dom.createElement(QStringLiteral("StyleList"));
        for (const QString &n : styleListOrder) {
            QDomElement en = dom.createElement(QStringLiteral("Entry"));
            en.setAttribute(QStringLiteral("name"), n);
            if (styleListHidden.contains(n))
                en.setAttribute(QStringLiteral("hidden"), 1);
            sl.appendChild(en);
        }
        for (const QString &n : styleListHidden)
            if (!styleListOrder.contains(n)) {
                QDomElement en = dom.createElement(QStringLiteral("Entry"));
                en.setAttribute(QStringLiteral("name"), n);
                en.setAttribute(QStringLiteral("hidden"), 1);
                en.setAttribute(QStringLiteral("unordered"), 1);
                sl.appendChild(en);
            }
        rootEl.appendChild(sl);
    }
    // styles are stored once the project has some of its own
    if (formatting.styles)
        rootEl.appendChild(styles::toXml(dom, *formatting.styles));
    // the script format once the project has one of its own (older versions ignore it)
    if (formatting.script) {
        QDomElement sf = dom.createElement(QStringLiteral("ScriptFormat"));
        sf.appendChild(dom.createTextNode(
            QString::fromUtf8(QJsonDocument(script::toJson(formatting.script->format)).toJson(QJsonDocument::Compact))));
        rootEl.appendChild(sf);
    }

    QDomElement tg = dom.createElement(QStringLiteral("Targets"));
    tg.setAttribute(QStringLiteral("draft"), targets.draftTarget);
    tg.setAttribute(QStringLiteral("draftChars"), targets.draftChars ? 1 : 0);
    tg.setAttribute(QStringLiteral("deadline"), targets.deadline.toString(Qt::ISODate));
    tg.setAttribute(QStringLiteral("session"), targets.sessionTarget);
    tg.setAttribute(QStringLiteral("sessionChars"), targets.sessionChars ? 1 : 0);
    tg.setAttribute(QStringLiteral("sessionReset"), targets.sessionReset);
    tg.setAttribute(QStringLiteral("countAnywhere"), targets.countAnywhere ? 1 : 0);
    tg.setAttribute(QStringLiteral("autoFromDeadline"), targets.autoFromDeadline ? 1 : 0);
    tg.setAttribute(QStringLiteral("writingDays"), targets.writingDays);
    tg.setAttribute(QStringLiteral("sessionStart"), targets.sessionStart.toString(Qt::ISODate));
    tg.setAttribute(QStringLiteral("sessionStartDraft"), targets.sessionStartDraft);
    tg.setAttribute(QStringLiteral("sessionStartTotal"), targets.sessionStartTotal);
    tg.setAttribute(QStringLiteral("sessionStartDraftChars"), targets.sessionStartDraftChars);
    tg.setAttribute(QStringLiteral("sessionStartTotalChars"), targets.sessionStartTotalChars);
    rootEl.appendChild(tg);

    writeBookmarks(dom, rootEl, projectBookmarks, QStringLiteral("ProjectBookmarks"));

    if (!pronunciations.isEmpty()) {   // 0.100.0: only when there are entries, so that other projects stay as they were
        QDomElement pr = dom.createElement(QStringLiteral("Pronunciations"));
        for (const pronunciation::Entry &e : pronunciations) {
            QDomElement pe = dom.createElement(QStringLiteral("Pronunciation"));
            pe.setAttribute(QStringLiteral("word"), e.word);
            pe.setAttribute(QStringLiteral("spoken"), e.spoken);
            pr.appendChild(pe);
        }
        rootEl.appendChild(pr);
    }

    QDomElement cols = dom.createElement(QStringLiteral("Collections"));
    for (const Collection &c : collections) {
        QDomElement ce = dom.createElement(QStringLiteral("Collection"));
        ce.setAttribute(QStringLiteral("id"), c.id);
        ce.setAttribute(QStringLiteral("name"), c.name);
        ce.setAttribute(QStringLiteral("color"), colorStr(c.color));
        ce.setAttribute(QStringLiteral("search"), c.isSearch ? 1 : 0);
        if (c.isSearch) {
            QDomElement q = dom.createElement(QStringLiteral("Query"));
            writeQuery(q, c.query);
            ce.appendChild(q);
        }
        for (const QString &id : c.items) {
            QDomElement de = dom.createElement(QStringLiteral("Doc"));
            de.appendChild(dom.createTextNode(id));
            ce.appendChild(de);
        }
        cols.appendChild(ce);
    }
    rootEl.appendChild(cols);

    QDomElement sp = dom.createElement(QStringLiteral("SpecialFolders"));
    sp.setAttribute(QStringLiteral("templates"), templatesFolderId);
    sp.setAttribute(QStringLiteral("notes"), notesFolderId);
    sp.setAttribute(QStringLiteral("compositionBackground"), compositionBackground);
    rootEl.appendChild(sp);

    QDomElement cp = dom.createElement(QStringLiteral("Compile"));
    cp.setAttribute(QStringLiteral("format"), compile.formatName);
    cp.setAttribute(QStringLiteral("exporter"), compile.exporterId);
    cp.setAttribute(QStringLiteral("group"), compile.compileGroupId);
    cp.setAttribute(QStringLiteral("complete"), compile.treatAsComplete ? 1 : 0);
    cp.setAttribute(QStringLiteral("groupText"), compile.includeGroupText ? 1 : 0);
    cp.setAttribute(QStringLiteral("front"), compile.frontMatterId);
    cp.setAttribute(QStringLiteral("back"), compile.backMatterId);
    cp.setAttribute(QStringLiteral("outputDir"), compile.lastOutputDir);
    cp.setAttribute(QStringLiteral("titleOverride"), compile.titleOverride);
    cp.setAttribute(QStringLiteral("authorOverride"), compile.authorOverride);
    {
        const QList<QPair<const char *, const QString *>> meta = {
            {"subtitle", &compile.subtitle},       {"subject", &compile.subject}, {"keywords", &compile.keywords},
            {"publisher", &compile.publisher},     {"description", &compile.description},
            {"language", &compile.language},       {"date", &compile.date},       {"cover", &compile.coverId},
            {"identifier", &compile.identifier}};
        for (const auto &m : meta)
            if (!m.second->isEmpty())
                cp.setAttribute(QLatin1String(m.first), *m.second);
    }
    for (auto i = compile.layoutAssignments.cbegin(); i != compile.layoutAssignments.cend(); ++i) {
        QDomElement a = dom.createElement(QStringLiteral("Assign"));
        a.setAttribute(QStringLiteral("key"), i.key());
        a.setAttribute(QStringLiteral("layout"), i.value());
        cp.appendChild(a);
    }
    for (auto i = compile.includeOverrides.cbegin(); i != compile.includeOverrides.cend(); ++i) {
        QDomElement a = dom.createElement(QStringLiteral("Include"));
        a.setAttribute(QStringLiteral("id"), i.key());
        a.setAttribute(QStringLiteral("value"), i.value() ? 1 : 0);
        cp.appendChild(a);
    }
    // 0.21: written only when used, so a project looks as before to older versions (which skip them)
    if (!compile.fontOverride.isEmpty())
        cp.setAttribute(QStringLiteral("fontOverride"), compile.fontOverride);
    if (compile.paper != CompilePaper::Format) { // 0.112.0; an older version compiles on the paper of the format, as before
        cp.setAttribute(QStringLiteral("paper"), ProjectPapers::compileKey(compile.paper));
        cp.setAttribute(QStringLiteral("sheet"), compile.sheet.paper);
        cp.setAttribute(QStringLiteral("sheetWidth"), compile.sheet.width);
        cp.setAttribute(QStringLiteral("sheetHeight"), compile.sheet.height);
        if (compile.sheet.landscape)
            cp.setAttribute(QStringLiteral("sheetLandscape"), 1);
    }
    if (compile.objectSheets)
        cp.setAttribute(QStringLiteral("objectSheets"), 1);
    if (!compile.objectCategories.isEmpty())
        cp.setAttribute(QStringLiteral("objectCategories"), compile.objectCategories.join(QLatin1Char(',')));
    for (const CompileReplacement &r : compile.replacements) {
        QDomElement a = dom.createElement(QStringLiteral("Replace"));
        a.setAttribute(QStringLiteral("find"), r.find);
        a.setAttribute(QStringLiteral("with"), r.replace);
        a.setAttribute(QStringLiteral("regex"), r.regex ? 1 : 0);
        a.setAttribute(QStringLiteral("case"), r.matchCase ? 1 : 0);
        a.setAttribute(QStringLiteral("whole"), r.wholeWords ? 1 : 0);
        a.setAttribute(QStringLiteral("on"), r.enabled ? 1 : 0);
        cp.appendChild(a);
    }
    rootEl.appendChild(cp);

    QDomElement hist = dom.createElement(QStringLiteral("History"));
    for (const WritingDay &d : history) {
        QDomElement de = dom.createElement(QStringLiteral("Day"));
        de.setAttribute(QStringLiteral("date"), d.date.toString(Qt::ISODate));
        de.setAttribute(QStringLiteral("draft"), d.draftWords);
        de.setAttribute(QStringLiteral("other"), d.otherWords);
        de.setAttribute(QStringLiteral("draftChars"), d.draftChars);
        de.setAttribute(QStringLiteral("otherChars"), d.otherChars);
        hist.appendChild(de);
    }
    rootEl.appendChild(hist);

    // characters XML does not allow (pasted control characters) would make the file unreadable
    return text::xmlSafeBytes(dom.toByteArray(1));
}

bool Project::saveIndex(QString *error)
{
    resolveIndexSha();
    // 0.64: the project file was written by someone else since it was read here (another computer
    // through a sync program): that version is kept before this one replaces it
    bool indexElsewhere = syncsafe::changedSince(m_indexMark, m_indexFile) && QFileInfo::exists(m_indexFile);
    // what the file holds now (0.65.0, audit F14; 0.92.0)
    QByteArray shaOnDisk;
    if (m_indexMark.known && QFileInfo::exists(m_indexFile)) {
        // (0.99.0: of the text: an encrypted file is decrypted; one that cannot be decrypted counts as another version)
        QByteArray cur;
        QString why;
        crypto::Error kind = crypto::Error::None;
        if (vault::readFile(m_indexFile, &cur, &why, &kind))
            shaOnDisk = QCryptographicHash::hash(cur, QCryptographicHash::Sha256);
        else if (kind != crypto::Error::Io && kind != crypto::Error::Locked && kind != crypto::Error::NoSecretKey)
            shaOnDisk = QByteArray("undecryptable"); // (0.99.0, audit AU-01: a locked or missing key is no comparison)
    }
    // 0.99.0 (Live Sync): a follower's file on disk is the replica's, which only the service writes; what the window knows
    // is what it read or last handed over (captured), so nothing counts as "changed elsewhere" here
    if (m_follower) {
        indexElsewhere = false;
        shaOnDisk = m_indexSha;
    }
    if (!shaOnDisk.isEmpty() && !m_indexSha.isEmpty()) {
        if (shaOnDisk != m_indexSha) {
            // 0.65.0 (audit F14): other bytes than read or written here, whatever its size and time say
            indexElsewhere = true;
        } else if (indexElsewhere) {
            // 0.92.0: the content decides, not the time. Only the file's time changed (a sync program sets it after
            // its upload): no other version, nothing kept or told; the remembered stamp is renewed
            indexElsewhere = false;
            m_indexMark = syncsafe::stampOf(m_indexFile);
        }
    }
    if (indexElsewhere) {
        const QString copy = syncsafe::keepCopy(m_indexFile, settingsDir(), tr("project file"));
        // 0.64.1: replaced only when that version was kept
        if (copy.isEmpty()) {
            if (error)
                *error = tr("The project file %1 was changed elsewhere (another computer or program), and that version could "
                            "not be kept in %2, so it was not replaced. Check that the project folder is writable and the "
                            "disk is not full.")
                             .arg(QDir::toNativeSeparators(m_indexFile), QDir::toNativeSeparators(settingsDir() + QStringLiteral("/conflicts")));
            return false;
        }
        emit conflictKept(QString(), tr("project file"), copy, false);
    }
    const QByteArray bytes = indexBytes();
    // 0.65.0 (audit F19): with the other files of the save; the marks are cleared once it is in place
    QString why;
    const QByteArray sha = QCryptographicHash::hash(bytes, QCryptographicHash::Sha256);
    // 0.92.0: the file holds exactly these bytes already: not written again (as texts since 0.64), so that a save
    // which changes nothing in the project file gives a sync program nothing to carry, and no round of
    // save, sync, changed time, save can start
    if (!indexElsewhere && !shaOnDisk.isEmpty() && shaOnDisk == sha) {
        m_indexMark = syncsafe::stampOf(m_indexFile);
        m_indexSha = sha;
        m_indexShaLazy = false;
        m_indexStaged = false;
        ++m_indexGeneration;
        // 0.93.0: when a save runs, the marks go only after the commit's checked sync (a folder whose sync failed before
        // is synced again there); at once when no save runs
        auto clear = [this] {
            m_indexDirty = false;
            m_countsDirty = false;
            m_lastIndexWrite.start();
        };
        if (savebatch::Batch *b = savebatch::current())
            b->after(clear);
        else
            clear();
        writeUiState();
        return true;
    }
    if (!savebatch::put(m_indexFile, bytes, &why, tr("project file"), QString(), [this] {
            m_indexDirty = false;
            m_countsDirty = false;
            m_lastIndexWrite.start();
        }, [this, sha, bytes] { // in place (also when the folder's sync then fails): what is on disk now
            m_indexMark = syncsafe::stampOf(m_indexFile);
            m_indexSha = sha;
            m_indexShaLazy = false;
            m_indexStaged = false; // the whole file is written from memory: the staged state is in it
            ++m_indexGeneration;
            if (m_keepIndexBytes) {
                m_patchBytes = bytes;
                m_patchSha = sha;
            }
        })) {
        if (error)
            *error = why;
        return false;
    }
    // ui state: this computer's own file (0.64)
    writeUiState();
    return true;
}

// the tag of the element that starts at `start` ends at the first '>' outside quotes
static int tagEnd(const QByteArray &b, int start)
{
    bool quote = false;
    for (int i = start; i < b.size(); ++i) {
        const char c = b.at(i);
        if (c == '"')
            quote = !quote;
        else if (c == '>' && !quote)
            return i;
    }
    return -1;
}

// the value of attribute `name` in the tag text replaced; false when the tag has no such attribute
static bool setTagAttribute(QByteArray &tag, const char *name, const QByteArray &value)
{
    const QByteArray key = QByteArrayLiteral(" ") + name + QByteArrayLiteral("=\"");
    const int at = tag.indexOf(key);
    if (at < 0)
        return false;
    const int from = at + key.size();
    const int to = tag.indexOf('"', from);
    if (to < 0)
        return false;
    tag.replace(from, to - from, value);
    return true;
}

void Project::resolveIndexSha()
{
    if (!m_indexShaLazy)
        return;
    m_indexSha = QCryptographicHash::hash(m_patchBytes, QCryptographicHash::Sha256);
    m_patchSha = m_indexSha;
    m_indexShaLazy = false;
}

bool Project::buildPatchedIndex(const QStringList &ids, QByteArray *out)
{
    if (m_leaving || m_indexDirty || m_follower || !scrivenerPath.isEmpty() || !m_indexMark.known || m_indexSha.isEmpty()
        || !QFileInfo::exists(m_indexFile) || syncsafe::changedSince(m_indexMark, m_indexFile))
        return false;
    if (!m_indexStaged && !m_indexShaLazy && m_patchSha != m_indexSha) {
        QByteArray cur;
        if (!vault::readFile(m_indexFile, &cur) || QCryptographicHash::hash(cur, QCryptographicHash::Sha256) != m_indexSha)
            return false;
        m_patchBytes = cur;
        m_patchSha = m_indexSha;
    }
    QByteArray b = m_patchBytes;
    for (const QString &id : ids) {
        const BinderItem *it = item(id);
        if (!it)
            continue;
        const QByteArray needle = QByteArrayLiteral(" id=\"") + id.toUtf8() + QByteArrayLiteral("\"");
        int pos = -1, ts = -1, te = -1;
        for (int from = 0; (pos = b.indexOf(needle, from)) >= 0; from = pos + 1) {
            ts = b.lastIndexOf('<', pos);
            if (ts >= 0 && b.mid(ts, 6) == "<Item ") {
                te = tagEnd(b, ts);
                break;
            }
        }
        if (pos < 0 || te < 0)
            return false;
        QByteArray tag = b.mid(ts, te - ts + 1);
        if (!setTagAttribute(tag, "words", QByteArray::number(it->wordCount)) || !setTagAttribute(tag, "chars", QByteArray::number(it->charCount))
            || !setTagAttribute(tag, "modified", it->modified.toString(Qt::ISODate).toUtf8()))
            return false;
        b.replace(ts, te - ts + 1, tag);
    }
    // today's line of the writing history: the whole (small) element is made as indexBytes makes it
    {
        QDomDocument dom;
        QDomElement root = dom.createElement(QStringLiteral("R"));
        dom.appendChild(root);
        QDomElement hist = dom.createElement(QStringLiteral("History"));
        for (const WritingDay &d : history) {
            QDomElement de = dom.createElement(QStringLiteral("Day"));
            de.setAttribute(QStringLiteral("date"), d.date.toString(Qt::ISODate));
            de.setAttribute(QStringLiteral("draft"), d.draftWords);
            de.setAttribute(QStringLiteral("other"), d.otherWords);
            de.setAttribute(QStringLiteral("draftChars"), d.draftChars);
            de.setAttribute(QStringLiteral("otherChars"), d.otherChars);
            hist.appendChild(de);
        }
        root.appendChild(hist);
        QByteArray mine = dom.toByteArray(1);
        const int a = mine.indexOf("<History");
        const int z = mine.lastIndexOf("</R>");
        if (a < 1 || z < a)
            return false;
        mine = mine.mid(a - 1, z - (a - 1)); // from the space before <History to the line end before </R>
        while (mine.endsWith('\n'))
            mine.chop(1);
        const int h0 = b.indexOf("\n <History");
        if (h0 < 0)
            return false;
        int h1 = tagEnd(b, h0 + 2);
        if (h1 < 0)
            return false;
        if (b.at(h1 - 1) != '/') { // not an empty element: up to its end tag
            h1 = b.indexOf("</History>", h1);
            if (h1 < 0)
                return false;
            h1 += int(sizeof("</History>")) - 2;
        }
        b.replace(h0 + 1, h1 - h0, mine);
    }
    *out = b;
    return true;
}

bool Project::patchIndexCounts(const QStringList &ids, QString *error)
{
    QByteArray b;
    if (!buildPatchedIndex(ids, &b))
        return false;
    // the one file is written the way every single file is (a temporary file, synced, then put in place: atomic by itself, so
    // no journal); its SHA-256 is only made when a full save or a check needs it (resolveIndexSha)
    m_saveTimer.stop();
    m_gapTimer.stop();
    m_dirtySince.invalidate();
    QString why;
    if (!finishInterruptedSave(&why)) {
        if (error)
            *error = why;
        m_lastSaveFailed = true;
        return false;
    }
    bool ok = safesave::writeFile(m_indexFile, b, &why);
    if (ok) {
        m_indexMark = syncsafe::stampOf(m_indexFile);
        m_patchBytes = b;
        m_indexShaLazy = true; // m_indexSha is of the bytes before; those of m_patchBytes are the file's now
        m_countsDirty = false;
        m_lastIndexWrite.start();
    } else if (error) {
        *error = tr("Cannot write %1").arg(why);
    }
    m_lastSaveFailed = !ok;
    if (ok)
        emit saved();
    return ok;
}

bool Project::stageIndexCounts(const QStringList &ids)
{
    QByteArray b;
    if (!buildPatchedIndex(ids, &b))
        return false;
    m_patchBytes = b;
    m_indexStaged = true;
    ++m_stageSerial;
    // the counts are in the staged bytes: an autosave does not write the file for them (placeIndex does, a full save too)
    m_countsDirty = true;
    m_saveTimer.stop();
    m_gapTimer.stop();
    m_dirtySince.invalidate();
    return true;
}

Project::StagedIndex Project::stagedIndex() const
{
    StagedIndex s;
    s.bytes = m_patchBytes;
    s.serial = m_stageSerial;
    s.generation = m_indexGeneration;
    return s;
}

bool Project::placeIndex(const StagedIndex &s, const QByteArray &sealed, const QByteArray &plainSha, QString *error)
{
    if (s.generation != m_indexGeneration || !m_indexStaged) // a full save wrote the whole file since: this state is older
        return false;
    // a sealed project's file is never written as plain text (a refused seal gives the bytes back unchanged)
    if (indexIsSealed() && !vault::isSealedData(sealed.left(64))) {
        if (error)
            *error = tr("The project file was not written: it is not encrypted.");
        return false;
    }
    if (m_leaving)
        return false;
    // an interrupted save waits in the journal: the file is not touched until it is finished (the state stays staged)
    if (QFileInfo::exists(journalFile())) {
        if (error)
            *error = tr("The project file was not written: a save of this project is not finished.");
        return false;
    }
    // the file was changed by someone else since it was read or written here (a sync program, a recovery that rolled a save
    // forward, a new encryption): it is not replaced. The counts stay for the next save, which goes through saveIndex and keeps
    // a copy of that other version.
    if (syncsafe::changedSince(m_indexMark, m_indexFile)) {
        m_indexStaged = false;
        m_countsDirty = true;
        return false;
    }
    QSaveFile f(m_indexFile);
    if (!f.open(QIODevice::WriteOnly) || safesave::writeRaw(f, sealed) != sealed.size() || !safesave::commit(f)) {
        if (error)
            *error = tr("Cannot write %1").arg(QDir::toNativeSeparators(m_indexFile));
        return false;
    }
    m_indexMark = syncsafe::stampOf(m_indexFile);
    m_indexSha = plainSha;
    m_indexShaLazy = false;
    m_lastIndexWrite.start();
    if (s.serial == m_stageSerial) { // nothing newer was staged meanwhile
        m_indexStaged = false;
        m_countsDirty = false;
        m_patchSha = plainSha;
    }
    return true;
}

bool Project::primeIndexCache()
{
    m_keepIndexBytes = true;
    if (m_indexSha.isEmpty() || m_patchSha == m_indexSha)
        return true;
    QByteArray cur;
    if (!vault::readFile(m_indexFile, &cur) || QCryptographicHash::hash(cur, QCryptographicHash::Sha256) != m_indexSha)
        return false;
    m_patchBytes = cur;
    m_patchSha = m_indexSha;
    return true;
}

QString Project::indexFilePath() const { return m_indexFile; }

bool Project::indexIsSealed() const { return vault::active() && vault::seals(m_indexFile); }

bool Project::loadIndex(QString *error)
{
    QFile f(m_indexFile);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = tr("Cannot open %1: %2").arg(m_indexFile, f.errorString());
        return false;
    }
    QDomDocument dom;
    QString msg;
    int line = 0, col = 0;
    m_loadedIndex = f.readAll();
    // 0.99.0: an encrypted project file is decrypted; one that cannot be is damaged (the spare copy is offered)
    {
        QString why;
        if (!vault::unseal(m_indexFile, m_loadedIndex, &why)) {
            if (error)
                *error = tr("The project file is damaged (%1).").arg(why);
            return false;
        }
    }
    m_indexMark = syncsafe::stampOf(m_indexFile);
    m_indexSha = QCryptographicHash::hash(m_loadedIndex, QCryptographicHash::Sha256);
    m_indexShaLazy = false;
    if (m_follower)
        m_follower->setIndexRead(m_loadedIndex); // (0.111.0)
    {
        // 0.70.0 (audit A F-08): nesting deeper than kRefusedDepth: refused as damaged
        int depth = 0, deepest = 0;
        QXmlStreamReader r(m_loadedIndex);
        while (!r.atEnd() && deepest <= kRefusedDepth * 2 + 4) {
            r.readNext();
            if (r.isStartElement())
                deepest = qMax(deepest, ++depth);
            else if (r.isEndElement())
                --depth;
        }
        if (deepest > kRefusedDepth * 2 + 4) { // an item is two elements deep per level (Item, Children)
            if (error)
                *error = tr("The project file is damaged: its binder is nested more than %1 levels deep.").arg(kRefusedDepth);
            return false;
        }
    }
    if (!dom.setContent(m_loadedIndex, &msg, &line, &col)) {
        // characters XML does not allow (written by versions before 0.20): removed, then read again
        int removed = 0;
        const QByteArray clean = text::xmlSafeBytes(m_loadedIndex, &removed);
        QDomDocument again;
        if (removed > 0 && again.setContent(clean)) {
            dom = again;
            m_loadedIndex = clean;
            m_indexDirty = true; // saved without them
            openNotice = tr("The project file contained %n character(s) that are not allowed in it (control characters, "
                            "for example from pasted text), so it could not be read before. They were removed, and the "
                            "project file is saved without them.",
                            nullptr, removed);
        } else {
            m_loadedIndex.clear();
            if (error)
                *error = tr("The project file is damaged (%1, line %2).").arg(msg).arg(line);
            return false;
        }
    }
    const QDomElement rootEl = dom.documentElement();
    // 0.70.0 (audit A F-06): a file that is not a project file of this program (other XML named *.qbx, a file a sync
    // program put there) is refused; before, it opened as an empty project and the first save replaced it
    if (rootEl.tagName() != QLatin1String("QuillbinderProject")
        || rootEl.attribute(QStringLiteral("version"), QStringLiteral("1")).toInt() < 1) {
        if (error)
            *error = tr("%1 is not a project file of %2 (it holds \"%3\"). It was not opened and is not changed.")
                         .arg(QDir::toNativeSeparators(m_indexFile), QLatin1String(QB_APP_NAME), rootEl.tagName());
        return false;
    }
    m_title = rootEl.attribute(QStringLiteral("title"), QFileInfo(m_indexFile).completeBaseName());
    needsVersion = rootEl.attribute(QStringLiteral("needs"));
    storage = rootEl.attribute(QStringLiteral("storage")) == QLatin1String("rtf") ? StorageFormat::Rtf
                                                                                  : StorageFormat::Markdown;
    scrivenerPath = rootEl.attribute(QStringLiteral("scrivener"));
    m_root = new BinderItem;
    m_root->id = QStringLiteral("ROOT");
    m_root->type = ItemType::Folder;
    const QDomElement binder = rootEl.firstChildElement(QStringLiteral("Binder"));
    int flattened = 0;
    for (QDomElement c = binder.firstChildElement(QStringLiteral("Item")); !c.isNull();
         c = c.nextSiblingElement(QStringLiteral("Item")))
        m_root->children.append(readItem(c, m_root, &flattened));
    // 0.70.0 (audit A F-07): ids must be unique: two items with one id shared one text, and emptying the Trash of
    // one deleted it for both. A second item with an id gets a new one, with a copy of the text folder they shared.
    int renamed = 0;
    {
        QSet<QString> seen;
        QList<BinderItem *> walk{m_root};
        while (!walk.isEmpty()) {
            BinderItem *it = walk.takeLast();
            if (it != m_root) {
                if (seen.contains(it->id)) {
                    const QString old = it->id;
                    it->id = newId();
                    const QString from = QDir(m_folder).filePath(QStringLiteral("content/") + old);
                    const QString to = QDir(m_folder).filePath(QStringLiteral("content/") + it->id);
                    if (QFileInfo(from).isDir()) {
                        QDirIterator di(from, QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
                        while (di.hasNext()) {
                            const QString f = di.next();
                            const QString target = to + QLatin1Char('/') + QDir(from).relativeFilePath(f);
                            QDir().mkpath(QFileInfo(target).absolutePath());
                            safesave::copyFile(f, target);
                        }
                    }
                    ++renamed;
                }
                seen.insert(it->id);
            }
            // (pushed from the last to the first, so the first in the binder keeps its id)
            for (qsizetype k = it->children.size() - 1; k >= 0; --k)
                walk.append(it->children.at(k));
        }
    }
    registerItem(m_root);
    if (flattened > 0 || renamed > 0) {
        m_indexDirty = true; // the repair is kept with the next save
        QStringList what;
        if (flattened > 0)
            what << tr("%n item(s) nested deeper than %1 levels (was|were) moved up to that level.", nullptr, flattened).arg(kMaxBinderDepth);
        if (renamed > 0)
            what << tr("%n item(s) had the same id as another item and (was|were) given a new one (each keeps a copy of the "
                       "text they shared); check them.", nullptr, renamed);
        const QString told = tr("The project file was repaired while it was read: %1").arg(what.join(QLatin1Char(' ')));
        openNotice = openNotice.isEmpty() ? told : openNotice + QStringLiteral("\n\n") + told;
    }
    for (BinderItem *c : m_root->children) {
        if (c->type == ItemType::Draft && !m_draft)
            m_draft = c;
        else if (c->type == ItemType::Research && !m_research)
            m_research = c;
        else if (c->type == ItemType::Trash && !m_trash)
            m_trash = c;
    }

    readSections(rootEl);
    // 0.109.0 (the audit of 2026-12-18, item 383): boards saved by 0.108.0 before the project said so (linked notes, the
    // auto-map, story logic): the project names the version it needs with its next save, so that an older version warns
    if (compareVersionText(QStringLiteral("0.108.0"), needsVersion) > 0) {
        for (auto it = m_items.constBegin(); it != m_items.constEnd(); ++it) {
            const QString board = mindmap::pathFor(contentDir(it.key()));
            QByteArray bytes;
            if (!QFileInfo(board).isFile() || !vault::readFile(board, &bytes))
                continue;
            if (const QString v = mindmap::neededVersionOf(bytes); !v.isEmpty() && compareVersionText(v, needsVersion) > 0) {
                needsVersion = v;
                m_indexDirty = true;
                break;
            }
        }
    }
    return true;
}

// 0.99.0 (Live Sync): the parts of the project file that are no items, read from the root element (loadIndex above, and
// applySectionsFromIndex for a remote commit)
void Project::readSections(const QDomElement &rootEl)
{
    const QDomElement lab = rootEl.firstChildElement(QStringLiteral("Labels"));
    labelTitle = lab.attribute(QStringLiteral("title"), tr("Label"));
    labels.clear();
    for (QDomElement l = lab.firstChildElement(QStringLiteral("Label")); !l.isNull(); l = l.nextSiblingElement(QStringLiteral("Label")))
        labels.append({l.attribute(QStringLiteral("id")).toInt(), l.text(), QColor(l.attribute(QStringLiteral("color")))});

    const QDomElement st = rootEl.firstChildElement(QStringLiteral("Statuses"));
    statusTitle = st.attribute(QStringLiteral("title"), tr("Status"));
    statuses.clear();
    for (QDomElement s = st.firstChildElement(QStringLiteral("Status")); !s.isNull(); s = s.nextSiblingElement(QStringLiteral("Status")))
        statuses.append({s.attribute(QStringLiteral("id")).toInt(), s.text()});

    keywords.clear();
    const QDomElement kws = rootEl.firstChildElement(QStringLiteral("Keywords"));
    for (QDomElement k = kws.firstChildElement(QStringLiteral("Keyword")); !k.isNull(); k = k.nextSiblingElement(QStringLiteral("Keyword")))
        keywords.append({k.attribute(QStringLiteral("id")), k.text(), QColor(k.attribute(QStringLiteral("color"))),
                         k.attribute(QStringLiteral("parent"))});

    customFields.clear();
    const QDomElement cfs = rootEl.firstChildElement(QStringLiteral("CustomFields"));
    for (QDomElement fe = cfs.firstChildElement(QStringLiteral("Field")); !fe.isNull(); fe = fe.nextSiblingElement(QStringLiteral("Field"))) {
        CustomField cf;
        cf.id = fe.attribute(QStringLiteral("id"));
        cf.title = fe.attribute(QStringLiteral("title"));
        const QString t = fe.attribute(QStringLiteral("type"));
        cf.type = t == QLatin1String("checkbox") ? CustomFieldType::Checkbox
                  : t == QLatin1String("list")   ? CustomFieldType::List
                  : t == QLatin1String("date")   ? CustomFieldType::Date
                                                 : CustomFieldType::Text;
        cf.defaultValue = fe.attribute(QStringLiteral("default"));
        cf.wrap = fe.attribute(QStringLiteral("wrap")) != QLatin1String("0");
        for (QDomElement o = fe.firstChildElement(QStringLiteral("Option")); !o.isNull(); o = o.nextSiblingElement(QStringLiteral("Option")))
            cf.options << o.text();
        customFields.append(cf);
    }

    sectionTypes.clear();
    const QDomElement sts = rootEl.firstChildElement(QStringLiteral("SectionTypes"));
    for (QDomElement s = sts.firstChildElement(QStringLiteral("Type")); !s.isNull(); s = s.nextSiblingElement(QStringLiteral("Type")))
        sectionTypes.append({s.attribute(QStringLiteral("id")), s.text()});
    auto readList = [&](const QString &tag) {
        QStringList l;
        const QDomElement e = sts.firstChildElement(tag);
        for (QDomElement x = e.firstChildElement(QStringLiteral("Level")); !x.isNull(); x = x.nextSiblingElement(QStringLiteral("Level")))
            l << x.text();
        return l;
    };
    structureDefaults.folders = readList(QStringLiteral("Folders"));
    structureDefaults.fileGroups = readList(QStringLiteral("FileGroups"));
    structureDefaults.files = readList(QStringLiteral("Files"));
    if (sectionTypes.isEmpty()) {
        setupDefaults();
    }

    const QDomElement fm = rootEl.firstChildElement(QStringLiteral("Formatting"));
    if (!fm.isNull()) {
        formatting.fontFamily = fm.attribute(QStringLiteral("font"));
        formatting.fontSize = fm.attribute(QStringLiteral("size"), QStringLiteral("13")).toDouble();
        formatting.lineSpacing = fm.attribute(QStringLiteral("lineSpacing"), QStringLiteral("1.2")).toDouble();
        formatting.firstLineIndent = fm.attribute(QStringLiteral("indent"), QStringLiteral("24")).toDouble();
        formatting.paragraphSpacing = fm.attribute(QStringLiteral("spacing"), QStringLiteral("4")).toDouble();
        formatting.align = alignmentFromName(fm.attribute(QStringLiteral("align")),
                                             fm.attribute(QStringLiteral("justify")) == QLatin1String("1") ? Qt::AlignJustify
                                                                                                       : Qt::AlignLeft);
    }
    styleListOrder.clear();
    styleListHidden.clear();
    for (QDomElement en = rootEl.firstChildElement(QStringLiteral("StyleList")).firstChildElement(QStringLiteral("Entry"));
         !en.isNull(); en = en.nextSiblingElement(QStringLiteral("Entry"))) {
        const QString n = en.attribute(QStringLiteral("name"));
        if (n.isEmpty())
            continue;
        if (en.attribute(QStringLiteral("unordered")) != QLatin1String("1"))
            styleListOrder << n;
        if (en.attribute(QStringLiteral("hidden")) == QLatin1String("1"))
            styleListHidden << n;
    }
    const QDomElement stylesEl = rootEl.firstChildElement(QStringLiteral("Styles"));
    if (!stylesEl.isNull())
        formatting.styles = QSharedPointer<const StyleSheet>(new StyleSheet(styles::fromXml(stylesEl)));
    const QDomElement scriptEl = rootEl.firstChildElement(QStringLiteral("ScriptFormat"));
    if (!scriptEl.isNull()) {
        bool ok = false;
        const script::Format sf = script::fromJson(QJsonDocument::fromJson(scriptEl.text().toUtf8()).object(), &ok);
        if (ok)
            formatting = script::withFormat(formatting, sf);
    }

    const QDomElement tg = rootEl.firstChildElement(QStringLiteral("Targets"));
    if (!tg.isNull()) {
        targets.draftTarget = tg.attribute(QStringLiteral("draft")).toInt();
        targets.draftChars = tg.attribute(QStringLiteral("draftChars")) == QLatin1String("1");
        targets.deadline = QDate::fromString(tg.attribute(QStringLiteral("deadline")), Qt::ISODate);
        targets.sessionTarget = tg.attribute(QStringLiteral("session")).toInt();
        targets.sessionChars = tg.attribute(QStringLiteral("sessionChars")) == QLatin1String("1");
        targets.sessionReset = tg.attribute(QStringLiteral("sessionReset"), QStringLiteral("midnight"));
        targets.countAnywhere = tg.attribute(QStringLiteral("countAnywhere")) == QLatin1String("1");
        targets.autoFromDeadline = tg.attribute(QStringLiteral("autoFromDeadline")) == QLatin1String("1");
        targets.writingDays = tg.attribute(QStringLiteral("writingDays"), QStringLiteral("1111111"));
        targets.sessionStart = QDateTime::fromString(tg.attribute(QStringLiteral("sessionStart")), Qt::ISODate);
        targets.sessionStartDraft = tg.attribute(QStringLiteral("sessionStartDraft")).toInt();
        targets.sessionStartTotal = tg.attribute(QStringLiteral("sessionStartTotal")).toInt();
        targets.sessionStartDraftChars = tg.attribute(QStringLiteral("sessionStartDraftChars")).toInt();
        targets.sessionStartTotalChars = tg.attribute(QStringLiteral("sessionStartTotalChars")).toInt();
    }

    projectBookmarks = readBookmarks(rootEl.firstChildElement(QStringLiteral("ProjectBookmarks")));

    pronunciations.clear();
    const QDomElement prs = rootEl.firstChildElement(QStringLiteral("Pronunciations"));
    for (QDomElement pe = prs.firstChildElement(QStringLiteral("Pronunciation")); !pe.isNull();
         pe = pe.nextSiblingElement(QStringLiteral("Pronunciation")))
        pronunciations.append({pe.attribute(QStringLiteral("word")), pe.attribute(QStringLiteral("spoken"))});
    pronunciations = pronunciation::normalized(pronunciations);

    collections.clear();
    const QDomElement cols = rootEl.firstChildElement(QStringLiteral("Collections"));
    for (QDomElement ce = cols.firstChildElement(QStringLiteral("Collection")); !ce.isNull();
         ce = ce.nextSiblingElement(QStringLiteral("Collection"))) {
        Collection c;
        c.id = ce.attribute(QStringLiteral("id"));
        c.name = ce.attribute(QStringLiteral("name"));
        c.color = QColor(ce.attribute(QStringLiteral("color")));
        c.isSearch = ce.attribute(QStringLiteral("search")) == QLatin1String("1");
        if (c.isSearch)
            c.query = readQuery(ce.firstChildElement(QStringLiteral("Query")));
        for (QDomElement d = ce.firstChildElement(QStringLiteral("Doc")); !d.isNull(); d = d.nextSiblingElement(QStringLiteral("Doc")))
            c.items << d.text();
        collections.append(c);
    }

    const QDomElement sp = rootEl.firstChildElement(QStringLiteral("SpecialFolders"));
    templatesFolderId = sp.attribute(QStringLiteral("templates"));
    notesFolderId = sp.attribute(QStringLiteral("notes"));
    compositionBackground = sp.attribute(QStringLiteral("compositionBackground"));

    const QDomElement cp = rootEl.firstChildElement(QStringLiteral("Compile"));
    if (!cp.isNull()) {
        compile.formatName = cp.attribute(QStringLiteral("format"), compile.formatName);
        compile.exporterId = cp.attribute(QStringLiteral("exporter"), compile.exporterId);
        compile.compileGroupId = cp.attribute(QStringLiteral("group"));
        compile.treatAsComplete = cp.attribute(QStringLiteral("complete")) == QLatin1String("1");
        compile.includeGroupText = cp.attribute(QStringLiteral("groupText"), QStringLiteral("1")) == QLatin1String("1");
        compile.frontMatterId = cp.attribute(QStringLiteral("front"));
        compile.backMatterId = cp.attribute(QStringLiteral("back"));
        compile.lastOutputDir = cp.attribute(QStringLiteral("outputDir"));
        compile.titleOverride = cp.attribute(QStringLiteral("titleOverride"));
        compile.authorOverride = cp.attribute(QStringLiteral("authorOverride"));
        compile.subtitle = cp.attribute(QStringLiteral("subtitle"));
        compile.subject = cp.attribute(QStringLiteral("subject"));
        compile.keywords = cp.attribute(QStringLiteral("keywords"));
        compile.publisher = cp.attribute(QStringLiteral("publisher"));
        compile.description = cp.attribute(QStringLiteral("description"));
        compile.language = cp.attribute(QStringLiteral("language"));
        compile.date = cp.attribute(QStringLiteral("date"));
        compile.coverId = cp.attribute(QStringLiteral("cover"));
        compile.identifier = cp.attribute(QStringLiteral("identifier"));
        for (QDomElement a = cp.firstChildElement(QStringLiteral("Assign")); !a.isNull(); a = a.nextSiblingElement(QStringLiteral("Assign")))
            compile.layoutAssignments.insert(a.attribute(QStringLiteral("key")), a.attribute(QStringLiteral("layout")));
        for (QDomElement a = cp.firstChildElement(QStringLiteral("Include")); !a.isNull(); a = a.nextSiblingElement(QStringLiteral("Include")))
            compile.includeOverrides.insert(a.attribute(QStringLiteral("id")), a.attribute(QStringLiteral("value")) == QLatin1String("1"));
        compile.fontOverride = cp.attribute(QStringLiteral("fontOverride"));
        compile.paper = ProjectPapers::compilePaper(cp.attribute(QStringLiteral("paper")));
        compile.sheet = PageSetup();
        if (cp.hasAttribute(QStringLiteral("sheet")))
            compile.sheet = PageSetup::fromVariant({{QStringLiteral("paper"), cp.attribute(QStringLiteral("sheet"))},
                                                    {QStringLiteral("width"), cp.attribute(QStringLiteral("sheetWidth"))},
                                                    {QStringLiteral("height"), cp.attribute(QStringLiteral("sheetHeight"))},
                                                    {QStringLiteral("landscape"), cp.attribute(QStringLiteral("sheetLandscape")) == QLatin1String("1")}},
                                                   PageSetup());
        else if (compile.paper != CompilePaper::Format)
            compile.sheet.width = 0; // (completeCompileSheet)
        compile.objectSheets = cp.attribute(QStringLiteral("objectSheets")) == QLatin1String("1");
        compile.objectCategories = cp.attribute(QStringLiteral("objectCategories")).split(QLatin1Char(','), Qt::SkipEmptyParts);
        compile.replacements.clear();
        for (QDomElement a = cp.firstChildElement(QStringLiteral("Replace")); !a.isNull(); a = a.nextSiblingElement(QStringLiteral("Replace"))) {
            CompileReplacement r;
            r.find = a.attribute(QStringLiteral("find"));
            r.replace = a.attribute(QStringLiteral("with"));
            r.regex = a.attribute(QStringLiteral("regex")) == QLatin1String("1");
            r.matchCase = a.attribute(QStringLiteral("case"), QStringLiteral("1")) == QLatin1String("1");
            r.wholeWords = a.attribute(QStringLiteral("whole")) == QLatin1String("1");
            r.enabled = a.attribute(QStringLiteral("on"), QStringLiteral("1")) == QLatin1String("1");
            if (!r.find.isEmpty())
                compile.replacements << r;
        }
    }

    history.clear();
    const QDomElement hist = rootEl.firstChildElement(QStringLiteral("History"));
    for (QDomElement d = hist.firstChildElement(QStringLiteral("Day")); !d.isNull(); d = d.nextSiblingElement(QStringLiteral("Day"))) {
        WritingDay w;
        w.date = QDate::fromString(d.attribute(QStringLiteral("date")), Qt::ISODate);
        w.draftWords = d.attribute(QStringLiteral("draft")).toInt();
        w.otherWords = d.attribute(QStringLiteral("other")).toInt();
        w.draftChars = d.attribute(QStringLiteral("draftChars")).toInt();
        w.otherChars = d.attribute(QStringLiteral("otherChars")).toInt();
        if (w.date.isValid())
            history.append(w);
    }
}

bool Project::applySectionsFromIndex(const QByteArray &indexXml, QString *error)
{
    QDomDocument dom;
    QString msg;
    if (!dom.setContent(indexXml, &msg) || dom.documentElement().tagName() != QLatin1String("QuillbinderProject")) {
        if (error)
            *error = tr("The project file is damaged (%1).").arg(msg);
        return false;
    }
    readSections(dom.documentElement());
    ProjectPapers::completeCompileSheet(this);
    emit settingsChanged();
    return true;
}

void Project::setFollower(collab::Follower *follower)
{
    waitForWrite();
    if (m_follower && m_follower != follower)
        collab::gate().detach(m_follower);
    m_follower = follower;
    if (follower)
        collab::gate().attach(follower, m_folder);
}

void Project::acknowledgeIndexOnDisk()
{
    m_indexShaLazy = false;
    m_indexStaged = false;
    ++m_indexGeneration;
    QByteArray cur;
    m_indexMark = syncsafe::stampOf(m_indexFile);
    if (vault::readFile(m_indexFile, &cur)) {
        m_indexSha = QCryptographicHash::hash(cur, QCryptographicHash::Sha256);
        if (m_keepIndexBytes) {
            m_patchBytes = cur;
            m_patchSha = m_indexSha;
        }
    }
}

bool Project::canChange(const QString &resource) const { return !m_follower || m_follower->canChange(resource); }

bool Project::liveReadOnly() const { return m_follower && m_follower->isFixedReadOnly(); }

void Project::beginRemoteApply()
{
    if (m_remoteApply++ == 0 && m_follower)
        m_follower->capture().setSuspended(true);
}

void Project::endRemoteApply()
{
    if (m_remoteApply > 0 && --m_remoteApply == 0 && m_follower)
        m_follower->capture().setSuspended(false);
}

QString Project::itemToXml(const BinderItem *item)
{
    QDomDocument dom;
    QDomElement holder = dom.createElement(QStringLiteral("H"));
    dom.appendChild(holder);
    writeItem(dom, holder, item);
    QDomElement e = holder.firstChildElement(QStringLiteral("Item"));
    const QDomElement ch = e.firstChildElement(QStringLiteral("Children"));
    if (!ch.isNull())
        e.removeChild(ch);
    QString out;
    QTextStream ts(&out);
    e.save(ts, 0);
    return out;
}

BinderItem *Project::itemFromXml(const QString &xml)
{
    QDomDocument dom;
    if (!dom.setContent(xml) || dom.documentElement().tagName() != QLatin1String("Item"))
        return nullptr;
    return readOneItem(dom.documentElement(), nullptr);
}

void Project::copyItemFields(BinderItem *to, const BinderItem &from)
{
    to->type = from.type;
    to->title = from.title;
    to->label = from.label;
    to->status = from.status;
    to->includeInCompile = from.includeInCompile;
    to->sectionType = from.sectionType;
    to->keywords = from.keywords;
    to->custom = from.custom;
    to->created = from.created;
    to->modified = from.modified;
    to->icon = from.icon;
    to->synopsis = from.synopsis;
    to->synopsisImage = from.synopsisImage;
    to->fileExt = from.fileExt;
    to->originalFileName = from.originalFileName;
    to->sourceUrl = from.sourceUrl;
    to->target = from.target;
    to->targetChars = from.targetChars;
    to->defaultTemplate = from.defaultTemplate;
    to->scriptMode = from.scriptMode;
    to->autoTitle = from.autoTitle;
    to->bookmarks = from.bookmarks;
    to->corkboardPos = from.corkboardPos;
    to->corkArrangement = from.corkArrangement;
    to->wordCount = from.wordCount;
    to->charCount = from.charCount;
}

} // namespace qb
