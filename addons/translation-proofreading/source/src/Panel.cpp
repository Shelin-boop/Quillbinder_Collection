#include "Panel.h"

#include "DeepL.h"
#include "TranslateTool.h"

#include <QAbstractTextDocumentLayout>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QFontMetrics>
#include <QFrame>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLocale>
#include <QMenu>
#include <QMouseEvent>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSplitter>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QVBoxLayout>
#include <QWheelEvent>

using namespace qb::tools;

namespace tp {

namespace {

enum Prop {
    UnitProp = QTextFormat::UserProperty + 1,
    WordProp,
    SegmentProp,
};

// The hint in an empty text field. Qt's own placeholder text was cut off at a narrow width; this label wraps its words over the
// whole viewport and goes away with the first text.
class WrappedPlaceholder : public QLabel
{
public:
    WrappedPlaceholder(QAbstractScrollArea *area, QTextDocument *doc, const QString &text)
        : QLabel(text, area->viewport())
        , m_doc(doc)
    {
        setObjectName(QStringLiteral("tpPlaceholder"));
        setWordWrap(true);
        setAlignment(Qt::AlignTop | Qt::AlignLeft);
        setMargin(4);
        setAttribute(Qt::WA_TransparentForMouseEvents);
        QPalette p = palette();
        p.setColor(QPalette::WindowText, p.color(QPalette::PlaceholderText));
        setPalette(p);
        area->viewport()->installEventFilter(this);
        connect(doc, &QTextDocument::contentsChanged, this, [this] { refresh(); });
        refresh();
    }
    bool eventFilter(QObject *o, QEvent *e) override
    {
        if (e->type() == QEvent::Resize)
            refresh();
        return QLabel::eventFilter(o, e);
    }
    void refresh()
    {
        setGeometry(parentWidget()->rect());
        setVisible(m_doc->isEmpty());
    }

private:
    QTextDocument *m_doc;
};

QString posName(const QString &pos)
{
    if (pos == QLatin1String("noun"))
        return Panel::tr("Noun");
    if (pos == QLatin1String("verb"))
        return Panel::tr("Verb");
    if (pos == QLatin1String("adjective"))
        return Panel::tr("Adjective");
    if (pos == QLatin1String("adverb"))
        return Panel::tr("Adverb");
    if (pos.isEmpty())
        return QString();
    QString p = pos;
    p[0] = p.at(0).toUpper();
    return p;
}

// 2.1: what a text sent to DeepL is translated by: the text and the settings (not the text around it, which changes with every sentence
// in the editor)
QString onlineKeyOf(const Request &r)
{
    QStringList parts{r.text, r.from, r.to, r.taskChoice, r.tone, QString::number(int(r.context)), QString::number(int(r.rules.noEmDash)),
                      QString::number(int(r.rules.american)), QString::number(int(r.rules.curlyQuotes)), QString::number(int(r.rules.plainEllipsis))};
    for (const auto &p : r.rules.replacements)
        parts << p.first << p.second;
    return parts.join(QChar(0x1f));
}

QString heldText(int characters)
{
    return characters == 1 ? Panel::tr("Not sent yet (1 character): press Translate with DeepL.")
                           : Panel::tr("Not sent yet (%1 characters): press Translate with DeepL.").arg(QLocale().toString(characters));
}

int paneIndex(QObject *o)
{
    for (; o; o = o->parent()) {
        const QVariant v = o->property("tpPane");
        if (v.isValid())
            return v.toInt();
    }
    return -1;
}

} // namespace

// ---------------------------------------------------------------- InputEdit

InputEdit::InputEdit(QWidget *parent)
    : QPlainTextEdit(parent)
{
    setObjectName(QStringLiteral("tpInput"));
    new WrappedPlaceholder(this, document(),
                           tr("Type or paste your text here. It is translated or proofread while you type: choose the "
                              "languages and the style above. One word gets its meanings, similar and related words."));
    setMouseTracking(true);
    viewport()->setMouseTracking(true);   // moving the pointer away from the clicked word ends the wait
    m_rest.setSingleShot(true);
    m_rest.setInterval(1000);
    connect(&m_rest, &QTimer::timeout, this, [this] {
        if (m_restPos >= 0)
            emit wordRested(m_restPos, m_restGlobal);
        m_restPos = -1;
    });
}

void InputEdit::replaceAll(const QString &text)
{
    QTextCursor c(document());
    c.beginEditBlock();
    c.select(QTextCursor::Document);
    c.insertText(text);
    c.endEditBlock();
    setTextCursor(c);
}

void InputEdit::mousePressEvent(QMouseEvent *e)
{
    m_rest.stop();
    m_restPos = -1;
    QPlainTextEdit::mousePressEvent(e);
    if (e->button() == Qt::LeftButton && !(e->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier))) {
        m_pressPos = e->pos();
        m_restPos = cursorForPosition(e->pos()).position();
        m_restGlobal = e->globalPosition().toPoint();
    }
}

void InputEdit::mouseMoveEvent(QMouseEvent *e)
{
    QPlainTextEdit::mouseMoveEvent(e);
    if (m_restPos >= 0 && (e->pos() - m_pressPos).manhattanLength() > 4) {
        m_rest.stop();
        m_restPos = -1;
    }
}

void InputEdit::mouseReleaseEvent(QMouseEvent *e)
{
    QPlainTextEdit::mouseReleaseEvent(e);
    // a plain click only places the cursor; resting on the word for about a second shows its similar words
    if (m_restPos >= 0 && e->button() == Qt::LeftButton && !textCursor().hasSelection() && (e->pos() - m_pressPos).manhattanLength() <= 4)
        m_rest.start();
    else {
        m_rest.stop();
        m_restPos = -1;
    }
}

void InputEdit::mouseDoubleClickEvent(QMouseEvent *e)
{
    m_rest.stop();
    m_restPos = -1;
    QPlainTextEdit::mouseDoubleClickEvent(e);   // the word is selected as usual
    emit wordDoubleClicked(cursorForPosition(e->pos()).position());
}

void InputEdit::keyPressEvent(QKeyEvent *e)
{
    m_rest.stop();
    m_restPos = -1;
    QPlainTextEdit::keyPressEvent(e);
}

// ---------------------------------------------------------------- OutputView

OutputView::OutputView(QWidget *parent)
    : QTextBrowser(parent)
{
    setObjectName(QStringLiteral("tpOutput"));
    setOpenLinks(false);
    new WrappedPlaceholder(this, document(),
                           tr("The result appears here. A click on a word offers other words; a double click shows what the "
                              "dictionary says about it, below."));
    viewport()->setCursor(Qt::PointingHandCursor);
    m_clickTimer.setSingleShot(true);
    m_clickTimer.setInterval(QApplication::doubleClickInterval());
    connect(&m_clickTimer, &QTimer::timeout, this, [this] {
        if (m_clickPos >= 0)
            emit wordClicked(m_clickPos, m_clickGlobal);
    });
}

int OutputView::charAt(const QPoint &viewportPos) const
{
    const QPoint docPos = viewportPos + QPoint(horizontalScrollBar()->value(), verticalScrollBar()->value());
    return document()->documentLayout()->hitTest(docPos, Qt::ExactHit);
}

void OutputView::mousePressEvent(QMouseEvent *e)
{
    m_pressPos = e->pos();
    QTextBrowser::mousePressEvent(e);
}

void OutputView::mouseReleaseEvent(QMouseEvent *e)
{
    QTextBrowser::mouseReleaseEvent(e);
    if (m_clickPos == -2) {   // the release of a double click
        m_clickPos = -1;
        return;
    }
    if (e->button() != Qt::LeftButton || (e->pos() - m_pressPos).manhattanLength() > 4)
        return;
    const QString href = anchorAt(e->pos());
    if (!href.isEmpty()) {
        emit linkClicked(href, e->globalPosition().toPoint());
        return;
    }
    const int pos = charAt(e->pos());
    if (pos >= 0) {
        m_clickPos = pos;
        m_clickGlobal = e->globalPosition().toPoint();
        m_clickTimer.start();
    }
}

void OutputView::mouseDoubleClickEvent(QMouseEvent *e)
{
    m_clickTimer.stop();
    const int pos = charAt(e->pos());
    m_clickPos = -2;
    if (pos >= 0)
        emit wordDoubleClicked(pos);
}

// ---------------------------------------------------------------- Panel

