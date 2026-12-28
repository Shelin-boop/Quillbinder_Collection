#include "ui/PageDialogs.h"
#include "compile/CompileFormat.h"
#include "core/DocumentStore.h"
#include "core/PrintSettings.h"
#include "core/Project.h"
#include "ui/AppSettings.h"
#include "ui/HintLabel.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLocale>
#include <QPainter>
#include <QPushButton>
#include <QRadioButton>
#include <QSignalBlocker>
#include <QVBoxLayout>

namespace qb {

QString paperText(const PageSetup &s)
{
    const bool metric = units::metric();
    const QSizeF size = s.sizeMm();
    const QLocale loc;
    auto number = [&](double mm) { // 21, 29.7, 8.27
        QString n = loc.toString(metric ? mm / 10.0 : mm / 25.4, 'f', 2);
        while (n.endsWith(loc.zeroDigit()))
            n.chop(1);
        if (n.endsWith(loc.decimalPoint()))
            n.chop(loc.decimalPoint().size());
        return n;
    };
    const QString numbers = (metric ? QStringLiteral("%1 × %2 cm") : QStringLiteral("%1 × %2 in")).arg(number(size.width()), number(size.height()));
    return s.paper == QLatin1String("Custom") ? numbers : s.paper + QStringLiteral(", ") + numbers;
}

void storePapersForNewProjects(const ProjectPapers &papers)
{
    auto json = [](const QVariantMap &m) {
        return QString::fromUtf8(QJsonDocument(QJsonObject::fromVariantMap(m)).toJson(QJsonDocument::Compact));
    };
    const QVariantMap others = papers.others();
    AppSettings &s = AppSettings::instance();
    s.newPageSetup = json(papers.pages.normalized().toVariant());
    s.newPapers = json(others);
    s.save();
    PageSetup::setStandard(papers.pages);
    ProjectPapers::setStandardOthers(others);
}

namespace {

// A sheet in the middle of l, with its text area where it has margins; scale in pixels per mm
void drawSheet(QLabel *l, const PageSetup &s, double scale, bool margins)
{
    const QSizeF size = s.sizeMm();
    const qreal dpr = l->devicePixelRatioF();
    QPixmap pm(l->size() * dpr);
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, false);
    const QRectF sheet((l->width() - size.width() * scale) / 2, (l->height() - size.height() * scale) / 2, size.width() * scale,
                       size.height() * scale);
    p.fillRect(sheet.translated(3, 3), QColor(0, 0, 0, 40));
    p.fillRect(sheet, Qt::white);
    p.setPen(QColor(120, 120, 120));
    p.drawRect(sheet);
    if (margins) {
        const QRectF text = sheet.adjusted(s.left * scale, s.top * scale, -s.right * scale, -s.bottom * scale);
        p.setPen(QPen(QColor(90, 140, 210), 1, Qt::DashLine));
        p.drawRect(text);
        p.setPen(QColor(170, 170, 170));
        for (double y = text.top() + 5; y < text.bottom() - 2; y += 5)
            p.drawLine(QPointF(text.left() + 3, y), QPointF(text.right() - 3, y));
    }
    p.end();
    l->setPixmap(pm);
}

const PageSetup::Paper *presetOf(const PageSetup &s, const QList<PageSetup::Paper> &papers)
{
    if (!s.landscape)
        for (const PageSetup::Paper &p : papers)
            if (p.name == s.paper)
                return &p;
    return nullptr;
}

} // namespace

// ---- the list of papers

PaperCombo::PaperCombo(QWidget *parent) : QComboBox(parent)
{
    setMaxVisibleItems(20);
    fill();
    connect(this, qOverload<int>(&QComboBox::activated), this, [this] {
        const QString what = currentData().toString();
        if (what == QLatin1String("other")) {
            PageSetupDialog dlg(m_paper, window());
            dlg.setSizeOnly();
            if (dlg.exec() != QDialog::Accepted) {
                fill();
                return;
            }
            m_paper = m_paper.withSizeOf(dlg.setup());
        } else if (what.startsWith(QLatin1String("preset:"))) {
            m_paper = m_paper.onPaper(what.mid(7));
        } else if (what == QLatin1String("none")) {
            return;
        }
        m_formatChosen = what == QLatin1String("format");
        m_none.clear();
        fill();
        emit chosen();
    });
}

