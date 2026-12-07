// 1.0 (card N4): the tablet reads the QR code of a Live Sync invitation with its camera (Qt Multimedia, which the APK carries
// for Speech Transcription). The camera permission is asked for at the first scan (Qt's permission API); without a camera, or
// without the permission, the writer pastes the code. The frames are read by ZXing-C++ (ui/QrCode.h, qr::readFrame).
#include "android/Mobile.h"

#include "core/collab/JoinCode.h"
#include "ui/LiveSyncControl.h"
#include "ui/QrCode.h"

#include <QApplication>
#include <QCamera>
#include <QDialog>
#include <QElapsedTimer>
#include <QLabel>
#include <QMediaCaptureSession>
#include <QMediaDevices>
#include <QMessageBox>
#include <QPermissions>
#include <QPointer>
#include <QPushButton>
#include <QVBoxLayout>
#include <QVideoFrame>
#include <QVideoSink>

namespace qb {
namespace mobile {

namespace {

void tell(QWidget *parent, const QString &text)
{
    auto *box = new QMessageBox(QMessageBox::Information, QCoreApplication::translate("MobileScan", "Scan QR Code"), text, QMessageBox::Ok, parent);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->show();
}

void openScanner(QWidget *parent, std::function<void(const QString &)> done)
{
    if (QMediaDevices::videoInputs().isEmpty()) {
        tell(parent, QCoreApplication::translate("MobileScan", "This tablet has no camera. Paste the code instead."));
        done(QString());
        return;
    }
    auto *dlg = new QDialog(parent);
    dlg->setObjectName(QStringLiteral("qrScanner"));
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->setWindowTitle(QCoreApplication::translate("MobileScan", "Scan QR Code"));
    auto *v = new QVBoxLayout(dlg);
    auto *note = new QLabel(QCoreApplication::translate("MobileScan", "Hold the QR code of the invitation in front of the camera."), dlg);
    note->setWordWrap(true);
    v->addWidget(note);
    auto *view = new QLabel(dlg);
    view->setMinimumSize(320, 240);
    view->setAlignment(Qt::AlignCenter);
    v->addWidget(view, 1);
    auto *cancel = new QPushButton(QCoreApplication::translate("MobileScan", "Cancel"), dlg);
    cancel->setMinimumHeight(48);
    v->addWidget(cancel);
    auto *camera = new QCamera(QMediaDevices::defaultVideoInput(), dlg);
    auto *session = new QMediaCaptureSession(dlg);
    auto *sink = new QVideoSink(dlg);
    session->setCamera(camera);
    session->setVideoSink(sink);
    auto finished = std::make_shared<bool>(false);
    auto finish = [dlg, camera, done, finished](const QString &code) {
        if (*finished)
            return;
        *finished = true;
        camera->stop();
        done(code);
        dlg->close();
    };
    auto *clock = new QElapsedTimer;
    clock->start();
    QObject::connect(dlg, &QObject::destroyed, [clock] { delete clock; });
    QObject::connect(sink, &QVideoSink::videoFrameChanged, dlg, [view, finish, clock](const QVideoFrame &frame) {
        if (clock->elapsed() < 250) // (about four frames a second are enough, and the tablet stays cool)
            return;
        clock->restart();
        const QImage img = frame.toImage();
        if (img.isNull())
            return;
        view->setPixmap(QPixmap::fromImage(img.scaled(view->size(), Qt::KeepAspectRatio)));
        const QString text = qr::readFrame(img);
        if (collab::parseJoinCode(text, nullptr))
            finish(text);
    });
    QObject::connect(cancel, &QPushButton::clicked, dlg, [finish] { finish(QString()); });
    QObject::connect(dlg, &QDialog::rejected, dlg, [finish] { finish(QString()); });
    QObject::connect(camera, &QCamera::errorOccurred, dlg, [dlg, note](QCamera::Error, const QString &) {
        note->setText(QCoreApplication::translate("MobileScan", "The camera cannot be used now. Close this window and paste the code instead."));
        Q_UNUSED(dlg)
    });
    dlg->resize(parent ? parent->size() * 0.8 : QSize(640, 480));
    dlg->show();
    camera->start();
}

} // namespace

void installQrScanner()
{
    livesync::setQrScanner([](QWidget *parent, std::function<void(const QString &)> done) {
        QCameraPermission perm;
        QPointer<QWidget> p = parent;
        switch (qApp->checkPermission(perm)) {
        case Qt::PermissionStatus::Granted:
            openScanner(parent, done);
            break;
        case Qt::PermissionStatus::Undetermined:
            qApp->requestPermission(perm, qApp, [p, done](const QPermission &answer) {
                if (answer.status() == Qt::PermissionStatus::Granted)
                    openScanner(p, done);
                else
                    done(QString());
            });
            break;
        default:
            tell(parent, QCoreApplication::translate("MobileScan", "Quillbinder may not use the camera (Android's settings, Apps, "
                                                                   "Quillbinder, Permissions). Paste the code instead."));
            done(QString());
            break;
        }
    });
}

} // namespace mobile
} // namespace qb