Panel::Panel(TranslateTool *tool, Place place, QWidget *parent)
    : QWidget(parent)
    , m_tool(tool)
    , m_place(place)
{
    setObjectName(place == Place::Window ? QStringLiteral("tpWindowPanel") : QStringLiteral("tpInspectorPanel"));

    // the input pane
    m_inputPane = new QWidget(this);
    m_inputPane->setObjectName(QStringLiteral("tpInputPane"));
    m_input = new InputEdit(m_inputPane);
    auto *il = new QVBoxLayout(m_inputPane);
    il->setContentsMargins(0, 0, 0, 0);
    il->addWidget(m_input);
    connect(m_input, &QPlainTextEdit::textChanged, this, [this] {
        if (!m_programmatic)
            userTyped();
        updateButtons();
    });
    connect(m_input, &InputEdit::wordDoubleClicked, this, &Panel::describeInput);
    connect(m_input, &InputEdit::wordRested, this, &Panel::inputRested);

    // the output pane
    m_outputPane = new QWidget(this);
    m_outputPane->setObjectName(QStringLiteral("tpOutputPane"));
    m_output = new OutputView(m_outputPane);
    m_notesLabel = new QLabel(m_outputPane);
    m_notesLabel->setObjectName(QStringLiteral("tpNotes"));
    m_notesLabel->setWordWrap(true);
    m_notesLabel->setVisible(false);
    auto *ol = new QVBoxLayout(m_outputPane);
    ol->setContentsMargins(0, 0, 0, 0);
    ol->addWidget(m_output, 1);
    ol->addWidget(m_notesLabel);
    connect(m_output, &OutputView::wordClicked, this, &Panel::outputClicked);
    connect(m_output, &OutputView::wordDoubleClicked, this, &Panel::describeOutput);
    connect(m_output, &OutputView::linkClicked, this, &Panel::listClicked);

    // the explanation pane: the status and the progress, then what the dictionary says
    m_explainPane = new QWidget(this);
    m_explainPane->setObjectName(QStringLiteral("tpExplanationPane"));
    m_status = new QLabel(tr("Ready."), m_explainPane);
    m_status->setObjectName(QStringLiteral("tpStatus"));
    m_status->setWordWrap(true);
    m_status->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_progress = new QProgressBar(m_explainPane);
    m_progress->setObjectName(QStringLiteral("tpProgress"));
    m_progress->setTextVisible(false);
    m_progress->setMaximumHeight(8);
    m_progress->setRange(0, 1);
    m_progress->setValue(0);
    m_explain = new QTextBrowser(m_explainPane);
    m_explain->setObjectName(QStringLiteral("tpExplanation"));
    m_explain->setOpenLinks(false);
    new WrappedPlaceholder(m_explain, m_explain->document(),
                           tr("Double-click a word in the text or in the result: what the dictionary says about it appears "
                              "here, with the status of the work above."));
    auto *el = new QVBoxLayout(m_explainPane);
    el->setContentsMargins(0, 0, 0, 0);
    el->addWidget(m_status);
    el->addWidget(m_progress);
    el->addWidget(m_explain, 1);

    m_settingsPane = buildSettingsPane();

    // the fixed line, and the notice of something missing
    m_fixed = new QLabel(tr("This tool only suggests: every suggestion needs someone who knows both languages to check it."), this);
    m_fixed->setObjectName(QStringLiteral("tpSuggestions"));
    m_fixed->setWordWrap(true);
    QFont bold = m_fixed->font();
    bold.setBold(true);
    m_fixed->setFont(bold);
    m_notice = new QWidget(this);
    m_notice->setObjectName(QStringLiteral("tpNotice"));
    auto *nl = new QHBoxLayout(m_notice);
    nl->setContentsMargins(0, 0, 0, 0);
    m_noticeText = new QLabel(m_notice);
    m_noticeText->setWordWrap(true);
    m_noticeButton = new QPushButton(tr("Options..."), m_notice);
    m_noticeButton->setObjectName(QStringLiteral("tpNoticeButton"));
    nl->addWidget(m_noticeText, 1);
    nl->addWidget(m_noticeButton);
    connect(m_noticeButton, &QPushButton::clicked, m_tool, &TranslateTool::showOptions);
    m_notice->setVisible(false);
    buildOnlineStrip();

    m_pause.setSingleShot(true);
    m_pause.setInterval(typingPause());
    connect(&m_pause, &QTimer::timeout, this, [this] { startWork(); });

    // the panes zoom on their own with Ctrl+wheel
    const struct {
        QWidget *w;
        Pane p;
    } zoomables[] = {{m_input, Pane::Input}, {m_output, Pane::Output}, {m_explain, Pane::Explanation}};
    for (const auto &z : zoomables) {
        z.w->setProperty("tpPane", int(z.p));
        z.w->installEventFilter(this);
        if (auto *area = qobject_cast<QAbstractScrollArea *>(z.w)) {
            area->viewport()->setProperty("tpPane", int(z.p));
            area->viewport()->installEventFilter(this);
        }
        m_baseSize.insert(int(z.p), z.w->font().pointSize() > 0 ? z.w->font().pointSize() : 10);
    }
    m_settingsBody->setProperty("tpPane", int(Pane::Settings));
    m_baseSize.insert(int(Pane::Settings), m_settingsBody->font().pointSize() > 0 ? m_settingsBody->font().pointSize() : 10);
    const QList<QWidget *> inside = m_settingsBody->findChildren<QWidget *>();
    for (QWidget *w : inside)
        w->installEventFilter(this);
    m_settingsScroll->viewport()->installEventFilter(this);
    m_settingsScroll->viewport()->setProperty("tpPane", int(Pane::Settings));

    if (place == Place::Window)
        buildWindowLayout();
    else
        buildInspectorLayout();

    for (Pane p : {Pane::Input, Pane::Settings, Pane::Output, Pane::Explanation})
        m_zoom.insert(int(p), m_tool->setting(QStringLiteral("zoom-%1").arg(int(p)), 0).toInt());
    applyZoom();
    fillLanguageBoxes();
    syncBoxesFromSettings();
    updateButtons();
    updateNotice();
    m_tool->warmUp();
}

Panel::~Panel() = default;

// 2.1: seen at once, in every theme: its own colors, the service's name and what it means. (DeepL's terms ask for its name or its logo
// beside what it translated; the logo is DeepL's own and is not part of this program.)
QWidget *Panel::buildOnlineStrip()
{
    m_online = new QFrame(this);
    m_online->setObjectName(QStringLiteral("tpOnline"));
    m_online->setStyleSheet(QStringLiteral("QFrame#tpOnline { background: #ffd978; border: 1px solid #b07800; border-radius: 4px; }"
                                           "QFrame#tpOnline QLabel { color: #2b1d00; background: transparent; }"
                                           "QFrame#tpOnline QLabel#tpOnlineName { color: #ffffff; background: #7a3b00; border-radius: 3px; "
                                           "padding: 1px 6px; font-weight: bold; }"));
    auto *g = new QGridLayout(m_online);
    g->setContentsMargins(6, 4, 6, 4);
    g->setVerticalSpacing(4);
    auto *name = new QLabel(tr("DeepL (online)"), m_online);
    name->setObjectName(QStringLiteral("tpOnlineName"));
    m_onlineText = new QLabel(m_online);
    m_onlineText->setObjectName(QStringLiteral("tpOnlineText"));
    m_onlineText->setWordWrap(true);
    m_send = new QPushButton(tr("Translate with DeepL"), m_online);
    m_send->setObjectName(QStringLiteral("tpSend"));
    m_send->setToolTip(tr("Sends your text to DeepL over the internet, with Context also the text around it. Nothing is sent while you "
                          "type."));
    m_onlineOff = new QPushButton(tr("Turn Off"), m_online);
    m_onlineOff->setObjectName(QStringLiteral("tpOnlineOff"));
    m_onlineOff->setToolTip(tr("Translates on this computer again. DeepL is switched on in File > Options > Translation Helper."));
    if (m_place == Place::Window) {
        g->addWidget(name, 0, 0, Qt::AlignVCenter);
        g->addWidget(m_onlineText, 0, 1);
        g->addWidget(m_send, 0, 2);
        g->addWidget(m_onlineOff, 0, 3);
        g->setColumnStretch(1, 1);
    } else {
        g->addWidget(name, 0, 0, Qt::AlignLeft);
        g->addWidget(m_onlineText, 1, 0, 1, 3);
        g->addWidget(m_send, 2, 0, 1, 2);
        g->addWidget(m_onlineOff, 2, 2);
        g->setColumnStretch(1, 1);
    }
    connect(m_send, &QPushButton::clicked, this, &Panel::translateOnline);
    connect(m_onlineOff, &QPushButton::clicked, this, [this] {
        m_tool->setSetting(QStringLiteral("deepl"), false);
        m_tool->settingsApplied();
    });
    m_online->setVisible(false);
    return m_online;
}

