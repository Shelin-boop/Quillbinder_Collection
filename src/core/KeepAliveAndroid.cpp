// Android 0.100.0 (to-do items 119 and 140): the foreground service of packaging/android/package/src/.../RecordService.java,
// started with the first reason to keep running (a recording of Speech Transcription) and stopped with the last one. Its
// notification names what runs; a tap brings Quillbinder to the front.
#include "core/KeepAlive.h"

#include <QCoreApplication>
#include <QDebug>
#include <QJniObject>
#include <QtCore/qnativeinterface.h>

namespace qb {
namespace keepalive {

void platformChanged(bool anyReason, const QStringList &reasons)
{
    const QJniObject context = QNativeInterface::QAndroidApplication::context();
    if (!context.isValid()) {
        qWarning() << "keepalive: no Android context" << reasons;
        return;
    }
    const QString title = QCoreApplication::translate("qb::keepalive", "Quillbinder is recording");
    const QString text = QCoreApplication::translate("qb::keepalive", "Speech Transcription goes on with the screen off. Tap to open Quillbinder.");
    // (audit ANDROIDPKG-1) the microphone's service type only while a reason records from the microphone; a file being
    // transcribed keeps the app running as a data job
    const bool microphone = reasons.contains(QStringLiteral("recording"));
    QJniObject::callStaticMethod<void>("io/github/shelin_boop/quillbinder/RecordService", "set",
                                       "(Landroid/content/Context;ZZLjava/lang/String;Ljava/lang/String;)V", context.object(),
                                       jboolean(anyReason), jboolean(microphone), QJniObject::fromString(title).object<jstring>(),
                                       QJniObject::fromString(text).object<jstring>());
    qInfo() << "keepalive:" << (anyReason ? "on" : "off") << reasons;
}

} // namespace keepalive
} // namespace qb
