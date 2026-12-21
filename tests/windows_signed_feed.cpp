#include "core/UpdateCheck.h"
#include <QCoreApplication>
#include <cstdio>

#if !defined(Q_OS_WIN) || defined(QB_TEST_SWITCHES)
#error This check requires production Windows settings
#endif

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    using namespace qb::updates;
    const QByteArray json = qgetenv("FIXTURE");
    const QByteArray encoded = qgetenv("FEED_SIGNATURE");
    const QByteArray sig = QByteArray::fromBase64(encoded);
    Feed feed;
    QString error;
    if (sig.size() != 64 || !readFeed(json, sig, &feed, &error)
        || !readFeed(json, encoded + '\n', &feed, &error))
        return 1;
    std::puts("PASS trusted raw and Base64 signatures");
    QByteArray changed = json;
    changed.replace("0.109.0", "0.999.0");
    QByteArray wrong = sig;
    wrong[0] = char(sig.at(0) ^ 1);
    if (changed == json || readFeed(changed, sig, nullptr, &error)
        || readFeed(json, wrong, nullptr, &error) || readFeed(json, {}, nullptr, &error))
        return 2;
    std::puts("PASS changed feed, changed signature and unsigned feed rejected");
    Installed here;
    here.appVersion = QStringLiteral("0.108.0");
    here.runtime = QStringLiteral("win64-qt6.12-msvc-r2");
    const auto offers = offersFor(feed, systemName(), here);
    if (offers.size() != 1 || offers.first().kind != Offer::Kind::NewSetup
        || offers.first().file.name != QStringLiteral("Quillbinder-0.109.0-full-windows-x64-setup.exe")
        || offers.first().file.url != QStringLiteral("https://verification.invalid/setup.exe"))
        return 3;
    here.appVersion = QStringLiteral("0.109.0");
    if (!offersFor(feed, systemName(), here).isEmpty())
        return 4;
    std::puts("PASS full Windows installer offered only to older version");
    return 0;
}