QWidget *Panel::buildSettingsPane()
{
    m_settingsBody = new QWidget;
    m_settingsBody->setObjectName(QStringLiteral("tpSettingsBody"));
    auto *g = new QGridLayout(m_settingsBody);
    g->setContentsMargins(2, 2, 2, 2);
    // The settings pane is a sixth of the panel, so it is laid out to be low: in the window the five drop-downs stand side by side
    // (the label above each) and the buttons in one row below; in the inspector two label-and-drop-down pairs share a row.
    const bool wide = m_place == Place::Window;
    int slot = 0;
    auto addRow = [&](int, const QString &label, QComboBox *&box, const QString &name, const QString &tip) {
        auto *l = new QLabel(label, m_settingsBody);
        box = new QComboBox(m_settingsBody);
        box->setObjectName(name);
        box->setToolTip(tip);
        box->setFocusPolicy(Qt::StrongFocus);
        box->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        box->setMinimumContentsLength(8);
        if (wide) {
            g->addWidget(l, 0, slot);
            g->addWidget(box, 1, slot);
            g->setColumnStretch(slot, 1);
        } else {
            g->addWidget(l, slot / 2, (slot % 2) * 2);
            g->addWidget(box, slot / 2, (slot % 2) * 2 + 1);
            g->setColumnStretch((slot % 2) * 2 + 1, 1);
        }
        ++slot;
    };
    addRow(0, tr("Input language"), m_inLang, QStringLiteral("tpInLanguage"),
           tr("The language of your text; Automatic finds it."));
    addRow(1, tr("Output language"), m_outLang, QStringLiteral("tpOutLanguage"), tr("The language of the translation."));
    addRow(2, tr("Style"), m_style, QStringLiteral("tpStyle"),
           tr("Correct stays close to the text; By meaning is free and natural."));
    addRow(3, tr("Tone"), m_tone, QStringLiteral("tpTone"), tr("For translating and for proofreading."));
    addRow(4, tr("Task"), m_task, QStringLiteral("tpTask"),
           tr("Automatic proofreads when the text is in the output language, and translates otherwise."));
    m_style->addItem(tr("Correct"), QStringLiteral("correct"));
    m_style->addItem(tr("By meaning"), QStringLiteral("meaning"));
    m_tone->addItem(tr("Formal"), QStringLiteral("formal"));
    m_tone->addItem(tr("Informal"), QStringLiteral("informal"));
    m_tone->addItem(tr("Novel"), QStringLiteral("novel"));
    m_task->addItem(tr("Automatic"), QStringLiteral("auto"));
    m_task->addItem(tr("Proofreading"), QStringLiteral("proofread"));
    m_task->addItem(tr("Translation"), QStringLiteral("translate"));
    m_contextBox = new QCheckBox(tr("Context"), m_settingsBody);
    m_contextBox->setObjectName(QStringLiteral("tpContext"));
    m_contextBox->setFocusPolicy(Qt::StrongFocus);
    m_contextBox->setToolTip(tr("The sentences around your text go along, so that the model sees who and what is meant: those in the "
                                "editor, when your text stands there, and those before it here. They are not translated. "
                                "For translating with Hy-MT3."));
    if (wide)
        g->addWidget(m_contextBox, 1, slot);
    else
        g->addWidget(m_contextBox, slot / 2, (slot % 2) * 2, 1, 2);

    auto button = [&](const QString &text, const QString &name, const QString &tip) {
        auto *b = new QPushButton(text, m_settingsBody);
        b->setObjectName(name);
        b->setToolTip(tip);
        return b;
    };
    m_back = button(tr("Translate Back"), QStringLiteral("tpBack"),
                    tr("The top output becomes the input and is translated back into the language of the text it came from."));
    m_into = button(tr("Into Editor"), QStringLiteral("tpIntoEditor"),
                    tr("Puts the top output into the editor at the cursor; a selection there is replaced."));
    m_copy = button(tr("Copy"), QStringLiteral("tpCopy"), tr("Copies the top output to the clipboard."));
    m_stop = button(tr("Stop"), QStringLiteral("tpStop"), tr("Stops the work that is running."));
    m_window = button(m_place == Place::Window ? tr("Inspector") : tr("Window"), QStringLiteral("tpWindow"),
                      m_place == Place::Window ? tr("Puts the Translation Helper back into the inspector.")
                                               : tr("Opens the Translation Helper in a window of its own."));
    // 2.0.x: in the narrow inspector (about 330 px) the five buttons do not fit in one row (they were cut in half): two rows of
    // three and two; the wide settings pane keeps one row
    auto *buttons = new QGridLayout;
    buttons->setContentsMargins(0, 0, 0, 0);
    {
        int n = 0;
        for (QPushButton *b : {m_back, m_into, m_copy, m_stop, m_window}) {
            buttons->addWidget(b, wide ? 0 : n / 3, wide ? n : n % 3);
            ++n;
        }
        for (int c = 0; c < (wide ? 5 : 3); ++c)
            buttons->setColumnStretch(c, 1);
    }
    g->addLayout(buttons, wide ? 2 : 3, 0, 1, wide ? 6 : 4);
    g->setRowStretch(wide ? 3 : 4, 1);

    connect(m_inLang, &QComboBox::activated, this, [this] { settingChanged(); });
    connect(m_outLang, &QComboBox::activated, this, [this] { settingChanged(); });
    connect(m_style, &QComboBox::activated, this, [this] { settingChanged(); });
    connect(m_tone, &QComboBox::activated, this, [this] { settingChanged(); });
    connect(m_task, &QComboBox::activated, this, [this] { settingChanged(); });
    connect(m_contextBox, &QCheckBox::clicked, this, [this] { settingChanged(); });
    connect(m_back, &QPushButton::clicked, this, &Panel::translateBack);
    connect(m_into, &QPushButton::clicked, this, &Panel::putIntoEditor);
    connect(m_copy, &QPushButton::clicked, this, &Panel::copyResult);
    connect(m_stop, &QPushButton::clicked, this, &Panel::stop);
    connect(m_window, &QPushButton::clicked, this, [this] {
        if (m_place == Place::Window)
            moveToInspector();
        else
            moveToWindow();
    });

    m_settingsScroll = new QScrollArea(this);
    m_settingsScroll->setObjectName(QStringLiteral("tpSettingsPane"));
    m_settingsScroll->setWidgetResizable(true);
    m_settingsScroll->setFrameShape(QFrame::NoFrame);
    m_settingsScroll->setWidget(m_settingsBody);
    return m_settingsScroll;
}

void Panel::fillLanguageBoxes()
{
    m_inLang->clear();
    m_outLang->clear();
    m_inLang->addItem(tr("Automatic"), QStringLiteral("auto"));
    for (const Language &l : languages()) {
        m_inLang->addItem(languageLabel(l.code), l.code);
        m_outLang->addItem(languageLabel(l.code), l.code);
    }
}

void Panel::syncBoxesFromSettings()
{
    auto set = [](QComboBox *b, const QString &value) {
        const int i = b->findData(value);
        if (i >= 0)
            b->setCurrentIndex(i);
    };
    set(m_inLang, m_transient ? m_transientIn : m_tool->setting(QStringLiteral("inLang"), QStringLiteral("auto")).toString());
    set(m_outLang, m_transient ? m_transientOut : m_tool->setting(QStringLiteral("outLang"), QStringLiteral("en")).toString());
    set(m_style, m_tool->setting(QStringLiteral("style"), QStringLiteral("correct")).toString());
    set(m_tone, m_tool->setting(QStringLiteral("tone"), QStringLiteral("novel")).toString());
    set(m_task, m_transient ? QStringLiteral("translate") : m_tool->setting(QStringLiteral("task"), QStringLiteral("auto")).toString());
    m_contextBox->setChecked(m_tool->setting(QStringLiteral("context"), true).toBool());
    m_input->setRestDelay(m_tool->setting(QStringLiteral("restMs"), 1000).toInt());
}

void Panel::buildInspectorLayout()
{
    auto *l = new QVBoxLayout(this);
    l->setContentsMargins(4, 4, 4, 4);
    l->addWidget(m_fixed);
    l->addWidget(m_online);
    l->addWidget(m_notice);
    m_split = new QSplitter(Qt::Vertical, this);
    m_split->setObjectName(QStringLiteral("tpSplitter"));
    m_split->setChildrenCollapsible(false);
    m_split->addWidget(m_inputPane);
    m_split->addWidget(m_settingsPane);
    m_split->addWidget(m_outputPane);
    m_split->addWidget(m_explainPane);
    // a third, a sixth, a third, a sixth
    m_split->setStretchFactor(0, 2);
    m_split->setStretchFactor(1, 1);
    m_split->setStretchFactor(2, 2);
    m_split->setStretchFactor(3, 1);
    l->addWidget(m_split, 1);
}

