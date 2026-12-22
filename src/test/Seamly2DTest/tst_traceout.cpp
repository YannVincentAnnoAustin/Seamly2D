/******************************************************************************
 *   @file   tst_traceout.cpp
 **  @brief  Tests for TraceOut: an independent copy of the outline of a part beside a free draft block.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#include "tst_traceout.h"

#include "../vtools/tools/drawTools/free_block.h"
#include "../vtools/tools/drawTools/trace_out.h"

#include <QDomDocument>
#include <QHash>
#include <QLineF>
#include <QSet>
#include <QTextStream>
#include <QtMath>
#include <QtTest>

namespace
{
// A free back, y grows downwards: the rectangle 1-2-3-4 (20 x 40). Everything else crosses it and goes on beyond it
// on both sides: the yoke line 14 at y = 10, the curve 15 that arches up to y = 21, the curve 16 through three
// nodes at y = 30 to 32. The arc 17 stands on the hem. The yoke is the part above line 14.
const char *back = R"(<pattern><unit>cm</unit><draftBlock name="Back">
  <calculation>
    <point id="1" name="A" type="single" x="0" y="0" mx="0.1" my="0.2"/>
    <point id="2" name="B" type="single" x="20" y="0" mx="0.1" my="0.2"/>
    <point id="3" name="C" type="single" x="20" y="40" mx="0.1" my="0.2"/>
    <point id="4" name="D" type="single" x="0" y="40" mx="0.1" my="0.2"/>
    <point id="5" name="E" type="single" x="-3" y="10" mx="0.1" my="0.2"/>
    <point id="6" name="F" type="single" x="23" y="10" mx="0.1" my="0.2"/>
    <point id="7" name="G" type="single" x="-2" y="25" mx="0.1" my="0.2"/>
    <point id="8" name="H" type="single" x="22" y="25" mx="0.1" my="0.2"/>
    <point id="9" name="J" type="single" x="-2" y="32" mx="0.1" my="0.2"/>
    <point id="20" name="K" type="single" x="10" y="30" mx="0.1" my="0.2"/>
    <point id="21" name="L" type="single" x="22" y="32" mx="0.1" my="0.2"/>
    <point id="22" name="M" type="single" x="10" y="40" mx="0.1" my="0.2"/>
    <line id="10" firstPoint="1" secondPoint="2" lineType="solidLine" lineWeight="0.35" lineColor="black"/>
    <line id="11" firstPoint="2" secondPoint="3" lineType="solidLine" lineWeight="0.35" lineColor="black"/>
    <line id="12" firstPoint="3" secondPoint="4" lineType="solidLine" lineWeight="0.35" lineColor="black"/>
    <line id="13" firstPoint="4" secondPoint="1" lineType="solidLine" lineWeight="0.35" lineColor="black"/>
    <line id="14" firstPoint="5" secondPoint="6" lineType="dashDotLine" lineWeight="0.5" lineColor="blue"/>
    <spline id="15" type="simpleInteractive" point1="7" point4="8" angle1="45" angle2="135" length1="8" length2="8" color="green" penStyle="dashLine" lineWeight="0.7"/>
    <spline id="16" type="pathInteractive" color="black" penStyle="solidLine" lineWeight="0.35">
      <pathPoint pSpline="9" angle1="190" angle2="10" length1="0" length2="4"/>
      <pathPoint pSpline="20" angle1="180" angle2="0" length1="4" length2="4"/>
      <pathPoint pSpline="21" angle1="170" angle2="350" length1="4" length2="0"/>
    </spline>
    <arc id="17" type="simple" center="22" radius="5" angle1="350" angle2="190" color="black" penStyle="solidLine" lineWeight="0.35"/>
  </calculation>
  <modeling/>
  <pieces/>
  <groups><group id="60" name="mine" visible="true"><item object="14" tool="14"/></group></groups>
</draftBlock></pattern>)";

// The same rectangle, but point 2 hangs on point 1 by a formula: not independent.
const char *constructed = R"(<pattern><unit>cm</unit><draftBlock name="Back">
  <calculation>
    <point id="1" name="A" type="single" x="0" y="0" mx="0.1" my="0.2"/>
    <point id="2" name="B" type="endLine" basePoint="1" angle="0" length="20" lineType="solidLine" lineColor="black" mx="0.1" my="0.2"/>
    <point id="3" name="C" type="single" x="20" y="40" mx="0.1" my="0.2"/>
    <point id="4" name="D" type="single" x="0" y="40" mx="0.1" my="0.2"/>
    <line id="11" firstPoint="2" secondPoint="3" lineType="solidLine" lineColor="black"/>
    <line id="12" firstPoint="3" secondPoint="4" lineType="solidLine" lineColor="black"/>
    <line id="13" firstPoint="4" secondPoint="1" lineType="solidLine" lineColor="black"/>
  </calculation>
  <modeling/>
  <pieces/>
</draftBlock></pattern>)";

const qreal blockRight = 23; // the far end of the yoke line
const qreal gap = 5;         // cm

QVector<TraceEdge> yoke()
{
    return {{10, QPointF(10, 0)}, {11, QPointF(20, 5)}, {14, QPointF(10, 10)}, {13, QPointF(0, 5)}};
}

/** Between the yoke line and the curve 15. */
QVector<TraceEdge> middle()
{
    return {{14, QPointF(10, 10)}, {11, QPointF(20, 15)}, {15, QPointF(10, 21)}, {13, QPointF(0, 15)}};
}

