#pragma once
#include <QDir>
#include <QProcess>
#include <QStandardPaths>

// Older suites define QB_TEST_SOURCE_DIR as tests/ and newer ones as the repository root.
inline QString windowsDistributionFailure(const QString &group)
{
    QDir root(QStringLiteral(QB_TEST_SOURCE_DIR));
    if (root.dirName() == QStringLiteral("tests"))
        root.cdUp();
    QProcess process;
    process.setWorkingDirectory(root.absolutePath());
    process.setProcessChannelMode(QProcess::MergedChannels);
    QString pythonExe = QStandardPaths::findExecutable(QStringLiteral("python"));
    if (pythonExe.isEmpty())
        pythonExe = QStringLiteral("python3");
    process.start(pythonExe, {QStringLiteral("-I"), QStringLiteral("tests/windows_distribution.py"), group});
    if (!process.waitForFinished(60000))
        return process.errorString();
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0)
        return QStringLiteral("Distribution checks failed: ") + QString::fromUtf8(process.readAll()).left(1200);
    return {};
}
