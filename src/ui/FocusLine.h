// 0.99.0 (UR-04): a clear line of 2 px in the theme's highlight color around the part of the window that has the keyboard
// (binder, editor, corkboard, outliner, inspector, copyholder), in every theme. One line at a time: the window has one
// FocusLine, a transparent layer over it that draws the frame of the part the keyboard is in and nothing else.
//
// 0.106.1 (item 260): the line disturbed the writing, so it no longer shows while one works. It shows only while a
// toolbar is dragged to a pane's side: then it is around that pane (its frame with the side bars), so the writer sees
// which pane the toolbar goes to (BarDock::placeChanged). The class still knows the part with the keyboard (part(),
// partWidget()), but draws nothing for it.
#pragma once

#include <QColor>
#include <QPointer>
#include <QRect>
#include <QString>
#include <QWidget>
#include <functional>

namespace qb {

class EditorPane;

class FocusLine : public QWidget
{
    Q_OBJECT
    // rc8 (item 277): the frame drawn, for the system test's driver, which sees a program only through Qt
    Q_PROPERTY(QRect lineRect READ lineRect)
public:
    FocusLine(QWidget *window, QWidget *binder, QWidget *inspector, std::function<QList<EditorPane *>()> panes);

    static constexpr int kWidth = 2;

    // The part that has the keyboard: "binder", "editor", "corkboard", "outliner", "inspector", "copyholder", or "" (none:
    // the keyboard is elsewhere, in a toolbar or another window)
    QString part() const { return m_part; }
    QWidget *partWidget() const { return m_target; }
    // The frame, in the window's coordinates; empty when no line is shown (0.106.1: always, except while a toolbar is
    // dragged to a pane's side)
    QRect lineRect() const { return m_rect; }
    // 0.106.1 (item 260): while a toolbar is dragged to a pane's side, the line is around that pane's frame; nullptr ends it
    void showPlace(QWidget *frame);
    QWidget *placeWidget() const { return m_place; }
    QColor lineColor() const; // the theme's highlight color

    // The part a widget with the keyboard belongs to (also for the checks); the widget of the part in *target
    QString partOf(QWidget *focus, QWidget **target = nullptr) const;
    void refresh(); // looks at where the keyboard is now
    void stopListening(); // cuts the connection to the application's focus signal (the window's end)

protected:
    void paintEvent(QPaintEvent *) override;
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    void setTarget(const QString &part, QWidget *target);
    void place();

    QPointer<QWidget> m_window;
    QPointer<QWidget> m_binder, m_inspector;
    std::function<QList<EditorPane *>()> m_panes;
    QMetaObject::Connection m_focusLink;
    QString m_part;
    QPointer<QWidget> m_target;
    QPointer<QWidget> m_place; // 0.106.1: the pane frame a dragged toolbar goes to
    QRect m_rect;
};

} // namespace qb
