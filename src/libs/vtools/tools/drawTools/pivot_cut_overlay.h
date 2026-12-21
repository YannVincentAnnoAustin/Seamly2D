/******************************************************************************
 *   @file   pivot_cut_overlay.h
 **  @brief  Preview of "Cut and Pivot" in the draft view.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#ifndef PIVOT_CUT_OVERLAY_H
#define PIVOT_CUT_OVERLAY_H

#include <QLineF>
#include <QList>
#include <QPair>
#include <QPointF>
#include <QPolygonF>
#include <QVector>

class QGraphicsEllipseItem;
class QGraphicsLineItem;
class QGraphicsPathItem;
class QGraphicsScene;
class QGraphicsSimpleTextItem;

/**
 * @brief The PivotCutOverlay class draws what "Cut and Pivot" is about to do: the pivot, the cut line, the lines the
 * user chose, and the part that rotates at its new place. Everything is in scene coordinates. Its items belong to the scene and are removed
 * when the overlay is destroyed.
 */
class PivotCutOverlay
{
public:
    explicit PivotCutOverlay(QGraphicsScene *scene);
    ~PivotCutOverlay();

    /** The clicks so far: the pivot, and where the cut meets the edge. */
    void setMarks(bool hasPivot, const QPointF &pivot, bool hasCut, const QPointF &cut);
    /** The part that rotates at its new place, and the edge of the opening on that side. */
    void setPreview(const QVector<QPolygonF> &rotated, const QLineF &opened);
    void clearPreview();
    /** The lines chosen so far with the place of the click, where each gets its number; empty: none. */
    void setChosen(const QVector<QPair<QPolygonF, QPointF>> &chosen);

private:
    Q_DISABLE_COPY(PivotCutOverlay)
    QGraphicsScene       *m_scene;
    QGraphicsEllipseItem *m_pivot;
    QGraphicsEllipseItem *m_cutPoint;
    QGraphicsLineItem    *m_cut;
    QGraphicsLineItem    *m_opened;
    QGraphicsPathItem    *m_rotated;
    QGraphicsPathItem    *m_chosen;
    QList<QGraphicsSimpleTextItem *> m_numbers;
};

#endif // PIVOT_CUT_OVERLAY_H
