#include "ui/DictionaryOffer.h"

#include "core/Addons.h"
#include "ui/AiDownloads.h"
#include "ui/Ask.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QMessageBox>
#include <QProgressDialog>
#include <QPushButton>

namespace qb {
namespace dictoffer {

namespace {
QString dtr(const char *s) { return QCoreApplication::translate("qb::dictoffer", s); }
} // namespace

bool offer(QWidget *parent, const dictionaries::Entry &e)
{
    if (dictionaries::switchedOff(e.id)) {   // audit BUILTIN-7: it is not "not downloaded"; the choice switches it on
        if (ask::question(parent, dtr(QT_TRANSLATE_NOOP("qb::dictoffer", "Spelling Dictionary")),
                          dtr(QT_TRANSLATE_NOOP("qb::dictoffer", "The %1 dictionary is switched off in the Add-on Manager. Switch it on?")).arg(dictionaries::languageName(e)),
                          QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes) != QMessageBox::Yes)
            return false;
        QString why;
        if (!addons::setEnabled(e.id, true, &why)) {
            QMessageBox::warning(parent, dtr(QT_TRANSLATE_NOOP("qb::dictoffer", "Spelling Dictionary")), why);
            return false;
        }
        return true;
    }
    if (dictionaries::installed(e.id))
        return true;
    if (ask::question(parent, dtr(QT_TRANSLATE_NOOP("qb::dictoffer", "Spelling Dictionary")), dictionaries::question(e),
                      QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes) != QMessageBox::Yes)
        return false;
    AiDownloads &d = AiDownloads::instance();
    if (d.busy()) {
        QMessageBox::information(parent, dtr(QT_TRANSLATE_NOOP("qb::dictoffer", "Spelling Dictionary")), dtr(QT_TRANSLATE_NOOP("qb::dictoffer", "Another download is running.")));
        return false;
    }
    QProgressDialog dlg(dtr(QT_TRANSLATE_NOOP("qb::dictoffer", "Downloading the %1 dictionary...")).arg(dictionaries::languageName(e)), dtr(QT_TRANSLATE_NOOP("qb::dictoffer", "Cancel")), 0, 0, parent);
    dlg.setObjectName(QStringLiteral("dictionaryDownload"));
    dlg.setWindowTitle(dtr(QT_TRANSLATE_NOOP("qb::dictoffer", "Spelling Dictionary")));
    dlg.setWindowModality(Qt::WindowModal);
    dlg.setMinimumDuration(0);
    QEventLoop loop;
    bool ok = false;
    QString message;
    bool done = false;
    const QString id = e.id;
    QObject::connect(&d, &AiDownloads::progress, &dlg, [&dlg, id](const QString &what, qint64 got, qint64 total) {
        if (what != id)
            return;
        dlg.setMaximum(total > 0 ? int(qMin<qint64>(total / 1000, 1 << 30)) : 0);
        dlg.setValue(total > 0 ? int(qMin<qint64>(got / 1000, 1 << 30)) : 0);
    });
    QObject::connect(&d, &AiDownloads::finished, &loop, [&](const QString &what, bool good, const QString &text) {
        if (what != id)
            return;
        ok = good;
        message = text;
        done = true;
        loop.quit();
    });
    QObject::connect(&dlg, &QProgressDialog::canceled, &d, [&d] { d.cancel(); });
    d.installEngine(e.id);
    if (!done) {
        dlg.show();
        loop.exec();
    }
    const bool cancelled = dlg.wasCanceled();
    dlg.reset();
    if (!ok && !dictionaries::installed(e.id)) {
        if (!cancelled && !message.isEmpty())
            QMessageBox::warning(parent, dtr(QT_TRANSLATE_NOOP("qb::dictoffer", "Spelling Dictionary")), message);
        return false;
    }
    return dictionaries::installed(e.id);
}

bool offerForSpell(QWidget *parent, const QString &spell)
{
    const dictionaries::Entry *e = dictionaries::forSpell(spell);
    return !e || offer(parent, *e);
}

bool offerSwitchSpelling(QWidget *parent, const dictionaries::Entry &e, const QString &currentSpell)
{
    return ask::question(parent, dtr(QT_TRANSLATE_NOOP("qb::dictoffer", "Spelling Dictionary")),
                         dtr(QT_TRANSLATE_NOOP("qb::dictoffer", "Check the spelling of your texts in %1 from now on? If not, they are still checked in %2."))
                             .arg(dictionaries::languageName(e), currentSpell),
                         QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
        == QMessageBox::Yes;
}

} // namespace dictoffer
} // namespace qb
