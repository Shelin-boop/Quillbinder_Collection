#include "DeepL.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QThread>
#include <QTimer>

#include <memory>

namespace tp {

namespace {

QString tr(const char *text)
{
    return QCoreApplication::translate("tp::DeepL", text);
}

// DeepL asks for another try later (too many requests, a server that is busy): these and no others are worth one
bool passing(int status)
{
    return status == 429 || status == 529 || status == 500 || status == 502 || status == 503 || status == 504;
}

QString languageOf(const QString &code, bool target)
{
    return target && code == QLatin1String("en") ? QStringLiteral("EN-US") : code.toUpper();
}

} // namespace

bool isFreeDeepLKey(const QString &key)
{
    return key.trimmed().endsWith(QLatin1String(":fx"));
}

bool looksLikeDeepLKey(const QString &key)
{
    static const QRegularExpression re(QStringLiteral("^[A-Za-z0-9-]{20,100}(:[A-Za-z0-9]{1,10})?$"));
    return re.match(key.trimmed()).hasMatch();
}

QUrl deepLServer(const QString &key)
{
#ifdef TP_TEST_SWITCHES
    if (qEnvironmentVariableIsSet("TP_TEST_DEEPL_URL"))   // test builds only
        return QUrl(qEnvironmentVariable("TP_TEST_DEEPL_URL"));
#endif
    return QUrl(isFreeDeepLKey(key) ? QStringLiteral("https://api-free.deepl.com") : QStringLiteral("https://api.deepl.com"));
}

DeepL::DeepL(const QString &key)
    : m_key(key.trimmed())
{
}

QNetworkRequest DeepL::request(const QString &key, const QString &path)
{
    QUrl url = deepLServer(key);
    url.setPath(path);
    QNetworkRequest q(url);
    q.setRawHeader("Authorization", "DeepL-Auth-Key " + key.trimmed().toLatin1());
    q.setHeader(QNetworkRequest::ContentTypeHeader, QByteArrayLiteral("application/json"));
    q.setHeader(QNetworkRequest::UserAgentHeader, QByteArrayLiteral("Quillbinder Translation Helper"));
    // (the key goes to this server and to no other)
    q.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    q.setTransferTimeout(60000);   // (without a byte: a long text takes DeepL a while)
    return q;
}

QByteArray DeepL::body(const Job &job)
{
    QJsonObject o;
    o.insert(QStringLiteral("text"), QJsonArray::fromStringList(job.texts));
    o.insert(QStringLiteral("source_lang"), languageOf(job.from, false));
    o.insert(QStringLiteral("target_lang"), languageOf(job.to, true));
    if (!job.context.isEmpty())
        o.insert(QStringLiteral("context"), job.context);
    // (a sentence that begins with a small letter or ends without a period stays that way)
    o.insert(QStringLiteral("preserve_formatting"), true);
    o.insert(QStringLiteral("model_type"), QStringLiteral("quality_optimized"));
    // formal: "Sie", informal: "du"; a language without the difference (English) is translated as usual
    if (job.tone == QLatin1String("formal"))
        o.insert(QStringLiteral("formality"), QStringLiteral("prefer_more"));
    else if (job.tone == QLatin1String("informal"))
        o.insert(QStringLiteral("formality"), QStringLiteral("prefer_less"));
    return QJsonDocument(o).toJson(QJsonDocument::Compact);
}

QString DeepL::problem(int status, int networkError)
{
    switch (status) {
    case 401:
    case 403:
        return tr("DeepL does not accept the key. Check it in File > Options > Translation Helper.");
    case 456:
        return tr("The characters of your DeepL plan are used up.");
    case 413:
        return tr("The text is too long for DeepL. Translate it in parts.");
    default:
        break;
    }
    if (passing(status))
        return tr("DeepL is busy. Try again in a while.");
    if (status > 0)
        return tr("DeepL answered with the error %1.").arg(status);
    if (networkError == QNetworkReply::SslHandshakeFailedError)
        return tr("No secure connection to DeepL could be made.");
    if (networkError == QNetworkReply::OperationCanceledError || networkError == QNetworkReply::TimeoutError)
        return tr("DeepL did not answer in time.");
    return tr("DeepL cannot be reached. Is this computer connected to the internet?");
}

QStringList DeepL::translate(const Job &job, const CancelFlag &cancel, QString *error)
{
    const auto stopped = [&cancel] { return cancel && cancel->load(); };
    const QByteArray data = body(job);
    if (error)
        error->clear();
    // (everything here belongs to the worker's thread, and nothing of the network stays behind: no cache, no cookies)
    QNetworkAccessManager net;
    QString why;
    for (int attempt = 0; attempt < 4 && !stopped(); ++attempt) {
        QEventLoop loop;
        QTimer watch;   // a job that was stopped lets go of the connection
        watch.setInterval(50);
        std::unique_ptr<QNetworkReply> reply(net.post(request(m_key, QStringLiteral("/v2/translate")), data));
        QObject::connect(reply.get(), &QNetworkReply::finished, &loop, &QEventLoop::quit);
        QObject::connect(&watch, &QTimer::timeout, reply.get(), [&] {
            if (stopped())
                reply->abort();
        });
        watch.start();
        if (!reply->isFinished())
            loop.exec();
        watch.stop();
        if (stopped())
            return {};
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status == 200 && reply->error() == QNetworkReply::NoError) {
            QStringList out;
            const QJsonArray all = QJsonDocument::fromJson(reply->readAll()).object().value(QLatin1String("translations")).toArray();
            for (const QJsonValue &v : all)
                out << v.toObject().value(QLatin1String("text")).toString();
            if (out.size() == job.texts.size())
                return out;
            why = tr("DeepL's answer could not be read.");
            break;
        }
        why = problem(status == 200 ? 0 : status, reply->error());
        if (!passing(status) || attempt == 3)
            break;
        // another try: after the time DeepL names, else after 1, 2 and 4 seconds and a little more
        const int named = reply->rawHeader("Retry-After").toInt();
        if (named > 20)
            break;
        const int wait = named > 0 ? named * 1000 : (1000 << attempt) + int(QRandomGenerator::global()->bounded(400));
        QElapsedTimer t;
        t.start();
        while (t.elapsed() < wait && !stopped())
            QThread::msleep(20);
    }
    if (error && !stopped())
        *error = why;
    return {};
}

DeepLUsage::DeepLUsage(const QString &key, QObject *parent)
    : QObject(parent)
{
    auto *net = new QNetworkAccessManager(this);
    QNetworkReply *reply = net->get(DeepL::request(key, QStringLiteral("/v2/usage")));
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QJsonObject o = QJsonDocument::fromJson(reply->readAll()).object();
        if (status == 200 && o.contains(QLatin1String("character_count"))) {
            const qint64 used = o.value(QLatin1String("character_count")).toInteger(), most = o.value(QLatin1String("character_limit")).toInteger();
            const QLocale l;
            // (a paid plan without a limit names a very large number)
            emit done(true, most > 0 && most < 100000000000LL
                                ? tp::tr("The key works: %1 of %2 characters used.").arg(l.toString(used), l.toString(most))
                                : tp::tr("The key works: %1 characters used.").arg(l.toString(used)));
        } else {
            emit done(false, status == 200 ? tp::tr("DeepL's answer could not be read.") : DeepL::problem(status, reply->error()));
        }
        deleteLater();
    });
}

} // namespace tp
