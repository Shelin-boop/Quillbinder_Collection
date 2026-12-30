#include "ui/AboutDialog.h"

#include "AppInfo.h"
#include "compile/PluginManager.h"
#include "core/AiCatalog.h"
#include "tools/ToolApi.h"
#include "ui/LicensesDialog.h"
#include "ui/MainWindow.h"
#include "ui/ToolHost.h"
#include "ui/WindowCare.h"

#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QSizePolicy>
#include <QRegularExpression>
#include <QScrollBar>
#include <QTabWidget>
#include <QTextBrowser>
#include <QTimer>
#include <QVBoxLayout>

namespace qb {
namespace aboutdialog {

namespace {

// the texts of this window; the long explanations that settings pages used to carry keep their translation context
// (their entries in the translation files stay where they were)
QString T(const char *context, const char *source) { return QCoreApplication::translate(context, source); }
QString mine(const char *source) { return QCoreApplication::translate("qb::aboutdialog", source); }

QString esc(const QString &s) { return s.toHtmlEscaped(); }

QString paragraph(const QString &text) { return QStringLiteral("<p>") + esc(text) + QStringLiteral("</p>"); }

QString heading(const QString &part, const QString &title)
{
    return QStringLiteral("<a name=\"%1\"></a><h3>%2</h3>").arg(part, esc(title));
}

QString mb(int n)
{
    return n >= 1000 ? mine(QT_TRANSLATE_NOOP("qb::aboutdialog", "%1 GB")).arg(QLocale().toString(n / 1000.0, 'f', 1)) : mine(QT_TRANSLATE_NOOP("qb::aboutdialog", "%1 MB")).arg(n);
}

// one model: its title, what it does, its license (a link to the license text), who made it, the size and the languages
QString modelEntry(const ai::CatalogModel &m)
{
    QString html = QStringLiteral("<p><b>%1</b>").arg(esc(m.title));
    if (!m.summary.isEmpty())
        html += QStringLiteral("<br>") + esc(m.summary);
    if (!m.license.isEmpty()) {
        const QString lic = m.licenseUrl.isEmpty() ? esc(m.license)
                                                   : QStringLiteral("<a href=\"%1\">%2</a>").arg(esc(m.licenseUrl), esc(m.license));
        html += QStringLiteral("<br>") + mine(QT_TRANSLATE_NOOP("qb::aboutdialog", "License: %1")).arg(lic);
        if (m.nonCommercial)
            html += QStringLiteral(" (") + mine(QT_TRANSLATE_NOOP("qb::aboutdialog", "non-commercial use only")) + QLatin1Char(')');
    }
    if (!m.credit.isEmpty())
        html += QStringLiteral("<br>") + mine(QT_TRANSLATE_NOOP("qb::aboutdialog", "Made by: %1")).arg(esc(m.credit));
    QStringList facts;
    if (m.sizeMB > 0)
        facts << mine(QT_TRANSLATE_NOOP("qb::aboutdialog", "download %1")).arg(mb(m.sizeMB));
    if (m.memoryMB > 0)
        facts << mine(QT_TRANSLATE_NOOP("qb::aboutdialog", "memory in use about %1")).arg(mb(m.memoryMB));
    if (!m.languages.isEmpty() && m.languages.value(0) != QLatin1String("*"))
        facts << mine(QT_TRANSLATE_NOOP("qb::aboutdialog", "languages: %1")).arg(m.languages.join(QStringLiteral(", ")));
    if (!facts.isEmpty())
        html += QStringLiteral("<br>") + esc(facts.join(QStringLiteral("; ")));
    return html + QStringLiteral("</p>");
}

// which part of the tab a catalog model belongs to
QString partOf(const ai::CatalogModel &m)
{
    if (m.is(QStringLiteral("tts")) || m.is(QStringLiteral("voicepack")) || m.is(QStringLiteral("stylepack")))
        return partReadAloud();
    if (m.is(QStringLiteral("asr")))
        return partSpeech();
    if (m.is(QStringLiteral("handwriting")) || m.is(QStringLiteral("wordlist")))
        return partHandwriting();
    return partGeneral();
}

QString modelsOf(const QString &part)
{
    QString html;
    for (const ai::CatalogModel &m : ai::Catalog::builtIn().models)
        if (partOf(m) == part)
            html += modelEntry(m);
    return html;
}

// a tool's license text (plain lines) as HTML: the first line and lines without "- " in bold, "- " lines as a list, web
// addresses as links
QString licenseHtml(const QString &text)
{
    static const QRegularExpression url(QStringLiteral("https?://[^\\s)<]+"));
    QString html;
    bool inList = false;
    bool first = true;
    auto closeList = [&] {
        if (inList)
            html += QStringLiteral("</ul>");
        inList = false;
    };
    for (const QString &raw : text.split(QLatin1Char('\n'))) {
        if (raw.trimmed().isEmpty()) {
            closeList();
            continue;
        }
        QString line = esc(raw.trimmed());
        line.replace(url, QStringLiteral("<a href=\"\\0\">\\0</a>"));
        if (raw.startsWith(QStringLiteral("- "))) {
            if (!inList)
                html += QStringLiteral("<ul>");
            inList = true;
            html += QStringLiteral("<li>") + line.mid(2) + QStringLiteral("</li>");
        } else {
            closeList();
            html += first ? QStringLiteral("<p><b>%1</b></p>").arg(line) : QStringLiteral("<p><i>%1</i></p>").arg(line);
        }
        first = false;
    }
    closeList();
    return html;
}

QString translationLicenses()
{
    for (tools::ToolInterface *t : compile::PluginManager::instance().tools())
        if (t->id() == QLatin1String("translation-proofreading"))
            if (tools::ToolLicenses *l = toolhost::Host::licenses(t))
                return licenseHtml(l->licenseText());
    return paragraph(mine(QT_TRANSLATE_NOOP("qb::aboutdialog", "Translation Helper is switched off or missing. Its licenses are listed here when it is on.")));
}

} // namespace

QString aiModelsHtml()
{
    QString h;
    h += QStringLiteral("<h2>") + esc(mine(QT_TRANSLATE_NOOP("qb::aboutdialog", "AI models"))) + QStringLiteral("</h2>");
    h += paragraph(mine(QT_TRANSLATE_NOOP("qb::aboutdialog", "The AI functions run their models on this computer. Nothing leaves it except the download of a model "
                        "that you choose. Every model has its own license; the models, their licenses and the details that "
                        "the settings pages leave out are listed here.")));

    // ---- all AI functions
    h += heading(partGeneral(), mine(QT_TRANSLATE_NOOP("qb::aboutdialog", "All AI functions")));
    h += paragraph(T("qb::OptionsDialog", QT_TRANSLATE_NOOP("qb::OptionsDialog", "One setting for every AI function. The default is three quarters of the cores (rounded "
                                         "down); a computer with 6 cores or fewer keeps one core free. The AI's work runs at a "
                                         "low priority.")));
    h += paragraph(T("qb::OptionsDialog", QT_TRANSLATE_NOOP("qb::OptionsDialog", "A model that is not used is unloaded after this time. Before a model loads, when more "
                                         "than half of the memory it needs (the computer's memory or a graphics card's) is in "
                                         "use, the model unused longest is unloaded first; when the new model would still bring "
                                         "that memory over 80 %, it is not loaded, and the message line under the inspector says "
                                         "why. When the system reports a shortage of memory, idle models are unloaded at once.")));
    h += modelsOf(partGeneral());

    // ---- Read Aloud
    h += heading(partReadAloud(), mine(QT_TRANSLATE_NOOP("qb::aboutdialog", "Read Aloud")));
    h += paragraph(T("qb::readaloud::ReadAloudPage",
                     QT_TRANSLATE_NOOP("qb::readaloud::ReadAloudPage", "Read Aloud reads the marked text (or from the cursor to the end) with a speech model on this computer. "
                     "Its models and voices are downloaded only when you choose them. The sound is only played, never saved.")));
    h += paragraph(T("qb::readaloud::ReadAloudPage", QT_TRANSLATE_NOOP("qb::readaloud::ReadAloudPage", "The processor cores and the minutes a model stays loaded are set for all AI "
                                                     "functions in File > Options > General > AI Models.")));
    h += modelsOf(partReadAloud());

    // ---- Speech Transcription
    h += heading(partSpeech(), mine(QT_TRANSLATE_NOOP("qb::aboutdialog", "Speech Transcription")));
    h += paragraph(T("SpeechOptions", QT_TRANSLATE_NOOP("SpeechOptions", "The model is downloaded once, when you choose it (from whisper.cpp's model files on Hugging "
                                      "Face); after that nothing leaves this computer. A model file of your own can be used "
                                      "instead: File > Options > General > AI Models > Transcription Model.")));
    h += modelsOf(partSpeech());

    // ---- Handwriting
    h += heading(partHandwriting(), mine(QT_TRANSLATE_NOOP("qb::aboutdialog", "Handwriting")));
    h += paragraph(T("qb::handwriting::HandwritingPage",
                     QT_TRANSLATE_NOOP("qb::handwriting::HandwritingPage", "Only lines you corrected are kept: the picture of the ink and the corrected text. They stay on this "
                     "device and are never sent anywhere. While an encrypted project is open, nothing is kept (the files "
                     "would be plain).")));
    h += modelsOf(partHandwriting());

    // ---- Translation Helper (the add-on's own list)
    h += heading(partTranslation(), mine(QT_TRANSLATE_NOOP("qb::aboutdialog", "Translation Helper")));
    h += translationLicenses();
    return h;
}

QPushButton *detailsLink(const QString &part, QWidget *parent)
{
    auto *b = new QPushButton(mine(QT_TRANSLATE_NOOP("qb::aboutdialog", "Details...")), parent);
    b->setObjectName(QStringLiteral("detailsLink"));
    b->setProperty("aboutPart", part);
    b->setFlat(true);
    b->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    b->setCursor(Qt::PointingHandCursor);
    b->setToolTip(mine(QT_TRANSLATE_NOOP("qb::aboutdialog", "More about this in Help > About, tab AI models")));
    QFont f = b->font();
    f.setUnderline(true);
    b->setFont(f);
    QObject::connect(b, &QPushButton::clicked, b, [b, part] { show(b->window(), QStringLiteral("ai"), part); });
    return b;
}

QString aiNoteText() { return mine(QT_TRANSLATE_NOOP("qb::aboutdialog", "Made by an AI model on this computer.")); }

QWidget *aiNoteRow(const QString &part, QWidget *parent)
{
    auto *row = new QWidget(parent);
    row->setObjectName(QStringLiteral("aiNoteRow"));
    auto *h = new QHBoxLayout(row);
    h->setContentsMargins(0, 0, 0, 0);
    auto *note = new QLabel(aiNoteText(), row);
    note->setObjectName(QStringLiteral("aiNote"));
    h->addWidget(note);
    h->addWidget(detailsLink(part, row));
    h->addStretch(1);
    return row;
}

void show(QWidget *parent, const QString &tab, const QString &part)
{
    QDialog box(parent);
    box.setWindowTitle(QCoreApplication::translate("qb::MainWindow", "About %1").arg(QLatin1String(QB_APP_NAME)));
    box.setObjectName(QLatin1String(boxName()));
    auto *lay = new QVBoxLayout(&box);
    auto *tabs = new QTabWidget(&box);
    tabs->setObjectName(QLatin1String(tabsName()));

    // tab 1: the program
    auto *aboutPage = new QWidget(tabs);
    auto *top = new QHBoxLayout(aboutPage);
    auto *icon = new QLabel(aboutPage);
    icon->setPixmap(QIcon(QStringLiteral(":/app/quillbinder.svg")).pixmap(64, 64));
    icon->setAlignment(Qt::AlignTop);
    top->addWidget(icon);
    auto *text = new QTextBrowser(aboutPage);
    text->setObjectName(QStringLiteral("aboutText"));
    text->setOpenExternalLinks(true);
    text->setFrameShape(QFrame::NoFrame);
    text->setHtml(MainWindow::aboutText());
    top->addWidget(text, 1);
    tabs->addTab(aboutPage, mine(QT_TRANSLATE_NOOP("qb::aboutdialog", "About")));

    // tab 2: the AI models
    auto *ai = new QTextBrowser(tabs);
    ai->setObjectName(QLatin1String(aiTextName()));
    ai->setOpenExternalLinks(true);
    ai->setFrameShape(QFrame::NoFrame);
    ai->setHtml(aiModelsHtml());
    tabs->addTab(ai, mine(QT_TRANSLATE_NOOP("qb::aboutdialog", "AI models")));
    lay->addWidget(tabs, 1);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, &box);
    QPushButton *licenses = buttons->addButton(QCoreApplication::translate("qb::MainWindow", "Third-Party Licenses…"),
                                               QDialogButtonBox::ActionRole);
    licenses->setObjectName(QStringLiteral("aboutLicenses"));
    bool wantLicenses = false;
    QObject::connect(licenses, &QPushButton::clicked, &box, [&box, &wantLicenses] {
        wantLicenses = true;
        box.accept();
    });
    QObject::connect(buttons, &QDialogButtonBox::rejected, &box, &QDialog::reject);
    lay->addWidget(buttons);

