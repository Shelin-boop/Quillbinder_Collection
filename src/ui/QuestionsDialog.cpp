#include "ui/QuestionsDialog.h"

#include "text/TextUtil.h"
#include "ui/DiffHtml.h"
#include "ui/HintLabel.h"

#include <QCheckBox>
#include <QEvent>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTextBrowser>
#include <QTextDocument>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace qb {

using collab::Conflict;
using collab::Keep;

namespace {
constexpr int kAround = 160; // characters of unchanged text around a change

QString paragraph(const QString &text) { return QStringLiteral("<p>%1</p>").arg(text.toHtmlEscaped()); }
QString named(const QString &name, const QString &value)
{
    QString v = value.toHtmlEscaped();
    v.replace(QLatin1Char('\n'), QLatin1String("<br>"));
    return QStringLiteral("<br><i>%1:</i> %2").arg(name.toHtmlEscaped(), v);
}
} // namespace

QuestionsDialog::QuestionsDialog(ProjectQuestions *questions, QWidget *parent) : QDialog(parent), m_questions(questions)
{
    setObjectName(QStringLiteral("questionsDialog"));
    setWindowTitle(tr("Changed on Two Devices"));
    setModal(false);
    setAttribute(Qt::WA_DeleteOnClose);
    resize(760, 560);
    auto *v = new QVBoxLayout(this);
    auto *intro = new QLabel(tr("These were changed on two devices while they were not connected. Choose which version stays. Nothing is lost: the other "
                                "version of a text or of notes becomes a snapshot of the document, anything else goes to the Trash. You can go on "
                                "writing and decide later, on any device."),
                             this);
    intro->setWordWrap(true);
    hintlabel::style(intro);
    v->addWidget(intro);
    m_tree = new QTreeWidget(this);
    m_tree->setObjectName(QStringLiteral("questionsTree"));
    m_tree->setAccessibleName(tr("Changed on Two Devices"));
    m_tree->setHeaderLabels({tr("Document"), tr("What"), tr("In the project now"), tr("Kept version")});
    m_tree->setRootIsDecorated(false);
    m_tree->header()->setStretchLastSection(false);
    m_tree->header()->setMinimumSectionSize(m_tree->fontMetrics().averageCharWidth() * 16); // (in a narrow window the title was left with three letters)
    m_tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    for (int i = 1; i < 4; ++i)
        m_tree->header()->setSectionResizeMode(i, QHeaderView::ResizeToContents);
    v->addWidget(m_tree, 2);
    m_empty = new QLabel(tr("Nothing is waiting for a decision."), this);
    m_empty->setObjectName(QStringLiteral("questionsEmpty"));
    v->addWidget(m_empty);
    m_legend = new QLabel(this);
    m_legend->setObjectName(QStringLiteral("questionsLegend"));
    m_legend->setTextFormat(Qt::RichText);
    m_legend->setWordWrap(true);
    v->addWidget(m_legend);
    m_view = new QTextBrowser(this);
    m_view->setObjectName(QStringLiteral("questionsView"));
    m_view->setAccessibleName(tr("What differs"));
    m_view->setOpenLinks(false);
    v->addWidget(m_view, 5);
    m_whole = new QCheckBox(tr("Show the whole text"), this);
    m_whole->setObjectName(QStringLiteral("questionsWhole"));
    v->addWidget(m_whole);
    m_note = new QLabel(this);
    m_note->setObjectName(QStringLiteral("questionsNote"));
    m_note->setWordWrap(true);
    m_note->hide();
    v->addWidget(m_note);
    auto *row = new QHBoxLayout;
    m_first = new QPushButton(this);
    m_first->setObjectName(QStringLiteral("questionFirst"));
    m_second = new QPushButton(this);
    m_second->setObjectName(QStringLiteral("questionSecond"));
    m_both = new QPushButton(tr("Keep Both"), this);
    m_both->setObjectName(QStringLiteral("questionBoth"));
    m_both->setToolTip(tr("The version in the project stays as it is, and the kept version becomes an entry of its own beside it."));
    for (QPushButton *b : {m_first, m_second, m_both})
        row->addWidget(b);
    row->addStretch(1);
    v->addLayout(row);
    auto *last = new QHBoxLayout;
    m_merge = new QPushButton(tr("Take Over Single Changes..."), this);
    m_merge->setObjectName(QStringLiteral("questionMerge"));
    m_merge->setToolTip(tr("Goes through the kept version change by change, and takes the ones you choose into the text of the project."));
    m_go = new QPushButton(tr("Go to Document"), this);
    m_go->setObjectName(QStringLiteral("questionGo"));
    auto *close = new QPushButton(tr("Close"), this);
    close->setObjectName(QStringLiteral("questionsClose"));
    last->addWidget(m_merge);
    last->addWidget(m_go);
    last->addStretch(1);
    last->addWidget(close);
    v->addLayout(last);
    for (QPushButton *b : {m_first, m_second, m_both, m_merge, m_go})
        b->setAutoDefault(false);

    connect(m_tree, &QTreeWidget::currentItemChanged, this, [this] {
        if (!m_filling) {
            m_note->hide();
            showCurrent();
        }
    });
    connect(m_whole, &QCheckBox::toggled, this, &QuestionsDialog::showCurrent);
    connect(m_first, &QPushButton::clicked, this, [this] { give(Keep(m_first->property("qbKeep").toInt())); });
    connect(m_second, &QPushButton::clicked, this, [this] { give(Keep(m_second->property("qbKeep").toInt())); });
    connect(m_both, &QPushButton::clicked, this, [this] { give(Keep::Both); });
    connect(m_merge, &QPushButton::clicked, this, [this] {
        const QPointer<QuestionsDialog> self(this);
        const QString id = currentId();
        if (m_questions && !id.isEmpty())
            emit m_questions->mergeWanted(id);
        if (self)
            showCurrent(); // (the text of the project may be another one now)
    });
    connect(m_go, &QPushButton::clicked, this, [this] {
        Conflict q;
        if (m_questions && m_questions->find(currentId(), &q) && !q.doc.isEmpty())
            emit m_questions->showDocumentWanted(q.doc);
    });
    connect(close, &QPushButton::clicked, this, &QDialog::close);
    if (m_questions) {
        connect(m_questions, &ProjectQuestions::changed, this, &QuestionsDialog::refresh);
        connect(m_questions, &QObject::destroyed, this, &QDialog::close); // (the project was closed)
    }
    refresh();
}