void Panel::buildWindowLayout()
{
    auto *l = new QVBoxLayout(this);
    l->setContentsMargins(4, 4, 4, 4);
    l->addWidget(m_fixed);
    l->addWidget(m_online);
    l->addWidget(m_notice);
    m_split = new QSplitter(Qt::Vertical, this);
    m_split->setObjectName(QStringLiteral("tpSplitter"));
    m_split->setChildrenCollapsible(false);
    m_ioSplit = new QSplitter(Qt::Horizontal, m_split);
    m_ioSplit->setObjectName(QStringLiteral("tpIoSplitter"));
    m_ioSplit->setChildrenCollapsible(false);
    m_ioSplit->addWidget(m_inputPane);
    m_ioSplit->addWidget(m_outputPane);
    m_ioSplit->setStretchFactor(0, 1);
    m_ioSplit->setStretchFactor(1, 1);
    m_split->addWidget(m_settingsPane);
    m_split->addWidget(m_ioSplit);
    m_split->addWidget(m_explainPane);
    // settings a sixth across the top, input and output a third each, explanation a sixth across the bottom
    m_split->setStretchFactor(0, 1);
    m_split->setStretchFactor(1, 4);
    m_split->setStretchFactor(2, 1);
    l->addWidget(m_split, 1);
}

QWidget *Panel::pane(Pane p) const
{
    switch (p) {
    case Pane::Input: return m_inputPane;
    case Pane::Settings: return m_settingsPane;
    case Pane::Output: return m_outputPane;
    case Pane::Explanation: return m_explainPane;
    }
    return nullptr;
}

void Panel::showEvent(QShowEvent *e)
{
    QWidget::showEvent(e);
    if (m_sized)
        return;
    m_sized = true;
    const QByteArray saved = m_tool->setting(QStringLiteral("panes-%1").arg(int(m_place))).toByteArray();
    if (!saved.isEmpty() && m_split->restoreState(saved)) {
        if (m_ioSplit)
            m_ioSplit->restoreState(m_tool->setting(QStringLiteral("panes-io")).toByteArray());
    } else {
        const int h = qMax(60, m_split->height());
        if (m_place == Place::Window)
            m_split->setSizes({h / 6, h * 4 / 6, h / 6});
        else
            m_split->setSizes({h * 2 / 6, h / 6, h * 2 / 6, h / 6});
        if (m_ioSplit)
            m_ioSplit->setSizes({m_ioSplit->width() / 2, m_ioSplit->width() / 2});
    }
    connect(m_split, &QSplitter::splitterMoved, this, [this] { saveSplitters(); });
    if (m_ioSplit)
        connect(m_ioSplit, &QSplitter::splitterMoved, this, [this] { saveSplitters(); });
}

void Panel::saveSplitters()
{
    m_tool->setSetting(QStringLiteral("panes-%1").arg(int(m_place)), m_split->saveState());
    if (m_ioSplit)
        m_tool->setSetting(QStringLiteral("panes-io"), m_ioSplit->saveState());
}

// ---------------------------------------------------------------- zoom

bool Panel::eventFilter(QObject *watched, QEvent *e)
{
    if (e->type() == QEvent::Wheel) {
        auto *w = static_cast<QWheelEvent *>(e);
        const int pane = paneIndex(watched);
        if (pane >= 0 && (w->modifiers() & Qt::ControlModifier)) {
            const int dy = w->angleDelta().y();
            if (dy != 0)
                zoomPane(Pane(pane), dy > 0 ? 1 : -1);
            return true;   // never zoomed by the widget itself: the pane under the pointer is the one that zooms
        }
        // a drop-down in the settings pane does not take the plain wheel: it scrolls the pane
        if (qobject_cast<QComboBox *>(watched) && !static_cast<QWidget *>(watched)->hasFocus()) {
            QApplication::sendEvent(m_settingsScroll->viewport(), e);
            return true;
        }
    }
    return QWidget::eventFilter(watched, e);
}

void Panel::zoomPane(Pane p, int steps)
{
    const int now = qBound(-4, m_zoom.value(int(p), 0) + steps, 24);
    m_zoom[int(p)] = now;
    applyZoom();
    m_tool->setSetting(QStringLiteral("zoom-%1").arg(int(p)), now);
}

void Panel::applyZoom()
{
    auto apply = [this](Pane p, QWidget *w) {
        QFont f = w->font();
        f.setPointSize(qMax(5, m_baseSize.value(int(p), 10) + m_zoom.value(int(p), 0)));
        w->setFont(f);
    };
    apply(Pane::Input, m_input);
    apply(Pane::Output, m_output);
    apply(Pane::Explanation, m_explain);
    apply(Pane::Settings, m_settingsBody);
}

// ---------------------------------------------------------------- settings

int Panel::typingPause() const
{
    return qBound(100, m_tool->setting(QStringLiteral("typingPause"), 700).toInt(), 5000);
}

void Panel::chooseInLanguage(const QString &code)
{
    const int i = m_inLang->findData(code);
    if (i >= 0)
        m_inLang->setCurrentIndex(i);
    settingChanged();
}

void Panel::chooseOutLanguage(const QString &code)
{
    const int i = m_outLang->findData(code);
    if (i >= 0)
        m_outLang->setCurrentIndex(i);
    settingChanged();
}

void Panel::chooseStyle(const QString &id)
{
    const int i = m_style->findData(id);
    if (i >= 0)
        m_style->setCurrentIndex(i);
    settingChanged();
}

void Panel::chooseTone(const QString &id)
{
    const int i = m_tone->findData(id);
    if (i >= 0)
        m_tone->setCurrentIndex(i);
    settingChanged();
}

void Panel::chooseTask(const QString &id)
{
    const int i = m_task->findData(id);
    if (i >= 0)
        m_task->setCurrentIndex(i);
    settingChanged();
}

void Panel::chooseContext(bool on)
{
    m_contextBox->setChecked(on);
    settingChanged();
}

void Panel::settingChanged()
{
    // the writer's choice in a drop-down becomes the setting (also while Translate back's languages stand in them)
    m_transient = false;
    m_tool->setSetting(QStringLiteral("inLang"), m_inLang->currentData().toString());
    m_tool->setSetting(QStringLiteral("outLang"), m_outLang->currentData().toString());
    m_tool->setSetting(QStringLiteral("style"), m_style->currentData().toString());
    m_tool->setSetting(QStringLiteral("tone"), m_tone->currentData().toString());
    m_tool->setSetting(QStringLiteral("task"), m_task->currentData().toString());
    m_tool->setSetting(QStringLiteral("context"), m_contextBox->isChecked());
    m_tool->panelSettingsChanged(this);
    // another setting replaces the work that runs
    if (!inputText().trimmed().isEmpty())
        startWork();
}

void Panel::resetTransient()
{
    if (!m_transient)
        return;
    m_transient = false;
    syncBoxesFromSettings();
}

void Panel::reloadSettingsQuietly()
{
    syncBoxesFromSettings();
}

void Panel::reloadSettings()
{
    syncBoxesFromSettings();
    m_pause.setInterval(typingPause());
    updateNotice();
    updateButtons();
    if (!inputText().trimmed().isEmpty())
        startWork();   // a changed option replaces the work that runs
}

// ---------------------------------------------------------------- the work

QString Panel::inputText() const
{
    return m_input->toPlainText();
}

void Panel::setInput(const QString &text)
{
    m_programmatic = true;
    m_input->setPlainText(text);
    m_programmatic = false;
    updateButtons();
}

QString Panel::status() const
{
    return m_status->text();
}

void Panel::setStatus(const QString &text)
{
    m_status->setText(text);
}

void Panel::setBusy(bool busy)
{
    m_busy = busy;
    if (busy) {
        m_progress->setRange(0, 0);
    } else {
        m_progress->setRange(0, 1);
        m_progress->setValue(0);
    }
    updateButtons();
}

void Panel::updateButtons()
{
    // (TRANSLATION-6) Copy and Into Editor give the result of the text that is in the input: not while another one is on its way
    const bool has = m_hasResult && !resultText().isEmpty() && !resultOutdated();
    m_stop->setEnabled(m_busy);
    m_send->setEnabled(!(m_busy && m_sending) && !inputText().trimmed().isEmpty() && m_task->currentData().toString() != QLatin1String("proofread"));
    m_back->setEnabled(has && !m_busy);
    m_copy->setEnabled(has);
    m_into->setEnabled(has && m_tool->host() && m_tool->host()->canInsertText());
}

void Panel::userTyped()
{
    // the next input resets the languages of Translate back, and replaces the work that runs
    resetTransient();
    closeWordMenu();
    if (m_busy) {
        m_tool->jobs()->cancel(m_job);
        ++m_gen;
        m_busy = false;
        m_progress->setRange(0, 1);
        m_progress->setValue(0);
    }
    if (inputText().trimmed().isEmpty()) {
        m_pause.stop();
        m_hasResult = m_held = false;
        m_out = Outcome();
        render();
        ++m_resultSerial;
        setStatus(tr("Ready."));
        updateButtons();
        emit finished();
        return;
    }
    setStatus(tr("Waiting for you to stop typing..."));
    m_pause.setInterval(typingPause());
    m_pause.start();
    updateButtons();
}

void Panel::runNow()
{
    m_pause.stop();
    startWork();
}

void Panel::translateOnline()
{
    m_pause.stop();
    if (m_tool->deepLOn())
        startWork(true);
}