/** Between the curve 15 and the curve 16. */
QVector<TraceEdge> band()
{
    return {{15, QPointF(10, 21)}, {11, QPointF(20, 27)}, {16, QPointF(10, 30)}, {13, QPointF(0, 27)}};
}

/** Under the arc. */
QVector<TraceEdge> cap()
{
    return {{17, QPointF(10, 35)}, {12, QPointF(10, 40)}};
}

struct Curve
{
    QPointF p1, p2, p3, p4;

    QPointF at(qreal t) const
    {
        const qreal u = 1 - t;
        return u * u * u * p1 + 3 * u * u * t * p2 + 3 * u * t * t * p3 + t * t * t * p4;
    }
};

QPointF polar(const QPointF &from, qreal length, qreal angle)
{
    return from + QLineF::fromPolar(length, angle).p2();
}

struct Fixture
{
    QDomDocument doc;
    QDomElement  block;
    QDomElement  calc;
    quint32      id{100};
    int          names{0};

    explicit Fixture(const char *xml = back)
    {
        doc.setContent(QString::fromUtf8(xml));
        block = doc.documentElement().firstChildElement(QStringLiteral("draftBlock"));
        calc = block.firstChildElement(QStringLiteral("calculation"));
    }

    bool trace(const QVector<TraceEdge> &edges, TraceResult *result = nullptr, QString *error = nullptr,
               const QVector<QRectF> &occupied = {})
    {
        TraceRequest request;
        request.edges = edges;
        request.occupied = occupied;
        QString problem;
        const bool ok = TraceOut::apply(block, request, [this]() { return ++id; },
                                        [this]() { return QStringLiteral("T%1").arg(++names); }, result, &problem);
        calc = block.firstChildElement(QStringLiteral("calculation"));
        if (error != nullptr)
        {
            *error = problem;
        }
        else if (!ok)
        {
            qWarning("trace: %s", qUtf8Printable(problem));
        }
        return ok;
    }

    QString xml() const
    {
        QString text;
        QTextStream stream(&text);
        doc.save(stream, 2);
        return text;
    }

    QDomElement element(quint32 objectId) const
    {
        const QString text = QString::number(objectId);
        for (QDomElement e = calc.firstChildElement(); !e.isNull(); e = e.nextSiblingElement())
        {
            if (e.attribute(QStringLiteral("id")) == text)
            {
                return e;
            }
        }
        return QDomElement();
    }

    QString text(quint32 objectId) const
    {
        QString out;
        QTextStream stream(&out);
        element(objectId).save(stream, 0);
        return out;
    }

    QPointF pos(quint32 pointId) const
    {
        const QDomElement e = element(pointId);
        return QPointF(e.attribute(QStringLiteral("x")).toDouble(), e.attribute(QStringLiteral("y")).toDouble());
    }

    QVector<quint32> ids() const
    {
        QVector<quint32> list;
        for (QDomElement e = calc.firstChildElement(); !e.isNull(); e = e.nextSiblingElement())
        {
            list.append(e.attribute(QStringLiteral("id")).toUInt());
        }
        return list;
    }

    /** The Bezier curves a spline of the block is made of. */
    QVector<Curve> curves(quint32 splineId) const
    {
        struct Node
        {
            QPointF pos;
            qreal a1, a2, l1, l2;
        };
        QVector<Node> nodes;
        const QDomElement e = element(splineId);
        const auto number = [](const QDomElement &from, const char *name)
        { return from.attribute(QLatin1String(name)).toDouble(); };
        if (e.hasAttribute(QStringLiteral("point1")))
        {
            nodes.append({pos(e.attribute(QStringLiteral("point1")).toUInt()), 0, number(e, "angle1"), 0,
                          number(e, "length1")});
            nodes.append({pos(e.attribute(QStringLiteral("point4")).toUInt()), number(e, "angle2"), 0,
                          number(e, "length2"), 0});
        }
        else
        {
            for (QDomElement c = e.firstChildElement(QStringLiteral("pathPoint")); !c.isNull();
                 c = c.nextSiblingElement(QStringLiteral("pathPoint")))
            {
                nodes.append({pos(c.attribute(QStringLiteral("pSpline")).toUInt()), number(c, "angle1"),
                              number(c, "angle2"), number(c, "length1"), number(c, "length2")});
            }
        }
        QVector<Curve> list;
        for (int i = 0; i + 1 < nodes.size(); ++i)
        {
            const Node &a = nodes.at(i);
            const Node &b = nodes.at(i + 1);
            list.append({a.pos, polar(a.pos, a.l2, a.a2), polar(b.pos, b.l1, b.a1), b.pos});
        }
        return list;
    }

    QPolygonF sampled(quint32 splineId, int perCurve) const
    {
        QPolygonF points;
        for (const Curve &curve : curves(splineId))
        {
            for (int k = 0; k <= perCurve; ++k)
            {
                points << curve.at(static_cast<qreal>(k) / perCurve);
            }
        }
        return points;
    }
};

qreal distanceTo(const QPolygonF &line, const QPointF &p)
{
    qreal best = -1;
    for (int k = 1; k < line.size(); ++k)
    {
        const QPointF ab = line.at(k) - line.at(k - 1);
        const qreal length2 = QPointF::dotProduct(ab, ab);
        const qreal f = length2 > 0 ? qBound(0.0, QPointF::dotProduct(p - line.at(k - 1), ab) / length2, 1.0) : 0;
        const qreal d = QLineF(p, line.at(k - 1) + ab * f).length();
        if (best < 0 || d < best)
        {
            best = d;
        }
    }
    return best;
}

