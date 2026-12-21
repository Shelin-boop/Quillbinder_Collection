// SPDX-License-Identifier: GPL-3.0-or-later
// Based on the source preview 0.1.0 of the Story Arc Analyzer, changed for Quillbinder 0.108.0 (see Analysis.h).
#include "ArcWindow.h"
#include "ArcPlot.h"

#include <QAbstractItemView>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHash>
#include <QHeaderView>
#include <QJsonObject>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSaveFile>
#include <QScrollArea>
#include <QScrollBar>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QSplitter>
#include <QThread>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <functional>

using namespace qb::tools;

namespace storyarc {

namespace {
const QString kTool = QStringLiteral("story-arc");
// the reference curves' names, for the translation (Analysis.cpp has no Qt)
const char *const kReferenceNames[] = {
    QT_TRANSLATE_NOOP("storyarc::Names", "Freytag"),        QT_TRANSLATE_NOOP("storyarc::Names", "Three-act"),
    QT_TRANSLATE_NOOP("storyarc::Names", "Hero's journey"), QT_TRANSLATE_NOOP("storyarc::Names", "Fichtean curve"),
    QT_TRANSLATE_NOOP("storyarc::Names", "Kishotenketsu"),  QT_TRANSLATE_NOOP("storyarc::Names", "Beat sheet"),
    QT_TRANSLATE_NOOP("storyarc::Names", "Episodic"),       QT_TRANSLATE_NOOP("storyarc::Names", "Escalation")};
} // namespace

// the worker thread's object: the analysis and its caches live there
class Worker : public QObject
{
public:
    Analyzer analyzer;
};

ArcWindow::ArcWindow(ToolHost *host, QWidget *parent) : QWidget(parent, Qt::Window), m_host(host)
{
    setObjectName(QStringLiteral("storyArcWindow"));
    setWindowTitle(tr("Story Arc Analyzer: Draft"));
    resize(1100, 760);
    auto *layout = new QVBoxLayout(this);
    auto *bar = new QHBoxLayout;
    layout->addLayout(bar);
    m_method = new QComboBox(this);
    m_method->setObjectName(QStringLiteral("storyArcMethod"));
    m_method->addItems({tr("A: Rules"), tr("B: Learns from your corrections")});
    m_method->setCurrentIndex(std::clamp(m_host->setting(kTool, QStringLiteral("method"), 0).toInt(), 0, 1));
    bar->addWidget(m_method);
    m_language = new QComboBox(this);
    m_language->setObjectName(QStringLiteral("storyArcLanguage"));
    m_language->addItems({tr("Each document's own language"), tr("English"), tr("German")});
    bar->addWidget(m_language);
    m_reference = new QComboBox(this);
    m_reference->setObjectName(QStringLiteral("storyArcReference"));
    m_reference->addItem(tr("No reference curve"));
    m_reference->addItems(referenceNames());
    bar->addWidget(m_reference);
    m_axis = new QComboBox(this);
    m_axis->setObjectName(QStringLiteral("storyArcAxis"));
    m_axis->addItems({tr("By document"), tr("By words")});
    bar->addWidget(m_axis);
    auto *reload = new QPushButton(tr("Analyze Draft"), this);
    reload->setObjectName(QStringLiteral("storyArcAnalyze"));
    bar->addWidget(reload);
    bar->addStretch();

    auto *options = new QHBoxLayout;
    layout->addLayout(options);
    options->addWidget(new QLabel(tr("Zoom:"), this));
    // 0.109.1 (item 409): the left end shows the whole Draft across the window; to the right the graph grows up to about 120
    // pixels a document (at least four times the window); the mouse wheel over the graph does the same around the mouse
    auto *zoom = new QSlider(Qt::Horizontal, this);
    m_zoom = zoom;
    zoom->setAccessibleName(tr("Zoom:"));
    zoom->setObjectName(QStringLiteral("storyArcZoom"));
    zoom->setRange(0, 100);
    zoom->setValue(0);
    zoom->setSingleStep(5);
    zoom->setPageStep(20);
    zoom->setMaximumWidth(160);
    zoom->setToolTip(tr("Zoom: at the left end the whole Draft; the mouse wheel over the graph zooms too, and the graph can be dragged"));
    options->addWidget(zoom);
    m_auto = new QCheckBox(tr("Refresh after edits"), this);
    m_auto->setObjectName(QStringLiteral("storyArcAuto"));
    options->addWidget(m_auto);
    options->addStretch();

    auto *split = new QSplitter(Qt::Vertical, this);
    layout->addWidget(split, 1);
    m_scroll = new QScrollArea(split);
    m_scroll->setWidgetResizable(true);
    m_plot = new ArcPlot(m_scroll);
    m_scroll->setWidget(m_plot);
    m_scroll->viewport()->installEventFilter(this);   // (a wider or narrower window keeps the zoom: the graph follows the view)
    split->addWidget(m_scroll);
    m_tree = new QTreeWidget(split);
    m_tree->setObjectName(QStringLiteral("storyArcList"));
    m_tree->setColumnCount(5);
    m_tree->setHeaderLabels({tr("Draft / document"), tr("Role"), tr("Tension"), tr("Why"), tr("Words found")});
    m_tree->setWordWrap(true);
    m_tree->setAlternatingRowColors(true);
    m_tree->header()->setSectionResizeMode(QHeaderView::Interactive);
    m_tree->header()->setStretchLastSection(true);
    m_tree->setColumnWidth(0, 245);
    m_tree->setColumnWidth(1, 175);
    m_tree->setColumnWidth(2, 75);
    m_tree->setColumnWidth(3, 360);
    split->addWidget(m_tree);
    split->setSizes({340, 420});

    // the legend: the curves in their colors (from the theme)
    auto *legend = new QLabel(this);
    legend->setObjectName(QStringLiteral("storyArcLegend"));
    legend->setText(QStringLiteral("<span style=\"color:%1\">\u25cf %2</span> &nbsp; - - %3")
                        .arg(ArcPlot::curveColor(palette(), 0).name(), tr("Tension").toHtmlEscaped(), tr("Reference").toHtmlEscaped()));
    options->addWidget(legend);
    for (int i = 0; i < 4; ++i) {
        auto *cb = new QCheckBox(featureName(ArcPlot::kExtraFeatures[i]), this);
        cb->setObjectName(QStringLiteral("storyArcCurve%1").arg(i));
        QPalette pal = cb->palette();
        pal.setColor(QPalette::WindowText, ArcPlot::curveColor(palette(), i + 1));
        cb->setPalette(pal);
        options->addWidget(cb);
        connect(cb, &QCheckBox::toggled, this, [this, i](bool v) {
            m_plot->extra[i] = v;
            m_plot->update();
        });
    }

    auto *bottom = new QHBoxLayout;
    layout->addLayout(bottom);
    m_status = new QLabel(this);
    m_status->setObjectName(QStringLiteral("storyArcStatus"));
    m_status->setWordWrap(true);
    bottom->addWidget(m_status, 1);
    auto *correct = new QPushButton(tr("Correct\u2026"), this);
    correct->setObjectName(QStringLiteral("storyArcCorrect"));
    auto *open = new QPushButton(tr("Open Document"), this);
    auto *csv = new QPushButton(tr("Export CSV\u2026"), this);
    auto *image = new QPushButton(tr("Export PNG\u2026"), this);
    bottom->addWidget(correct);
    bottom->addWidget(open);
    bottom->addWidget(csv);
    bottom->addWidget(image);

    connect(reload, &QPushButton::clicked, this, &ArcWindow::refresh);
    connect(m_method, &QComboBox::currentIndexChanged, this, [this](int i) {
        m_host->setSetting(kTool, QStringLiteral("method"), i);
        reclassify();
    });
    connect(m_language, &QComboBox::currentIndexChanged, this, &ArcWindow::refresh);
    connect(m_reference, &QComboBox::currentIndexChanged, this, [this](int i) {
        m_plot->reference = i - 1;
        m_plot->update();
    });
    connect(m_axis, &QComboBox::currentIndexChanged, this, [this](int i) {
        m_plot->wordAxis = i == 1;
        m_plot->update();
    });
    connect(zoom, &QSlider::valueChanged, this, [this](int v) {
        const double anchor = m_anchorX;
        m_anchorX = -1;
        applyZoom(factorFor(v), anchor);
    });
    connect(m_plot, &ArcPlot::wheelZoom, this, [this](int delta, double x) {
        // a notch of the wheel is a tenth of the slider; the place under the mouse stays under it
        const int steps = int(std::lround(delta / 120.0 * 10));
        const int to = std::clamp(m_zoom->value() + (steps == 0 ? (delta > 0 ? 1 : -1) : steps), m_zoom->minimum(), m_zoom->maximum());
        if (to == m_zoom->value())
            return;
        m_anchorX = x - m_scroll->horizontalScrollBar()->value();
        m_zoom->setValue(to);
    });
    connect(m_plot, &ArcPlot::dragged, this, [this](double dx) {
        QScrollBar *bar = m_scroll->horizontalScrollBar();
        bar->setValue(bar->value() - int(std::lround(dx)));
    });
    connect(m_plot, &ArcPlot::chosen, this, &ArcWindow::selectDocument);
    connect(m_plot, &ArcPlot::opened, this, [this](int i) {
        selectDocument(i);
        openSelected();
    });
    connect(m_tree, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *item, QTreeWidgetItem *) {
        m_plot->selected = item ? item->data(0, Qt::UserRole).toInt() : -1;
        m_plot->update();
    });
    connect(m_tree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *item, int) {
        if (item->data(0, Qt::UserRole).toInt() >= 0)
            openSelected();
        else
            item->setExpanded(!item->isExpanded());
    });
    connect(correct, &QPushButton::clicked, this, &ArcWindow::correctSelected);
    connect(open, &QPushButton::clicked, this, &ArcWindow::openSelected);
    connect(csv, &QPushButton::clicked, this, [this] {
        const QString f = QFileDialog::getSaveFileName(this, tr("Export the Analysis"), QStringLiteral("story-arc.csv"),
                                                       QStringLiteral("CSV (*.csv)"));
        if (!f.isEmpty())
            exportCsv(f);
    });
    connect(image, &QPushButton::clicked, this, [this] {
        const QString f = QFileDialog::getSaveFileName(this, tr("Export the Graph"), QStringLiteral("story-arc.png"),
                                                       QStringLiteral("PNG (*.png)"));
        if (!f.isEmpty() && !exportPng(f))
            QMessageBox::warning(this, windowTitle(), tr("The picture could not be saved."));
    });

    m_timer = new QTimer(this);
    m_timer->setSingleShot(true);
    m_timer->setInterval(1300);
    connect(m_timer, &QTimer::timeout, this, &ArcWindow::editorChanged);
    connect(m_auto, &QCheckBox::toggled, this, &ArcWindow::setAutomatic);
    if (QObject *ev = m_host->events()) {
        connect(ev, SIGNAL(projectChanged()), this, SLOT(refresh()));
        if (m_host->apiVersion() >= 150) {
            connect(ev, SIGNAL(editorChanged()), m_timer, SLOT(start()));
            connect(ev, SIGNAL(projectClosing()), this, SLOT(clear()));
            connect(ev, SIGNAL(projectDataChanged(QString)), this, SLOT(projectDataChanged(QString)));
        }
    }

    // 0.108.0 (item 361): the measuring runs in a thread of its own; the window stays usable with a long manuscript
    m_thread = new QThread(this);
    m_thread->setObjectName(QStringLiteral("storyArcWorker"));
    m_worker = new Worker;
    m_worker->moveToThread(m_thread);
    connect(m_thread, &QThread::finished, m_worker, &QObject::deleteLater);
    m_thread->start(QThread::LowPriority);
    refresh();
}

