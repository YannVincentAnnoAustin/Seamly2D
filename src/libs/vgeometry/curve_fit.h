/***************************************************************************
 **  @file   curve_fit.h
 **
 **  @brief  Fits one cubic curve with given end tangents to a sequence of points.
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

#ifndef CURVE_FIT_H
#define CURVE_FIT_H

#include <QPointF>
#include <QVector>
#include <QtGlobal>

/** Result of fitCubicWithTangents(). All values are in scene pixels. */
struct CubicFit
{
    qreal length1{0};      ///< handle length at the start point
    qreal length2{0};      ///< handle length at the end point
    qreal maxDeviation{0}; ///< largest distance from an input point to the fitted curve
};

/**
 * Fits one cubic curve from points.first() to points.last() whose handles leave the end points at @p angle1 and
 * @p angle2 (degrees, QLineF convention; angle2 points from the end point towards its handle). Least squares on the
 * two handle lengths with chord-length parameters, then reparametrization until the lengths settle. A handle length
 * that comes out negative or degenerate is set to a third of the chord.
 */
CubicFit fitCubicWithTangents(const QVector<QPointF> &points, qreal angle1, qreal angle2);

#endif // CURVE_FIT_H
