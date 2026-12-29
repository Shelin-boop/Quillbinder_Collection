#pragma once
// Help > Encryption of Projects > Decrypt a Project... (0.113.0): a readable copy of an encrypted project or backup (core/DecryptCopy.h). One window from top to
// bottom: which project (a folder or a backup's file; the program finds the rest), what opens it (nothing when this device has the key; the six words; or the
// key file and its passphrase), and where the copy goes. Then how it went, with the ways to open the copy.
#include "core/DecryptCopy.h"

#include <QDialog>

#include <functional>
#include <memory>

class QComboBox;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QStackedWidget;

namespace qb {

class DecryptCopyDialog : public QDialog
{
    Q_OBJECT
public:
    // before: called before the files are read (the window saves the project that is open)
    explicit DecryptCopyDialog(QWidget *parent = nullptr, std::function<void(const QString &folder)> before = {});
    ~DecryptCopyDialog() override;

    void choose(const QString &path);      // a folder or a file
    void setKeyFile(const QString &path);  // a key file, or the folder with it
    void setPlace(const QString &folder);  // where the copy goes
    bool run();                            // the button Decrypt: true when there is a copy
    const decryptcopy::Result &result() const { return m_result; }
    QString projectToOpen() const { return m_open; } // the writer pressed Open the Project

    void reject() override;

private:
    enum Page { Nothing, Device, Words, KeyFile };
    const decryptcopy::Source *source() const;
    void showSource();
    void update();
    void say(const QString &problem);
    void setRunning(bool on);
    void showResult();

    std::function<void(const QString &)> m_before;
    QList<decryptcopy::Source> m_found;
    std::unique_ptr<crypto::KeyRing> m_ring; // what the words or the key file opened
    decryptcopy::Result m_result;
    QString m_open;
    Page m_page = Nothing;
    bool m_running = false, m_stop = false;

    QStackedWidget *m_pages = nullptr, *m_open1 = nullptr;
    QLineEdit *m_path = nullptr, *m_words = nullptr, *m_keyFile = nullptr, *m_pass = nullptr, *m_place = nullptr;
    QComboBox *m_which = nullptr;
    QLabel *m_what = nullptr, *m_wordsText = nullptr, *m_said = nullptr, *m_done = nullptr;
    QProgressBar *m_bar = nullptr;
    QPushButton *m_go = nullptr, *m_close = nullptr, *m_folder = nullptr, *m_file = nullptr, *m_openProject = nullptr, *m_openFolder = nullptr;
};

} // namespace qb