// one comes back from the text: what differs may be something else now
bool QuestionsDialog::event(QEvent *e)
{
    if (e->type() == QEvent::WindowActivate && m_questions && !m_questions->isBusy())
        showCurrent();
    return QDialog::event(e);
}

QString QuestionsDialog::currentId() const
{
    const QTreeWidgetItem *it = m_tree->currentItem();
    return it ? it->data(0, Qt::UserRole).toString() : QString();
}

void QuestionsDialog::select(const QString &question)
{
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i)
        if (m_tree->topLevelItem(i)->data(0, Qt::UserRole).toString() == question)
            m_tree->setCurrentItem(m_tree->topLevelItem(i));
}

void QuestionsDialog::refresh()
{
    const QString keep = currentId();
    const int at = m_tree->indexOfTopLevelItem(m_tree->currentItem());
    m_filling = true;
    m_tree->clear();
    if (m_questions)
        for (const Conflict &q : m_questions->list()) {
            const QString title = m_questions->titleOf(q);
            auto *it = new QTreeWidgetItem(m_tree, {title.isEmpty() ? tr("(the project)") : title, m_questions->whatText(q),
                                                    m_questions->sideText(q.standing), m_questions->sideText(q.other)});
            it->setData(0, Qt::UserRole, q.id);
            if (q.id == keep)
                m_tree->setCurrentItem(it);
        }
    // (an answered one goes: the next one is shown)
    if (!m_tree->currentItem() && m_tree->topLevelItemCount() > 0)
        m_tree->setCurrentItem(m_tree->topLevelItem(qBound(0, at, m_tree->topLevelItemCount() - 1)));
    m_filling = false;
    m_empty->setVisible(m_tree->topLevelItemCount() == 0);
    showCurrent();
}

