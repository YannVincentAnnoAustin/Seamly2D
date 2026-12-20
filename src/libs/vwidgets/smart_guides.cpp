/**************************************************************************
 **  @file   smart_guides.cpp
 **  @brief  Align a dragged point with other points (Illustrator-like smart guides).
 **
 **  This source code is part of the Seamly2D project, a pattern making
 **  program to create and model patterns of clothing.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 **************************************************************************/

#include "smart_guides.h"

#include <QLineF>
#include <QtMath>

//---------------------------------------------------------------------------------------------------------------------
GuideHit SmartGuides::align(QPointF target, const QVector<QPointF> &others, qreal tolerance)
{
    GuideHit hit;
    qreal bestDx = tolerance;
    qreal bestDy = tolerance;
    qreal bestXDistance = 0;
    qreal bestYDistance = 0;
    for (const QPointF &other : others)
    {
        const qreal dx = qAbs(other.x() - target.x());
        const qreal dy = qAbs(other.y() - target.y());
        const qreal distance = QLineF(other, target).length();
        if (dx <= bestDx && (!hit.hasX || dx < bestDx || distance < bestXDistance))
        {
            hit.hasX = true;
            hit.x = other.x();
            hit.fromX = other;
            bestDx = dx;
            bestXDistance = distance;
        }
        if (dy <= bestDy && (!hit.hasY || dy < bestDy || distance < bestYDistance))
        {
            hit.hasY = true;
            hit.y = other.y();
            hit.fromY = other;
            bestDy = dy;
            bestYDistance = distance;
        }
    }
    return hit;
}
