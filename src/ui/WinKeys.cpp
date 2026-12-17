#include "ui/WinKeys.h"

#include <QCoreApplication>
#include <QKeyEvent>
#include <QObject>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace qb {
namespace winkeys {

#ifdef Q_OS_WIN
namespace {

// (item 310) the character of Ctrl+Alt(+Shift)+key in the layout, asked of Windows itself (ToUnicodeEx with the key state of
// the two keys, bit 2 of the flags: the keyboard's state, dead keys included, stays as it is); a dead key counts as typing
// (*dead says so: Windows puts its accent on the next key, so the key press itself goes on unchanged)
QString ask(quint32 vk, quint32 scan, bool shift, HKL layout, bool *dead = nullptr)
{
    if (dead)
        *dead = false;
    if (vk == 0 || vk >= 256)
        return QString();
    BYTE state[256] = {};
    state[VK_CONTROL] = state[VK_LCONTROL] = 0x80;
    state[VK_MENU] = state[VK_LMENU] = 0x80;
    if (shift)
        state[VK_SHIFT] = state[VK_LSHIFT] = 0x80;
    if (GetKeyState(VK_CAPITAL) & 1)
        state[VK_CAPITAL] = 0x01;
    wchar_t buf[8] = {};
    const int n = ToUnicodeEx(vk, scan, state, buf, 8, 0x4, layout ? layout : GetKeyboardLayout(0));
    if (n == 0)
        return QString();
    if (dead)
        *dead = n < 0;
    const QString s = QString::fromWCharArray(buf, n < 0 ? 1 : qMin(n, 8));
    if (s.isEmpty() || s.at(0).unicode() < 0x20 || s.at(0).unicode() == 0x7f)
        return QString();
    return s;
}

class Filter : public QObject
{
public:
    using QObject::QObject;

protected:
    bool eventFilter(QObject *o, QEvent *e) override
    {
        if (e->type() != QEvent::ShortcutOverride && e->type() != QEvent::KeyPress)
            return false;
        auto *k = static_cast<QKeyEvent *>(e);
        const Qt::KeyboardModifiers m = k->modifiers();
        // the left Ctrl and Alt together; AltGr itself is Qt::GroupSwitchModifier since 0.90.4 (platform::qpaWithAltGr)
        if (!(m & Qt::ControlModifier) || !(m & Qt::AltModifier) || (m & (Qt::MetaModifier | Qt::GroupSwitchModifier)))
            return false;
        bool dead = false;
        const QString ch = ask(k->nativeVirtualKey(), k->nativeScanCode(), m & Qt::ShiftModifier, nullptr, &dead);
        if (ch.isEmpty())
            return false;
        if (e->type() == QEvent::ShortcutOverride) {
            // the key types: no shortcut of the program takes it
            k->accept();
            return true;
        }
        // a dead key (French Ctrl+Alt+2 for ~): no character yet, Windows gives the accented one with the next key
        if (dead)
            return false;
        // the key press goes on as AltGr's does: the character as text, the modifier of the AltGr key (the text controls take
        // it as typing), so the program's own editors type it as they type AltGr's characters
        QKeyEvent typed(QEvent::KeyPress, ch.at(0).toUpper().unicode(), Qt::GroupSwitchModifier | (m & Qt::ShiftModifier),
                        k->nativeScanCode(), k->nativeVirtualKey(), k->nativeModifiers(), ch, k->isAutoRepeat(), k->count());
        QCoreApplication::sendEvent(o, &typed);
        return true;
    }
};

} // namespace

void install(QObject *app)
{
    if (app)
        app->installEventFilter(new Filter(app));
}

QString typedWithCtrlAlt(quint32 virtualKey, quint32 scanCode, bool shift, quintptr layout)
{
    return ask(virtualKey, scanCode, shift, reinterpret_cast<HKL>(layout));
}

#else

void install(QObject *) {}

QString typedWithCtrlAlt(quint32, quint32, bool, quintptr) { return QString(); }

#endif

} // namespace winkeys
} // namespace qb
