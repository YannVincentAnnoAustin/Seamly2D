/***************************************************************************
 **  @file   point_drag_overlay.cpp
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

#include "point_drag_overlay.h"

#include <QBrush>
#include <QFont>
#include <QGraphicsEllipseItem>
#include <QGraphicsLineItem>
#include <QGraphicsScene>
#include <QGraphicsSimpleTextItem>
#include <QGraphicsView>
#include <QPen>

#include "../../../../vwidgets/global.h"

namespace
{
const QColor accent(0xff, 0x2e, 0x7e);
const qreal  overlayZ = 10000;
}

//---------------------------------------------------------------------------------------------------------------------
PointDragOverlay::PointDragOverlay(QGraphicsScene *scene)
    : m_scene(scene)
    , m_band(new QGraphicsLineItem())
    , m_ghost(new QGraphicsEllipseItem())
    , m_label(new QGraphicsSimpleTextItem())
{
    QPen band(accent, 1, Qt::DashLine);
    band.setCosmetic(true);
    m_band->setPen(band);
    m_band->setZValue(overlayZ);

    QPen ghost(accent, 1.5);
    ghost.setCosmetic(true);
    m_ghost->setPen(ghost);
    m_ghost->setBrush(QColor(accent.red(), accent.green(), accent.blue(), 80));
    m_ghost->setZValue(overlayZ);

    QFont font = m_label->font();
    font.setPointSizeF(11);
    m_label->setFont(font);
    m_label->setBrush(QColor(0x1d, 0x1d, 0x1f));
    m_label->setFlag(QGraphicsItem::ItemIgnoresTransformations, true);
    m_label->setZValue(overlayZ);

    for (QGraphicsItem *item : {static_cast<QGraphicsItem *>(m_band), static_cast<QGraphicsItem *>(m_ghost),
                                static_cast<QGraphicsItem *>(m_label)})
    {
        item->setAcceptedMouseButtons(Qt::NoButton);
        item->setAcceptHoverEvents(false);
        m_scene->addItem(item);
    }
}

//---------------------------------------------------------------------------------------------------------------------
PointDragOverlay::~PointDragOverlay()
{
    delete m_band;
    delete m_ghost;
    delete m_label;
}

//---------------------------------------------------------------------------------------------------------------------
void PointDragOverlay::update(const QPointF &anchor, const QPointF &position, const QString &text, bool snapped)
{
    const qreal scale = qMax(0.01, sceneScale(m_scene));
    const qreal radius = (snapped ? 6.0 : 4.5) / scale;
    m_band->setLine(QLineF(anchor, position));
    m_ghost->setRect(QRectF(position.x() - radius, position.y() - radius, 2 * radius, 2 * radius));
    m_label->setText(text);

    // Put the label right of the cursor, or left of it when it would run past the visible area.
    QPointF labelPos = position + QPointF(12 / scale, 12 / scale);
    const QList<QGraphicsView *> views = m_scene->views();
    if (!views.isEmpty())
    {
        const QGraphicsView *view = views.first();
        const QRectF visible = view->mapToScene(view->viewport()->rect()).boundingRect();
        const qreal width = m_label->boundingRect().width() / scale;
        if (labelPos.x() + width > visible.right())
        {
            labelPos.setX(qMax(visible.left(), position.x() - 12 / scale - width));
        }
    }
    m_label->setPos(labelPos);
}