void Panel::stop()
{
    m_pause.stop();
    if (!m_busy)
        return;
    m_stopped = true;
    m_tool->jobs()->cancelAll();
    setBusy(false);
    setStatus(tr("Stopped."));
    updateButtons();
}

// 2.1 (the context option): where the input stands in the active editor's text. A text the writer copied from the editor and works
// on here keeps the surroundings it had; another text loses them.
void Panel::findAround()
{
    const QString text = inputText().trimmed();
    const qb::tools::EditorView view = m_tool->host() && m_tool->host()->apiVersion() >= 150 ? m_tool->host()->editorView()
                                                                                              : qb::tools::EditorView();
    Around now;
    if (view.text && m_contextBox->isChecked())
        now = textAround(view.text->toPlainText(), text, view.text->textCursor().selectionStart());
    if (!now.found && m_contextBox->isChecked() && sameWriting(m_aroundFor, text))
        now = m_around;
    m_around = now;
    m_aroundFor = now.found ? text : QString();
}

bool Panel::buildRequest(Request *r, QString *problem, bool send)
{
    const QString text = inputText();
    r->text = text;
    r->from = m_inLang->currentData().toString();
    r->to = m_outLang->currentData().toString();
    r->taskChoice = m_task->currentData().toString();
    r->style = m_style->currentData().toString();
    r->tone = m_tone->currentData().toString();
    r->rules = m_tool->rules();
    r->context = m_contextBox->isChecked();
    findAround();
    r->around = m_around;
    r->beam = m_tool->setting(QStringLiteral("careful"), false).toBool() ? 6 : 4;
    r->dictionaries = m_tool->dictionaries();
    r->slot = slotName();
    r->threads = m_tool->threads();
    QString word;
    const bool single = isSingleWord(text.trimmed(), &word);
    // 2.1: DeepL translates; the key is asked for only when the writer sends the text. The model on this computer is the one that
    // proofreads then, and that it is missing is no problem before there is something to proofread (Work.cpp says so).
    r->online = m_tool->deepLOn();
    r->send = r->online && send;
    if (r->send) {
        const QString key = m_tool->deepLKey(problem);
        if (key.isEmpty())
            return false;
        m_tool->store()->prepareNetwork();
        r->translator = std::make_shared<DeepL>(key);
    }
    const QString modelId = r->online ? m_tool->proofreadingModel() : m_tool->helperModel();
    if (modelId.isEmpty()) {
        if (!single && !r->online) {
            *problem = m_tool->missingForChosen();
            return false;
        }
        return true;   // a single word still gets its lists
    }
    QString error;
    EngineInterface *engine = m_tool->engine(&error);
    if (!engine) {
        if (!single && !r->online) {
            *problem = tr("The engine cannot be used: %1").arg(error);
            return false;
        }
        return true;
    }
    // never a model the computer has no room for (it would make the system swap or stop programs)
    const QString memory = m_tool->loadProblem(slotName(), modelId);
    if (!memory.isEmpty() && r->online)
        r->localProblem = memory;
    if (!memory.isEmpty() && !r->online) {
        if (!single) {
            *problem = memory;
            return false;
        }
        return true;
    }
    r->engine = engine;
    r->model = m_tool->store()->files(modelId);
    if (const CatalogModel *c = m_tool->store()->model(modelId))
        r->modelTitle = c->title;
    // 2.1: a model that only translates (Hy-MT3) has another one beside it for a text that is proofread
    const QString proof = m_tool->proofreadingModel();
    if (proof != modelId && !proof.isEmpty()) {
        r->proofModel = m_tool->store()->files(proof);
        r->proofTitle = m_tool->store()->model(proof)->title;
    }
    return true;
}

void Panel::startWork(bool send)
{
    m_pause.stop();
    closeWordMenu();
    const QString text = inputText();
    if (text.trimmed().isEmpty()) {
        m_tool->jobs()->cancel(m_job);
        ++m_gen;
        setBusy(false);
        m_hasResult = m_held = false;
        m_out = Outcome();
        ++m_resultSerial;
        render();
        setStatus(tr("Ready."));
        updateButtons();
        emit finished();
        return;
    }
    Request r;
    QString problem;
    if (!buildRequest(&r, &problem, send)) {
        m_tool->jobs()->cancel(m_job);
        ++m_gen;
        m_held = m_held || r.online;
        setBusy(false);
        setStatus(problem);
        updateNotice();
        emit finished();
        return;
    }
    updateNotice();
    // 2.1: DeepL's result on show was made for exactly this text and these settings (typed and taken back, the options closed): it stays
    if (r.online && !send && m_hasResult && m_out.online && m_onlineKey == onlineKeyOf(r)) {
        m_tool->jobs()->cancel(m_job);
        ++m_gen;
        m_held = false;
        setBusy(false);
        setStatus(m_onlineStatus);
        emit finished();
        return;
    }
    r.cache = m_cache; // (item 200)
    m_sending = r.send;
    const QString onlineKey = onlineKeyOf(r);
    m_stopped = false;
    const quint64 gen = ++m_gen;
    setBusy(true);
    setStatus(!r.online && r.engine && r.engine->loaded(r.slot) != r.model.id && !r.model.id.isEmpty()
                  ? tr("Loading %1...").arg(r.modelTitle.isEmpty() ? r.model.id : r.modelTitle)
                  : tr("Working..."));
    QPointer<Panel> self(this);
    // (TRANSLATION-1) the application object may be gone when the work ends late: a pointer that knows it
    QPointer<QObject> context(QCoreApplication::instance());
    auto report = [self, gen, context](const QString &text, int done, int total) {
        QObject *c = context.data();
        if (!c)
            return;
        QMetaObject::invokeMethod(c, [self, gen, text, done, total] {
            if (!self || self->m_gen != gen || !self->m_busy)
                return;
            self->setStatus(text);
            if (total > 0) {
                self->m_progress->setRange(0, total);
                self->m_progress->setValue(done);
            } else {
                self->m_progress->setRange(0, 0);
            }
        }, Qt::QueuedConnection);
    };
    m_job = m_tool->jobs()->submit(
        [self, gen, context, r, report, onlineKey](const CancelFlag &cancel) {
            TranslateTool::lowerPriority();
            const Outcome o = runRequest(r, cancel, report);
            if (QObject *c = context.data())
                QMetaObject::invokeMethod(c, [self, gen, o, onlineKey] {
                    if (!self)
                        return;
                    if (gen == self->m_gen && o.online && o.ok)
                        self->m_onlineKey = o.cancelled ? QString() : onlineKey;   // (stopped halfway: not this text's result)
                    self->deliver(gen, o);
                }, Qt::QueuedConnection);
        },
        QStringLiteral("run"));
}

// the panel closes (its tab or window is left): the results kept for its sentences go (item 200)
void Panel::hideEvent(QHideEvent *e)
{
    QWidget::hideEvent(e);
    if (!e->spontaneous())
        m_cache = std::make_shared<ResultCache>();
}

void Panel::deliver(quint64 gen, const Outcome &o)
{
    if (gen != m_gen)
        return;   // the work of an input or a setting that was replaced
    applyOutcome(o);
}

void Panel::applyOutcome(const Outcome &o)
{
    const bool stopped = m_stopped;
    setBusy(false);
    m_tool->touchEngine();
    if (!o.error.isEmpty() && !o.ok) {
        m_held = m_held || o.request.online;   // (nothing came from DeepL for this text: a result on show is not its translation)
        updateButtons();
        setStatus(tr("The work failed: %1").arg(o.error));
        emit finished();
        return;
    }
    if (o.held && !o.single) {   // 2.1: for DeepL, and the writer has not sent it: the result on show stays, as an older one
        m_held = true;
        updateButtons();
        setStatus(heldText(o.characters));
        emit finished();
        return;
    }
    if (!o.ok) {   // stopped before anything was done (a model that was loading, for instance)
        if (stopped || o.cancelled)
            setStatus(tr("Stopped."));
        emit finished();
        return;
    }
    m_out = o;
    m_held = o.held;   // (a single word has its lists from the dictionaries here)
    if (o.online)
        m_out.notes.prepend(tr("Translated by DeepL (online)."));
    ++m_resultSerial;
    closeWordMenu();
    m_hasResult = true;
    render();
    const QString done = tr("Done in %1 s").arg(o.seconds, 0, 'f', 1);
    if (stopped || o.cancelled) {
        setStatus(tr("Stopped. The sentences done so far are shown; the rest is as you wrote it."));
    } else if (o.held) {
        setStatus(heldText(o.characters));
    } else if (o.online) {
        // (what a paid plan is charged for)
        setStatus((o.characters == 0 ? tr("Translated by DeepL. %1. Nothing new had to be sent.")
                   : o.characters == 1 ? tr("Translated by DeepL. %1. 1 character sent.")
                                       : tr("Translated by DeepL. %1. %2 characters sent.").arg(QStringLiteral("%1"), QLocale().toString(o.characters)))
                      .arg(done));
        m_onlineStatus = status();
    } else if (o.single) {
        setStatus(tr("%1.").arg(done));
    } else if (o.request.task == Task::Proofread) {
        int changes = 0;
        for (const Unit &u : o.units)
            for (const Segment &s : u.segments)
                if (s.changed)
                    ++changes;
        setStatus(changes == 0 ? tr("%1: no changes.").arg(done)
                  : changes == 1 ? tr("%1: 1 change. Click a word for other words.").arg(done)
                                 : tr("%1: %2 changes. Click a word for other words.").arg(done).arg(changes));
    } else {
        setStatus((o.withAround ? tr("Translated with the text around it. %1. Click a word for other words.")
                                : tr("Translated. %1. Click a word for other words.")).arg(done));
    }
    updateButtons();
    emit finished();
}