ArcWindow::~ArcWindow()
{
    m_thread->quit();
    m_thread->wait();
}

bool ArcWindow::hasDraftAll() const { return m_host->apiVersion() >= 160; }

QStringList ArcWindow::referenceNames() const
{
    QStringList out;
    for (const char *n : kReferenceNames)
        out << QCoreApplication::translate("storyarc::Names", n);
    return out;
}

void ArcWindow::setAutomatic(bool on)
{
    m_automatic = on;
    if (m_auto->isChecked() != on) {
        const QSignalBlocker block(m_auto);
        m_auto->setChecked(on);
    }
    if (!on)
        m_timer->stop();
}

void ArcWindow::clear()
{
    m_timer->stop();
    ++m_generation;
    m_docs.clear();
    m_binder = QJsonArray();
    m_plot->docs.clear();
    m_plot->bands.clear();
    m_plot->selected = -1;
    m_tree->clear();
    m_rows.clear();
    m_zoom->setValue(0);
    m_plot->update();
    m_status->setText(tr("No project."));
}

// ---------------------------------------------------------------------------- the zoom (0.109.1, item 409)

double ArcWindow::maxZoom() const
{
    const int view = std::max(1, m_scroll->viewport()->width());
    return std::max(4.0, double(m_plot->docs.size()) * 120.0 / double(view));
}

