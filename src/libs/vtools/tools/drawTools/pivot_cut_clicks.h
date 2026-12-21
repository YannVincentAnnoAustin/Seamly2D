/******************************************************************************
 *   @file   pivot_cut_clicks.h
 **  @brief  The three clicks of "Cut and Pivot" and the rotation by dragging, without any GUI.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#ifndef PIVOT_CUT_CLICKS_H
#define PIVOT_CUT_CLICKS_H

#include <QCoreApplication>
#include <QDomElement>
#include <QPointF>
#include <QString>
#include <QVector>

#include "pivot_cut.h"

/**
 * @brief The PivotCutClicks class turns the clicks in the draft view into a PivotCutRequest: first the pivot, then
 * where to cut, then the part that rotates: by one click on it (Step::Side), or, with chooseLines(), by clicking its
 * lines and curves one after the other (Step::Choose). A click that can't be used leaves the step as it is and says
 * why.
 */
class PivotCutClicks
{
    Q_DECLARE_TR_FUNCTIONS(PivotCutClicks)
public:
    enum class Step { Pivot, Cut, Side, Choose, Adjust };

    Step    step() const { return m_step; }
    /** What to do next, for the status bar. */
    QString prompt() const;

    /** Takes the click @p pick on the block @p calculation. @return false with @p message if it can't be used. */
    bool click(const QDomElement &calculation, const PivotCutPick &pick, QString *message);
    /** Back to the first click. chooseLines() stays as it is. */
    void reset();

    /** Whether the user picks the lines of the part. Switching after the cut goes back to that step. */
    bool chooseLines() const { return m_chooseLines; }
    void setChooseLines(bool on);
    /** The lines chosen so far, in the order of the clicks. */
    const QVector<TraceEdge> &chosen() const { return m_chosen; }
    /** The choice is complete. @return false with @p message if the lines do not surround a part with the cut. */
    bool finish(const QDomElement &calculation, QString *message);
    /** Takes the last chosen line back; from Step::Adjust back to the choice. @return false if there is nothing. */
    bool back();

    const PivotCutRequest &request() const { return m_request; }
    QPointF pivotPos() const { return m_pivotPos; }
    QPointF cutPos() const { return m_cutPos; }

    /** How far to snap, in degrees. */
    static qreal snapTolerance() { return 1.5; }

    /**
     * The angle while dragging: the angle the rotation had at the press plus the turn of the mouse around the
     * pivot since. With @p snap it catches on @p snapAngles (and on 0) within snapTolerance().
     */
    static qreal dragAngle(const QPointF &pivot, const QPointF &press, const QPointF &now, qreal angleAtPress,
                           const QVector<qreal> &snapAngles, bool snap);

private:
    Step               m_step{Step::Pivot};
    PivotCutRequest    m_request;
    QPointF            m_pivotPos;
    QPointF            m_cutPos;
    bool               m_chooseLines{false};
    QVector<TraceEdge> m_chosen;
};

#endif // PIVOT_CUT_CLICKS_H