// ---------------------------------------------------------------- the result

QString Panel::unitText(int unit) const
{
    if (unit < 0 || unit >= m_out.units.size())
        return QString();
    QStringList parts;
    for (const Segment &s : m_out.units.at(unit).segments)
        parts << (s.changed && !s.accepted ? s.before : s.after);
    return parts.join(QLatin1Char(' ')).simplified();
}

QString Panel::resultText() const
{
    if (!m_hasResult)
        return QString();
    if (m_out.single)
        return m_out.main;
    QStringList texts;
    for (int i = 0; i < m_out.units.size(); ++i)
        texts << unitText(i);
    return joinPlan(m_out.plan, texts);
}

void Panel::render()
{
    const int scroll = m_output->verticalScrollBar()->value();
    QTextDocument *doc = m_output->document();
    doc->clear();
    if (!m_hasResult) {
        m_notesLabel->setVisible(false);
        return;
    }
    QTextCursor c(doc);
    const QPalette pal = m_output->palette();
    QTextCharFormat plain;
    plain.setForeground(pal.color(QPalette::Text));
    if (m_out.single) {
        renderSingle(c, plain);
    } else {
        QTextCharFormat changed = plain;
        changed.setBackground(QColor(255, 196, 0, 110));
        QTextCharFormat kept = plain;
        kept.setUnderlineStyle(QTextCharFormat::DotLine);
        kept.setUnderlineColor(QColor(230, 150, 0));
        QTextCharFormat flagged = plain;
        flagged.setUnderlineStyle(QTextCharFormat::WaveUnderline);
        flagged.setUnderlineColor(QColor(150, 150, 150));
        for (int p = 0; p < m_out.plan.paragraphs.size(); ++p) {
            if (p > 0)
                c.insertBlock();
            const QList<int> &idx = m_out.plan.paragraphs.at(p);
            if (idx.isEmpty()) {
                c.insertText(m_out.plan.emptyParagraphs.value(p), plain);
                continue;
            }
            for (int k = 0; k < idx.size(); ++k) {
                const int u = idx.at(k);
                const Unit &unit = m_out.units.at(u);
                if (k > 0)
                    c.insertText(QStringLiteral(" "), plain);
                int word = 0;
                bool firstWord = true;
                for (int s = 0; s < unit.segments.size(); ++s) {
                    const Segment &seg = unit.segments.at(s);
                    const QStringList shown = seg.changed && !seg.accepted ? seg.before : seg.after;
                    QTextCharFormat f = !seg.changed ? (unit.flag.isEmpty() ? plain : flagged) : seg.accepted ? changed : kept;
                    f.setProperty(UnitProp, u);
                    f.setProperty(SegmentProp, seg.changed ? s : -1);
                    if (seg.changed)
                        f.setToolTip(seg.accepted ? (seg.before.isEmpty() ? tr("Added. Click to leave it out.")
                                                                          : tr("Was: %1").arg(seg.before.join(QLatin1Char(' '))))
                                                  : tr("Suggested: %1").arg(seg.after.isEmpty() ? tr("(leave out)")
                                                                                                 : seg.after.join(QLatin1Char(' '))));
                    else if (!unit.flag.isEmpty())
                        f.setToolTip(unit.flag);
                    if (shown.isEmpty()) {
                        // a word left out (or an added one not taken): a small mark to click
                        if (!firstWord)
                            c.insertText(QStringLiteral(" "), plain);
                        QTextCharFormat m = f;
                        m.setProperty(WordProp, -1);
                        c.insertText(QStringLiteral("‸"), m);
                        firstWord = false;
                        continue;
                    }
                    for (const QString &w : shown) {
                        if (!firstWord) {
                            QTextCharFormat space = plain;
                            space.setProperty(UnitProp, u);
                            c.insertText(QStringLiteral(" "), space);
                        }
                        QTextCharFormat wf = f;
                        wf.setProperty(WordProp, word++);
                        c.insertText(w, wf);
                        firstWord = false;
                    }
                }
            }
        }
    }
    m_output->verticalScrollBar()->setValue(scroll);
    m_notesLabel->setText(m_out.notes.join(QLatin1Char('\n')));
    m_notesLabel->setVisible(!m_out.notes.isEmpty());
}

QString Panel::posLabel(const QString &pos, const QString &gender) const
{
    QString s = posName(pos);
    if (!gender.isEmpty())
        s += QStringLiteral(" (%1)").arg(gender);
    return s;
}

void Panel::renderSingle(QTextCursor &c, const QTextCharFormat &plain)
{
    const QPalette pal = m_output->palette();
    QTextCharFormat top = plain;
    QFont bold = top.font();
    bold.setBold(true);
    top.setFont(bold);
    top.setProperty(UnitProp, -1);
    c.insertText(m_out.main, top);
    QTextCharFormat head = plain;
    head.setForeground(pal.color(QPalette::PlaceholderText));
    QTextCharFormat strong = plain;
    strong.setFontWeight(QFont::Bold);
    auto words = [&](const QString &title, const QStringList &list) {
        if (list.isEmpty())
            return;
        c.insertBlock();
        c.insertText(title + QStringLiteral(" "), head);
        for (int i = 0; i < list.size(); ++i) {
            if (i > 0)
                c.insertText(QStringLiteral(", "), plain);
            QTextCharFormat l = plain;
            l.setAnchor(true);
            l.setAnchorHref(QStringLiteral("tp-use:") + list.at(i));
            l.setForeground(pal.color(QPalette::Link));
            l.setToolTip(tr("Click to use this word"));
            c.insertText(list.at(i), l);
        }
    };
    words(tr("Spelling:"), m_out.info.spelling);
    for (const WordClass &wc : m_out.info.classes) {
        c.insertBlock();
        c.insertBlock();
        c.insertText(posLabel(wc.pos, wc.gender), strong);
        for (int i = 0; i < wc.meanings.size(); ++i) {
            c.insertBlock();
            c.insertText(QStringLiteral("%1. %2").arg(i + 1).arg(wc.meanings.at(i)), plain);
        }
        words(tr("Similar:"), wc.similar);
        words(tr("Related words:"), wc.related);
    }
    if (!m_out.info.note.isEmpty()) {
        c.insertBlock();
        c.insertBlock();
        c.insertText(m_out.info.note, head);
    } else if (m_out.info.classes.isEmpty() && !m_out.info.known) {
        c.insertBlock();
        c.insertBlock();
        c.insertText(tr("The dictionary does not have this word."), head);
    }
}

Panel::WordPlace Panel::wordAt(int position) const
{
    WordPlace w;
    QTextCursor c(m_output->document());
    c.setPosition(qBound(0, position, qMax(0, m_output->document()->characterCount() - 1)));
    QTextCursor probe = c;
    if (probe.atBlockEnd() && !probe.atBlockStart())
        probe.movePosition(QTextCursor::PreviousCharacter);
    else
        probe.movePosition(QTextCursor::NextCharacter);
    const QTextCharFormat f = probe.charFormat();
    if (!f.hasProperty(WordProp) || !f.hasProperty(UnitProp))
        return w;
    w.unit = f.property(UnitProp).toInt();
    w.word = f.property(WordProp).toInt();
    w.segment = f.property(SegmentProp).toInt();
    // the word's text: the characters of this block with the same word and unit
    const int at = probe.position() < c.position() ? probe.position() : probe.position() - 1;
    const QTextBlock block = probe.block();
    const int first = block.position(), last = first + block.length() - 1;   // [first, last)
    auto same = [&](int pos) {
        QTextCursor q(m_output->document());
        q.setPosition(pos + 1);   // charFormat() is the format of the character before the cursor
        const QTextCharFormat cf = q.charFormat();
        return cf.hasProperty(WordProp) && cf.property(WordProp).toInt() == w.word && cf.property(UnitProp).toInt() == w.unit;
    };
    int from = at, to = at;
    while (from > first && same(from - 1))
        --from;
    while (to + 1 < last && same(to + 1))
        ++to;
    w.text = block.text().mid(from - first, to - from + 1);
    return w;
}

