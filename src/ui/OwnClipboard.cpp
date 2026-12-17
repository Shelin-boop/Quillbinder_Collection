#include "ui/OwnClipboard.h"

#include <QMimeData>
#include <QString>
#include <QStringList>
#include <QDebug>

namespace qb {
namespace ownclip {

#ifdef Q_OS_ANDROID
static QMimeData *&ownCopy()
{
    static QMimeData *m = nullptr;
    return m;
}
static QString clipText(const QMimeData *m)
{
    if (!m)
        return QString();
    // (the object character of a picture or figure does not survive Android's clipboard: S-T03, a figure cut and
    // pasted, run 43856407155)
    QString t = m->text();
    t.remove(QChar(0xFFFC));
    return t.simplified();
}
void keep(const QMimeData *md)
{
    auto *c = new QMimeData;
    for (const QString &f : md->formats())
        c->setData(f, md->data(f));
    delete ownCopy();
    ownCopy() = c;
}
const QMimeData *with(const QMimeData *source, bool atPaste)
{
    const QMimeData *own = ownCopy();
    const bool take = own && source && source != own && !source->hasFormat(QStringLiteral("application/x-quillbinder-text"))
                      && (source->hasText() || source->hasHtml()) && clipText(source) == clipText(own);
    if (atPaste) {
        // Android 0.93.2 (to-do item 35, S-T03: a figure cut and pasted did not come back): what Android's clipboard
        // gave at the paste and whether the program's own copy was taken, for the system test's log (logcat)
        auto about = [](const QMimeData *m) {
            if (!m)
                return QStringLiteral("none");
            QString t = m->text();
            const int all = int(t.size());
            t.remove(QChar(0xFFFC));
            return QStringLiteral("formats [%1], text %2 characters (%3 without U+FFFC), html %4 characters")
                .arg(m->formats().join(QStringLiteral(", ")))
                .arg(all)
                .arg(t.size())
                .arg(m->hasHtml() ? m->html().size() : 0);
        };
        qInfo().noquote() << QStringLiteral("clipboard: paste; Android's: %1; own copy: %2; %3")
                                 .arg(about(source), about(own),
                                      take ? QStringLiteral("the own copy is pasted")
                                           : QStringLiteral("the clipboard's content is pasted"));
    }
    return take ? own : source;
}
#else
void keep(const QMimeData *) {}
const QMimeData *with(const QMimeData *source, bool) { return source; }
#endif

} // namespace ownclip
} // namespace qb
