#pragma once
// 2.1: translating with DeepL, a service on the internet, in the place of the model on this computer. Off until the writer switches it
// on and enters a key of their own, from a paid DeepL API plan. What is described at developers.deepl.com, read 2026-12-23: POST /v2/translate
// and GET /v2/usage, the key in the header "Authorization: DeepL-Auth-Key ..."; a key of the free plan ends in ":fx" and has a server
// of its own. The helper takes no such key: on the free plan DeepL may keep the texts for good and train with them, and its terms connect
// translation programs to the paid plan only (the writer's decision of 2026-12-23).
//
// The key: the program keeps it where this device keeps its secrets (ToolApi.h, 1.7); here it is in memory only. It never stands in a
// setting, a status, an error or a log.
#include "Work.h"

#include <QObject>
#include <QUrl>

class QNetworkAccessManager;
class QNetworkReply;
class QNetworkRequest;

namespace tp {

// a key of the free plan: not taken, not kept and never sent anywhere
bool isFreeDeepLKey(const QString &key);
// a key the helper takes: made of what DeepL's keys are made of (letters, digits, "-" and ":"), and not one of the free plan
bool usableDeepLKey(const QString &key);
QUrl deepLServer();   // that of the paid plans (https), or in the checks TP_TEST_DEEPL_URL

class DeepL : public OnlineTranslator
{
public:
    explicit DeepL(const QString &key);
    QStringList translate(const Job &job, const CancelFlag &cancel, QString *error) override;

    // The body of a request (public for the checks).
    static QByteArray body(const Job &job);
    // What the writer reads about an answer that is none. The server's own words are not shown.
    static QString problem(int httpStatus, int networkError);
    static QNetworkRequest request(const QString &key, const QString &path);

private:
    QString m_key;
};

// Asks DeepL how many characters the plan has and how many are used, which shows whether the key is good; no text is sent. Main thread;
// the object deletes itself after done().
class DeepLUsage : public QObject
{
    Q_OBJECT
public:
    DeepLUsage(const QString &key, QObject *parent);
signals:
    void done(bool good, const QString &text);
};

} // namespace tp
