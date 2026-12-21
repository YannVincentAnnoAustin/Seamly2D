/******************************************************************************
 *   @file   pivot_cut_tool.h
 **  @brief  "Cut and Pivot" in the draft view: three clicks, a window for the rotation, a preview.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#ifndef PIVOT_CUT_TOOL_H
#define PIVOT_CUT_TOOL_H

#include <QDomElement>
#include <QObject>
#include <QPointF>
#include <QPointer>
#include <QScopedPointer>

#include "../vtools/tools/drawTools/pivot_cut.h"
#include "../vtools/tools/drawTools/pivot_cut_clicks.h"

class PivotCutDialog;
class PivotCutOverlay;
class QGraphicsScene;
class QWidget;
class VAbstractPattern;

/**
 * @brief The PivotCutTool class runs "Cut and Pivot" on the active draft block. While it is active it takes the
 * clicks in the draft scene: the pivot, where to cut, the part that rotates. Then a window asks how far to rotate
 * while the drawing shows the result; dragging in the drawing rotates too. It changes nothing itself: with OK it
 * hands the finished request to the main window (accepted), which makes the cut in one undo step.
 */
class PivotCutTool : public QObject
{
    Q_OBJECT
public:
    PivotCutTool(QGraphicsScene *scene, VAbstractPattern *doc, QWidget *window);
    virtual ~PivotCutTool() override;

    bool isActive() const { return m_active; }

    /** Waits for the first click. @return false with @p message if the active draft block is not independent. */
    bool start(QString *message);
    /** Ends the tool without changing the pattern. */
    void stop();

    /** The settings key of "Create a new step automatically" (default: off). */
    static QString autoNewStepKey() { return QStringLiteral("steps/autoNewStep"); }

    /** The window for the rotation while it is open, else null. For tests. */
    PivotCutDialog *dialog() const;
    /** A left click at @p scenePos, as the draft view sends it. For tests. */
    void click(const QPointF &scenePos);

signals:
    /** What the user should do next, for the status bar. */
    void prompt(const QString &text);
    /** OK was pressed: make this cut, in a copy of the block if @p newStep. */
    void accepted(const PivotCutRequest &request, bool newStep);
    /** The tool ended, with or without a cut. */
    void stopped();

protected:
    virtual bool eventFilter(QObject *watched, QEvent *event) override;

private:
    Q_DISABLE_COPY(PivotCutTool)
    QGraphicsScene                 *m_scene;
    VAbstractPattern               *m_doc;
    QWidget                        *m_window;
    bool                            m_active{false};
    PivotCutClicks                  m_clicks;
    PivotCutInfo                    m_info;
    QScopedPointer<PivotCutOverlay> m_overlay;
    QPointer<PivotCutDialog>        m_dialog;
    qreal                           m_angle{0};
    bool                            m_dragging{false};
    bool                            m_moved{false};
    QPointF                         m_pressPos;       // pattern units
    qreal                           m_angleAtPress{0};
    qreal                           m_dragAngle{0};   // the angle of the last drag, not rounded for the window
    bool                            m_hasDragAngle{false};

    QDomElement draftBlock() const;
    QDomElement calculation() const;
    PivotCutRequest request() const;
    void press(const QPointF &scenePos);
    void drag(const QPointF &scenePos, bool snap);
    void release();
    void openDialog();
    void refresh();
    void updateMarks();
    void accept();
};

#endif // PIVOT_CUT_TOOL_H
