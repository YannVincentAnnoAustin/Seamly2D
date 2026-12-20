#include "tst_hitshape.h"

#include <QPainterPath>
#include <QPen>
#include <QtTest>

#include "../vwidgets/global.h"

TST_HitShape::TST_HitShape(QObject *parent)
    : QObject(parent)
{}

namespace
{
QPainterPath horizontalLine()
{
    QPainterPath path;
    path.moveTo(0, 0);
    path.lineTo(100, 0);
    return path;
}
}

void TST_HitShape::lineHitWidth() const
{
    const QPainterPath shape = hitShapeFromPath(horizontalLine(), QPen(Qt::black, 1), 1);
    QVERIFY(shape.contains(QPointF(50, 3.5)));
    QVERIFY(!shape.contains(QPointF(50, 5)));
}

void TST_HitShape::lineHitWidthZoomed() const
{
    const QPainterPath shape = hitShapeFromPath(horizontalLine(), QPen(Qt::black, 1), 2);
    QVERIFY(shape.contains(QPointF(50, 1.9)));
    QVERIFY(!shape.contains(QPointF(50, 2.5)));
}

void TST_HitShape::thickPenKeepsItsWidth() const
{
    const QPainterPath shape = hitShapeFromPath(horizontalLine(), QPen(Qt::black, 20), 1);
    QVERIFY(shape.contains(QPointF(50, 9.5)));
}

void TST_HitShape::lineHitWidthZoomedOut() const
{
    // At 50 % zoom 8 screen pixels are 16 scene pixels.
    const QPainterPath shape = hitShapeFromPath(horizontalLine(), QPen(Qt::black, 1), 0.5);
    QVERIFY(shape.contains(QPointF(50, 7.5)));
    QVERIFY(!shape.contains(QPointF(50, 9)));
}
