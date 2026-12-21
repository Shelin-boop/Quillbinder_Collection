// The system test's own cases of Windows 0.100.0 (the Windows run's plan, section 6):
//   W-E01  the passphrase kept by Windows' Credential Manager: the program's key store writes it, reads it back, and
//          removes it, and Windows' own tool (cmdkey) shows it while it is there
//   W-G01  Gpg4win's gpg.exe (the GnuPG that Kleopatra uses on Windows) opens an encrypted backup and a project's text with
//          the recovery key alone: S-Z04 with that gpg.exe first on the PATH
// Both say SKIP on Linux (plat::notOnThisPlatform).
#include "cs.h"

#include "core/crypto/KeyStore.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>

namespace cs {

namespace qc = qb::crypto;

namespace {
QString cmdkeyList()
{
    QProcess p;
    p.start(QStringLiteral("cmdkey"), {QStringLiteral("/list")});
    p.waitForFinished(30000);
    return QString::fromLocal8Bit(p.readAllStandardOutput());
}

// Gpg4win's GnuPG: the 64-bit and the older 32-bit place
QString gpg4winBin()
{
    for (const QString &d : {qEnvironmentVariable("ProgramFiles") + QStringLiteral("/GnuPG/bin"),
                             qEnvironmentVariable("ProgramFiles(x86)") + QStringLiteral("/GnuPG/bin")})
        if (QFileInfo::exists(d + QStringLiteral("/gpg.exe")))
            return QDir::fromNativeSeparators(d);
    return QString();
}
} // namespace

void caseWE01()
{
    qc::KeyStore &ks = qc::KeyStore::system();
    fact(QStringLiteral("W-E01 key store"), ks.name());
    const QString entry = QStringLiteral("Quillbinder system test W-E01 %1").arg(QDateTime::currentMSecsSinceEpoch());
    const QByteArray secret("a passphrase for W-E01, with letters outside ASCII: \xc3\xa4\xc3\xb6\xc3\xbc \xc3\x9f");
    QString err;
    step(QStringLiteral("written"));
    check(ks.write(entry, secret, &err) == qc::KeyStore::Status::Ok, QStringLiteral("the key store takes a passphrase"), err);
    QByteArray back;
    check(ks.read(entry, &back, &err) == qc::KeyStore::Status::Ok && back == secret, QStringLiteral("it reads the same bytes back"), err);
    check(cmdkeyList().contains(entry), QStringLiteral("Windows' Credential Manager holds it (cmdkey /list names it)"));
    step(QStringLiteral("removed"));
    check(ks.remove(entry, &err) == qc::KeyStore::Status::Ok, QStringLiteral("it is removed"), err);
    back.clear();
    check(ks.read(entry, &back, &err) == qc::KeyStore::Status::NotFound && back.isEmpty(), QStringLiteral("... and is no longer found"), err);
    check(!cmdkeyList().contains(entry), QStringLiteral("... and no longer in the Credential Manager"));
}

void caseWG01()
{
    // The Actions runner uses the native binaries extracted from the pinned,
    // hash- and signature-checked Gpg4win bundle. Keep installed discovery for
    // normal runs and distinguish these two environments in the evidence.
    const QString portable = QDir::fromNativeSeparators(qEnvironmentVariable("QB_NATIVE_GPG"));
    const QString bin = portable.isEmpty() ? gpg4winBin() : portable;
    fact(QStringLiteral("W-G01 runtime"), portable.isEmpty() ? QStringLiteral("installed") : QStringLiteral("extracted"));
    check(!bin.isEmpty() && QFileInfo::exists(bin + QStringLiteral("/gpg.exe")), QStringLiteral("native Gpg4win executable present"));
    if (bin.isEmpty())
        return;
    QProcess v;
    v.start(bin + QStringLiteral("/gpg.exe"), {QStringLiteral("--version")});
    check(v.waitForFinished(30000) && v.exitStatus() == QProcess::NormalExit && v.exitCode() == 0, QStringLiteral("Gpg4win reports its version"));
    fact(QStringLiteral("W-G01 gpg"), QString::fromUtf8(v.readAllStandardOutput()).section(QLatin1Char('\n'), 0, 0).trimmed());
    // S-Z04 starts "gpg" by name: with Gpg4win's folder first on the PATH it is that gpg.exe
    const QByteArray path = qgetenv("PATH");
    qputenv("PATH", QDir::toNativeSeparators(bin).toLocal8Bit() + ';' + path);
    check(QDir::fromNativeSeparators(QStandardPaths::findExecutable(QStringLiteral("gpg"))).startsWith(bin, Qt::CaseInsensitive),
          QStringLiteral("(gpg is Gpg4win's on the PATH)"), QStandardPaths::findExecutable(QStringLiteral("gpg")));
    caseSZ04();
    qputenv("PATH", path);
}

} // namespace cs
