/**************************************************************************
 **  @file   smart_guides.h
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

#ifndef SMART_GUIDES_H
#define SMART_GUIDES_H

#include <QPointF>
#include <QVector>

/** Result of SmartGuides::align(): which axes found a point to line up with. */
struct GuideHit
{
    bool    hasX{false}; ///< x taken from a point above or below
    bool    hasY{false}; ///< y taken from a point left or right
    qreal   x{0};
    qreal   y{0};
    QPointF fromX;       ///< the point the vertical guide comes from
    QPointF fromY;       ///< the point the horizontal guide comes from

    /** @p target moved onto the guides that were found. */
    QPointF apply(QPointF target) const
    {
        return QPointF(hasX ? x : target.x(), hasY ? y : target.y());
    }
};

class SmartGuides
{
public:
    /** The nearest point with |dx| <= tolerance gives x, the nearest with |dy| <= tolerance gives y. */
    static GuideHit align(QPointF target, const QVector<QPointF> &others, qreal tolerance);
};

#endif // SMART_GUIDES_H