double ArcWindow::factorFor(int value) const
{
    return std::pow(maxZoom(), std::clamp(value, 0, 100) / 100.0);
}

void ArcWindow::applyZoom(double factor, double anchorX)
{
    QScrollBar *bar = m_scroll->horizontalScrollBar();
    const int view = std::max(1, m_scroll->viewport()->width());
    if (anchorX < 0)
        anchorX = view / 2.0;
    const double oldWidth = std::max(1, m_plot->width());
    const double place = (bar->value() + anchorX) / oldWidth;   // the place under the anchor, as a part of the whole graph
    m_zoomFactor = std::max(1.0, factor);
    m_viewWidth = view;
    m_plot->zoom = m_zoomFactor;
    m_plot->viewWidth = view;
    m_plot->resetSize();
    const int width = m_zoomFactor > 1.0001 ? int(std::lround(view * m_zoomFactor)) : view;
    m_plot->resize(width, std::max(m_plot->height(), m_plot->minimumHeight()));   // (the scroll bar takes its new range at once)
    bar->setValue(int(std::lround(place * width - anchorX)));
    if (m_zoomFactor > 1.0001)
        m_plot->setCursor(Qt::OpenHandCursor);
    else
        m_plot->unsetCursor();
}

bool ArcWindow::eventFilter(QObject *o, QEvent *e)
{
    if (o == m_scroll->viewport() && e->type() == QEvent::Resize && m_scroll->viewport()->width() != m_viewWidth) {
        // the same zoom for the new width: the graph keeps the place at the left edge of the view
        QTimer::singleShot(0, this, [this] {
            if (m_scroll->viewport()->width() != m_viewWidth)
                applyZoom(factorFor(m_zoom->value()), 0);
        });
    }
    return QWidget::eventFilter(o, e);
}

