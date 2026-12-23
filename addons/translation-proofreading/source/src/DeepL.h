#pragma once
// 2.1: translating with DeepL, a service on the internet, in the place of the model on this computer. Off until the writer switches it
// on and enters a key of their own (a DeepL API plan). What is described at developers.deepl.com, read 2026-12-23: POST /v2/translate
// and GET /v2/usage, the key in the header "Authorization: DeepL-Auth-Key ..."; a key of the free plan ends in ":fx" and has a server
// of its own.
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

// a key of the free plan: DeepL may keep and use the texts it gets with it (what the options page says about it)
bool isFreeDeepLKey(const QString &key);
// what DeepL's keys are made of (letters, digits, "-" and ":"): anything else cannot be a key, and is not sent
bool looksLikeDeepLKey(const QString &key);
QUrl deepLServer(const QString &key);   // https, or in the checks TP_TEST_DEEPL_URL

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
