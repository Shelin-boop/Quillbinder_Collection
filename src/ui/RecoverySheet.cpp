#include "ui/RecoverySheet.h"

#include "core/crypto/ProjectKeys.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRandomGenerator>
#include <QStackedWidget>
#include <QVBoxLayout>

namespace qb {
namespace sheetui {

namespace {

QString say(const char *text) { return QCoreApplication::translate("RecoverySheet", text); }

QLabel *lines(const QString &text, QWidget *parent, const char *name = nullptr)
{
    auto *l = new QLabel(text, parent);
    l->setWordWrap(true);
    if (name)
        l->setObjectName(QLatin1String(name));
    return l;
}

QStringList wordsOf(const Sheet &s) { return s.words.split(QLatin1Char(' '), Qt::SkipEmptyParts); }

QString madeText(const Sheet &s)
{
    return s.device.isEmpty() ? s.date : say(QT_TRANSLATE_NOOP("RecoverySheet", "%1, on %2")).arg(s.date, s.device);
}

class Dialog : public QDialog
{
public:
    Dialog(QWidget *parent, const Sheet &sheet) : QDialog(parent), m_sheet(sheet)
    {
        setObjectName(QStringLiteral("recoverySheet"));
        setProperty("qbSecret", true); // (Android: mobile::keepOutOfPictures, like every "qbSecret")
        setProperty("qbShrinks", true); // (Android: MobileRoom.cpp)
        setWindowTitle(say(QT_TRANSLATE_NOOP("RecoverySheet", "Recovery Sheet")));
        auto *v = new QVBoxLayout(this);
        m_pages = new QStackedWidget(this);
        v->addWidget(m_pages, 1);
        m_pages->addWidget(makeWords());
        m_pages->addWidget(makeCheck());
        auto *row = new QHBoxLayout;
        const auto button = [&](const QString &text, const char *name) {
            auto *b = new QPushButton(text, this);
            b->setObjectName(QLatin1String(name));
            b->setAutoDefault(false);
            row->addWidget(b);
            return b;
        };
        // (Android) no Print... here: the print window of a tablet knows no printer, only a PDF file, and the words would lie readable in one of its folders
        m_back = button(say(QT_TRANSLATE_NOOP("RecoverySheet", "Back")), "sheetBack");
        row->addStretch(1);
        auto *cancel = button(say(QT_TRANSLATE_NOOP("RecoverySheet", "Cancel")), "sheetCancel");
        m_next = button(say(QT_TRANSLATE_NOOP("RecoverySheet", "I Have the Words on Paper")), "sheetNext");
        m_done = button(say(QT_TRANSLATE_NOOP("RecoverySheet", "Finish")), "sheetDone");
        v->addLayout(row);
        connect(m_back, &QPushButton::clicked, this, [this] { show(0); });
        connect(m_next, &QPushButton::clicked, this, [this] { show(1); });
        connect(m_done, &QPushButton::clicked, this, [this] { check(); });
        connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
        // two of the six, not the same ones each time
        m_askA = QRandomGenerator::global()->bounded(6);
        m_askB = (m_askA + 1 + QRandomGenerator::global()->bounded(5)) % 6;
        if (m_askA > m_askB)
            std::swap(m_askA, m_askB);
        m_labelA->setText(say(QT_TRANSLATE_NOOP("RecoverySheet", "Word %1:")).arg(m_askA + 1));
        m_labelB->setText(say(QT_TRANSLATE_NOOP("RecoverySheet", "Word %1:")).arg(m_askB + 1));
        show(0);
        resize(600, sizeHint().height());
    }

    using QDialog::show;

private:
    void show(int page)
    {
        m_pages->setCurrentIndex(page);
        for (int i = 0; i < m_pages->count(); ++i) // (Android: the page with the two fields is low, so that the window has room above the on-screen keyboard, qbShrinks)
            m_pages->widget(i)->setSizePolicy(QSizePolicy::Preferred, i == page ? QSizePolicy::Preferred : QSizePolicy::Ignored);
        m_back->setVisible(page == 1);
        m_next->setVisible(page == 0);
        m_done->setVisible(page == 1);
        m_next->setDefault(page == 0);
        m_done->setDefault(page == 1);
        if (page == 1)
            m_a->setFocus();
    }