void ArcWindow::showEvent(QShowEvent *e)
{
    QWidget::showEvent(e);
    // opened (also again, from the Project menu): the whole Draft across the window
    if (!e->spontaneous()) {
        m_zoom->setValue(0);
        QTimer::singleShot(0, this, [this] { applyZoom(factorFor(m_zoom->value()), -1); });
    }
}

int ArcWindow::zoomValue() const { return m_zoom->value(); }
void ArcWindow::setZoomValue(int value) { m_zoom->setValue(value); }
double ArcWindow::zoomFactor() const { return m_zoomFactor; }

int ArcWindow::firstShown() const
{
    if (m_plot->docs.isEmpty())
        return -1;
    const int x = m_scroll->horizontalScrollBar()->value();
    for (int i = 0; i < m_plot->docs.size(); ++i)
        if (m_plot->centerOf(i) >= x)
            return i;
    return int(m_plot->docs.size()) - 1;
}

int ArcWindow::lastShown() const
{
    if (m_plot->docs.isEmpty())
        return -1;
    const int right = m_scroll->horizontalScrollBar()->value() + m_scroll->viewport()->width();
    for (int i = int(m_plot->docs.size()) - 1; i >= 0; --i)
        if (m_plot->centerOf(i) <= right)
            return i;
    return 0;
}

QList<int> ArcWindow::numberedDocuments() const { return m_plot->numbered(); }

int ArcWindow::documentAt(int viewX) const
{
    return m_plot->hit(QPointF(viewX + m_scroll->horizontalScrollBar()->value(), m_plot->height() / 2.0));
}

int ArcWindow::selectedDocument() const { return m_plot->selected; }