void PaperCombo::setBrief(bool on)
{
    m_brief = on;
    fill();
}

void PaperCombo::setPaper(const PageSetup &s)
{
    m_paper = s;
    m_none.clear();
    m_formatChosen = false;
    fill();
}

void PaperCombo::setFormatPaper(const PageSetup &paper, bool chosen)
{
    m_format = paper;
    m_formatChosen = chosen;
    fill();
}

void PaperCombo::setNone(const QString &text)
{
    m_none = text;
    fill();
}

QString PaperCombo::text(const PageSetup &s) const
{
    return m_brief && presetOf(s, PageSetup::papers()) ? s.paper : paperText(s);
}

void PaperCombo::fill()
{
    const QList<PageSetup::Paper> papers = PageSetup::papers();
    QSignalBlocker b(this);
    clear();
    if (!m_none.isEmpty())
        addItem(m_none, QStringLiteral("none"));
    if (m_format)
        addItem((m_brief ? tr("The format's: %1") : tr("The compile format's: %1")).arg(text(*m_format)), QStringLiteral("format"));
    const PageSetup::Paper *preset = presetOf(m_paper, papers);
    if (!preset && !m_formatChosen && m_none.isEmpty())
        addItem(text(m_paper), QStringLiteral("own")); // a size of the writer's own, or landscape
    for (const PageSetup::Paper &p : papers)
        addItem(text(PageSetup().onPaper(p.name)), QStringLiteral("preset:") + p.name);
    addItem(tr("Other Size…"), QStringLiteral("other"));
    setCurrentIndex(findData(!m_none.isEmpty() ? QStringLiteral("none")
                             : m_formatChosen  ? QStringLiteral("format")
                             : preset          ? QStringLiteral("preset:") + preset->name
                                               : QStringLiteral("own")));
}

// ---- one paper with every detail

PageSetupDialog::PageSetupDialog(const PageSetup &current, QWidget *parent) : QDialog(parent), m_metric(units::metric())
{
    setWindowTitle(tr("Size and Margins"));
    auto *lay = new QVBoxLayout(this);
    auto *row = new QHBoxLayout;
    auto *left = new QVBoxLayout;
    auto *paperBox = new QGroupBox(tr("Paper"), this);
    auto *pf = new QFormLayout(paperBox);
    m_paper = new QComboBox(paperBox);
    m_paper->setObjectName(QStringLiteral("pagePaper"));
    for (const PageSetup::Paper &p : PageSetup::papers())
        m_paper->addItem(p.name, p.name);
    m_paper->addItem(tr("Custom"), QStringLiteral("Custom"));
    pf->addRow(tr("&Size:"), m_paper);
    const QString suffix = m_metric ? tr(" cm") : tr(" in");
    auto spin = [&](QWidget *parent, const char *name, double max) {
        auto *s = new QDoubleSpinBox(parent);
        s->setObjectName(QLatin1String(name));
        s->setDecimals(2);
        s->setRange(0, max);
        s->setSingleStep(m_metric ? 0.1 : 0.05);
        s->setSuffix(suffix);
        return s;
    };
    m_width = spin(paperBox, "pageWidth", m_metric ? 100 : 40);
    m_height = spin(paperBox, "pageHeight", m_metric ? 150 : 60);
    pf->addRow(tr("&Width:"), m_width);
    pf->addRow(tr("&Height:"), m_height);
    m_portrait = new QRadioButton(tr("&Portrait"), paperBox);
    m_landscape = new QRadioButton(tr("&Landscape"), paperBox);
    m_landscape->setObjectName(QStringLiteral("pageLandscape"));
    auto *orient = new QHBoxLayout;
    orient->addWidget(m_portrait);
    orient->addWidget(m_landscape);
    orient->addStretch(1);
    pf->addRow(tr("Orientation:"), orient);
    left->addWidget(paperBox);

    auto *marginBox = m_marginBox = new QGroupBox(tr("Margins"), this);
    auto *mf = new QFormLayout(marginBox);
    m_top = spin(marginBox, "pageTop", m_metric ? 50 : 20);
    m_bottom = spin(marginBox, "pageBottom", m_metric ? 50 : 20);
    m_left = spin(marginBox, "pageLeft", m_metric ? 50 : 20);
    m_right = spin(marginBox, "pageRight", m_metric ? 50 : 20);
    mf->addRow(tr("&Top:"), m_top);
    mf->addRow(tr("&Bottom:"), m_bottom);
    mf->addRow(tr("L&eft:"), m_left);
    mf->addRow(tr("&Right:"), m_right);
    left->addWidget(marginBox);
    left->addStretch(1);
    row->addLayout(left);

    auto *right = new QVBoxLayout;
    m_preview = new QLabel(this);
    m_preview->setFixedSize(200, 230);
    m_preview->setAlignment(Qt::AlignCenter);
    m_info = new QLabel(this);
    m_info->setAlignment(Qt::AlignCenter);
    right->addWidget(m_preview);
    right->addWidget(m_info);
    right->addStretch(1);
    row->addLayout(right);
    lay->addLayout(row);

    auto *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::RestoreDefaults, this);
    lay->addWidget(bb);
    connect(bb, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(bb->button(QDialogButtonBox::RestoreDefaults), &QPushButton::clicked, this,
            [this] { setSetup(PageSetup::forLocale()); });

    connect(m_paper, qOverload<int>(&QComboBox::activated), this, [this] { paperChosen(); });
    for (QDoubleSpinBox *s : {m_width, m_height})
        connect(s, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this] {
            // a size typed by hand is a custom paper
            const int custom = m_paper->findData(QStringLiteral("Custom"));
            if (m_paper->currentIndex() != custom) {
                QSignalBlocker b(m_paper);
                m_paper->setCurrentIndex(custom);
            }
            updatePreview();
        });
    for (QDoubleSpinBox *s : {m_left, m_right, m_top, m_bottom})
        connect(s, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this] { updatePreview(); });
    connect(m_landscape, &QRadioButton::toggled, this, [this] { updatePreview(); });
    setSetup(current);
}

