// Quillbinder: what must be in no picture of the screen (see Mobile.h, keepOutOfPictures). Android 0.114.0.
#include "android/Mobile.h"

#include <QJniObject>
#include <QLoggingCategory>
#include <QPointer>
#include <QTimer>
#include <QVariant>
#include <QWidget>
#include <QtCore/qcoreapplication_platform.h>

Q_LOGGING_CATEGORY(lcSecret, "qb.tablet")

namespace qb {
namespace mobile {

namespace {
constexpr int kLook = 400;           // (ms between two looks whether the words are still on the screen)
constexpr int kFlagSecure = 0x2000;  // android.view.WindowManager.LayoutParams.FLAG_SECURE

// On Android's own thread, behind everything Qt has sent there so far. A window that opens is drawn after it: its show event comes before its view is made.
void tellAndroid(bool secret)
{
    (void)QNativeInterface::QAndroidApplication::runOnAndroidMainThread([secret]() -> QVariant {
        const QJniObject activity(QNativeInterface::QAndroidApplication::context());
        const QJniObject window = activity.isValid() ? activity.callObjectMethod("getWindow", "()Landroid/view/Window;") : QJniObject();
        if (window.isValid())
            window.callMethod<void>(secret ? "addFlags" : "clearFlags", "(I)V", jint(kFlagSecure));
        return {};
    });
    qCInfo(lcSecret, "tablet: pictures of the screen are %s", secret ? "kept from the words" : "allowed again");
}

class Secrets : public QObject
{
public:
    explicit Secrets(QObject *parent) : QObject(parent)
    {
        m_timer.setInterval(kLook);
        connect(&m_timer, &QTimer::timeout, this, [this] { look(); });
    }
    void add(QWidget *w)
    {
        if (!m_shown.contains(w))
            m_shown << w;
        m_gone = 0;
        if (!m_timer.isActive()) {
            tellAndroid(true);
            m_timer.start();
        }
    }

private:
    // The words are gone when nothing with them is there any more at two looks: what the screen showed last goes a moment after its window
    void look()
    {
        m_shown.removeIf([](const QPointer<QWidget> &w) { return !w || !w->isVisible(); });
        m_gone = m_shown.isEmpty() ? m_gone + 1 : 0;
        if (m_gone < 2)
            return;
        m_timer.stop();
        m_gone = 0;
        tellAndroid(false);
    }

    QList<QPointer<QWidget>> m_shown;
    QTimer m_timer;
    int m_gone = 0;
};
} // namespace

void keepOutOfPictures(QWidget *w)
{
    static Secrets *secrets = new Secrets(qApp);
    secrets->add(w);
}

} // namespace mobile
} // namespace qb