void ArcWindow::refresh()
{
    if (!m_host->hasProject()) {
        clear();
        return;
    }
    // every text document of the Draft (1.6); an older program: the project's documents, of which only the Draft's are read
    QList<DocInput> inputs;
    const QList<TextDocument> snapshot = m_host->documents(hasDraftAll() ? Scope::DraftAll : Scope::Project);
    for (const TextDocument &d : snapshot) {
        if (!d.inDraft)
            continue;
        inputs << DocInput{d.id, d.title, d.path, d.text, m_host->countWords(d.text)};
    }
    if (hasDraftAll()) {
        m_binder = m_host->binder();
    } else {
        m_binder = QJsonArray();
        for (const ProjectInfo &p : m_host->openProjects())
            if (p.thisWindow)
                m_binder = p.binder;
    }
    dispatch(inputs, true);
}

void ArcWindow::dispatch(const QList<DocInput> &inputs, bool whole)
{
    const quint64 gen = ++m_generation;
    const auto choice = LanguageChoice(std::clamp(m_language->currentIndex(), 0, 2));
    ++m_pending;
    m_status->setText(tr("Analyzing\u2026"));
    QPointer<ArcWindow> self(this);
    Worker *worker = m_worker;
    QMetaObject::invokeMethod(worker, [worker, inputs, choice, gen, whole, self] {
        QList<Doc> out;
        out.reserve(inputs.size());
        for (const DocInput &in : inputs)
            out << worker->analyzer.analyze(in, choice);
        const int measured = worker->analyzer.measured();
        if (!self)
            return;
        QMetaObject::invokeMethod(self.data(), [self, out, gen, whole, measured] {
            if (!self)
                return;
            ArcWindow *w = self.data();
            w->m_pending = std::max(0, w->m_pending - 1);
            w->setProperty("qbMeasured", measured);
            if (gen != w->m_generation)
                return;   // a newer request is on its way
            QString selectedId;
            const int old = w->selectedIndex();
            if (old >= 0 && old < w->m_docs.size())
                selectedId = w->m_docs[old].id;
            if (whole) {
                w->m_docs = out;
            } else {
                for (const Doc &d : out)
                    for (Doc &mine : w->m_docs)
                        if (mine.id == d.id) {
                            const Correction keep = mine.correction;
                            mine = d;
                            mine.correction = keep;
                        }
            }
            w->reloadCorrections();
            w->reclassify();
            for (int i = 0; i < w->m_docs.size(); ++i)
                if (w->m_docs[i].id == selectedId)
                    w->selectDocument(i);
        }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
}

bool ArcWindow::waitIdle(int milliseconds)
{
    QElapsedTimer t;
    t.start();
    while (m_pending > 0 && t.elapsed() < milliseconds)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    return m_pending == 0;
}

// 0.108.0 (item 361): an editor change measures only the document it shows, and only when its text changed; the preview read
// the whole project and asked every running instance for its binder each time, a scroll included
void ArcWindow::editorChanged()
{
    if (!m_automatic || !isVisible() || !m_host->hasProject() || m_host->apiVersion() < 150)
        return;
    const QString id = m_host->editorView().documentId;
    if (id.isEmpty())
        return;
    if (!hasDraftAll()) {
        refresh();
        return;
    }
    const TextDocument d = m_host->document(id);
    int index = -1;
    for (int i = 0; i < m_docs.size(); ++i)
        if (m_docs[i].id == id)
            index = i;
    if (index < 0) {
        if (!d.id.isEmpty() && d.inDraft)
            refresh();   // a document new in the Draft: the order and the folders may have changed
        return;
    }
    if (d.id.isEmpty() || !d.inDraft) {
        refresh();       // moved out of the Draft or emptied
        return;
    }
    if (digestOf(d.text) == m_docs[index].digest)
        return;          // the text is the same: nothing to measure
    dispatch({DocInput{d.id, d.title, d.path, d.text, m_host->countWords(d.text)}}, false);
}

void ArcWindow::projectDataChanged(const QString &toolId)
{
    if (toolId != kTool || !isVisible())
        return;
    reloadCorrections();   // another device's correction (Live Sync) or this window's own: nothing is measured again
    reclassify();
}

void ArcWindow::reloadCorrections()
{
    for (Doc &d : m_docs)
        d.correction = m_host->apiVersion() >= 150 ? parseCorrection(m_host->projectData(kTool, dataName(d.id)), d.digest) : Correction();
}

void ArcWindow::reclassify()
{
    m_samples = classifyAll(m_docs, m_method->currentIndex() == 1);
    rebuildTree();
    m_plot->docs = m_docs;
    applyZoom(factorFor(m_zoom->value()), -1);   // (the largest zoom follows the number of documents)
    const QString docs = tr("%n document(s)", "", int(m_docs.size()));
    const QString examples = tr("%n example(s) for B", "", m_samples);
    m_status->setText(tr("Draft only \u00b7 %1 \u00b7 %2 \u00b7 the values are estimates; the reference curves are schematic.").arg(docs, examples));
}

QString ArcWindow::keywords(const Doc &d) const
{
    std::vector<std::pair<std::string, int>> k(d.a.keywords.begin(), d.a.keywords.end());
    std::sort(k.begin(), k.end(), [](const auto &a, const auto &b) { return a.second == b.second ? a.first < b.first : a.second > b.second; });
    QStringList s;
    for (size_t i = 0; i < std::min<size_t>(8, k.size()); ++i)
        s << QString::fromStdString(k[i].first) + QStringLiteral(" \u00d7%1").arg(k[i].second);
    return s.join(QStringLiteral(", "));
}

QString ArcWindow::reason(const Doc &d) const
{
    if (!valid(d))
        return tr("Too little text (under 12 words).");
    std::vector<int> idx;
    for (int i = 0; i < FeatureCount; ++i)
        idx.push_back(i);
    std::stable_sort(idx.begin(), idx.end(), [&](int a, int b) { return d.a.f[a] > d.a.f[b]; });
    QStringList s;
    for (int i : idx) {
        if (d.a.f[i] < 15 || s.size() >= 3)
            break;
        s << featureName(i) + QStringLiteral(" %1/100").arg(qRound(d.a.f[i]));
    }
    QString v = s.isEmpty() ? tr("Few words of the lists.") : tr("Strongest: %1").arg(s.join(QStringLiteral(" \u00b7 ")));
    if (d.result.valid && d.result.role != Unknown && !d.correction.exists)
        v += tr("; second choice: %1").arg(roleName(d.result.alternative));
    if (d.result.adaptiveWeight > 0.005)
        v += tr("; your examples count %1 %").arg(qRound(d.result.adaptiveWeight * 100));
    if (d.correction.exists)
        v += tr("; corrected by you");
    else if (d.result.role == Unknown)
        v += tr("; role unclear");
    return v;
}

void ArcWindow::fill(QTreeWidgetItem *item, int i)
{
    const Doc &d = m_docs[i];
    item->setData(0, Qt::UserRole, i);
    item->setText(0, d.title);
    item->setText(1, roleName(effectiveRole(d)));
    item->setText(2, valid(d) ? QStringLiteral("%1/100").arg(effectiveStrength(d)) : QStringLiteral("\u2013"));
    item->setText(3, reason(d));
    item->setText(4, keywords(d));
    item->setToolTip(0, d.path);
    item->setToolTip(3, reason(d));
    item->setToolTip(4, keywords(d));
    m_rows[i] = item;
}

void ArcWindow::rebuildTree()
{
    const QSignalBlocker block(m_tree);
    m_tree->clear();
    m_rows.clear();
    for (int i = 0; i < m_docs.size(); i++)
        m_rows << nullptr;
    m_plot->bands.clear();
    m_plot->selected = -1;
    QHash<QString, int> ids;
    for (int i = 0; i < m_docs.size(); ++i)
        ids.insert(m_docs[i].id, i);
    int hue = 0;
    std::function<bool(const QJsonObject &)> contains = [&](const QJsonObject &n) {
        if (ids.contains(n.value(QStringLiteral("id")).toString()))
            return true;
        for (const auto &x : n.value(QStringLiteral("children")).toArray())
            if (contains(x.toObject()))
                return true;
        return false;
    };
    std::function<QPair<int, int>(const QJsonObject &, QTreeWidgetItem *, int, int)> add = [&](const QJsonObject &n, QTreeWidgetItem *parent,
                                                                                               int depth, int bandHue) {
        const QString id = n.value(QStringLiteral("id")).toString(), title = n.value(QStringLiteral("title")).toString();
        const QJsonArray children = n.value(QStringLiteral("children")).toArray();
        const bool folder = n.value(QStringLiteral("folder")).toBool() || !children.isEmpty();
        const int index = ids.value(id, -1);
        if (!folder && index < 0)
            return QPair<int, int>{-1, -1};
        auto *item = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(m_tree);
        item->setText(0, title);
        item->setData(0, Qt::UserRole, -1);
        int lo = index, hi = index;
        if (index >= 0)
            fill(item, index);
        if (folder) {
            if (depth <= 1)
                bandHue = hue++;
            item->setForeground(0, QBrush(ArcPlot::bandColor(palette(), bandHue)));
            for (const auto &child : children) {
                const auto r = add(child.toObject(), item, depth + 1, bandHue);
                if (r.first >= 0) {
                    lo = lo < 0 ? r.first : std::min(lo, r.first);
                    hi = std::max(hi, r.second);
                }
            }
            if (lo >= 0) {
                m_plot->bands << Band{title, id, lo, hi, depth, bandHue};
                if (index < 0) {
                    int sum = 0, count = 0, peak = 0;
                    for (int j = lo; j <= hi; ++j)
                        if (valid(m_docs[j])) {
                            const int v = effectiveStrength(m_docs[j]);
                            sum += v;
                            ++count;
                            peak = std::max(peak, v);
                        }
                    item->setText(2, count ? QStringLiteral("\u00d8 %1").arg(qRound(double(sum) / count)) : QStringLiteral("\u2013"));
                    item->setText(3, tr("%n document(s)", "", hi - lo + 1) + QStringLiteral(" \u00b7 ") + tr("peak %1").arg(peak));
                }
            }
        }
        return QPair<int, int>{lo, hi};
    };
    for (const auto &root : m_binder) {
        const QJsonObject n = root.toObject();
        if (contains(n))
            add(n, nullptr, 0, 0);   // a top folder without a document of the Draft is never shown
    }
    for (int i = 0; i < m_docs.size(); ++i)
        if (!m_rows[i]) {
            auto *item = new QTreeWidgetItem(m_tree);
            fill(item, i);
        }
    m_tree->expandAll();
}

int ArcWindow::selectedIndex() const
{
    QTreeWidgetItem *item = m_tree->currentItem();
    return item ? item->data(0, Qt::UserRole).toInt() : -1;
}

void ArcWindow::selectDocument(int i)
{
    if (i < 0 || i >= m_rows.size() || !m_rows[i])
        return;
    for (QTreeWidgetItem *p = m_rows[i]->parent(); p; p = p->parent())
        p->setExpanded(true);
    m_tree->setCurrentItem(m_rows[i]);
    m_tree->scrollToItem(m_rows[i], QAbstractItemView::PositionAtCenter);
    m_plot->selected = i;
    m_plot->update();
}

void ArcWindow::openSelected()
{
    const int i = selectedIndex();
    if (i >= 0 && i < m_docs.size() && m_host->hasProject())
        m_host->showDocument(m_docs[i].id);
}

bool ArcWindow::saveCorrection(int i, int role, int tension, bool train)
{
    if (i < 0 || i >= m_docs.size() || m_host->apiVersion() < 150 || role < 0 || role >= RoleCount || tension < 0 || tension > 100)
        return false;
    const Doc &d = m_docs[i];
    QString error;
    if (!m_host->setProjectData(kTool, dataName(d.id), correctionJson(role, tension, train, d.a.f, d.position, d.digest), &error)) {
        m_status->setText(error);
        return false;
    }
    reloadCorrections();
    reclassify();
    return true;
}

bool ArcWindow::resetCorrection(int i)
{
    if (i < 0 || i >= m_docs.size() || m_host->apiVersion() < 150)
        return false;
    QString error;
    if (!m_host->setProjectData(kTool, dataName(m_docs[i].id), QByteArray(), &error))
        return false;
    reloadCorrections();
    reclassify();
    return true;
}

void ArcWindow::correctSelected()
{
    const int i = selectedIndex();
    if (i < 0 || i >= m_docs.size())
        return;
    if (m_host->apiVersion() < 150) {
        QMessageBox::warning(this, windowTitle(), tr("Corrections need Quillbinder with tool interface 1.5 or later."));
        return;
    }
    const Doc d = m_docs[i];
    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("storyArcCorrectDialog"));
    dialog.setWindowTitle(tr("Correct the Analysis"));
    auto *form = new QFormLayout(&dialog);
    auto *roles = new QComboBox(&dialog);
    for (int r = 0; r < RoleCount; r++)
        roles->addItem(roleName(r));
    roles->setCurrentIndex(effectiveRole(d));
    auto *value = new QSpinBox(&dialog);
    value->setRange(0, 100);
    value->setValue(std::max(0, effectiveStrength(d)));
    auto *train = new QCheckBox(tr("Use as an example for B"), &dialog);
    train->setChecked(d.correction.train);
    form->addRow(tr("Role:"), roles);
    form->addRow(tr("Tension:"), value);
    form->addRow(train);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel | QDialogButtonBox::Reset, &dialog);
    form->addRow(buttons);
    bool reset = false;
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(buttons->button(QDialogButtonBox::Reset), &QPushButton::clicked, &dialog, [&] {
        reset = true;
        dialog.accept();
    });
    if (dialog.exec() != QDialog::Accepted)
        return;
    const bool ok = reset ? resetCorrection(i) : saveCorrection(i, roles->currentIndex(), value->value(), train->isChecked());
    if (!ok)
        QMessageBox::warning(this, windowTitle(), m_status->text());
}

bool ArcWindow::exportCsv(const QString &file)
{
    QSaveFile out(file);
    if (!out.open(QIODevice::WriteOnly))
        return false;
    // a field that starts like a formula is written as text (a spreadsheet would run it)
    auto quote = [](QString s) {
        if (!s.isEmpty() && QStringLiteral("=+-@\t\r").contains(s.front()))
            s.prepend(QLatin1Char('\''));
        s.replace(QStringLiteral("\""), QStringLiteral("\"\""));
        return QStringLiteral("\"") + s + QStringLiteral("\"");
    };
    out.write("id,path,title,words,role,tension,why,words found\n");
    for (const Doc &d : m_docs) {
        QStringList fields{d.id, d.path, d.title, QString::number(d.words), roleName(effectiveRole(d)),
                           valid(d) ? QString::number(effectiveStrength(d)) : QString(), reason(d), keywords(d)};
        for (QString &s : fields)
            s = quote(s);
        out.write((fields.join(QLatin1Char(',')) + QLatin1Char('\n')).toUtf8());
    }
    return out.commit();
}

bool ArcWindow::exportPng(const QString &file)
{
    const QImage img = m_plot->image();
    return !img.isNull() && img.save(file, "PNG");
}

int ArcWindow::documentCount() const { return int(m_docs.size()); }
QString ArcWindow::documentTitle(int i) const { return i >= 0 && i < m_docs.size() ? m_docs[i].title : QString(); }
QString ArcWindow::roleText(int i) const { return i >= 0 && i < m_docs.size() ? roleName(effectiveRole(m_docs[i])) : QString(); }
int ArcWindow::tensionAt(int i) const { return i >= 0 && i < m_docs.size() && valid(m_docs[i]) ? effectiveStrength(m_docs[i]) : -1; }
QString ArcWindow::languageOf(int i) const
{
    if (i < 0 || i >= m_docs.size())
        return QString();
    return m_docs[i].a.language == Language::German ? QStringLiteral("de") : QStringLiteral("en");
}
int ArcWindow::measuredTexts() const { return property("qbMeasured").toInt(); }
int ArcWindow::bandCount() const { return int(m_plot->bands.size()); }
QString ArcWindow::statusText() const { return m_status->text(); }
void ArcWindow::setMethod(int method) { m_method->setCurrentIndex(std::clamp(method, 0, 1)); }
void ArcWindow::setLanguageChoice(int choice) { m_language->setCurrentIndex(std::clamp(choice, 0, 2)); }
void ArcWindow::setReference(int index) { m_reference->setCurrentIndex(std::clamp(index + 1, 0, m_reference->count() - 1)); }

} // namespace storyarc
