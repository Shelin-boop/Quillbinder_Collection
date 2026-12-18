// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Writing tool "Story Arc Analyzer" (0.108.0, items 360 and 361): its window (Project > Story Arc Analyzer...).
//
// The window reads the Draft (every text document in it, marked for compile or not: tool interface 1.6, Scope::DraftAll),
// measures the texts in a worker thread and shows the tension in a graph with the folders above it and in a list below.
// With "Refresh after edits" a change in the editor measures only that document again, and only when its text changed (a
// scroll or a click changes nothing). The writer's corrections are kept in the project (tooldata/story-arc).
//
// Based on the source preview 0.1.0 of the Story Arc Analyzer, changed for Quillbinder (see Analysis.h).
#include "ArcData.h"
#include "tools/ToolApi.h"

#include <QJsonArray>
#include <QPointer>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QScrollArea;
class QSlider;
class QThread;
class QTimer;
class QTreeWidget;
class QTreeWidgetItem;

namespace storyarc {

class ArcPlot;
class Worker;

class ArcWindow : public QWidget
{
    Q_OBJECT
public:
    ArcWindow(qb::tools::ToolHost *host, QWidget *parent);
    ~ArcWindow() override;

public slots:
    // also called by the tests (QMetaObject::invokeMethod)
    void refresh();                             // the whole Draft again
    bool waitIdle(int milliseconds);            // until the worker has answered
    int documentCount() const;
    QString documentTitle(int i) const;
    QString roleText(int i) const;
    int tensionAt(int i) const;                 // -1: too little text
    QString languageOf(int i) const;            // "en", "de"
    int measuredTexts() const;                  // texts the worker measured (not taken from its cache)
    int bandCount() const;
    QString statusText() const;
    void setMethod(int method);                 // 0: rules, 1: learns from the corrections
    void setLanguageChoice(int choice);         // LanguageChoice
    void setReference(int index);               // -1: none
    void setAutomatic(bool on);
    void selectDocument(int i);
    bool saveCorrection(int i, int role, int tension, bool train);
    bool resetCorrection(int i);
    bool exportCsv(const QString &file);
    bool exportPng(const QString &file);
    QStringList referenceNames() const;

protected:
    void showEvent(QShowEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void editorChanged();
    void projectDataChanged(const QString &toolId);
    void clear();

private:
    void dispatch(const QList<DocInput> &inputs, bool whole);
    void reloadCorrections();
    void reclassify();
    void rebuildTree();
    void fill(QTreeWidgetItem *item, int i);
    QString reason(const Doc &d) const;
    QString keywords(const Doc &d) const;
    int selectedIndex() const;
    void openSelected();
    void correctSelected();
    bool hasDraftAll() const;

    qb::tools::ToolHost *m_host;
    QList<Doc> m_docs;
    QJsonArray m_binder;
    QList<QTreeWidgetItem *> m_rows;
    QComboBox *m_method, *m_language, *m_reference, *m_axis;
    QSlider *m_zoom = nullptr;
    QScrollArea *m_scroll = nullptr;
    ArcPlot *m_plot;
    QTreeWidget *m_tree;
    QLabel *m_status;
    QTimer *m_timer;
    QCheckBox *m_auto;
    QThread *m_thread;
    Worker *m_worker;
    quint64 m_generation = 0;   // the newest request; an older answer is dropped
    int m_pending = 0;
    int m_samples = 0;
    bool m_automatic = false;
};

} // namespace storyarc
