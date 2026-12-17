// 0.100.0 (item 134): a small window that shows the full text of a message that the status line or the message line cut
// off. It scrolls, has a Copy button and a Close button, and fits a small screen (it takes at most 90 % of its parent).
#pragma once

#include <QDialog>
#include <QString>

class QPlainTextEdit;

namespace qb {

class FullMessageDialog : public QDialog
{
    Q_OBJECT
public:
    explicit FullMessageDialog(const QString &text, QWidget *parent = nullptr);
    QString text() const;
    // Copies the whole text to the clipboard (the Copy button).
    void copyText();

    // Opens the window (not blocking, deleted when closed); a window that is open already shows the new text.
    static FullMessageDialog *showFull(QWidget *parent, const QString &text);

private:
    QPlainTextEdit *m_edit;
};

} // namespace qb