void Panel::toggleSegment(int unit, int segment)
{
    if (unit < 0 || unit >= m_out.units.size() || segment < 0 || segment >= m_out.units.at(unit).segments.size())
        return;
    Segment &s = m_out.units[unit].segments[segment];
    if (!s.changed)
        return;
    s.accepted = !s.accepted;
    render();
}

void Panel::applyAlternative(int unit, const Alternative &a)
{
    if (unit < 0 || unit >= m_out.units.size())
        return;
    // the sentence goes on from the chosen word as the model writes it: when the word changes the meaning, the rest is fitted
    settleUnit(m_out.units[unit], a.sentence, m_out.request, false, &m_out.notes);
    render();
    updateButtons();
}

void Panel::useWord(const QString &word)
{
    if (!m_hasResult || !m_out.single || word.isEmpty())
        return;
    m_out.main = word;
    render();
    setStatus(tr("%1 is the output now.").arg(word));
    updateButtons();
}

void Panel::closeWordMenu()
{
    if (m_wordMenu)
        m_wordMenu->close();
}

// (TRANSLATION-3, 6) the result on show is not the result of what is in the input now: a run is on its way (a pause in typing, a
// job), or the text is another one than the run was made for
bool Panel::resultOutdated() const
{
    return m_hasResult && (m_busy || m_held || m_pause.isActive() || inputText() != m_out.request.text);
}

void Panel::outputClicked(int position, const QPoint &globalPos)
{
    // (TRANSLATION-3) no menu on a result that is going to be replaced (the writer typed, a run is on its way)
    if (m_busy || resultOutdated() || !m_hasResult || m_out.single)
        return;
    const WordPlace w = wordAt(position);
    if (w.unit < 0)
        return;
    closeWordMenu();
    const quint64 serial = m_resultSerial;   // the menu's choices belong to this result and to no other
    auto *menu = new QMenu(this);
    menu->setObjectName(QStringLiteral("tpWordMenu"));
    menu->setAttribute(Qt::WA_DeleteOnClose);
    m_wordMenu = menu;
    const Unit &unit = m_out.units.at(w.unit);
    if (w.segment >= 0 && w.segment < unit.segments.size() && unit.segments.at(w.segment).changed) {
        const Segment &s = unit.segments.at(w.segment);
        const int u = w.unit, seg = w.segment;
        menu->addAction(s.accepted ? tr("Keep my words") : tr("Use the correction"), this, [this, u, seg, serial] {
            if (serial == m_resultSerial)
                toggleSegment(u, seg);
        });
        menu->addSeparator();
    }
    if (w.word < 0) {
        menu->popup(globalPos);
        return;
    }
    if (m_out.online) {
        menu->addAction(tr("DeepL offers no other words."))->setEnabled(false);
        menu->popup(globalPos);
        emit otherWordsShown(0);
        return;
    }
    QAction *waiting = menu->addAction(tr("Looking for other words..."));
    waiting->setEnabled(false);
    // the other words come from the same job queue: a job that can be stopped (closing the menu stops it)
    Request r = m_out.request;
    const QString current = toPlainQuotes(unitText(w.unit));
    const int request = ++m_altRequest;
    QPointer<Panel> self(this);
    QPointer<QMenu> pm(menu);
    QPointer<QObject> context(QCoreApplication::instance());
    const int unitIndex = w.unit, wordIndex = w.word;
    if (r.engine && !r.model.id.isEmpty()) {
        const quint64 id = m_tool->jobs()->submit(
            [=](const CancelFlag &cancel) {
                TranslateTool::lowerPriority();
                const AltOutcome o = runAlternatives(r, unit, current, wordIndex, cancel, nullptr);
                QObject *c = context.data();
                if (!c)
                    return;
                QMetaObject::invokeMethod(c, [=] {
                    // a stopped job, or one for a result that is gone, shows nothing
                    if (!self || self->m_altRequest != request || !pm || o.cancelled || serial != self->m_resultSerial)
                        return;
                    QMenu *m = pm;
                    m->removeAction(waiting);
                    QSet<QString> seen;
                    seen.insert(words(current).value(wordIndex).toLower());
                    int shown = 0;
                    for (const Alternative &a : (o.ok ? o.alternatives : QList<Alternative>())) {
                        if (seen.contains(a.word.toLower()) || a.word.isEmpty())
                            continue;
                        seen.insert(a.word.toLower());
                        m->addAction(tr("Use: %1").arg(a.word), self.data(), [self, unitIndex, a, serial] {
                            if (self && serial == self->m_resultSerial)
                                self->applyAlternative(unitIndex, a);
                        });
                        if (++shown >= 6)
                            break;
                    }
                    if (shown == 0)
                        m->addAction(tr("No other words found."))->setEnabled(false);
                    emit self->otherWordsShown(shown);
                }, Qt::QueuedConnection);
            },
            QStringLiteral("alternatives"));
        connect(menu, &QMenu::aboutToHide, this, [this, id] { m_tool->jobs()->cancel(id); });
    } else {
        waiting->setText(tr("No model is available for other words."));
    }
    menu->popup(globalPos);
}

void Panel::listClicked(const QString &href, const QPoint &globalPos)
{
    if (!href.startsWith(QLatin1String("tp-use:")))
        return;
    const QString word = href.mid(7);
    auto *menu = new QMenu(this);
    menu->setObjectName(QStringLiteral("tpUseMenu"));
    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->addAction(tr("Use this word"), this, [this, word] { useWord(word); });
    menu->popup(globalPos);
}

// ---------------------------------------------------------------- the explanation

QString Panel::languageOfInput() const
{
    const QString chosen = m_inLang->currentData().toString();
    if (isLanguage(chosen))
        return chosen;
    if (m_hasResult && isLanguage(m_out.request.from))
        return m_out.request.from;
    return detectLanguageOf(inputText());
}

QString Panel::htmlFor(const WordInfo &info) const
{
    QString h = QStringLiteral("<p><b>%1</b> (%2)</p>").arg(info.word.toHtmlEscaped(), languageName(info.lang).toHtmlEscaped());
    if (!info.note.isEmpty())
        h += QStringLiteral("<p>%1</p>").arg(info.note.toHtmlEscaped());
    if (!info.known && info.classes.isEmpty() && info.note.isEmpty())
        h += QStringLiteral("<p>%1</p>").arg(tr("The dictionary does not have this word.").toHtmlEscaped());
    if (!info.spelling.isEmpty())
        h += QStringLiteral("<p>%1 %2</p>").arg(tr("Spelling:").toHtmlEscaped(), info.spelling.join(QStringLiteral(", ")).toHtmlEscaped());
    for (const WordClass &wc : info.classes) {
        h += QStringLiteral("<p><b>%1</b>").arg(posLabel(wc.pos, wc.gender).toHtmlEscaped());
        if (!wc.meanings.isEmpty()) {
            h += QStringLiteral("<ol>");
            for (const QString &m : wc.meanings)
                h += QStringLiteral("<li>%1</li>").arg(m.toHtmlEscaped());
            h += QStringLiteral("</ol>");
        }
        if (!wc.similar.isEmpty())
            h += QStringLiteral("<br>%1 %2").arg(tr("Similar:").toHtmlEscaped(), wc.similar.join(QStringLiteral(", ")).toHtmlEscaped());
        if (!wc.related.isEmpty())
            h += QStringLiteral("<br>%1 %2").arg(tr("Related words:").toHtmlEscaped(), wc.related.join(QStringLiteral(", ")).toHtmlEscaped());
        h += QStringLiteral("</p>");
    }
    return h;
}

void Panel::describe(const QString &lang, const QString &word)
{
    // (TRANSLATION-4) the lookup is work: reading a dictionary and searching it takes long, so it runs in the lookup queue (a thread of
    // its own, the translation work is not stopped by it) and the answer is shown when it comes; a newer lookup replaces an older one
    const quint64 serial = ++m_describeSerial;
    const QHash<QString, QString> dictionaries = m_tool->dictionaries();
    QPointer<Panel> self(this);
    QPointer<QObject> context(QCoreApplication::instance());
    m_tool->lookups()->submit(
        [self, context, serial, lang, word, dictionaries](const CancelFlag &cancel) {
            TranslateTool::lowerPriority();
            if (cancel && cancel->load())
                return;
            const WordInfo info = describeWord(lang, word, dictionaries);
            if (QObject *c = context.data())
                QMetaObject::invokeMethod(c, [self, serial, info] {
                    if (self && self->m_describeSerial == serial) {
                        self->m_explain->setHtml(self->htmlFor(info));
                        emit self->explanationShown();
                    }
                }, Qt::QueuedConnection);
        },
        QStringLiteral("describe"));
}

