/***************************************************************************
 **  @file   curve_fit.cpp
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

#include "curve_fit.h"

#include <QLineF>
#include <QtMath>

#include <limits>

namespace
{
const int maxReparametrizationRounds = 100;
const qreal convergedLength = 1e-4; // pixels
const int deviationSamples = 400;

qreal dot(const QPointF &a, const QPointF &b)
{
    return a.x() * b.x() + a.y() * b.y();
}

QPointF unitVector(qreal angle)
{
    return QLineF::fromPolar(1.0, angle).p2();
}

struct Bezier
{
    QPointF p0, p1, p2, p3;

    QPointF at(qreal t) const
    {
        const qreal s = 1 - t;
        return s * s * s * p0 + 3 * s * s * t * p1 + 3 * s * t * t * p2 + t * t * t * p3;
    }

    QPointF firstDerivative(qreal t) const
    {
        const qreal s = 1 - t;
        return 3 * s * s * (p1 - p0) + 6 * s * t * (p2 - p1) + 3 * t * t * (p3 - p2);
    }

    QPointF secondDerivative(qreal t) const
    {
        return 6 * (1 - t) * (p2 - 2 * p1 + p0) + 6 * t * (p3 - 2 * p2 + p1);
    }
};

QVector<qreal> chordLengthParameters(const QVector<QPointF> &points)
{
    QVector<qreal> t(points.size(), 0);
    for (int i = 1; i < points.size(); ++i)
    {
        t[i] = t.at(i - 1) + QLineF(points.at(i - 1), points.at(i)).length();
    }
    const qreal total = t.last();
    for (int i = 1; i < t.size(); ++i)
    {
        t[i] = total > 0 ? t.at(i) / total : static_cast<qreal>(i) / (t.size() - 1);
    }
    return t;
}

/** Least squares for the two handle lengths with fixed parameters @p t. */
void solveLengths(const QVector<QPointF> &points, const QVector<qreal> &t, const QPointF &u1, const QPointF &u2,
                  qreal chord, qreal &length1, qreal &length2)
{
    const QPointF start = points.first();
    const QPointF end = points.last();
    qreal c11 = 0, c12 = 0, c22 = 0, x1 = 0, x2 = 0;
    for (int i = 0; i < points.size(); ++i)
    {
        const qreal s = 1 - t.at(i);
        const qreal b0 = s * s * s;
        const qreal b1 = 3 * s * s * t.at(i);
        const qreal b2 = 3 * s * t.at(i) * t.at(i);
        const qreal b3 = t.at(i) * t.at(i) * t.at(i);
        const QPointF a1 = b1 * u1;
        const QPointF a2 = b2 * u2;
        const QPointF rest = points.at(i) - (b0 + b1) * start - (b2 + b3) * end;
        c11 += dot(a1, a1);
        c12 += dot(a1, a2);
        c22 += dot(a2, a2);
        x1 += dot(a1, rest);
        x2 += dot(a2, rest);
    }
    const qreal det = c11 * c22 - c12 * c12;
    const qreal fallback = chord / 3;
    if (qAbs(det) <= 1e-12 * qMax(1.0, c11 * c22))
    {
        length1 = fallback;
        length2 = fallback;
        return;
    }
    length1 = (x1 * c22 - x2 * c12) / det;
    length2 = (c11 * x2 - c12 * x1) / det;
    if (length1 <= 0 || qIsNaN(length1))
    {
        length1 = fallback;
    }
    if (length2 <= 0 || qIsNaN(length2))
    {
        length2 = fallback;
    }
}

/** One Newton step per inner point towards the nearest parameter on @p curve. */
void reparametrize(const QVector<QPointF> &points, const Bezier &curve, QVector<qreal> &t)
{
    for (int i = 1; i < points.size() - 1; ++i)
    {
        const QPointF diff = curve.at(t.at(i)) - points.at(i);
        const QPointF d1 = curve.firstDerivative(t.at(i));
        const QPointF d2 = curve.secondDerivative(t.at(i));
        const qreal denominator = dot(d1, d1) + dot(diff, d2);
        if (qAbs(denominator) > 1e-12)
        {
            t[i] = qBound(0.0, t.at(i) - dot(diff, d1) / denominator, 1.0);
        }
    }
}

qreal distanceToSegment(const QPointF &p, const QPointF &a, const QPointF &b)
{
    const QPointF ab = b - a;
    const qreal lengthSquared = dot(ab, ab);
    const qreal t = lengthSquared > 0 ? qBound(0.0, dot(p - a, ab) / lengthSquared, 1.0) : 0.0;
    return QLineF(p, a + t * ab).length();
}

qreal maxDistance(const QVector<QPointF> &points, const Bezier &curve)
{
    QVector<QPointF> polyline;
    polyline.reserve(deviationSamples + 1);
    for (int i = 0; i <= deviationSamples; ++i)
    {
        polyline.append(curve.at(static_cast<qreal>(i) / deviationSamples));
    }
    qreal worst = 0;
    for (const QPointF &p : points)
    {
        qreal best = (std::numeric_limits<qreal>::max)();
        for (int i = 1; i < polyline.size(); ++i)
        {
            best = qMin(best, distanceToSegment(p, polyline.at(i - 1), polyline.at(i)));
        }
        worst = qMax(worst, best);
    }
    return worst;
}
}

//---------------------------------------------------------------------------------------------------------------------
CubicFit fitCubicWithTangents(const QVector<QPointF> &points, qreal angle1, qreal angle2)
{
    CubicFit fit;
    if (points.size() < 2)
    {
        return fit;
    }
    const QPointF start = points.first();
    const QPointF end = points.last();
    const qreal chord = QLineF(start, end).length();
    const QPointF u1 = unitVector(angle1);
    const QPointF u2 = unitVector(angle2);

    QVector<qreal> t = chordLengthParameters(points);
    solveLengths(points, t, u1, u2, chord, fit.length1, fit.length2);
    // Alternate parameters and lengths until the lengths settle. Convergence is linear: after three rounds the
    // handles of a sampled exact cubic are still about 6 px off.
    for (int round = 0; round < maxReparametrizationRounds; ++round)
    {
        const qreal previous1 = fit.length1;
        const qreal previous2 = fit.length2;
        reparametrize(points, {start, start + fit.length1 * u1, end + fit.length2 * u2, end}, t);
        solveLengths(points, t, u1, u2, chord, fit.length1, fit.length2);
        if (qAbs(fit.length1 - previous1) < convergedLength && qAbs(fit.length2 - previous2) < convergedLength)
        {
            break;
        }
    }
    fit.maxDeviation = maxDistance(points, {start, start + fit.length1 * u1, end + fit.length2 * u2, end});
    return fit;
}
