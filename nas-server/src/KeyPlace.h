#pragma once
// Reads the key file from the other device of the home network where it lies (0.112.0): from a shared folder (SMB, what Windows, a NAS, and
// most routers with a USB port speak) or from a web address (http). The server does it by itself, so nothing has to be connected with the
// container. Shared folders are read by smbclient of Ubuntu's Samba, as a process of its own: what an unknown device answers is taken
// apart outside the program that holds the keys, and Samba gets its security updates with every new image.
#include "LockBox.h"

#include <QByteArray>
#include <QObject>
#include <QPointer>
#include <QTimer>

class QNetworkAccessManager;
class QNetworkReply;
class QProcess;

namespace qbns {

class KeyPlace : public QObject
{
    Q_OBJECT
public:
    enum class Result {
        Read,       // here is the file
        NoAddress,  // the address is not one of the two kinds
        NotAtHome,  // it leads out of the home network
        NotReached, // the other device does not answer (it is switched off, or the name is wrong)
        NotLetIn,   // it does not take the name and the password
        NoFile,     // it answers, and has no such folder or file
        Failed
    };
    Q_ENUM(Result)
    explicit KeyPlace(QObject *parent = nullptr);
    ~KeyPlace() override;

    // "smb://device/share/folder/file", "\\device\share\folder\file" and "//device/share/file" are the same; http://device/file
    struct Parts {
        enum Kind { None, Smb, Http, Local } kind = None;
        QString host, share, path; // Smb; the path with "/"
        QString address;           // as it is kept
    };
    static Parts parse(const QString &address);
    static Result check(const Parts &p); // Read = nothing speaks against it

    // one at a time: a reading that runs is given up. Then done(), always, after half a minute at most, never from inside this call.
    void read(const LockBox::Place &place);
    bool isReading() const { return m_running; }
    void stop();

signals:
    void done(qbns::KeyPlace::Result result, const QByteArray &content);

private:
    void end(Result r, const QByteArray &content = QByteArray());
    void readSmb(const Parts &p, const LockBox::Place &place);
    void readHttp(const Parts &p, const LockBox::Place &place);
    QNetworkAccessManager *m_net = nullptr;
    QPointer<QProcess> m_process;
    QPointer<QNetworkReply> m_reply;
    QTimer m_limit;
    bool m_running = false;
};

} // namespace qbns