double PageSetupDialog::toUnit(double mm) const { return m_metric ? mm / 10.0 : mm / 25.4; }
double PageSetupDialog::fromUnit(double v) const { return m_metric ? v * 10.0 : v * 25.4; }

void PageSetupDialog::setSetup(const PageSetup &in)
{
    const PageSetup s = in.normalized();
    QSignalBlocker b1(m_paper), b2(m_width), b3(m_height), b4(m_left), b5(m_right), b6(m_top), b7(m_bottom),
        b8(m_landscape), b9(m_portrait);
    int idx = m_paper->findData(s.paper);
    if (idx < 0)
        idx = m_paper->findData(QStringLiteral("Custom"));
    m_paper->setCurrentIndex(idx);
    m_width->setValue(toUnit(s.width));
    m_height->setValue(toUnit(s.height));
    m_left->setValue(toUnit(s.left));
    m_right->setValue(toUnit(s.right));
    m_top->setValue(toUnit(s.top));
    m_bottom->setValue(toUnit(s.bottom));
    m_landscape->setChecked(s.landscape);
    m_portrait->setChecked(!s.landscape);
    m_given = s;
    m_givenFields = fromFields();
    updatePreview();
}

// Fields nobody touched give back what they were given, not what they round it to (25 mm shown as 0.98 in).
PageSetup PageSetupDialog::setup() const
{
    const PageSetup s = fromFields();
    return s == m_givenFields ? m_given : s;
}

PageSetup PageSetupDialog::fromFields() const
{
    PageSetup s;
    s.paper = m_paper->currentData().toString();
    s.width = fromUnit(m_width->value());
    s.height = fromUnit(m_height->value());
    for (const PageSetup::Paper &p : PageSetup::papers())
        if (p.name == s.paper) { // exact size of a preset, not the rounded one of the fields
            s.width = p.w;
            s.height = p.h;
        }
    s.landscape = m_landscape->isChecked();
    s.left = fromUnit(m_left->value());
    s.right = fromUnit(m_right->value());
    s.top = fromUnit(m_top->value());
    s.bottom = fromUnit(m_bottom->value());
    return s.normalized();
}

void PageSetupDialog::setSizeOnly()
{
    m_marginBox->hide();
    m_info->hide();
    setWindowTitle(tr("Paper Size"));
    updatePreview();
}

