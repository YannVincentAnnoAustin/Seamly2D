/***************************************************************************
 **  @file   point_drag_overlay.h
 **
 **  @brief  Preview shown while a point is dragged: rubber band, ghost point, live values.
 **
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 **
 **  Seamly2D is distributed in the hope that it will be useful,
 **  but WITHOUT ANY WARRANTY; without even the implied warranty of
 **  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 **  GNU General Public License for more details.
 **
 **  You should have received a copy of the GNU General Public License
 **  along with Seamly2D. If not, see <http://www.gnu.org/licenses/>.
 **************************************************************************/

#ifndef POINT_DRAG_OVERLAY_H
#define POINT_DRAG_OVERLAY_H

#include <QPointF>
#include <QString>

class QGraphicsEllipseItem;
class QGraphicsLineItem;
class QGraphicsScene;
class QGraphicsSimpleTextItem;

/**
 * @brief The PointDragOverlay class draws the preview of a dragged point. Its items belong to the scene and are
 * removed when the overlay is destroyed.
 */
class PointDragOverlay
{
public:
    explicit PointDragOverlay(QGraphicsScene *scene);
    ~PointDragOverlay();

    /**
     * @param anchor   the point the dragged point hangs on
     * @param position where the point lands
     * @param text     live values shown next to the mouse
     * @param snapped  true when the point snapped onto another point (drawn pink)
     */
    void update(const QPointF &anchor, const QPointF &position, const QString &text, bool snapped);

private:
    Q_DISABLE_COPY(PointDragOverlay)
    QGraphicsScene          *m_scene;
    QGraphicsLineItem       *m_band;
    QGraphicsEllipseItem    *m_ghost;
    QGraphicsSimpleTextItem *m_label;
};

#endif // POINT_DRAG_OVERLAY_H