QString QuestionsDialog::differences(const Conflict &q, QString *legend) const
{
    const QString standing = m_questions->sideText(q.standing), other = m_questions->sideText(q.other);
    *legend = tr("<span style=\"color:#1a5fd0; text-decoration:underline;\">Blue</span>: only in the project now (%1). "
                 "<span style=\"color:#c02020; text-decoration:line-through;\">Red</span>: only in the kept version (%2).")
                  .arg(standing.toHtmlEscaped(), other.toHtmlEscaped());
    if (q.kind == Conflict::Text || q.kind == Conflict::Notes) {
        QTextDocument now, kept;
        if (!m_questions->texts(q, &now, &kept)) {
            legend->clear();
            return paragraph(tr("The kept version cannot be read."));
        }
        const QString a = text::plainText(&kept, true), b = text::plainText(&now, true);
        if (a == b) {
            legend->clear();
            return paragraph(tr("Both versions have the same words. Only the formatting differs, or a picture."));
        }
        return diffHtml(diffTexts(a, b), m_whole->isChecked() ? -1 : kAround);
    }
    QString html;
    const QList<collab::Point> points = m_questions->points(q);
    const bool words = q.kind == Conflict::MindMap || q.kind == Conflict::File;
    for (const collab::Point &p : points) {
        if (words) {
            if (p.standing == p.other) {
                legend->clear();
                return paragraph(q.kind == Conflict::MindMap ? tr("Both versions have the same words. The drawing differs.")
                                                             : tr("The two versions of the file differ. What is in them cannot be shown here."));
            }
            html += diffHtml(diffTexts(p.other, p.standing, DiffGranularity::Paragraph), m_whole->isChecked() ? -1 : kAround);
            continue;
        }
        if (html.isEmpty())
            legend->clear();
        const QString none = tr("(empty)");
        const QString now = m_questions->valueText(q, p.name, p.standing), kept = m_questions->valueText(q, p.name, p.other);
        html += QStringLiteral("<p><b>%1</b>").arg(m_questions->pointText(q, p.name).toHtmlEscaped());
        html += named(standing, now.isEmpty() ? none : now) + named(other, kept.isEmpty() ? none : kept) + QStringLiteral("</p>");
    }
    if (html.isEmpty()) {
        legend->clear();
        html = paragraph(tr("The two versions of these settings differ."));
    }
    return html;
}

void QuestionsDialog::showCurrent()
{
    Conflict q;
    const bool any = m_questions && m_questions->find(currentId(), &q);
    QString legend;
    const QString html = any ? differences(q, &legend) : QString();
    if (html != m_shown) // (else the place one reads at stays)
        m_view->setHtml(html);
    m_shown = html;
    m_legend->setText(legend);
    m_legend->setVisible(!legend.isEmpty());
    m_view->setVisible(any);
    m_whole->setVisible(any && !m_legend->text().isEmpty());
    updateButtons();
}

void QuestionsDialog::updateButtons()
{
    Conflict q;
    const bool any = m_questions && m_questions->find(currentId(), &q);
    const QString why = m_questions ? m_questions->whyNot() : QString();
    const bool can = any && why.isEmpty() && !m_questions->isBusy();
    const QList<Keep> answers = any ? m_questions->answers(q) : QList<Keep>{Keep::Standing, Keep::Other};
    QPushButton *const buttons[] = {m_first, m_second};
    for (int i = 0; i < 2; ++i) {
        buttons[i]->setProperty("qbKeep", int(answers.at(i)));
        buttons[i]->setText(any ? m_questions->buttonText(q, answers.at(i)) : i == 0 ? tr("My Version") : tr("Other Version"));
        buttons[i]->setToolTip(any ? answers.at(i) == Keep::Standing ? tr("What is in the project now stays: %1.").arg(m_questions->sideText(q.standing))
                                                                    : tr("The kept version comes into the project: %1.").arg(m_questions->sideText(q.other))
                                   : QString());
        buttons[i]->setEnabled(can);
    }
    m_both->setEnabled(can && answers.contains(Keep::Both));
    m_merge->setEnabled(can && q.kind == Conflict::Text && !q.doc.isEmpty());
    m_go->setEnabled(any && !q.doc.isEmpty());
    if (any && !why.isEmpty()) {
        m_note->setText(tr("The project cannot be changed here now: %1.").arg(why));
        m_note->show();
    }
}

void QuestionsDialog::give(Keep keep)
{
    if (!m_questions)
        return;
    const QPointer<QuestionsDialog> self(this);
    const QPointer<ProjectQuestions> questions = m_questions;
    const QString id = currentId();
    for (QPushButton *b : {m_first, m_second, m_both, m_merge})
        b->setEnabled(false); // (the answer takes a moment)
    QString why;
    const bool ok = questions->answer(id, keep, &why);
    if (!self)
        return;
    m_note->setText(why);
    m_note->setVisible(!ok && !why.isEmpty());
    updateButtons();
}

namespace livesync {

QuestionsDialog *showQuestionsDialog(QWidget *parent, ProjectQuestions *questions, const QString &question)
{
    static QPointer<QuestionsDialog> open;
    if (!questions)
        return nullptr;
    if (open && (!open->isVisible() || open->property("qbQuestions").value<QObject *>() != questions)) {
        open->close();
        open = nullptr;
    }
    if (!open) {
        open = new QuestionsDialog(questions, parent);
        open->setProperty("qbQuestions", QVariant::fromValue<QObject *>(questions));
    }
    if (!question.isEmpty())
        open->select(question);
    open->show();
    open->raise();
    open->activateWindow();
    return open;
}

} // namespace livesync

} // namespace qb
