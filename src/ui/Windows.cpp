#include "ui/Windows.h"
#include "ui/NetStatusIcons.h"
#include "ui/LookMenu.h"
#include "ui/Zoom.h"
#include "ui/Commands.h"
#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "core/ItemIcons.h"
#include "ui/AppSettings.h"
#include "ui/MediaView.h"
#include "ui/TextColumnView.h"
#include "ui/TextEditor.h"
#include "ui/WindowCare.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QGuiApplication>
#include <QScrollBar>
#include <QCloseEvent>
#include <QComboBox>
#include <QCursor>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPointingDevice>
#include <QScreen>
#include <QSlider>
#include <QSignalBlocker>
#include <QToolButton>
#include <QVBoxLayout>

namespace qb {

// ------------------------------------------------------------------ composition

CompositionWindow::CompositionWindow(Project *p, const QList<BinderItem *> &items, bool combined,
                                     BinderItem *focusItem, int cursorPos)
    : QWidget(nullptr, Qt::Window), m_project(p)
{
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(tr("Focus Mode"));
    const AppSettings &s = AppSettings::instance();
    if (!p->compositionBackground.isEmpty())
        m_background = QPixmap(p->compositionBackground);

    // composition mode has its own paper; the pages of the page view rest meanwhile
    p->docs()->suspendPageView(true);
    m_pagesSuspended = true;
    m_view = new TextColumnView(this);
    m_view->setFollowsPageView(false);
    m_view->setLookPart(int(lookmenu::Part::Composition)); // a right-click beside the text (0.40.2)
    m_view->setProject(p);
    m_view->setCustomColors(theme::color(theme::Role::CompositionText), theme::color(theme::Role::CompositionPaper),
                            QColor(0, 0, 0, 0));
    m_view->viewport()->setAutoFillBackground(false);
    m_view->setAttribute(Qt::WA_TranslucentBackground);
    // A style sheet on the view itself would freeze the palettes of the
    // editors inside it (colors could not follow the theme while the window
    // is open), so only the scroll bar gets one.
    m_view->verticalScrollBar()->setStyleSheet(QStringLiteral("QScrollBar:vertical { width: 8px; }"));
    m_view->setTypewriter(true);

    // side panel (inspector-like)
    m_side = new QWidget(this);
    m_side->setAutoFillBackground(true);
    auto themed = [this] {
        const QColor paper = theme::color(theme::Role::CompositionPaper), text = theme::color(theme::Role::CompositionText);
        m_view->setCustomColors(text, paper, QColor(0, 0, 0, 0));
        QPalette sp = QApplication::palette();
        sp.setColor(QPalette::Window, paper.lightness() < 128 ? paper.darker(115) : paper.darker(106));
        sp.setColor(QPalette::WindowText, text);
        sp.setColor(QPalette::Base, paper);
        sp.setColor(QPalette::Text, text);
        QColor faded = text;
        faded.setAlpha(120);
        sp.setColor(QPalette::PlaceholderText, faded);
        m_side->setPalette(sp);
        update();
    };
    themed();
    connect(&theme::Notifier::instance(), &theme::Notifier::changed, this, themed);
    auto *sl = new QVBoxLayout(m_side);
    m_sideTitle = new QLineEdit(m_side);
    m_sideSynopsis = new QPlainTextEdit(m_side);
    m_sideSynopsis->setPlaceholderText(tr("Synopsis"));
    m_sideSynopsis->setMaximumHeight(140);
    m_sideNotes = new TextEditor(m_side);
    m_sideNotes->setLineWrapMode(QTextEdit::WidgetWidth);
    sl->addWidget(m_sideTitle);
    sl->addWidget(m_sideSynopsis);
    sl->addWidget(new QLabel(tr("Notes"), m_side));
    sl->addWidget(m_sideNotes, 1);
    m_side->hide();
    connect(m_sideSynopsis, &QPlainTextEdit::textChanged, this, [this] {
        BinderItem *it = m_view->activeItem();
        if (it && m_project && it->synopsis != m_sideSynopsis->toPlainText()) {
            it->synopsis = m_sideSynopsis->toPlainText();
            m_project->notifyItemChanged(it, false);
        }
    });
    connect(m_sideTitle, &QLineEdit::editingFinished, this, [this] {
        BinderItem *it = m_view->activeItem();
        if (it && m_project && it->title != m_sideTitle->text())
            m_project->model()->setData(m_project->model()->indexFor(it), m_sideTitle->text(), Qt::EditRole);
    });
    connect(m_view, &TextColumnView::activeItemChanged, this, &CompositionWindow::updateInspector);

    // control bar
    m_bar = new QWidget(this);
    m_bar->setAutoFillBackground(true);
    QPalette bp = m_bar->palette();
    bp.setColor(QPalette::Window, QColor(20, 22, 26, 235));
    bp.setColor(QPalette::WindowText, QColor(220, 220, 220));
    bp.setColor(QPalette::ButtonText, QColor(220, 220, 220));
    // The buttons and the zoom box are drawn from the same palette as the texts: the bar is dark in every theme, so the
    // button face, the box and the marks are set here and do not follow the theme's light buttons (0.94.0).
    bp.setColor(QPalette::Button, QColor(52, 56, 64));
    bp.setColor(QPalette::Base, QColor(36, 39, 45));
    bp.setColor(QPalette::Text, QColor(220, 220, 220));
    bp.setColor(QPalette::Light, QColor(78, 84, 96));
    bp.setColor(QPalette::Midlight, QColor(65, 70, 80));
    bp.setColor(QPalette::Mid, QColor(40, 43, 50));
    bp.setColor(QPalette::Dark, QColor(14, 15, 18));
    bp.setColor(QPalette::Highlight, QColor(70, 110, 170));
    bp.setColor(QPalette::HighlightedText, QColor(255, 255, 255));
    for (auto g : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
        bp.setColor(g, QPalette::ButtonText, g == QPalette::Disabled ? QColor(170, 170, 170) : QColor(220, 220, 220));
        bp.setColor(g, QPalette::WindowText, g == QPalette::Disabled ? QColor(170, 170, 170) : QColor(220, 220, 220));
        bp.setColor(g, QPalette::Text, g == QPalette::Disabled ? QColor(170, 170, 170) : QColor(220, 220, 220));
    }
    m_bar->setPalette(bp);
    auto *bl = new QHBoxLayout(m_bar);
    bl->setContentsMargins(12, 6, 12, 6);
    m_zoom = new QComboBox(m_bar);
    for (int z : {100, 110, 125, 150, 175, 200, 250})
        m_zoom->addItem(QStringLiteral("%1%").arg(z), z);
    bl->addWidget(new QLabel(tr("Zoom"), m_bar));
    bl->addWidget(m_zoom);
    bl->addSpacing(12);
    bl->addWidget(new QLabel(tr("Paper width"), m_bar));
    m_width = new QSlider(Qt::Horizontal, m_bar);
    m_width->setRange(25, 95);
    m_width->setValue(int(s.compositionPaperWidth * 100));
    m_width->setMaximumWidth(160);
    bl->addWidget(m_width);
    bl->addSpacing(12);
    bl->addWidget(new QLabel(tr("Background fade"), m_bar));
    m_fade = new QSlider(Qt::Horizontal, m_bar);
    m_fade->setRange(0, 100);
    m_fade->setValue(int(s.compositionFade * 100));
    m_fade->setMaximumWidth(140);
    bl->addWidget(m_fade);
    bl->addStretch(1);
    m_count = new QLabel(m_bar);
    bl->addWidget(m_count);
    bl->addStretch(1);
    auto *typewriter = new QToolButton(m_bar);
    typewriter->setText(tr("Typewriter"));
    typewriter->setCheckable(true);
    typewriter->setChecked(true);
    bl->addWidget(typewriter);
    auto *insp = new QToolButton(m_bar);
    insp->setText(tr("Inspector"));
    insp->setCheckable(true);
    bl->addWidget(insp);
    auto *exit = new QToolButton(m_bar);
    exit->setText(tr("Exit (Esc)"));
    bl->addWidget(exit);
    m_bar->hide();
    // Live Sync's status icons at the bottom left, always in view while Live Sync is on (item 177); the bar starts beside
    // them when it shows
    m_net = new NetStatusIcons(this);
    m_net->setPalette(bp);
    m_net->setBackdrop(true);
    m_net->setProjectUuid(livesync::liveSyncControl().model()->projectOfFolder(p->folderPath()).uuid);
    connect(m_net, &NetStatusIcons::sizeChanged, this, &CompositionWindow::updateLayout);

    m_oldZoom = p->docs()->zoom();
    const int wantZoom = s.compositionZoomPercent;
    m_zoom->setCurrentIndex(qMax(0, m_zoom->findData(wantZoom)));
    p->docs()->setZoom(wantZoom / 100.0);

    // Ctrl + mouse wheel (0.21): the zoom list of the bar, one entry per notch
    zoom::setHandler(this, [this](int steps) {
        const int i = qBound(0, m_zoom->currentIndex() + steps, m_zoom->count() - 1);
        if (i == m_zoom->currentIndex())
            return;
        m_zoom->setCurrentIndex(i);
        emit m_zoom->activated(i);
    });
    connect(m_zoom, qOverload<int>(&QComboBox::activated), this, [this](int i) {
        const int z = m_zoom->itemData(i).toInt();
        AppSettings::instance().compositionZoomPercent = z;
        AppSettings::instance().save();
        if (m_project)
            m_project->docs()->setZoom(z / 100.0);
        updateLayout();
    });
    connect(m_width, &QSlider::valueChanged, this, [this](int v) {
        AppSettings::instance().compositionPaperWidth = v / 100.0;
        updateLayout();
    });
    connect(m_width, &QSlider::sliderReleased, this, [] { AppSettings::instance().save(); });
    connect(m_fade, &QSlider::valueChanged, this, [this](int v) {
        AppSettings::instance().compositionFade = v / 100.0;
        update();
    });
    connect(m_fade, &QSlider::sliderReleased, this, [] { AppSettings::instance().save(); });
    connect(typewriter, &QToolButton::toggled, m_view, &TextColumnView::setTypewriter);
    connect(insp, &QToolButton::toggled, this, [this](bool on) {
        m_side->setVisible(on);
        updateInspector();
        updateLayout();
    });
    connect(exit, &QToolButton::clicked, this, &QWidget::close);
    connect(p->docs(), &DocumentStore::countsUpdated, this, [this] {
        int words = 0;
        for (BinderItem *it : m_view->items())
            words += m_project ? m_project->docs()->wordsShown(it) : it->wordCount; // (0.106.0, item 253)
        m_count->setText(tr("%1 words").arg(QLocale().toString(words)));
    });

    m_hover.setInterval(150);
    connect(&m_hover, &QTimer::timeout, this, [this] {
        const QPoint pos = mapFromGlobal(QCursor::pos());
        const bool near = rect().contains(pos) && pos.y() > height() - 70;
        // (Android 0.109.2: it stays while its zoom list is open or a slider of it is held. The list reaches up beyond the edge, and it closed
        // with the bar; the hand that drags a slider goes up beyond it, too, as Linux 0.109.4 has it)
        showBar(near || m_barHeld || m_zoom->view()->isVisible() || m_width->isSliderDown() || m_fade->isSliderDown());
    });
    m_hover.start();
    // (Android 0.109.2) a finger has no pointer that could rest at the bottom edge, and a pen's is gone when it taps: there a
    // tap at the bottom edge brings the bar up, and it stays until a tap beside it
    if (windowcare::tabletMode())
        qApp->installEventFilter(this);

    showItems(items, combined);
    // File > Options > Behaviors > Composition Mode: the screen it opens on (0.21)
    {
        const QString want = AppSettings::instance().compositionScreen;
        QScreen *target = nullptr;
        if (want == QLatin1String("primary"))
            target = QGuiApplication::primaryScreen();
        else if (want != QLatin1String("current"))
            for (QScreen *sc : QGuiApplication::screens())
                if (sc->name() == want)
                    target = sc;
        if (!target) // the screen of the main window (or the one under the mouse)
            target = QApplication::activeWindow() ? QApplication::activeWindow()->screen() : QGuiApplication::screenAt(QCursor::pos());
        if (target)
            setGeometry(target->geometry());
    }
    showFullScreen();
    if (focusItem) {
        m_view->focusItem(focusItem);
        if (TextEditor *e = m_view->activeEditor()) {
            QTextCursor c = e->textCursor();
            c.setPosition(qBound(0, cursorPos, e->document()->characterCount() - 1));
            e->setTextCursor(c);
        }
    } else if (TextEditor *e = m_view->activeEditor()) {
        e->setFocus();
    }
}

CompositionWindow::~CompositionWindow()
{
    if (m_project && m_pagesSuspended)
        m_project->docs()->suspendPageView(false);
}

void CompositionWindow::showBar(bool on)
{
    if (on == m_bar->isVisible())
        return;
    m_bar->setVisible(on);
    m_bar->raise();
    m_net->raise();
}

bool CompositionWindow::eventFilter(QObject *o, QEvent *e)
{
    const QEvent::Type t = e->type();
    const bool press = t == QEvent::MouseButtonPress || t == QEvent::MouseButtonDblClick;
    if ((!press && t != QEvent::MouseMove && t != QEvent::MouseButtonRelease) || !o->isWidgetType()
        || static_cast<QWidget *>(o)->window() != this)
        return QWidget::eventFilter(o, e);
    const auto *me = static_cast<QMouseEvent *>(e);
    const QInputDevice::DeviceType by = me->pointingDevice() ? me->pointingDevice()->type() : QInputDevice::DeviceType::Mouse;
    if (!press) {
        const bool taken = m_tapTaken;
        if (t == QEvent::MouseButtonRelease)
            m_tapTaken = false;
        return taken || QWidget::eventFilter(o, e);
    }
    m_tapTaken = false;
    const QPoint at = mapFromGlobal(me->globalPosition().toPoint());
    if (m_bar->isVisible() && m_bar->geometry().contains(at)) {
        m_barHeld = m_barHeld || by != QInputDevice::DeviceType::Mouse; // (a mouse stays where it is, and so does the bar)
        return QWidget::eventFilter(o, e);
    }
    const bool hand = by == QInputDevice::DeviceType::TouchScreen || by == QInputDevice::DeviceType::Stylus;
    const bool icons = !m_net->isHidden() && m_net->geometry().contains(at);
    if (hand && !icons && me->button() == Qt::LeftButton && at.y() >= height() - m_bar->height() && !m_bar->isVisible()) {
        m_barHeld = m_tapTaken = true;
        showBar(true);
        return true;
    }
    m_barHeld = false;
    return QWidget::eventFilter(o, e);
}

void CompositionWindow::showItems(const QList<BinderItem *> &items, bool combined)
{
    m_view->setItems(items, combined);
    m_view->setCustomColors(theme::color(theme::Role::CompositionText), theme::color(theme::Role::CompositionPaper),
                            QColor(0, 0, 0, 0));
    int words = 0;
    for (BinderItem *it : m_view->items())
        words += it->wordCount;
    m_count->setText(tr("%1 words").arg(QLocale().toString(words)));
    updateLayout();
    if (TextEditor *e = m_view->activeEditor())
        e->setFocus();
    updateInspector();
}

void CompositionWindow::updateInspector()
{
    if (!m_side->isVisible())
        return;
    BinderItem *it = m_view->activeItem();
    if (!it || !m_project)
        return;
    m_sideTitle->setText(it->title);
    if (m_sideSynopsis->toPlainText() != it->synopsis)
        m_sideSynopsis->setPlainText(it->synopsis);
    m_sideNotes->setProjectDocument(m_project, it, m_project->docs()->notes(it->id), true);
}

void CompositionWindow::updateLayout()
{
    const int sideW = m_side->isVisible() ? qMin(360, width() / 4) : 0;
    const int w = int((width() - sideW) * AppSettings::instance().compositionPaperWidth);
    m_view->setGeometry((width() - sideW - w) / 2, 0, w, height());
    m_view->setColumnWidthOverride(w - 40);
    m_view->setTopMargin(qMax(24, height() / 9));
    m_side->setGeometry(width() - sideW, 0, sideW, height());
    m_bar->setGeometry(0, height() - 48, width(), 48);
    if (m_net) {
        const QSize s = m_net->sizeHint();
        m_net->setGeometry(12, height() - 24 - s.height() / 2, s.width(), s.height());
        m_net->raise();
        m_bar->layout()->setContentsMargins(m_net->isHidden() ? 12 : 24 + s.width(), 6, 12, 6);
    }
}

void CompositionWindow::resizeEvent(QResizeEvent *e)
{
    QWidget::resizeEvent(e);
    updateLayout();
}

void CompositionWindow::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const AppSettings &s = AppSettings::instance();
    if (!m_background.isNull())
        p.drawPixmap(rect(), m_background.scaled(size(), Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation));
    else
        p.fillRect(rect(), theme::color(theme::Role::CompositionBackground));
    if (s.compositionFade > 0) {
        QColor c = theme::color(theme::Role::CompositionBackground);
        c.setAlphaF(float(s.compositionFade));
        p.fillRect(rect(), c);
    }
    // paper
    const QRect paper = m_view->geometry();
    p.fillRect(paper, theme::color(theme::Role::CompositionPaper));
}

