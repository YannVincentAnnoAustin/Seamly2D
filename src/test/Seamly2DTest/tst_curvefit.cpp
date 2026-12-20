/***************************************************************************
 **  @file   tst_curvefit.cpp
 **
 **  @brief  Tests for fitting one cubic curve to the points of a spline path.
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

#include "tst_curvefit.h"

#include "../vgeometry/curve_fit.h"

#include <QLineF>
#include <QtMath>
#include <QtTest>

namespace
{
QPointF cubicPoint(const QPointF &p1, const QPointF &c1, const QPointF &c2, const QPointF &p4, qreal t)
{
    const qreal s = 1 - t;
    return s * s * s * p1 + 3 * s * s * t * c1 + 3 * s * t * t * c2 + t * t * t * p4;
}

QVector<QPointF> sampleCubic(const QPointF &p1, const QPointF &c1, const QPointF &c2, const QPointF &p4, int count)
{
    QVector<QPointF> points;
    for (int i = 0; i <= count; ++i)
    {
        points.append(cubicPoint(p1, c1, c2, p4, static_cast<qreal>(i) / count));
    }
    return points;
}
}

TST_CurveFit::TST_CurveFit(QObject *parent)
    : QObject(parent)
{}

void TST_CurveFit::exactCubicIsFound() const
{
    const QPointF p1(0, 0), c1(100, 0), c2(200, 100), p4(300, 100);
    const QVector<QPointF> points = sampleCubic(p1, c1, c2, p4, 60);
    const CubicFit fit = fitCubicWithTangents(points, QLineF(p1, c1).angle(), QLineF(p4, c2).angle());
    QVERIFY2(qAbs(fit.length1 - 100) <= 0.5, qPrintable(QString::number(fit.length1)));
    QVERIFY2(qAbs(fit.length2 - 100) <= 0.5, qPrintable(QString::number(fit.length2)));
    QVERIFY2(fit.maxDeviation < 0.5, qPrintable(QString::number(fit.maxDeviation)));
}

void TST_CurveFit::straightLineFitsExactly() const
{
    QVector<QPointF> points;
    for (int i = 0; i <= 30; ++i)
    {
        points.append(QPointF(i * 10, 0));
    }
    const CubicFit fit = fitCubicWithTangents(points, 0, 180);
    QVERIFY2(fit.maxDeviation < 0.01, qPrintable(QString::number(fit.maxDeviation)));
    QVERIFY(fit.length1 > 0);
    QVERIFY(fit.length2 > 0);
}

void TST_CurveFit::sCurveDeviates() const
{
    // Two S-shaped segments: more turns than one cubic curve can follow.
    QVector<QPointF> points = sampleCubic(QPointF(0, 0), QPointF(50, -80), QPointF(100, 80), QPointF(150, 0), 30);
    const QVector<QPointF> second =
        sampleCubic(QPointF(150, 0), QPointF(200, -80), QPointF(250, 80), QPointF(300, 0), 30);
    points += second.mid(1);
    const CubicFit fit = fitCubicWithTangents(points, QLineF(points.at(0), points.at(1)).angle(),
                                              QLineF(points.last(), points.at(points.size() - 2)).angle());
    QVERIFY2(fit.maxDeviation > 5, qPrintable(QString::number(fit.maxDeviation)));
}
