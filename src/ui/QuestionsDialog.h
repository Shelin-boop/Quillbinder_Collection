#pragma once
// Live Sync > Changed on Two Devices (0.111.0): the list of what was changed on two devices, for the selected entry what differs between the
// two versions, and the writer's answer (ui/ProjectQuestions.h).
#include "ui/ProjectQuestions.h"

#include <QDialog>
#include <QPointer>

class QCheckBox;
class QLabel;
class QPushButton;
class QTextBrowser;
class QTreeWidget;

namespace qb {

class QuestionsDialog : public QDialog
{
    Q_OBJECT
public:
    QuestionsDialog(ProjectQuestions *questions, QWidget *parent);
    void refresh();
    void select(const QString &question);
    QString currentId() const;

protected:
    bool event(QEvent *e) override;

private:
    void showCurrent();
    void updateButtons();
    void give(collab::Keep keep);
    QString differences(const collab::Conflict &q, QString *legend) const;
    QPointer<ProjectQuestions> m_questions;
    QTreeWidget *m_tree;
    QLabel *m_empty, *m_legend, *m_note;
    QTextBrowser *m_view;
    QCheckBox *m_whole;
    QPushButton *m_first, *m_second, *m_both, *m_merge, *m_go;
    QString m_shown; // what m_view shows
    bool m_filling = false;
};

namespace livesync {
// opens the window, or brings the one that is open to the front, with this question selected ("" = as it is)
QuestionsDialog *showQuestionsDialog(QWidget *parent, ProjectQuestions *questions, const QString &question = QString());
} // namespace livesync

} // namespace qb