void PageSetupDialog::paperChosen()
{
    const QString name = m_paper->currentData().toString();
    for (const PageSetup::Paper &p : PageSetup::papers())
        if (p.name == name) {
            QSignalBlocker b1(m_width), b2(m_height);
            m_width->setValue(toUnit(p.w));
            m_height->setValue(toUnit(p.h));
        }
    updatePreview();
}

void PageSetupDialog::updatePreview()
{
    const PageSetup s = setup();
    const QSizeF size = s.sizeMm();
    drawSheet(m_preview, s, qMin((m_preview->width() - 16) / size.width(), (m_preview->height() - 16) / size.height()),
              !m_marginBox->isHidden());
    const QString fmt = m_metric ? QStringLiteral("%1 × %2 cm") : QStringLiteral("%1 × %2 in");
    const QLocale loc;
    m_info->setText(tr("Text area: %1").arg(fmt.arg(loc.toString(toUnit(size.width() - s.left - s.right), 'f', 1),
                                                    loc.toString(toUnit(size.height() - s.top - s.bottom), 'f', 1))));
}

// ---- all three

PapersDialog::PapersDialog(const ProjectPapers &papers, const PageSetup &formatPaper, const QString &formatName, QWidget *parent)
    : QDialog(parent), m_papers(papers), m_formatPaper(formatPaper)
{
    setWindowTitle(tr("Paper Size and Margins"));
    auto *lay = new QVBoxLayout(this);
    auto *intro = new QLabel(tr("A project has three papers, because they can differ: a book in A5, for example, and a printer with A4. "
                                "Each one can also be changed in its own place; it is the same setting there and here."),
                             this);
    intro->setWordWrap(true);
    intro->setMinimumWidth(590); // (so that the lines below stay in one row)
    lay->addWidget(intro);

    auto *allRow = new QHBoxLayout;
    auto *allLabel = new QLabel(tr("&Same paper for all three:"), this);
    m_all = new PaperCombo(this);
    m_all->setObjectName(QStringLiteral("paperAll"));
    m_all->setToolTip(tr("Sets the size of all three at once. Their margins stay as they are."));
    allLabel->setBuddy(m_all);
    allRow->addWidget(allLabel);
    allRow->addWidget(m_all);
    allRow->addStretch(1);
    lay->addLayout(allRow);

    auto row = [this, lay](const char *name, const QString &title, const QString &what, const QString &where, QLabel **sheet) {
        auto *box = new QGroupBox(title, this);
        auto *g = new QGridLayout(box);
        g->setColumnStretch(3, 1);
        *sheet = new QLabel(box);
        (*sheet)->setFixedSize(66, 78);
        g->addWidget(*sheet, 0, 0, 4, 1, Qt::AlignTop);
        auto *l = new QLabel(what, box);
        l->setWordWrap(true);
        g->addWidget(l, 0, 1, 1, 3);
        auto *combo = new PaperCombo(box);
        combo->setObjectName(QLatin1String(name));
        combo->setAccessibleName(title);
        g->addWidget(combo, 1, 1);
        auto *also = new QLabel(where, box);
        hintlabel::style(also);
        g->addWidget(also, 3, 1, 1, 3);
        lay->addWidget(box);
        return combo;
    };
    auto margins = [this](PaperCombo *combo, const char *name, const QString &title, PageSetup *of) {
        auto *b = new QPushButton(tr("Margins…"), combo->parentWidget());
        b->setObjectName(QLatin1String(name));
        b->setToolTip(tr("The size and the margins"));
        static_cast<QGridLayout *>(combo->parentWidget()->layout())->addWidget(b, 1, 2);
        connect(b, &QPushButton::clicked, this, [this, of, title] { editDetails(of, title); });
    };
    m_pages = row("paperPages", tr("Page View"), tr("How the pages look on the screen while you write."),
                  tr("Also under File > Options > Appearance > Main Editor."), &m_pagesSheet);
    margins(m_pages, "paperPagesMargins", tr("Page View"), &m_papers.pages);
    m_pageView = new QCheckBox(tr("Show the text on pa&ges"), m_pages->parentWidget());
    m_pageView->setObjectName(QStringLiteral("paperPageView"));
    m_pageView->setToolTip(tr("The same as View > Text Editing > Page View. Without pages, the text is one column; its width is set "
                              "under File > Options > Appearance > Main Editor."));
    static_cast<QGridLayout *>(m_pages->parentWidget()->layout())->addWidget(m_pageView, 2, 1, 1, 3);
    m_compiled = row("paperCompiled", tr("Compile"),
                     tr("The finished book or file. Its margins come from the compile format \"%1\".").arg(formatName),
                     tr("Also under File > Compile."), &m_compiledSheet);
    m_printed = row("paperPrinted", tr("Printer"), tr("The paper in your printer, for File > Print Current Document."),
                    tr("Also under File > Print Settings."), &m_printedSheet);
    margins(m_printed, "paperPrintedMargins", tr("Printer"), &m_papers.printed);

    m_newProjects = new QCheckBox(tr("Suggest these papers for &new projects"), this);
    m_newProjects->setObjectName(QStringLiteral("paperNewProjects"));
    lay->addWidget(m_newProjects);
    auto *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    lay->addWidget(bb);
    connect(bb, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);

    connect(m_all, &PaperCombo::chosen, this, [this] {
        m_papers.setAll(m_all->paper());
        showPapers();
    });
    connect(m_pages, &PaperCombo::chosen, this, [this] {
        m_papers.pages = m_pages->paper();
        showPapers();
    });
    connect(m_compiled, &PaperCombo::chosen, this, [this] {
        m_papers.formatSize = m_compiled->formatChosen();
        m_papers.compiled = m_papers.formatSize ? m_formatPaper : m_compiled->paper();
        showPapers();
    });
    connect(m_printed, &PaperCombo::chosen, this, [this] {
        m_papers.printed = m_printed->paper();
        showPapers();
    });
    showPapers();
}