    const bool onAi = tab == QLatin1String("ai");
    if (onAi)
        tabs->setCurrentWidget(ai);
    const QRect area = windowcare::usableArea(parent);
    box.resize(qMin(720, area.width() - 16), qMin(700, area.height() - 40));
    if (onAi && !part.isEmpty()) {
        QTimer::singleShot(0, ai, [ai, part] { ai->scrollToAnchor(part); });
        // once more when the window's size and the text's layout have settled: the last part (Translation Helper) lies near
        // the end, where a scroll made before the layout ended stops short of it
        QTimer::singleShot(200, ai, [ai, part] { ai->scrollToAnchor(part); });
    }
    box.exec();
    if (wantLicenses)
        showThirdPartyLicenses(parent);
}

QString oneLine(const QString &text, int max)
{
    const QString plain = text.simplified();
    if (plain.size() <= max)
        return plain;
    const int dot = plain.indexOf(QRegularExpression(QStringLiteral("[.!?](\\s|$)")));
    if (dot > 0 && dot + 1 <= max)
        return plain.left(dot + 1);
    const int paren = plain.lastIndexOf(QStringLiteral(" ("), max);
    if (paren >= 30)
        return plain.left(paren);
    QString cut = plain.left(max - 3);
    const int space = cut.lastIndexOf(QLatin1Char(' '));
    if (space > max / 2)
        cut = cut.left(space);
    return cut + QStringLiteral("...");
}

} // namespace aboutdialog
} // namespace qb