    QWidget *makeWords()
    {
        auto *p = new QWidget;
        auto *v = new QVBoxLayout(p);
        v->setContentsMargins(0, 0, 0, 0);
        v->addWidget(lines(say(QT_TRANSLATE_NOOP("RecoverySheet", "These six words open this project and every backup of it, also when none of your devices is left. Write them down on paper "
                                                 "together with the number of the sheet. They are shown only now, and Quillbinder keeps them nowhere.")),
                           p));
        auto *paper = new QFrame(p);
        paper->setObjectName(QStringLiteral("sheetPaper"));
        paper->setFrameShape(QFrame::StyledPanel);
        paper->setAutoFillBackground(true);
        paper->setBackgroundRole(QPalette::Base);
        auto *pv = new QVBoxLayout(paper);
        auto *g = new QGridLayout;
        g->setColumnStretch(1, 1);
        g->setHorizontalSpacing(16);
        pv->addLayout(g);
        int at = 0;
        const auto add = [&](const QString &name, const QString &value, const char *object = nullptr) {
            auto *n = new QLabel(name, paper);
            auto *l = new QLabel(value, paper);
            l->setWordWrap(true);
            if (object)
                l->setObjectName(QLatin1String(object));
            g->addWidget(n, at, 0, Qt::AlignTop);
            g->addWidget(l, at++, 1, Qt::AlignTop);
        };
        add(say(QT_TRANSLATE_NOOP("RecoverySheet", "Project")), QStringLiteral("%1 (#%2)").arg(m_sheet.title, m_sheet.id));
        add(say(QT_TRANSLATE_NOOP("RecoverySheet", "Sheet")), m_sheet.number, "sheetNumber");
        add(say(QT_TRANSLATE_NOOP("RecoverySheet", "Made")), madeText(m_sheet));
        if (!m_sheet.replaces.isEmpty())
            add(say(QT_TRANSLATE_NOOP("RecoverySheet", "Replaces sheet")), m_sheet.replaces);
        auto *words = new QGridLayout;
        words->setContentsMargins(0, 12, 0, 6);
        words->setHorizontalSpacing(10);
        words->setVerticalSpacing(10);
        words->setColumnStretch(1, 1);
        words->setColumnStretch(3, 1);
        pv->addLayout(words);
        const QStringList w = wordsOf(m_sheet);
        for (int i = 0; i < w.size(); ++i) {
            auto *n = new QLabel(QString::number(i + 1), paper);
            auto *l = new QLabel(w.at(i), paper);
            l->setObjectName(QStringLiteral("sheetWord%1").arg(i + 1));
            QFont f = l->font();
            f.setPointSizeF(f.pointSizeF() * 1.5);
            f.setBold(true);
            l->setFont(f);
            words->addWidget(n, i / 2, (i % 2) * 2, Qt::AlignRight | Qt::AlignVCenter);
            words->addWidget(l, i / 2, (i % 2) * 2 + 1);
        }
        v->addWidget(paper);
        // 0.114.0 (a writer in Kleopatra: "what password, I only have six words"). On Linux and Windows it stands on the printed sheet; here the window is all that the writer copies from
        v->addWidget(lines(say(QT_TRANSLATE_NOOP("RecoverySheet", "Another program that opens it, such as Kleopatra, asks for a password or a passphrase. That is these six words: all in one line, in small letters, with one "
                                                 "space between them.")),
                           p, "sheetPassword"));
        v->addWidget(lines(m_sheet.replaces.isEmpty()
                               ? say(QT_TRANSLATE_NOOP("RecoverySheet", "Whoever has the words and a copy of the project can read it: keep the sheet away from your devices and your backups."))
                               : say(QT_TRANSLATE_NOOP("RecoverySheet", "Whoever has the words and a copy of the project can read it: keep the sheet away from your devices and your backups. Keep the "
                                                       "old sheet, too, as long as you keep backups from before: it opens those.")),
                           p));
        v->addStretch(1);
        return p;
    }

    QWidget *makeCheck()
    {
        auto *p = new QWidget;
        auto *v = new QVBoxLayout(p);
        v->setContentsMargins(0, 0, 0, 0);
        v->addWidget(lines(say(QT_TRANSLATE_NOOP("RecoverySheet", "Type two of the words from your paper. This makes sure that it says what it has to. Until then nothing is changed in the project.")), p));
        auto *form = new QFormLayout;
        const auto field = [&](QLabel *&l, const char *name) {
            auto *e = new QLineEdit(p);
            e->setObjectName(QLatin1String(name));
            e->setInputMethodHints(Qt::ImhNoAutoUppercase | Qt::ImhNoPredictiveText | Qt::ImhSensitiveData);
            l = new QLabel(p);
            l->setObjectName(QLatin1String(name) + QStringLiteral("Label"));
            form->addRow(l, e);
            return e;
        };
        m_a = field(m_labelA, "sheetAskA");
        m_b = field(m_labelB, "sheetAskB");
        v->addLayout(form);
        m_wrong = lines(QString(), p, "sheetWrong");
        m_wrong->setStyleSheet(QStringLiteral("color: #c0392b;"));
        v->addWidget(m_wrong);
        v->addStretch(1);
        return p;
    }

    void check()
    {
        const QStringList w = wordsOf(m_sheet);
        QStringList wrong;
        for (const auto &[edit, at] : {std::pair{m_a, m_askA}, std::pair{m_b, m_askB}})
            if (edit->text().trimmed().compare(w.value(at), Qt::CaseInsensitive) != 0)
                wrong << QString::number(at + 1);
        if (wrong.isEmpty()) {
            accept();
            return;
        }
        m_wrong->setText(wrong.size() == 1 ? say(QT_TRANSLATE_NOOP("RecoverySheet", "Word %1 is not the one on the sheet. Go back to look at the sheet again.")).arg(wrong.first())
                                           : say(QT_TRANSLATE_NOOP("RecoverySheet", "Words %1 and %2 are not the ones on the sheet. Go back to look at the sheet again.")).arg(wrong.first(), wrong.last()));
        (wrong.first().toInt() == m_askA + 1 ? m_a : m_b)->setFocus();
    }