void PapersDialog::showPapers()
{
    m_pages->setPaper(m_papers.pages);
    m_compiled->setPaper(m_papers.compiled);
    m_compiled->setFormatPaper(m_formatPaper, m_papers.formatSize);
    m_printed->setPaper(m_papers.printed);
    m_all->setPaper(m_papers.pages);
    if (!m_papers.same())
        m_all->setNone(tr("Different papers"));
    const PageSetup compiled = m_formatPaper.withSizeOf(m_papers.compiled);
    double w = 210, h = 297; // (a small sheet looks small)
    for (const PageSetup &s : {m_papers.pages, compiled, m_papers.printed}) {
        w = qMax(w, s.sizeMm().width());
        h = qMax(h, s.sizeMm().height());
    }
    const double scale = qMin((m_pagesSheet->width() - 6) / w, (m_pagesSheet->height() - 6) / h);
    drawSheet(m_pagesSheet, m_papers.pages, scale, true);
    drawSheet(m_compiledSheet, compiled, scale, true);
    drawSheet(m_printedSheet, m_papers.printed, scale, true);
}

void PapersDialog::editDetails(PageSetup *of, const QString &title)
{
    PageSetupDialog dlg(*of, this);
    dlg.setWindowTitle(tr("%1: Size and Margins").arg(title));
    if (dlg.exec() != QDialog::Accepted)
        return;
    *of = dlg.setup();
    showPapers();
}

void PapersDialog::setPageView(bool on) { m_pageView->setChecked(on); }
bool PapersDialog::pageView() const { return m_pageView->isChecked(); }
bool PapersDialog::useForNewProjects() const { return m_newProjects->isChecked(); }

bool PapersDialog::edit(Project *p, QWidget *parent, const UnsavedPapers &unsaved)
{
    if (!p || !p->docs())
        return false;
    ProjectPapers papers = ProjectPapers::ofProject(p, unsaved.compile);
    if (unsaved.printed)
        papers.printed = *unsaved.printed;
    const compile::Format format = compile::formatByName(unsaved.compile ? unsaved.compile->formatName : p->compile.formatName);
    PapersDialog dlg(papers, compile::paperOf(format), compile::shownName(format), parent);
    const bool pageView = p->docs()->pageViewSetting();
    dlg.setPageView(pageView);
    if (dlg.exec() != QDialog::Accepted)
        return false;
    papers = dlg.papers();
    papers.store(p, unsaved.compile);
    if (dlg.pageView() != pageView)
        p->docs()->setPageView(dlg.pageView());
    if (dlg.useForNewProjects())
        storePapersForNewProjects(papers);
    return true;
}

} // namespace qb