void Panel::describeInput(int position)
{
    QTextCursor c(m_input->document());
    c.setPosition(qBound(0, position, qMax(0, m_input->document()->characterCount() - 1)));
    c.select(QTextCursor::WordUnderCursor);
    QString w = c.selectedText();
    while (!w.isEmpty() && !w.at(0).isLetter() && !w.at(0).isNumber())
        w.remove(0, 1);
    while (!w.isEmpty() && !w.at(w.size() - 1).isLetter() && !w.at(w.size() - 1).isNumber())
        w.chop(1);
    if (w.isEmpty())
        return;
    describe(languageOfInput(), w);
}

void Panel::describeOutput(int position)
{
    QString word;
    const WordPlace p = wordAt(position);
    if (p.unit >= 0)
        word = p.text;
    else if (m_out.single) {
        QTextCursor c(m_output->document());
        c.setPosition(qBound(0, position, qMax(0, m_output->document()->characterCount() - 1)));
        c.select(QTextCursor::WordUnderCursor);
        word = c.selectedText();
    }
    while (!word.isEmpty() && !word.at(0).isLetter() && !word.at(0).isNumber())
        word.remove(0, 1);
    while (!word.isEmpty() && !word.at(word.size() - 1).isLetter() && !word.at(word.size() - 1).isNumber())
        word.chop(1);
    if (word.isEmpty())
        return;
    const QString lang = m_hasResult ? (m_out.request.task == Task::Proofread ? m_out.request.from : m_out.request.to)
                                     : m_outLang->currentData().toString();
    describe(lang, word);
}

// the word of the input at a position and its language (main thread; no lookup)
QString Panel::inputWordAt(int position, QString *langOut) const
{
    QTextCursor c(m_input->document());
    c.setPosition(qBound(0, position, qMax(0, m_input->document()->characterCount() - 1)));
    c.select(QTextCursor::WordUnderCursor);
    QString w = c.selectedText();
    while (!w.isEmpty() && !w.at(0).isLetter())
        w.remove(0, 1);
    while (!w.isEmpty() && !w.at(w.size() - 1).isLetter())
        w.chop(1);
    if (langOut)
        *langOut = w.isEmpty() ? QString() : languageOfInput();
    return w;
}

QList<WordClass> Panel::similarAt(int position, QString *wordOut, QString *langOut) const
{
    QString lang;
    const QString w = inputWordAt(position, &lang);
    if (wordOut)
        *wordOut = w;
    if (langOut)
        *langOut = lang;
    if (w.isEmpty())
        return {};
    return similarFor(lang, w, m_tool->dictionaries());
}

void Panel::inputRested(int position, const QPoint &globalPos)
{
    QString lang;
    const QString word = inputWordAt(position, &lang);
    if (word.isEmpty())
        return;
    // (TRANSLATION-4) the words are looked up in the lookup queue; the menu opens when they are there (when the text is still the same)
    const quint64 serial = ++m_similarSerial;
    const QString textNow = inputText();
    const QHash<QString, QString> dictionaries = m_tool->dictionaries();
    QPointer<Panel> self(this);
    QPointer<QObject> context(QCoreApplication::instance());
    m_tool->lookups()->submit(
        [self, context, serial, textNow, position, globalPos, word, lang, dictionaries](const CancelFlag &cancel) {
            TranslateTool::lowerPriority();
            if (cancel && cancel->load())
                return;
            const QList<WordClass> classes = similarFor(lang, word, dictionaries);
            if (QObject *c = context.data())
                QMetaObject::invokeMethod(c, [self, serial, textNow, position, globalPos, word, classes] {
                    if (self && self->m_similarSerial == serial && self->inputText() == textNow)
                        self->showSimilarMenu(position, globalPos, word, classes);
                }, Qt::QueuedConnection);
        },
        QStringLiteral("similar"));
}

void Panel::showSimilarMenu(int position, const QPoint &globalPos, const QString &word, const QList<WordClass> &classes)
{
    auto *menu = new QMenu(this);
    menu->setObjectName(QStringLiteral("tpSimilarMenu"));
    menu->setAttribute(Qt::WA_DeleteOnClose);
    if (classes.isEmpty()) {
        menu->addAction(tr("No similar words found."))->setEnabled(false);
    } else {
        for (const WordClass &wc : classes) {
            menu->addSection(posLabel(wc.pos, QString()));
            for (const QString &s : wc.similar.mid(0, 8)) {
                menu->addAction(s, this, [this, position, s] {
                    // the word of the input is replaced as one edit (Undo brings it back)
                    QTextCursor c(m_input->document());
                    c.setPosition(qBound(0, position, qMax(0, m_input->document()->characterCount() - 1)));
                    c.select(QTextCursor::WordUnderCursor);
                    c.insertText(s);
                });
            }
        }
    }
    menu->popup(globalPos);
    emit similarShown(word, int(classes.size()));
}

// ---------------------------------------------------------------- the buttons

void Panel::translateBack()
{
    if (!m_hasResult || m_busy || resultOutdated())
        return;
    const QString top = resultText();
    if (top.isEmpty())
        return;
    // the top output becomes the input, and the output language of this one run is the language the text came from
    const QString outLangNow = m_out.request.task == Task::Proofread ? m_out.request.from : m_out.request.to;
    const QString back = m_out.request.from;
    m_transient = true;
    m_transientIn = outLangNow;
    m_transientOut = back;
    syncBoxesFromSettings();
    m_pause.stop();
    m_programmatic = true;
    m_input->replaceAll(top);   // one edit: Undo in the input brings the writer's text back
    m_programmatic = false;
    startWork(true);   // (with DeepL: the writer pressed the button for it)
}

void Panel::putIntoEditor()
{
    const QString text = resultText();
    ToolHost *h = m_tool->host();
    if (text.isEmpty() || resultOutdated() || !h || !h->canInsertText())
        return;
    if (h->insertText(text))   // the program puts it in as one edit: a selection is replaced, Undo takes it out in one step
        setStatus(tr("Put into the editor."));
}

void Panel::copyResult()
{
    const QString text = resultText();
    if (text.isEmpty() || resultOutdated())
        return;
    QGuiApplication::clipboard()->setText(text);
    setStatus(tr("Copied."));
}

// ---------------------------------------------------------------- window and inspector

void Panel::takeOver(Panel *other)
{
    if (!other || other == this)
        return;
    // (TRANSLATION-5) work that is on its way in the other panel (a run, or a pause in typing) goes on here: the other panel lets
    // go of it, so that its answer is not delivered into a panel nobody sees
    const bool pending = other->m_busy || other->m_pause.isActive(), sending = other->m_busy && other->m_sending;
    if (pending) {
        other->m_pause.stop();
        if (other->m_busy) {
            m_tool->jobs()->cancel(other->m_job);
            ++other->m_gen;
            other->m_busy = false;
            other->m_progress->setRange(0, 1);
            other->m_progress->setValue(0);
            other->updateButtons();
        }
    }
    other->closeWordMenu();
    closeWordMenu();
    m_transient = other->m_transient;
    m_transientIn = other->m_transientIn;
    m_transientOut = other->m_transientOut;
    m_around = other->m_around;
    m_aroundFor = other->m_aroundFor;
    syncBoxesFromSettings();
    m_programmatic = true;
    m_input->setPlainText(other->m_input->toPlainText());
    m_programmatic = false;
    m_out = other->m_out;
    ++m_resultSerial;
    m_hasResult = other->m_hasResult;
    m_held = other->m_held;
    m_onlineKey = other->m_onlineKey;
    m_onlineStatus = other->m_onlineStatus;
    render();
    setStatus(other->m_status->text());
    for (Pane p : {Pane::Input, Pane::Settings, Pane::Output, Pane::Explanation})
        m_zoom[int(p)] = m_tool->setting(QStringLiteral("zoom-%1").arg(int(p)), 0).toInt();
    applyZoom();
    m_explain->setHtml(other->m_explain->toHtml());
    updateButtons();
    if (pending && !inputText().trimmed().isEmpty())
        startWork(sending);
}

void Panel::moveToWindow()
{
    m_tool->openWindow(this);
}

void Panel::moveToInspector()
{
    m_tool->showInspector(this);
}

void Panel::updateNotice()
{
    const bool online = m_tool->deepLOn();
    m_online->setVisible(online);
    m_onlineText->setText(tr("Not on this computer: your text goes to DeepL when you press the button.")
                          + (m_tool->freeDeepLKey() ? QLatin1Char(' ') + tr("Free plan: DeepL may keep it and train with it.") : QString()));
    m_style->setEnabled(!online);
    QStringList missing;
    const QString model = online ? QString() : m_tool->missingForChosen();   // (DeepL needs no model)
    if (!model.isEmpty())
        missing << model;
    // (only a model that is told the text around takes it: Hy-MT3)
    const CatalogModel *now = m_tool->store()->model(m_tool->helperModel());
    m_contextBox->setEnabled(online || (now && now->prompt == QLatin1String("hy-mt")));
    m_noticeText->setText(missing.join(QLatin1Char(' ')));
    m_notice->setVisible(!missing.isEmpty());
}

} // namespace tp