bool isNear(const QPointF &a, const QPointF &b, qreal tolerance = 1e-4)
{
    return QLineF(a, b).length() <= tolerance;
}

/** @p polygon as the flood fill sees its border: a point every @p step, @p inset inside the polygon. */
QPolygonF asContour(const QPolygonF &polygon, qreal step, qreal inset)
{
    QPointF centre;
    for (const QPointF &p : polygon)
    {
        centre += p;
    }
    centre /= polygon.size();
    QPolygonF contour;
    for (int i = 0; i < polygon.size(); ++i)
    {
        const QLineF side(polygon.at(i), polygon.at((i + 1) % polygon.size()));
        const int steps = qMax(1, qCeil(side.length() / step));
        for (int k = 0; k < steps; ++k)
        {
            const QPointF p = side.pointAt(static_cast<qreal>(k) / steps);
            QLineF inwards(p, centre);
            inwards.setLength(qMin(inset, inwards.length()));
            contour << inwards.p2();
        }
    }
    return contour;
}

QVector<quint32> objectsOf(const QVector<TraceEdge> &edges)
{
    QVector<quint32> ids;
    for (const TraceEdge &edge : edges)
    {
        ids.append(edge.object);
    }
    return ids;
}

/** True if @p found is @p wanted, started anywhere and either way round. */
bool sameRing(QVector<quint32> found, const QVector<quint32> &wanted)
{
    if (found.size() != wanted.size())
    {
        return false;
    }
    for (int turn = 0; turn < 2; ++turn)
    {
        for (int shift = 0; shift < found.size(); ++shift)
        {
            if (found == wanted)
            {
                return true;
            }
            found.append(found.takeFirst());
        }
        std::reverse(found.begin(), found.end());
    }
    return false;
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
TST_TraceOut::TST_TraceOut(QObject *parent)
    : QObject(parent)
{}

//---------------------------------------------------------------------------------------------------------------------
void TST_TraceOut::copiesOutline() const
{
    Fixture f;
    TraceResult result;
    QVERIFY(f.trace(yoke(), &result));

    // Four corners, four lines between them, nothing else.
    QCOMPARE(result.corners.size(), 4);
    QCOMPARE(result.points.size(), 4);
    QCOMPARE(result.objects.size(), 4);
    const QPointF offset = result.offset;
    const QVector<QPointF> wanted{QPointF(20, 0), QPointF(20, 10), QPointF(0, 10), QPointF(0, 0)};
    for (int i = 0; i < 4; ++i)
    {
        const QDomElement point = f.element(result.corners.at(i));
        QCOMPARE(point.tagName(), QStringLiteral("point"));
        QCOMPARE(point.attribute(QStringLiteral("type")), QStringLiteral("single"));
        QVERIFY2(isNear(f.pos(result.corners.at(i)), wanted.at(i) + offset),
                 qPrintable(QStringLiteral("corner %1").arg(i)));
    }
    // Every line joins the corner before it to the corner behind it: the outline is closed.
    for (int i = 0; i < 4; ++i)
    {
        const QDomElement line = f.element(result.objects.at(i));
        QCOMPARE(line.tagName(), QStringLiteral("line"));
        QCOMPARE(line.attribute(QStringLiteral("firstPoint")).toUInt(), result.corners.at((i + 3) % 4));
        QCOMPARE(line.attribute(QStringLiteral("secondPoint")).toUInt(), result.corners.at(i));
    }
    // The copy looks like the original: the yoke line stays dash-dotted, blue and 0.5 wide.
    const QDomElement yokeLine = f.element(result.objects.at(2));
    QCOMPARE(yokeLine.attribute(QStringLiteral("lineType")), QStringLiteral("dashDotLine"));
    QCOMPARE(yokeLine.attribute(QStringLiteral("lineColor")), QStringLiteral("blue"));
    QCOMPARE(yokeLine.attribute(QStringLiteral("lineWeight")), QStringLiteral("0.5"));
    // The copy has the size of the part: 20 x 10.
    QVERIFY(qAbs(QLineF(f.pos(result.corners.at(0)), f.pos(result.corners.at(1))).length() - 10) < 1e-4);
    QVERIFY(qAbs(QLineF(f.pos(result.corners.at(1)), f.pos(result.corners.at(2))).length() - 20) < 1e-4);
    QVERIFY(FreeBlock::isFree(f.calc));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_TraceOut::originalUntouched() const
{
    Fixture f;
    const QVector<quint32> idsBefore = f.ids();
    QHash<quint32, QString> before;
    for (quint32 id : idsBefore)
    {
        before.insert(id, f.text(id));
    }
    QString groupBefore;
    {
        QTextStream stream(&groupBefore);
        f.block.firstChildElement(QStringLiteral("groups")).firstChildElement(QStringLiteral("group")).save(stream, 0);
    }

    QVERIFY(f.trace(yoke()));
    QVERIFY(f.trace(middle()));
    QVERIFY(f.trace(band()));
    QVERIFY(f.trace(cap()));

    // Same objects in the same order at the start of the block, each with the very same XML.
    const QVector<quint32> idsAfter = f.ids();
    QVERIFY(idsAfter.size() > idsBefore.size());
    QCOMPARE(idsAfter.mid(0, idsBefore.size()), idsBefore);
    for (quint32 id : idsBefore)
    {
        QCOMPARE(f.text(id), before.value(id));
    }
    QString groupAfter;
    {
        QTextStream stream(&groupAfter);
        f.block.firstChildElement(QStringLiteral("groups")).firstChildElement(QStringLiteral("group")).save(stream, 0);
    }
    QCOMPARE(groupAfter, groupBefore);
    // No new object uses an old point: moving the copy never moves the original.
    const QSet<quint32> old(idsBefore.cbegin(), idsBefore.cend());
    for (quint32 id : idsAfter.mid(idsBefore.size()))
    {
        const QDomElement e = f.element(id);
        for (const char *name : {"firstPoint", "secondPoint", "point1", "point4", "center"})
        {
            if (e.hasAttribute(QLatin1String(name)))
            {
                QVERIFY2(!old.contains(e.attribute(QLatin1String(name)).toUInt()), name);
            }
        }
        for (QDomElement c = e.firstChildElement(QStringLiteral("pathPoint")); !c.isNull();
             c = c.nextSiblingElement(QStringLiteral("pathPoint")))
        {
            QVERIFY(!old.contains(c.attribute(QStringLiteral("pSpline")).toUInt()));
        }
    }
}

//---------------------------------------------------------------------------------------------------------------------
void TST_TraceOut::curvesAreTrimmed() const
{
    Fixture f;
    TraceResult result;
    QVERIFY(f.trace(middle(), &result));
    QCOMPARE(result.objects.size(), 4);

    const quint32 copyId = result.objects.at(2);
    const QDomElement copy = f.element(copyId);
    QCOMPARE(copy.tagName(), QStringLiteral("spline"));
    QCOMPARE(copy.attribute(QStringLiteral("type")), QStringLiteral("simpleInteractive"));
    QCOMPARE(copy.attribute(QStringLiteral("color")), QStringLiteral("green"));
    QCOMPARE(copy.attribute(QStringLiteral("penStyle")), QStringLiteral("dashLine"));

    // The copy ends where the curve crosses the two sides of the rectangle, not at the ends of the curve.
    const QPointF first = f.pos(copy.attribute(QStringLiteral("point1")).toUInt()) - result.offset;
    const QPointF last = f.pos(copy.attribute(QStringLiteral("point4")).toUInt()) - result.offset;
    QVERIFY2(qAbs(first.x()) < 1e-4, qPrintable(QString::number(first.x())));
    QVERIFY2(qAbs(last.x() - 20) < 1e-4, qPrintable(QString::number(last.x())));
    QVERIFY(first.y() > 21 && first.y() < 25);
    QVERIFY(last.y() > 21 && last.y() < 25);

    // It is a stretch of the original curve: every place of it lies on the original, and it is shorter.
    const QPolygonF original = f.sampled(15, 4000);
    const QPolygonF traced = f.sampled(copyId, 200);
    qreal length = 0;
    for (int k = 0; k < traced.size(); ++k)
    {
        const qreal away = distanceTo(original, traced.at(k) - result.offset);
        QVERIFY2(away < 1e-4, qPrintable(QStringLiteral("sample %1 is %2 away").arg(k).arg(away)));
        length += k > 0 ? QLineF(traced.at(k - 1), traced.at(k)).length() : 0;
    }
    qreal whole = 0;
    for (int k = 1; k < original.size(); ++k)
    {
        whole += QLineF(original.at(k - 1), original.at(k)).length();
    }
    QVERIFY2(length < whole - 4 && length > 20, qPrintable(QStringLiteral("%1 of %2").arg(length).arg(whole)));

    // The lines are cut as well: the two sides only reach from the yoke line to the curve.
    const QDomElement side = f.element(result.objects.at(1));
    const QPointF from = f.pos(side.attribute(QStringLiteral("firstPoint")).toUInt()) - result.offset;
    const QPointF to = f.pos(side.attribute(QStringLiteral("secondPoint")).toUInt()) - result.offset;
    QVERIFY(isNear(from, QPointF(20, 10)));
    QVERIFY(isNear(to, last));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_TraceOut::shiftedClear() const
{
    Fixture f;
    TraceResult result;
    QVERIFY(f.trace(middle(), &result));
    QVERIFY(qAbs(TraceOut::gap(f.calc) - gap) < 1e-9);

    // Straight to the right, a gap away from the far end of the block.
    QVERIFY(qAbs(result.offset.y()) < 1e-9);
    qreal left = 1e9;
    for (quint32 id : result.points)
    {
        left = qMin(left, f.pos(id).x());
    }
    QVERIFY2(qAbs(left - (blockRight + gap)) < 1e-4, qPrintable(QString::number(left)));
    // The curve of the copy, too, is clear of the block.
    for (const QPointF &p : f.sampled(result.objects.at(2), 100))
    {
        QVERIFY(p.x() >= blockRight + gap - 1e-4);
    }

    // The next copy stays clear of the first one.
    TraceResult second;
    QVERIFY(f.trace(yoke(), &second));
    qreal firstRight = -1e9;
    for (quint32 id : result.points)
    {
        firstRight = qMax(firstRight, f.pos(id).x());
    }
    for (quint32 id : second.points)
    {
        QVERIFY2(f.pos(id).x() >= firstRight + gap - 1e-4, qPrintable(QString::number(f.pos(id).x())));
    }
}

//---------------------------------------------------------------------------------------------------------------------
void TST_TraceOut::notFreeIsRefused() const
{
    Fixture f(constructed);
    QVERIFY(!FreeBlock::isFree(f.calc));
    const QString before = f.xml();
    QString error;
    QVERIFY(!f.trace({{11, QPointF(20, 20)}, {12, QPointF(10, 40)}, {13, QPointF(0, 20)}}, nullptr, &error));
    QVERIFY2(error.contains(QStringLiteral("not independent")), qPrintable(error));
    QVERIFY2(error.contains(QStringLiteral("Make everything independent")), qPrintable(error));
    QCOMPARE(f.xml(), before);

    QPolygonF polygon;
    error.clear();
    QVERIFY(!TraceOut::outline(f.calc, {{11, QPointF(20, 20)}, {12, QPointF(10, 40)}, {13, QPointF(0, 20)}}, &polygon,
                               &error));
    QVERIFY(error.contains(QStringLiteral("not independent")));
    QCOMPARE(f.xml(), before);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_TraceOut::tracingTwiceKeepsNamesAndIdsUnique() const
{
    Fixture f;
    TraceResult first;
    TraceResult second;
    QVERIFY(f.trace(yoke(), &first));
    QVERIFY(f.trace(yoke(), &second));

    QSet<quint32> ids;
    QSet<QString> names;
    int points = 0;
    QVector<QDomElement> stack{f.block};
    while (!stack.isEmpty())
    {
        const QDomElement e = stack.takeLast();
        for (QDomElement child = e.firstChildElement(); !child.isNull(); child = child.nextSiblingElement())
        {
            stack.append(child);
        }
        if (e.hasAttribute(QStringLiteral("id")))
        {
            const quint32 id = e.attribute(QStringLiteral("id")).toUInt();
            QVERIFY2(id != 0 && !ids.contains(id), qPrintable(QStringLiteral("id %1 twice").arg(id)));
            ids.insert(id);
        }
        if (e.tagName() == QLatin1String("point"))
        {
            const QString name = e.attribute(QStringLiteral("name"));
            QVERIFY2(!name.isEmpty() && !names.contains(name), qPrintable(QStringLiteral("name %1 twice").arg(name)));
            names.insert(name);
            ++points;
        }
    }
    QCOMPARE(points, 12 + 4 + 4);
    QVERIFY(first.group != second.group);
    QVERIFY(first.groupName != second.groupName);
    // The second copy lies beside the first one, not on it.
    QVERIFY(second.offset.x() > first.offset.x() + 20);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_TraceOut::curveAndLinesThatCrossBeyond() const
{
    // The part between the yoke line (which goes on beyond the rectangle on both sides), the two sides of the
    // rectangle (which go on up and down) and the curve (which starts and ends outside the rectangle).
    Fixture f;
    QPolygonF outline;
    QString error;
    QVERIFY2(TraceOut::outline(f.calc, middle(), &outline, &error), qPrintable(error));
    const QRectF box = outline.boundingRect();
    QVERIFY(qAbs(box.left()) < 1e-4 && qAbs(box.right() - 20) < 1e-4 && qAbs(box.top() - 10) < 1e-4);
    QVERIFY(box.bottom() > 21 && box.bottom() < 25);

    TraceResult result;
    QVERIFY(f.trace(middle(), &result));
    QCOMPARE(result.corners.size(), 4);
    QCOMPARE(result.points.size(), 4); // nothing beyond the corners is copied
    // The corners of the copy are the four crossings.
    const QPolygonF curve = f.sampled(15, 4000);
    int onCurve = 0;
    for (quint32 id : result.corners)
    {
        const QPointF p = f.pos(id) - result.offset;
        QVERIFY2(qAbs(p.x()) < 1e-4 || qAbs(p.x() - 20) < 1e-4, qPrintable(QString::number(p.x())));
        if (qAbs(p.y() - 10) > 1e-4)
        {
            QVERIFY(distanceTo(curve, p) < 1e-4);
            ++onCurve;
        }
    }
    QCOMPARE(onCurve, 2);
    // Every new object hangs on corners only, and every corner is used by exactly two objects.
    QHash<quint32, int> uses;
    for (quint32 id : result.objects)
    {
        const QDomElement e = f.element(id);
        for (const char *name : {"firstPoint", "secondPoint", "point1", "point4"})
        {
            if (e.hasAttribute(QLatin1String(name)))
            {
                ++uses[e.attribute(QLatin1String(name)).toUInt()];
            }
        }
    }
    QCOMPARE(uses.size(), 4);
    for (quint32 id : result.corners)
    {
        QCOMPARE(uses.value(id), 2);
    }
}

//---------------------------------------------------------------------------------------------------------------------
void TST_TraceOut::pathKeepsItsInnerNodes() const
{
    Fixture f;
    TraceResult result;
    QVERIFY(f.trace(band(), &result));
    // Four corners and the node of curve 16 that lies inside the part.
    QCOMPARE(result.corners.size(), 4);
    QCOMPARE(result.points.size(), 5);

    const quint32 copyId = result.objects.at(2);
    const QDomElement copy = f.element(copyId);
    QCOMPARE(copy.attribute(QStringLiteral("type")), QStringLiteral("pathInteractive"));
    QVERIFY(!copy.hasAttribute(QStringLiteral("point1")));
    QCOMPARE(copy.elementsByTagName(QStringLiteral("pathPoint")).size(), 3);
    const quint32 inner = copy.firstChildElement(QStringLiteral("pathPoint")).nextSiblingElement()
                              .attribute(QStringLiteral("pSpline")).toUInt();
    QVERIFY(isNear(f.pos(inner) - result.offset, QPointF(10, 30)));
    QVERIFY(!result.corners.contains(inner));

    const QPolygonF original = f.sampled(16, 4000);
    const QPolygonF traced = f.sampled(copyId, 200);
    for (const QPointF &p : traced)
    {
        QVERIFY(distanceTo(original, p - result.offset) < 1e-4);
    }
    QVERIFY(qAbs(traced.first().x() - result.offset.x()) < 1e-4 || qAbs(traced.first().x() - result.offset.x() - 20) < 1e-4);

    // The simple curve above it became a simple curve again.
    QCOMPARE(f.element(result.objects.at(0)).attribute(QStringLiteral("type")), QStringLiteral("simpleInteractive"));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_TraceOut::arcIsTrimmedAndGetsItsOwnCentre() const
{
    Fixture f;
    TraceResult result;
    QVERIFY(f.trace(cap(), &result));
    QCOMPARE(result.corners.size(), 2);
    QCOMPARE(result.points.size(), 3); // and the centre
    const QDomElement arc = f.element(result.objects.at(0));
    QCOMPARE(arc.tagName(), QStringLiteral("arc"));
    const quint32 centre = arc.attribute(QStringLiteral("center")).toUInt();
    QVERIFY(centre != 22);
    QVERIFY(isNear(f.pos(centre) - result.offset, QPointF(10, 40)));
    QCOMPARE(arc.attribute(QStringLiteral("radius")), QStringLiteral("5"));
    // The arc ran from 350 to 190 degrees; the hem cuts it at 0 and 180.
    QVERIFY2(qAbs(arc.attribute(QStringLiteral("angle1")).toDouble()) < 1e-3
                 || qAbs(arc.attribute(QStringLiteral("angle1")).toDouble() - 360) < 1e-3,
             qPrintable(arc.attribute(QStringLiteral("angle1"))));
    QVERIFY2(qAbs(arc.attribute(QStringLiteral("angle2")).toDouble() - 180) < 1e-3,
             qPrintable(arc.attribute(QStringLiteral("angle2"))));
    const QDomElement line = f.element(result.objects.at(1));
    QCOMPARE(line.tagName(), QStringLiteral("line"));
    const qreal x1 = f.pos(line.attribute(QStringLiteral("firstPoint")).toUInt()).x() - result.offset.x();
    const qreal x2 = f.pos(line.attribute(QStringLiteral("secondPoint")).toUInt()).x() - result.offset.x();
    QVERIFY(qAbs(qMin(x1, x2) - 5) < 1e-4 && qAbs(qMax(x1, x2) - 15) < 1e-4);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_TraceOut::eitherWayRoundGivesTheSamePart() const
{
    QVector<TraceEdge> backwards = middle();
    std::reverse(backwards.begin(), backwards.end());
    Fixture a;
    Fixture b;
    TraceResult ra;
    TraceResult rb;
    QVERIFY(a.trace(middle(), &ra));
    QVERIFY(b.trace(backwards, &rb));
    QCOMPARE(ra.offset, rb.offset);
    QVector<QPointF> ca;
    for (quint32 id : ra.corners)
    {
        ca.append(a.pos(id));
    }
    for (quint32 id : rb.corners)
    {
        const QPointF p = b.pos(id);
        QVERIFY(std::any_of(ca.cbegin(), ca.cend(), [&p](const QPointF &q) { return isNear(p, q); }));
    }
    // The curve keeps the direction of the original either way.
    const QPolygonF curveA = a.sampled(ra.objects.at(2), 50);
    const QPolygonF curveB = b.sampled(rb.objects.at(1), 50);
    QVERIFY(isNear(curveA.first(), curveB.first()));
    QVERIFY(isNear(curveA.last(), curveB.last()));
    QVERIFY(curveA.first().x() < curveA.last().x());
}

//---------------------------------------------------------------------------------------------------------------------
void TST_TraceOut::errorsChangeNothing() const
{
    Fixture f;
    const QString before = f.xml();
    QString error;
    // Top and hem do not meet.
    QVERIFY(!f.trace({{10, QPointF(10, 0)}, {12, QPointF(10, 40)}, {13, QPointF(0, 20)}}, nullptr, &error));
    QVERIFY(!error.isEmpty());
    QCOMPARE(f.xml(), before);
    // One edge is no part.
    error.clear();
    QVERIFY(!f.trace({{10, QPointF(10, 0)}}, nullptr, &error));
    QVERIFY(!error.isEmpty());
    // A point is not an edge.
    error.clear();
    QVERIFY(!f.trace({{1, QPointF(0, 0)}, {10, QPointF(10, 0)}, {13, QPointF(0, 20)}}, nullptr, &error));
    QVERIFY(!error.isEmpty());
    // No such object.
    error.clear();
    QVERIFY(!f.trace({{999, QPointF(0, 0)}, {10, QPointF(10, 0)}, {13, QPointF(0, 20)}}, nullptr, &error));
    QVERIFY(!error.isEmpty());
    // Two lines meet once only.
    error.clear();
    QVERIFY(!f.trace({{10, QPointF(10, 0)}, {11, QPointF(20, 20)}}, nullptr, &error));
    QVERIFY(!error.isEmpty());
    QCOMPARE(f.xml(), before);
    QCOMPARE(f.id, quint32(100)); // not one id was taken
}

//---------------------------------------------------------------------------------------------------------------------
void TST_TraceOut::staysClearOfOtherBlocks() const
{
    Fixture f;
    TraceResult result;
    // Another draft block lies where the copy would go.
    const QRectF other(26, -5, 30, 30);
    QVERIFY(f.trace(yoke(), &result, nullptr, {other}));
    for (quint32 id : result.points)
    {
        QVERIFY2(f.pos(id).x() >= other.right() + gap - 1e-4, qPrintable(QString::number(f.pos(id).x())));
    }
    QVERIFY(qAbs(result.offset.y()) < 1e-9);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_TraceOut::copyIsInAGroupOfItsOwn() const
{
    Fixture f;
    TraceResult result;
    QVERIFY(f.trace(band(), &result));
    QCOMPARE(result.groupName, QStringLiteral("Trace 1"));
    const QDomElement groups = f.block.firstChildElement(QStringLiteral("groups"));
    QCOMPARE(groups.elementsByTagName(QStringLiteral("group")).size(), 2);
    const QDomElement group = groups.lastChildElement(QStringLiteral("group"));
    QCOMPARE(group.attribute(QStringLiteral("id")).toUInt(), result.group);
    QCOMPARE(group.attribute(QStringLiteral("name")), QStringLiteral("Trace 1"));
    QCOMPARE(group.attribute(QStringLiteral("visible")), QStringLiteral("true"));
    QSet<quint32> items;
    for (QDomElement item = group.firstChildElement(QStringLiteral("item")); !item.isNull();
         item = item.nextSiblingElement(QStringLiteral("item")))
    {
        QCOMPARE(item.attribute(QStringLiteral("object")), item.attribute(QStringLiteral("tool")));
        items.insert(item.attribute(QStringLiteral("object")).toUInt());
    }
    const QVector<quint32> all = result.points + result.objects;
    QCOMPARE(items, QSet<quint32>(all.cbegin(), all.cend()));

    TraceResult second;
    QVERIFY(f.trace(yoke(), &second));
    QCOMPARE(second.groupName, QStringLiteral("Trace 2"));

    // A block without groups gets the element.
    Fixture bare;
    bare.block.removeChild(bare.block.firstChildElement(QStringLiteral("groups")));
    QVERIFY(bare.trace(yoke(), &result));
    QCOMPARE(bare.block.firstChildElement(QStringLiteral("groups")).elementsByTagName(QStringLiteral("group")).size(),
             1);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_TraceOut::copyHasNoFormulasAndUsesOnlyFreeKinds() const
{
    Fixture f;
    const int before = static_cast<int>(f.ids().size());
    QVERIFY(f.trace(yoke()));
    QVERIFY(f.trace(middle()));
    QVERIFY(f.trace(band()));
    QVERIFY(f.trace(cap()));
    QVERIFY(FreeBlock::isFree(f.calc));

    QSet<quint32> defined;
    const QVector<quint32> ids = f.ids();
    for (int i = 0; i < ids.size(); ++i)
    {
        const QDomElement e = f.element(ids.at(i));
        if (i >= before)
        {
            const QString tag = e.tagName();
            const QString type = e.attribute(QStringLiteral("type"));
            QVERIFY2((tag == QLatin1String("point") && type == QLatin1String("single"))
                         || tag == QLatin1String("line")
                         || (tag == QLatin1String("spline")
                             && (type == QLatin1String("simpleInteractive") || type == QLatin1String("pathInteractive")))
                         || (tag == QLatin1String("arc") && type == QLatin1String("simple")),
                     qPrintable(tag + QLatin1Char(' ') + type));
            // What an object hangs on stands before it in the file.
            for (const char *name : {"firstPoint", "secondPoint", "point1", "point4", "center"})
            {
                if (e.hasAttribute(QLatin1String(name)))
                {
                    QVERIFY2(defined.contains(e.attribute(QLatin1String(name)).toUInt()), name);
                }
            }
            for (QDomElement c = e.firstChildElement(QStringLiteral("pathPoint")); !c.isNull();
                 c = c.nextSiblingElement(QStringLiteral("pathPoint")))
            {
                QVERIFY(defined.contains(c.attribute(QStringLiteral("pSpline")).toUInt()));
            }
            // Numbers only.
            for (const char *name : {"x", "y", "angle1", "angle2", "length1", "length2", "radius"})
            {
                if (e.hasAttribute(QLatin1String(name)))
                {
                    bool ok = false;
                    e.attribute(QLatin1String(name)).toDouble(&ok);
                    QVERIFY2(ok, name);
                }
            }
        }
        defined.insert(ids.at(i));
    }
}

//---------------------------------------------------------------------------------------------------------------------
void TST_TraceOut::edgesAreFoundAlongAContour() const
{
    Fixture f;
    // What the flood fill gives for a click in the yoke: its border, a little inside the lines.
    const QPolygonF yokeArea{QPointF(0, 0), QPointF(20, 0), QPointF(20, 10), QPointF(0, 10)};
    QVector<TraceEdge> edges = TraceOut::edgesAlongContour(f.calc, asContour(yokeArea, 0.02, 0.05), {}, 0.12);
    QVERIFY2(sameRing(objectsOf(edges), {10, 11, 14, 13}), qPrintable(QString::number(edges.size())));
    TraceResult result;
    QVERIFY(f.trace(edges, &result));
    QCOMPARE(result.points.size(), 4);

    // The part with the curve: its border from the outline itself.
    QPolygonF area;
    QVERIFY(TraceOut::outline(f.calc, band(), &area, nullptr));
    edges = TraceOut::edgesAlongContour(f.calc, asContour(area, 0.02, 0.05), {}, 0.12);
    QVERIFY2(sameRing(objectsOf(edges), {15, 11, 16, 13}), qPrintable(QString::number(edges.size())));
    QVERIFY(f.trace(edges, &result));
    QCOMPARE(result.points.size(), 5);

    // Under the arc: two edges.
    QVERIFY(TraceOut::outline(f.calc, cap(), &area, nullptr));
    edges = TraceOut::edgesAlongContour(f.calc, asContour(area, 0.02, 0.05), {}, 0.12);
    QVERIFY2(sameRing(objectsOf(edges), {17, 12}), qPrintable(QString::number(edges.size())));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_TraceOut::contourIgnoresLinesThatOnlyCross() const
{
    // The whole rectangle as the border (the flood fill was told that only the 0.35 lines are borders, or the
    // other lines are hidden): the lines and curves that cross it are no edges of it.
    Fixture f;
    const QPolygonF whole{QPointF(0, 0), QPointF(20, 0), QPointF(20, 40), QPointF(0, 40)};
    const QVector<TraceEdge> edges = TraceOut::edgesAlongContour(f.calc, asContour(whole, 0.02, 0.05),
                                                                 {10, 11, 12, 13, 14, 15}, 0.12);
    QVERIFY2(sameRing(objectsOf(edges), {10, 11, 12, 13}), qPrintable(QString::number(edges.size())));

    // Objects that are not allowed are not looked at.
    const QPolygonF yokeArea{QPointF(0, 0), QPointF(20, 0), QPointF(20, 10), QPointF(0, 10)};
    QVERIFY(TraceOut::edgesAlongContour(f.calc, asContour(yokeArea, 0.02, 0.05), {10, 11, 13}, 0.12).size() != 4
            || !sameRing(objectsOf(TraceOut::edgesAlongContour(f.calc, asContour(yokeArea, 0.02, 0.05), {10, 11, 13},
                                                               0.12)), {10, 11, 14, 13}));
    // No contour, no edges.
    QVERIFY(TraceOut::edgesAlongContour(f.calc, QPolygonF(), {}, 0.12).isEmpty());
}

//---------------------------------------------------------------------------------------------------------------------
void TST_TraceOut::groupOutlineGivesThePiecePath() const
{
    Fixture f;
    TraceResult result;
    QVERIFY(f.trace(band(), &result));

    // Asked with any object of the copy: a point, a line, the curve.
    for (quint32 asked : {result.corners.at(0), result.objects.at(1), result.objects.at(2), result.points.last()})
    {
        QString name;
        const QVector<AreaNode> nodes = TraceOut::groupOutline(f.block, asked, &name);
        QCOMPARE(name, result.groupName);
        // Four corners and the two curves; the lines are not nodes of a piece.
        QCOMPARE(nodes.size(), 6);
        int curves = 0;
        QPolygonF corners;
        for (const AreaNode &node : nodes)
        {
            if (node.isCurve)
            {
                ++curves;
                QVERIFY(result.objects.contains(node.id));
                QCOMPARE(f.element(node.id).tagName(), QStringLiteral("spline"));
            }
            else
            {
                QVERIFY(result.corners.contains(node.id));
                corners << f.pos(node.id);
            }
        }
        QCOMPARE(curves, 2);
        QCOMPARE(corners.size(), 4);
        // Clockwise on screen (y grows downwards): the shoelace sum is positive.
        qreal area = 0;
        for (int k = 0; k < corners.size(); ++k)
        {
            const QPointF a = corners.at(k);
            const QPointF b = corners.at((k + 1) % corners.size());
            area += a.x() * b.y() - a.y() * b.x();
        }
        QVERIFY2(area > 0, qPrintable(QString::number(area)));
        // A curve stands between the two corners it joins, and is reversed if it runs against the round.
        for (int k = 0; k < nodes.size(); ++k)
        {
            if (!nodes.at(k).isCurve)
            {
                continue;
            }
            const AreaNode &before = nodes.at((k + nodes.size() - 1) % nodes.size());
            const AreaNode &after = nodes.at((k + 1) % nodes.size());
            QVERIFY(!before.isCurve && !after.isCurve);
            const QPolygonF curve = f.sampled(nodes.at(k).id, 20);
            const QPointF start = nodes.at(k).reverse ? curve.last() : curve.first();
            const QPointF end = nodes.at(k).reverse ? curve.first() : curve.last();
            QVERIFY(isNear(start, f.pos(before.id)));
            QVERIFY(isNear(end, f.pos(after.id)));
        }
    }
}

//---------------------------------------------------------------------------------------------------------------------
void TST_TraceOut::groupOutlineOnlyForClosedTraces() const
{
    Fixture f;
    // The original is in no closed group: the yoke line is in the group "mine", alone.
    QVERIFY(TraceOut::groupOutline(f.block, 14).isEmpty());
    QVERIFY(TraceOut::groupOutline(f.block, 10).isEmpty());
    QVERIFY(TraceOut::groupOutline(f.block, 0).isEmpty());

    TraceResult result;
    QVERIFY(f.trace(yoke(), &result));
    QCOMPARE(TraceOut::groupOutline(f.block, result.objects.at(0)).size(), 4);
    QVERIFY(TraceOut::groupOutline(f.block, 10).isEmpty()); // still not the original

    // A copy that was opened (one line deleted) is no outline any more.
    f.calc.removeChild(f.element(result.objects.at(3)));
    QVERIFY(TraceOut::groupOutline(f.block, result.objects.at(0)).isEmpty());
}
