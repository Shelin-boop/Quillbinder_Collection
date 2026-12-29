#pragma once
// The questions about access to an encrypted project with a key of its own (0.113.0, core/collab/KeyAccess.h), in windows:
//   WhoseBox    whose device it is: one of the writer's own, or somebody else's, which may let in others or not
//   AskDialog   "Tablet wants to open My Novel": on a device that may let others in; with the six digits when the two do not know each other yet
//   WaitDialog  on the device that waits: what it waits for, the six digits, the six words of the recovery sheet, and asking again
// None of them blocks the program. LiveSyncDialogs.h shows them (showAccessQuestion, showAccessWait).
#include "core/collab/KeyAccess.h"

#include <QDialog>
#include <QPointer>

class QCheckBox;
class QLabel;
class QPushButton;
class QRadioButton;

namespace qb {
namespace accessui {

// why no digits were compared, as a sentence (KeyAccess::codeEnded)
QString codeText(const QString &reason);

class WhoseBox : public QWidget
{
    Q_OBJECT
public:
    explicit WhoseBox(QWidget *parent = nullptr);
    // `mostly`: the right of this device, which cannot give more than it has; `mine`: that device is known as one of the writer's own already
    void set(crypto::projectkeys::Right mostly, bool mine);
    crypto::projectkeys::Right right() const; // None: nothing chosen yet

signals:
    void changed();

private:
    QRadioButton *m_own, *m_other;
    QCheckBox *m_letsIn;
};

// six digits, and whether the other device shows the same
class DigitsBox : public QWidget
{
    Q_OBJECT
public:
    explicit DigitsBox(QWidget *parent = nullptr);
    void show(const QString &otherDevice, const QString &code);

signals:
    void answered(bool same);

private:
    QLabel *m_text, *m_code;
    QPushButton *m_same, *m_differ;
};

class AskDialog : public QDialog
{
    Q_OBJECT
public:
    AskDialog(collab::KeyAccess *keys, const QString &uuid, const QString &device, QWidget *parent = nullptr);

private:
    void refresh();
    void allow();
    void fail(const QString &why);
    void done(int r) override;
    const collab::KeyAccess::Ask *find();

    QPointer<collab::KeyAccess> m_keys;
    const QString m_uuid, m_device;
    collab::KeyAccess::Ask m_ask;
    enum class Step { Question, Digits, Giving } m_step = Step::Question;
    QLabel *m_text, *m_hint, *m_note;
    WhoseBox *m_whose;
    DigitsBox *m_digits;
    QPushButton *m_allow, *m_refuse, *m_later;
};

class WaitDialog : public QDialog
{
    Q_OBJECT
public:
    WaitDialog(collab::KeyAccess *keys, const QString &uuid, QWidget *parent = nullptr);
    // the copy is whole (it was not opened by the Join window)
    void arrived(const QString &folder);

signals:
    void openProject(const QString &folder);

private:
    void refresh();
    void typeWords();
    void done(int r) override;

    QPointer<collab::KeyAccess> m_keys;
    const QString m_uuid;
    QString m_title, m_sheet, m_with, m_folder; // m_with: the device that the digits are compared with
    QLabel *m_text, *m_note;
    DigitsBox *m_digits;
    QPushButton *m_words, *m_again, *m_open, *m_close;
};

} // namespace accessui
} // namespace qb