    Sheet m_sheet;
    QStackedWidget *m_pages = nullptr;
    QPushButton *m_back = nullptr, *m_next = nullptr, *m_done = nullptr;
    QLineEdit *m_a = nullptr, *m_b = nullptr;
    QLabel *m_labelA = nullptr, *m_labelB = nullptr, *m_wrong = nullptr;
    int m_askA = 0, m_askB = 1;
};

} // namespace

Hooks &hooks()
{
    static Hooks h;
    return h;
}

bool confirm(QWidget *parent, const Sheet &sheet)
{
    if (hooks().confirm)
        return hooks().confirm(sheet);
    Dialog dlg(parent, sheet);
    return dlg.exec() == QDialog::Accepted;
}

QString unknownWords(const QString &typed)
{
    QStringList unknown;
    const auto count = crypto::projectkeys::normalWords(typed, &unknown).split(QLatin1Char(' '), Qt::SkipEmptyParts).size();
    // (the word that is being typed is not finished yet)
    if (!typed.isEmpty() && !typed.back().isSpace() && count < 6 && !unknown.isEmpty())
        unknown.removeLast();
    unknown.removeDuplicates();
    return unknown.isEmpty()      ? QString()
           : unknown.size() == 1 ? say(QT_TRANSLATE_NOOP("RecoverySheet", "\"%1\" is not one of the words that Quillbinder uses. Look at the sheet again.")).arg(unknown.first())
                                 : say(QT_TRANSLATE_NOOP("RecoverySheet", "These are not among the words that Quillbinder uses: %1. Look at the sheet again.")).arg(unknown.join(QStringLiteral(", ")));
}

bool askWords(QWidget *parent, const QString &title, const QString &text, const QString &number, const QString &go,
              const std::function<QString(const QString &)> &attempt)
{
    if (hooks().words) {
        const QString w = hooks().words(number);
        return !w.isEmpty() && attempt(crypto::projectkeys::normalWords(w)).isEmpty();
    }
    QDialog dlg(parent);
    dlg.setObjectName(QStringLiteral("recoveryWords"));
    dlg.setProperty("qbSecret", true);
    dlg.setWindowTitle(title);
    auto *v = new QVBoxLayout(&dlg);
    v->addWidget(lines(text, &dlg, "wordsText"));
    auto *which = lines(say(QT_TRANSLATE_NOOP("RecoverySheet", "The six words of sheet %1, with spaces between them:")).arg(number), &dlg, "wordsWhich");
    v->addWidget(which);
    auto *edit = new QPlainTextEdit(&dlg);
    edit->setObjectName(QStringLiteral("wordsEdit"));
    edit->setTabChangesFocus(true);
    edit->setInputMethodHints(Qt::ImhNoAutoUppercase | Qt::ImhNoPredictiveText | Qt::ImhSensitiveData);
    QFont f = edit->font();
    f.setPointSizeF(f.pointSizeF() * 1.2);
    edit->setFont(f);
    edit->setMaximumHeight(QFontMetrics(f).lineSpacing() * 3 + 16);
    which->setBuddy(edit);
    v->addWidget(edit);
    auto *said = lines(QString(), &dlg, "wordsSaid");
    said->setStyleSheet(QStringLiteral("color: #c0392b;"));
    said->setMinimumHeight(QFontMetrics(said->font()).lineSpacing() * 2);
    said->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    v->addWidget(said);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    QPushButton *ok = buttons->button(QDialogButtonBox::Ok);
    ok->setText(go);
    ok->setObjectName(QStringLiteral("wordsGo"));
    v->addWidget(buttons);
    const auto count = [edit] { return crypto::projectkeys::normalWords(edit->toPlainText()).split(QLatin1Char(' '), Qt::SkipEmptyParts).size(); };
    QObject::connect(edit, &QPlainTextEdit::textChanged, &dlg, [&, edit, ok, said] {
        said->setText(unknownWords(edit->toPlainText()));
        ok->setEnabled(count() == 6);
    });
    ok->setEnabled(false);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, [&] {
        QApplication::setOverrideCursor(Qt::WaitCursor);
        const QString why = attempt(crypto::projectkeys::normalWords(edit->toPlainText()));
        QApplication::restoreOverrideCursor();
        if (why.isEmpty()) {
            dlg.accept();
            return;
        }
        said->setText(why);
        edit->setFocus();
    });
    edit->setFocus();
    v->activate();
    dlg.resize(560, qMax(dlg.sizeHint().height(), v->totalHeightForWidth(560)));
    const bool done = dlg.exec() == QDialog::Accepted;
    edit->clear();
    return done;
}

} // namespace sheetui
} // namespace qb
