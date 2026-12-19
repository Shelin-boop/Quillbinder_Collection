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
    // 0.109.1 (item 409): the zoom (the slider's 0, its left end, shows the whole Draft across the view), the documents the view
    // shows at least in part, the factor of the graph's width to the view's, and the documents numbered below the graph
    int zoomValue() const;
    void setZoomValue(int value);
    double zoomFactor() const;
    int firstShown() const;
    int lastShown() const;
    QList<int> numberedDocuments() const;
    int documentAt(int viewX) const;            // the document at this place of the view (-1: none)
    int selectedDocument() const;               // the one chosen in the graph or the list (-1: none)

private slots:
    void editorChanged();
    void projectDataChanged(const QString &toolId);
    void clear();

protected:
    bool eventFilter(QObject *o, QEvent *e) override;
    void showEvent(QShowEvent *e) override;

private:
    double maxZoom() const;
    double factorFor(int value) const;
    // the graph made `factor` times the view's width, the place at `anchorX` (in the view) kept where it is
    void applyZoom(double factor, double anchorX);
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
    QScrollArea *m_scroll;
    ArcPlot *m_plot;
    QSlider *m_zoom = nullptr;
    double m_zoomFactor = 1.0;
    double m_anchorX = -1;      // where the next zoom keeps its place (the wheel's place; -1: the middle of the view)
    int m_viewWidth = 0;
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