void CompositionWindow::keyPressEvent(QKeyEvent *e)
{
    // F11 always closes; Escape unless File > Options > Behaviors > Composition Mode says no (0.21)
    if ((e->key() == Qt::Key_Escape && AppSettings::instance().compositionEscCloses) || e->key() == Qt::Key_F11) {
        close();
        return;
    }
    // the shortcuts of the commands of the main window (they may have been changed there)
    const QKeySequence pressed(e->keyCombination());
    auto is = [&pressed](const char *command) {
        const QKeySequence ks = commands::shortcutOf(QLatin1String(command));
        return !ks.isEmpty() && ks == pressed;
    };
    if (is("prevDoc") || is("nextDoc")) {
        emit navigate(is("nextDoc"));
        return;
    }
    if (is("back") || is("forward")) {
        emit historyRequested(is("back"));
        return;
    }
    QWidget::keyPressEvent(e);
}

void CompositionWindow::closeEvent(QCloseEvent *e)
{
    BinderItem *it = m_view->activeItem();
    int pos = 0;
    if (TextEditor *ed = m_view->activeEditor())
        pos = ed->textCursor().position();
    if (m_project)
        m_project->docs()->setZoom(m_oldZoom);
    if (m_project && m_pagesSuspended)
        m_project->docs()->suspendPageView(false);
    m_pagesSuspended = false;
    emit closed(it, pos);
    QWidget::closeEvent(e);
}

} // namespace qb
