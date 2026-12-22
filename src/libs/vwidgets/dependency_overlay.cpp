/**************************************************************************
 **  @file   dependency_overlay.cpp
 **  @brief  Highlights the parents and children of the selected objects on the draft scene.
 **
 **  This source code is part of the Seamly2D project, a pattern making
 **  program to create and model patterns of clothing.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 **************************************************************************/

#include "dependency_overlay.h"

#include <QBrush>
#include <QGraphicsEllipseItem>
#include <QGraphicsLineItem>
#include <QGraphicsPathItem>
#include <QGraphicsScene>
#include <QPen>

#include "vscenepoint.h"

namespace
{
const qreal overlayZ = 9000;
}

//---------------------------------------------------------------------------------------------------------------------
DependencyOverlay::~DependencyOverlay()
{
    clear();
}

//---------------------------------------------------------------------------------------------------------------------
void DependencyOverlay::show(QGraphicsScene *scene, const QList<QGraphicsItem *> &parents,
                             const QList<QGraphicsItem *> &children)
{
    clear();
    if (scene == nullptr)
    {
        return;
    }
    m_scene = scene;
    for (QGraphicsItem *item : parents)
    {
        addFor(scene, item, parentColor(), 0);
    }
    for (QGraphicsItem *item : children)
    {
        addFor(scene, item, childColor(), 0);
    }
}

//---------------------------------------------------------------------------------------------------------------------
void DependencyOverlay::clear()
{
    for (QGraphicsItem *item : qAsConst(m_items))
    {
        if (m_scene != nullptr && item->scene() == m_scene)
        {
            m_scene->removeItem(item);
        }
        delete item;
    }
    m_items.clear();
}

//---------------------------------------------------------------------------------------------------------------------
void DependencyOverlay::addFor(QGraphicsScene *scene, QGraphicsItem *item, const QColor &color, int depth)
{
    if (item == nullptr || item->scene() != scene || !item->isVisible() || depth > 1)
    {
        return;
    }
    QPen pen(color);
    pen.setCosmetic(true);
    pen.setWidthF(6);
    pen.setCapStyle(Qt::RoundCap);

    QGraphicsItem *mark = nullptr;
    if (dynamic_cast<VScenePoint *>(item) != nullptr)
    {
        auto *ring = new QGraphicsEllipseItem(-9, -9, 18, 18);
        QPen ringPen(color);
        ringPen.setCosmetic(true);
        ringPen.setWidthF(3);
        ring->setPen(ringPen);
        ring->setBrush(Qt::NoBrush);
        ring->setFlag(QGraphicsItem::ItemIgnoresTransformations, true);
        ring->setPos(item->scenePos());
        mark = ring;
    }
    else if (auto *line = dynamic_cast<QGraphicsLineItem *>(item))
    {
        auto *halo = new QGraphicsLineItem(QLineF(line->mapToScene(line->line().p1()),
                                                  line->mapToScene(line->line().p2())));
        halo->setPen(pen);
        mark = halo;
    }
    else if (auto *path = dynamic_cast<QGraphicsPathItem *>(item))
    {
        auto *halo = new QGraphicsPathItem(path->mapToScene(path->path()));
        halo->setPen(pen);
        halo->setBrush(Qt::NoBrush);
        mark = halo;
    }
    else
    {
        // An operation: its results are child items.
        const QList<QGraphicsItem *> childItems = item->childItems();
        for (QGraphicsItem *child : childItems)
        {
            addFor(scene, child, color, depth + 1);
        }
        return;
    }
    mark->setZValue(overlayZ);
    mark->setAcceptedMouseButtons(Qt::NoButton);
    mark->setAcceptHoverEvents(false); // but not disabled: a disabled item swallows the right click
    mark->setData(0, QStringLiteral("overlay")); // never exported
    scene->addItem(mark);
    m_items.append(mark);
}
