#include "ui/DecryptCopyDialog.h"

#include "core/Backup.h"
#include "core/crypto/OpenPgp.h"
#include "core/crypto/ProjectKeys.h"
#include "ui/AppSettings.h"
#include "ui/RecoverySheet.h"

#include <QApplication>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDir>
#include <QEventLoop>
#include <QFileDialog>
#include <QFileInfo>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QThread>
#include <QUrl>
#include <QVBoxLayout>
#include <atomic>

namespace qb {

namespace {

QLabel *text(const QString &t, QWidget *parent, const char *name)
{
    auto *l = new QLabel(t, parent);
    l->setObjectName(QLatin1String(name));
    l->setTextFormat(Qt::PlainText);
    l->setWordWrap(true);
    l->setTextInteractionFlags(Qt::TextSelectableByMouse);
    return l;
}

QLineEdit *pathEdit(QWidget *parent, const char *name)
{
    auto *e = new QLineEdit(parent);
    e->setObjectName(QLatin1String(name));
    e->setReadOnly(true);
    return e;
}

QPushButton *button(const QString &t, QWidget *parent, const char *name)
{
    auto *b = new QPushButton(t, parent);
    b->setObjectName(QLatin1String(name));
    b->setAutoDefault(false);
    return b;
}

QString documents()
{
#ifdef Q_OS_ANDROID
    // (what Qt calls Documents is inside the app there, where no other program sees it and where it goes with the app: the copy goes beside the projects)
    if (const QString projects = AppSettings::instance().lastProjectDir; !projects.isEmpty() && QFileInfo(projects).isDir())
        return projects;
#endif
    const QString d = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    return !d.isEmpty() && QFileInfo(d).isDir() ? d : QDir::homePath();
}

} // namespace

DecryptCopyDialog::DecryptCopyDialog(QWidget *parent, std::function<void(const QString &)> before) : QDialog(parent), m_before(std::move(before))
{
    setObjectName(QStringLiteral("decryptCopyDialog"));
    setProperty("qbShrinks", true); // (Android: its page scrolls, so its buttons can stand above the keyboard; src/android/MobileRoom.cpp)
    setWindowTitle(tr("Decrypt a Project"));
    auto *outer = new QVBoxLayout(this);
    m_pages = new QStackedWidget(this);
    outer->addWidget(m_pages);

    auto *ask = new QWidget(m_pages);
    auto *v = new QVBoxLayout(ask);
    v->setContentsMargins(0, 0, 0, 0);
    v->addWidget(text(tr("This makes a copy of an encrypted project that everybody can read. The project itself stays encrypted, and nothing in it changes."), ask, "decryptIntro"));

    auto *which = new QGroupBox(tr("1. The project"), ask);
    auto *wv = new QVBoxLayout(which);
    wv->addWidget(text(tr("Choose the project's folder, or a backup of it. A folder with several projects or backups in it will do, too."), which, "decryptWhichText"));
    m_path = pathEdit(which, "decryptPath");
    m_path->setPlaceholderText(tr("Nothing chosen yet"));
    m_folder = button(tr("Choose a &Folder..."), which, "decryptChooseFolder");
    m_file = button(tr("Choose a &Backup..."), which, "decryptChooseFile");
    wv->addWidget(m_path);
    auto *wh = new QHBoxLayout;
    wh->addWidget(m_folder);
    wh->addWidget(m_file);
    wh->addStretch(1);
    wv->addLayout(wh);
    m_which = new QComboBox(which);
    m_which->setObjectName(QStringLiteral("decryptWhich"));
    m_which->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_which->hide();
    wv->addWidget(m_which);
    v->addWidget(which);

    auto *key = new QGroupBox(tr("2. What opens it"), ask);
    auto *kv = new QVBoxLayout(key);
    m_what = text(QString(), key, "decryptWhat");
    kv->addWidget(m_what);
    m_open1 = new QStackedWidget(key);
    m_open1->addWidget(new QWidget(m_open1)); // Nothing
    m_open1->addWidget(new QWidget(m_open1)); // Device
    auto *words = new QWidget(m_open1);
    auto *wov = new QVBoxLayout(words);
    wov->setContentsMargins(0, 0, 0, 0);
    m_wordsText = text(QString(), words, "decryptWordsText");
    m_words = new QLineEdit(words);
    m_words->setObjectName(QStringLiteral("decryptWords"));
    m_words->setProperty("qbSecret", true); // (Android: mobile::keepOutOfPictures)
    m_words->setInputMethodHints(Qt::ImhSensitiveData | Qt::ImhNoAutoUppercase | Qt::ImhNoPredictiveText);
    m_wordsText->setBuddy(m_words);
    wov->addWidget(m_wordsText);
    wov->addWidget(m_words);
    wov->addStretch(1);
    m_open1->addWidget(words);
    auto *old = new QWidget(m_open1);
    auto *ov = new QVBoxLayout(old);
    ov->setContentsMargins(0, 0, 0, 0);
    m_keyFile = pathEdit(old, "decryptKeyFile");
    m_keyFile->setPlaceholderText(QStringLiteral("my-key-secret.asc"));
    auto *chooseKey = button(tr("Choose the &Key File..."), old, "decryptChooseKey");
    auto *oh = new QHBoxLayout;
    oh->addWidget(m_keyFile, 1);
    oh->addWidget(chooseKey);
    ov->addLayout(oh);
    m_pass = new QLineEdit(old);
    m_pass->setObjectName(QStringLiteral("decryptPassphrase"));
    m_pass->setEchoMode(QLineEdit::Password);
    m_pass->setPlaceholderText(tr("The passphrase of this key"));
    ov->addWidget(m_pass);
    ov->addStretch(1);
    m_open1->addWidget(old);
    kv->addWidget(m_open1);
    v->addWidget(key);

    auto *where = new QGroupBox(tr("3. Where the copy goes"), ask);
    auto *pv = new QVBoxLayout(where);
    auto *ph = new QHBoxLayout;
    m_place = pathEdit(where, "decryptPlace");
    auto *choosePlace = button(tr("Choose a &Place..."), where, "decryptChoosePlace");
    ph->addWidget(m_place, 1);
    ph->addWidget(choosePlace);
    pv->addLayout(ph);
    pv->addWidget(text(tr("The copy is a new folder there. Whoever can open this folder can read your texts, so do not choose one that others or a cloud service see."), where, "decryptPlaceText"));
    v->addWidget(where);

    m_said = text(QString(), ask, "decryptSaid");
    m_said->setStyleSheet(QStringLiteral("color: #c0392b;"));
    v->addWidget(m_said);
    m_bar = new QProgressBar(ask);
    m_bar->setObjectName(QStringLiteral("decryptProgress"));
    m_bar->hide();
    v->addWidget(m_bar);
    v->addStretch(1);
    // (a small screen, or the screen of a tablet with its keyboard: the page scrolls, the buttons stay)
    auto *scroll = new QScrollArea(m_pages);
    scroll->setObjectName(QStringLiteral("decryptScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidget(ask);
    m_pages->addWidget(scroll);

    auto *end = new QWidget(m_pages);
    auto *ev = new QVBoxLayout(end);
    ev->setContentsMargins(0, 0, 0, 0);
    m_done = text(QString(), end, "decryptDone");
    ev->addWidget(m_done);
    ev->addStretch(1);
    auto *endScroll = new QScrollArea(m_pages);
    endScroll->setWidgetResizable(true);
    endScroll->setFrameShape(QFrame::NoFrame);
    endScroll->setWidget(end);
    m_pages->addWidget(endScroll);

    auto *buttons = new QDialogButtonBox(this);
    m_openFolder = buttons->addButton(tr("Show the &Folder"), QDialogButtonBox::ActionRole);
    m_openFolder->setObjectName(QStringLiteral("decryptOpenFolder"));
    m_openProject = buttons->addButton(tr("&Open the Copy"), QDialogButtonBox::ActionRole);
    m_openProject->setObjectName(QStringLiteral("decryptOpenProject"));
    m_go = buttons->addButton(tr("&Decrypt"), QDialogButtonBox::ActionRole);
    m_go->setObjectName(QStringLiteral("decryptGo"));
    m_close = buttons->addButton(QDialogButtonBox::Close);
    m_close->setObjectName(QStringLiteral("decryptClose"));
    m_openFolder->hide();
    m_openProject->hide();
    outer->addWidget(buttons);

    connect(m_folder, &QPushButton::clicked, this, [this] {
        const QString d = QFileDialog::getExistingDirectory(this, tr("Choose the Project's Folder"), m_path->text().isEmpty() ? AppSettings::instance().lastProjectDir : m_path->text());
        if (!d.isEmpty())
            choose(d);
    });
    connect(m_file, &QPushButton::clicked, this, [this] {
        const QString f = QFileDialog::getOpenFileName(this, tr("Choose a Backup"), backup::folderToLookIn(AppSettings::instance().backupDir), tr("Backups (*.zip *.zip.gpg)"));
        if (!f.isEmpty())
            choose(f);
    });
    connect(chooseKey, &QPushButton::clicked, this, [this] {
        const QString f = QFileDialog::getOpenFileName(this, tr("Choose the Key File"), m_keyFile->text().isEmpty() ? QDir::homePath() : m_keyFile->text(), tr("Key files (*.asc *.gpg *.pgp *.key)"));
        if (!f.isEmpty())
            setKeyFile(f);
    });
    connect(choosePlace, &QPushButton::clicked, this, [this] {
        const QString d = QFileDialog::getExistingDirectory(this, tr("Where Should the Copy Go?"), m_place->text());
        if (!d.isEmpty())
            setPlace(d);
    });
    connect(m_which, &QComboBox::currentIndexChanged, this, [this] { showSource(); });
    connect(m_words, &QLineEdit::textChanged, this, [this](const QString &t) {
        say(sheetui::unknownWords(t));
        update();
    });
    connect(m_pass, &QLineEdit::textChanged, this, [this] {
        say(QString());
        update();
    });
    connect(m_go, &QPushButton::clicked, this, [this] { run(); });
    connect(m_close, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_openFolder, &QPushButton::clicked, this, [this] { QDesktopServices::openUrl(QUrl::fromLocalFile(m_result.folder)); });
    connect(m_openProject, &QPushButton::clicked, this, [this] {
        m_open = m_result.projectFile;
        accept();
    });
    setPlace(documents());
    showSource();
    resize(620, 580);
}

DecryptCopyDialog::~DecryptCopyDialog() = default;

const decryptcopy::Source *DecryptCopyDialog::source() const
{
    const int i = m_which->currentIndex();
    return i >= 0 && i < m_found.size() ? &m_found.at(i) : nullptr;
}

void DecryptCopyDialog::choose(const QString &path)
{
    QApplication::setOverrideCursor(Qt::WaitCursor);
    QString why;
    m_found = decryptcopy::find(path, &why);
    QApplication::restoreOverrideCursor();
    m_path->setText(QDir::toNativeSeparators(path));
    m_path->setToolTip(m_path->text());
    {
        const QSignalBlocker b(m_which);
        m_which->clear();
        for (const decryptcopy::Source &s : std::as_const(m_found))
            m_which->addItem(s.kind == decryptcopy::Source::Kind::Backup ? tr("Backup: %1").arg(s.title) : tr("Project: %1").arg(s.title));
        m_which->setCurrentIndex(m_found.isEmpty() ? -1 : 0);
    }
    m_which->setVisible(m_found.size() > 1);
    showSource();
    if (m_found.isEmpty())
        say(why);
}

void DecryptCopyDialog::showSource()
{
    m_ring.reset();
    m_words->clear();
    m_pass->clear();
    const decryptcopy::Source *s = source();
    if (!s) {
        m_page = Nothing;
        m_what->setText(tr("First choose a project."));
    } else if (decryptcopy::deviceOpens(*s)) {
        m_page = Device;
        m_what->setText(tr("\"%1\" opens with the key that this device has. There is nothing to type.").arg(s->title));
    } else if (s->words) {
        m_page = Words;
        m_what->setText(tr("This device has no access to \"%1\". The six words of its recovery sheet open it.").arg(s->title));
        m_wordsText->setText(s->sheet.isEmpty() ? tr("The six words, with spaces between them:") : tr("The six words of sheet %1, with spaces between them:").arg(s->sheet));
    } else {
        m_page = KeyFile;
        m_what->setText(tr("\"%1\" was encrypted before version 0.113, and its key is not on this device. The file with the secret key from your folder \"Quillbinder Keys\" opens it, and the passphrase of this key.").arg(s->title));
        if (m_keyFile->text().isEmpty())
            if (const QString keys = decryptcopy::keysBeside(*s); !keys.isEmpty())
                setKeyFile(keys + QStringLiteral("/my-key-secret.asc"));
    }
    m_open1->setCurrentIndex(m_page);
    m_open1->setVisible(m_page == Words || m_page == KeyFile);
    say(QString());
    update();
}

void DecryptCopyDialog::setKeyFile(const QString &path)
{
    m_keyFile->setText(QDir::toNativeSeparators(path));
    m_keyFile->setToolTip(m_keyFile->text());
    say(QString());
    update();
}

void DecryptCopyDialog::setPlace(const QString &folder)
{
    m_place->setText(QDir::toNativeSeparators(folder));
    m_place->setToolTip(m_place->text());
    say(QString());
    update();
}

void DecryptCopyDialog::say(const QString &problem) { m_said->setText(problem); }

void DecryptCopyDialog::update()
{
    const bool key = m_page == Device || (m_page == Words && crypto::projectkeys::normalWords(m_words->text()).count(QLatin1Char(' ')) == 5)
        || (m_page == KeyFile && !m_keyFile->text().isEmpty() && !m_pass->text().isEmpty());
    m_go->setEnabled(!m_running && source() && key && !m_place->text().isEmpty());
    m_go->setDefault(m_go->isEnabled());
}

void DecryptCopyDialog::setRunning(bool on)
{
    m_running = on;
    m_stop = false;
    for (QWidget *w : {static_cast<QWidget *>(m_folder), static_cast<QWidget *>(m_file), static_cast<QWidget *>(m_which), static_cast<QWidget *>(m_words), static_cast<QWidget *>(m_pass)})
        w->setEnabled(!on);
    m_bar->setRange(0, 0);
    m_bar->setVisible(on);
    m_close->setText(on ? tr("Stop") : tr("Close"));
    update();
}

bool DecryptCopyDialog::run()
{
    const decryptcopy::Source *chosen = source();
    if (!chosen || m_running)
        return false;
    const decryptcopy::Source s = *chosen;
    say(QString());
    if (m_page == Words || m_page == KeyFile) {
        m_ring = std::make_unique<crypto::KeyRing>();
        QString why;
        QApplication::setOverrideCursor(Qt::WaitCursor);
        const bool opened = m_page == Words ? decryptcopy::openWithWords(*m_ring, s, m_words->text(), &why)
                                            : decryptcopy::openWithKeyFile(*m_ring, s, QDir::fromNativeSeparators(m_keyFile->text()), m_pass->text(), &why);
        QApplication::restoreOverrideCursor();
        if (!opened) {
            m_ring.reset();
            say(why);
            (m_page == Words ? m_words : m_pass)->setFocus();
            return false;
        }
    }
    if (m_before && s.kind == decryptcopy::Source::Kind::Project)
        m_before(s.path);
    setRunning(true);
    std::atomic<int> done{0}, total{0};
    std::atomic<bool> stop{false};
    decryptcopy::Result r;
    const QString into = QDir::fromNativeSeparators(m_place->text());
    const crypto::KeyRing *ring = m_page == Device ? nullptr : m_ring.get();
    QThread *t = QThread::create([&] {
        r = decryptcopy::make(s, ring, into, [&](int d, int n) {
            done = d;
            total = n;
            return !stop.load();
        });
    });
    t->start();
    while (!t->wait(40)) {
        QApplication::processEvents();
        stop = m_stop;
        m_bar->setMaximum(total.load());
        m_bar->setValue(done.load());
    }
    delete t;
    setRunning(false);
    m_ring.reset();
    m_result = r;
    if (!r.ok) {
        say(r.error);
        return false;
    }
    QString why;
    decryptcopy::settle(r, &why);
    m_words->clear();
    m_pass->clear();
    showResult();
    return true;
}

void DecryptCopyDialog::showResult()
{
    const decryptcopy::Result &r = m_result;
    QString t = r.failed.isEmpty() ? tr("The copy is ready:\n%1").arg(QDir::toNativeSeparators(r.folder)) : tr("The copy is ready, but not complete:\n%1").arg(QDir::toNativeSeparators(r.folder));
    t += QStringLiteral("\n\n") + tr("Files: %1.").arg(r.decrypted + r.copied);
    if (!r.failed.isEmpty())
        t += QStringLiteral("\n\n") + tr("These files could not be decrypted and are missing in the copy. In the project they are still there. A backup may have them in good order:") + QLatin1Char('\n')
            + r.failed.join(QLatin1Char('\n'));
    if (r.projectFile.endsWith(QLatin1String(".qbx"), Qt::CaseInsensitive))
        t += QStringLiteral("\n\n") + tr("Quillbinder opens the copy like every other project. To read it without Quillbinder, open \"contents-by-title.txt\" in it: the list says which text is in which file, "
                                         "and any text editor opens these files.");
    t += QStringLiteral("\n\n") + tr("The copy is not encrypted. Delete it when you do not need it any more.");
    m_done->setText(t);
    m_pages->setCurrentIndex(1);
    m_go->hide();
    m_openFolder->show();
    m_openProject->setVisible(!r.projectFile.isEmpty());
    m_close->setFocus();
}

void DecryptCopyDialog::reject()
{
    if (m_running) {
        m_stop = true;
        return;
    }
    QDialog::reject();
}

} // namespace qb
