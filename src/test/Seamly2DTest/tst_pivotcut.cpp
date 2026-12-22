/******************************************************************************
 *   @file   tst_pivotcut.cpp
 **  @brief  Tests for PivotCut: cut a free draft block to a pivot point and rotate one side.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#include "tst_pivotcut.h"

#include "../vtools/tools/drawTools/free_block.h"
#include "../vtools/tools/drawTools/pivot_cut.h"
#include "../vtools/tools/drawTools/pivot_cut_clicks.h"

#include <QDomDocument>
#include <QFile>
#include <QHash>
#include <QLineF>
#include <QSet>
#include <QTextStream>
#include <QtMath>
#include <QtTest>

#include <algorithm>

namespace
{
// A free front bodice, y grows downwards. Apex 1 at (10, 20). Shoulder dart: legs 1-2 and 1-3, 12 long, at 100 and
// 80 degrees. Armhole in two curves 5-10 and 10-6, neckline 9-4 in one. Helper 11-12 crosses the cut 1-10. The
// bust line is the two helpers 1-13 and 1-14.
const char *bodice = R"(<pattern><unit>cm</unit><draftBlock name="Front">
  <calculation>
    <point id="1" name="P" type="single" x="10" y="20" mx="0.1" my="0.2"/>
    <point id="2" name="L1" type="single" x="7.916222" y="8.182307"/>
    <point id="3" name="L2" type="single" x="12.083778" y="8.182307"/>
    <point id="4" name="N" type="single" x="4" y="8"/>
    <point id="5" name="S" type="single" x="18" y="10"/>
    <point id="6" name="U" type="single" x="20" y="22"/>
    <point id="7" name="H" type="single" x="20" y="40"/>
    <point id="8" name="F" type="single" x="0" y="40"/>
    <point id="9" name="G" type="single" x="0" y="12"/>
    <point id="10" name="A" type="single" x="19" y="15"/>
    <point id="11" name="K1" type="single" x="14" y="10"/>
    <point id="12" name="K2" type="single" x="16" y="24"/>
    <point id="13" name="B1" type="single" x="0" y="20"/>
    <point id="14" name="B2" type="single" x="19.3" y="20"/>
    <point id="15" name="M" type="single" x="12" y="40"/>
    <line id="20" firstPoint="1" secondPoint="2" lineType="solidLine" lineColor="black"/>
    <line id="21" firstPoint="1" secondPoint="3" lineType="solidLine" lineColor="black"/>
    <line id="22" firstPoint="11" secondPoint="12" lineType="dashLine" lineWeight="0.35" lineColor="blue"/>
    <line id="23" firstPoint="1" secondPoint="13" lineType="dashLine" lineColor="black"/>
    <line id="24" firstPoint="1" secondPoint="14" lineType="dashLine" lineColor="black"/>
    <line id="25" firstPoint="3" secondPoint="5" lineType="solidLine" lineColor="black"/>
    <line id="26" firstPoint="4" secondPoint="2" lineType="solidLine" lineColor="black"/>
    <line id="27" firstPoint="6" secondPoint="7" lineType="solidLine" lineColor="black"/>
    <line id="28" firstPoint="7" secondPoint="15" lineType="solidLine" lineColor="black"/>
    <line id="29" firstPoint="15" secondPoint="8" lineType="solidLine" lineColor="black"/>
    <line id="30" firstPoint="8" secondPoint="9" lineType="solidLine" lineColor="black"/>
    <spline id="31" type="simpleInteractive" point1="9" point4="4" angle1="0" angle2="270" length1="2" length2="2" color="black"/>
    <spline id="32" type="simpleInteractive" point1="5" point4="10" angle1="250" angle2="90" length1="2" length2="1.5" color="green" penStyle="dashLine"/>
    <spline id="33" type="simpleInteractive" point1="10" point4="6" angle1="270" angle2="110" length1="2" length2="2" color="black"/>
  </calculation>
  <modeling/>
  <pieces/>
  <groups><group id="60" name="mine" visible="true"><item object="22" tool="22"/></group></groups>
</draftBlock></pattern>)";

const qreal cutAngle = 29.0546040990771; // direction 1 -> 10

struct Fixture
{
    QDomDocument doc;
    QDomElement  block;
    QDomElement  calc;
    quint32      id{100};
    int          names{0};

    explicit Fixture(const char *xml = bodice)
    {
        doc.setContent(QString::fromUtf8(xml));
        block = doc.documentElement().firstChildElement(QStringLiteral("draftBlock"));
        calc = block.firstChildElement(QStringLiteral("calculation"));
    }

    bool apply(const PivotCutRequest &request, QString *error = nullptr)
    {
        QString problem;
        const bool ok = PivotCut::apply(block, request, [this]() { return ++id; },
                                        [this]() { return QStringLiteral("N%1").arg(++names); }, &problem);
        calc = block.firstChildElement(QStringLiteral("calculation"));
        if (error != nullptr)
        {
            *error = problem;
        }
        else if (!ok)
        {
            qWarning("apply: %s", qUtf8Printable(problem));
        }
        return ok;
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

    QPointF pos(quint32 pointId) const
    {
        const QDomElement e = element(pointId);
        return QPointF(e.attribute(QStringLiteral("x")).toDouble(), e.attribute(QStringLiteral("y")).toDouble());
    }

    QString xy(quint32 pointId) const
    {
        const QDomElement e = element(pointId);
        return e.attribute(QStringLiteral("x")) + QLatin1Char(';') + e.attribute(QStringLiteral("y"));
    }

    QVector<quint32> pointIds() const
    {
        QVector<quint32> ids;
        for (QDomElement e = calc.firstChildElement(QStringLiteral("point")); !e.isNull();
             e = e.nextSiblingElement(QStringLiteral("point")))
        {
            ids.append(e.attribute(QStringLiteral("id")).toUInt());
        }
        return ids;
    }

    /** Ids of the points at @p place. */
    QVector<quint32> pointsAt(const QPointF &place, qreal tolerance = 1e-4) const
    {
        QVector<quint32> ids;
        for (quint32 pointId : pointIds())
        {
            if (QLineF(pos(pointId), place).length() < tolerance)
            {
                ids.append(pointId);
            }
        }
        return ids;
    }

    /** The lines that join @p a and @p b, in any direction. */
    QVector<quint32> lines(quint32 a, quint32 b) const
    {
        QVector<quint32> ids;
        for (QDomElement e = calc.firstChildElement(QStringLiteral("line")); !e.isNull();
             e = e.nextSiblingElement(QStringLiteral("line")))
        {
            const quint32 first = e.attribute(QStringLiteral("firstPoint")).toUInt();
            const quint32 second = e.attribute(QStringLiteral("secondPoint")).toUInt();
            if ((first == a && second == b) || (first == b && second == a))
            {
                ids.append(e.attribute(QStringLiteral("id")).toUInt());
            }
        }
        return ids;
    }

    QDomElement group(const QString &name) const
    {
        const QDomElement groups = block.firstChildElement(QStringLiteral("groups"));
        for (QDomElement g = groups.firstChildElement(QStringLiteral("group")); !g.isNull();
             g = g.nextSiblingElement(QStringLiteral("group")))
        {
            if (g.attribute(QStringLiteral("name")) == name)
            {
                return g;
            }
        }
        return QDomElement();
    }

    QSet<quint32> members(const QString &name) const
    {
        QSet<quint32> ids;
        const QDomElement g = group(name);
        for (QDomElement item = g.firstChildElement(QStringLiteral("item")); !item.isNull();
             item = item.nextSiblingElement(QStringLiteral("item")))
        {
            ids.insert(item.attribute(QStringLiteral("object")).toUInt());
            if (item.attribute(QStringLiteral("object")) != item.attribute(QStringLiteral("tool")))
            {
                ids.insert(0); // marks a broken item
            }
        }
        return ids;
    }
};

QPointF rotated(const QPointF &pivot, const QPointF &p, qreal angle)
{
    QLineF line(pivot, p);
    line.setAngle(line.angle() + angle);
    return line.p2();
}

qreal turn(qreal from, qreal to)
{
    qreal d = std::fmod(to - from, 360.0);
    if (d > 180)
    {
        d -= 360;
    }
    if (d <= -180)
    {
        d += 360;
    }
    return d;
}

bool same(const QPointF &a, const QPointF &b, qreal tolerance = 1e-4)
{
    return QLineF(a, b).length() < tolerance;
}

QPointF polar(const QPointF &from, qreal length, qreal angle)
{
    return from + QLineF::fromPolar(length, angle).p2();
}

/** Points along the curve @p spline of @p f: a simple spline or a spline path. */
QVector<QPointF> sample(const Fixture &f, const QDomElement &spline, int steps = 200)
{
    struct Node
    {
        QPointF p;
        qreal   a1, a2, l1, l2;
    };
    QVector<Node> nodes;
    const auto number = [](const QDomElement &e, const char *name) { return e.attribute(QLatin1String(name)).toDouble(); };
    if (spline.hasAttribute(QStringLiteral("point1")))
    {
        nodes.append({f.pos(spline.attribute(QStringLiteral("point1")).toUInt()), 0, number(spline, "angle1"), 0,
                      number(spline, "length1")});
        nodes.append({f.pos(spline.attribute(QStringLiteral("point4")).toUInt()), number(spline, "angle2"), 0,
                      number(spline, "length2"), 0});
    }
    else
    {
        for (QDomElement c = spline.firstChildElement(QStringLiteral("pathPoint")); !c.isNull();
             c = c.nextSiblingElement(QStringLiteral("pathPoint")))
        {
            nodes.append({f.pos(c.attribute(QStringLiteral("pSpline")).toUInt()), number(c, "angle1"),
                          number(c, "angle2"), number(c, "length1"), number(c, "length2")});
        }
    }
    QVector<QPointF> points;
    for (int i = 0; i + 1 < nodes.size(); ++i)
    {
        const QPointF p1 = nodes.at(i).p;
        const QPointF p4 = nodes.at(i + 1).p;
        const QPointF p2 = polar(p1, nodes.at(i).l2, nodes.at(i).a2);
        const QPointF p3 = polar(p4, nodes.at(i + 1).l1, nodes.at(i + 1).a1);
        for (int k = 0; k <= steps; ++k)
        {
            const qreal t = static_cast<qreal>(k) / steps;
            const qreal u = 1 - t;
            points.append(u * u * u * p1 + 3 * u * u * t * p2 + 3 * u * t * t * p3 + t * t * t * p4);
        }
    }
    return points;
}

qreal distance(const QPointF &p, const QVector<QPointF> &line)
{
    qreal best = 1e9;
    for (int i = 1; i < line.size(); ++i)
    {
        const QPointF a = line.at(i - 1);
        const QPointF ab = line.at(i) - a;
        const qreal length2 = ab.x() * ab.x() + ab.y() * ab.y();
        qreal t = 0;
        if (length2 > 0)
        {
            t = qBound(0.0, QPointF::dotProduct(p - a, ab) / length2, 1.0);
        }
        best = qMin(best, QLineF(p, a + ab * t).length());
    }
    return best;
}

PivotCutRequest dartRequest(qreal angle = 15)
{
    PivotCutRequest request;
    request.pivot = 1;
    request.cutPoint = 10;
    request.sidePoint = 3;
    request.angle = angle;
    return request;
}

PivotCutRequest halfPlaneRequest(qreal angle = 10)
{
    PivotCutRequest request;
    request.pivot = 10;
    request.cutPoint = 15;
    request.sidePoint = 7;
    request.angle = angle;
    return request;
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
TST_PivotCut::TST_PivotCut(QObject *parent)
    : QObject(parent)
{}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::analyseFindsDart() const
{
    Fixture f;
    const PivotCutInfo info = PivotCut::analyse(f.calc, dartRequest());
    QVERIFY2(info.valid, qUtf8Printable(info.error));
    QVERIFY(info.isDart);
    QCOMPARE(info.otherLeg, quint32(2));
    QVERIFY(qAbs(info.closingAngle - 20) < 1e-4);
    QSet<quint32> region;
    for (quint32 id : info.region)
    {
        region.insert(id);
    }
    QCOMPARE(region, (QSet<quint32>{3, 5, 11}));

    // From the other leg the dart closes the other way; the region is then the neck side of a cut to the neckline.
    PivotCutRequest other;
    other.pivot = 1;
    other.cutPoint = 4;
    other.sidePoint = 2;
    const PivotCutInfo mirrored = PivotCut::analyse(f.calc, other);
    QVERIFY(mirrored.valid);
    QCOMPARE(mirrored.otherLeg, quint32(3));
    QVERIFY(qAbs(mirrored.closingAngle + 20) < 1e-4);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::centreLineIsNotTheOtherLeg() const
{
    // A dart with a centre line 0.3 mm shorter than the legs, as tools leave it: the leg of equal length closes.
    QString xml = QString::fromUtf8(bodice);
    xml.replace(QStringLiteral("<line id=\"20\""),
                QStringLiteral("<point id=\"40\" name=\"Mid\" type=\"single\" x=\"10\" y=\"8.03\"/>"
                               "<line id=\"41\" firstPoint=\"1\" secondPoint=\"40\" lineType=\"dashLine\"/>"
                               "<line id=\"20\""));
    const QByteArray bytes = xml.toUtf8();
    Fixture f(bytes.constData());
    const PivotCutInfo info = PivotCut::analyse(f.calc, dartRequest());
    QCOMPARE(info.otherLeg, quint32(2));
    QVERIFY(qAbs(info.closingAngle - 20) < 1e-4);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::closingMovesLegOntoOtherLeg() const
{
    Fixture f;
    PivotCutRequest request = dartRequest();
    request.angle = PivotCut::analyse(f.calc, request).closingAngle;
    QVERIFY(f.apply(request));
    QVERIFY(same(f.pos(2), QPointF(7.916222, 8.182307)));
    // The shoulder that turned meets the other half there: one point, one leg.
    QVERIFY(f.element(3).isNull());
    QCOMPARE(f.element(25).attribute(QStringLiteral("firstPoint")), QStringLiteral("2"));
    QCOMPARE(f.lines(1, 2), QVector<quint32>{20});
    QVERIFY(f.element(21).isNull());
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::cutPointIsDoubled() const
{
    Fixture f;
    const QPointF old = f.pos(10);
    QVERIFY(f.apply(dartRequest(15)));
    QCOMPARE(f.xy(10), QStringLiteral("19;15"));
    const QVector<quint32> twins = f.pointsAt(rotated(QPointF(10, 20), old, 15));
    QCOMPARE(twins.size(), 1);
    const QDomElement twin = f.element(twins.first());
    QCOMPARE(twin.attribute(QStringLiteral("type")), QStringLiteral("single"));
    QVERIFY(twins.first() > 100);
    QVERIFY(!twin.attribute(QStringLiteral("name")).isEmpty());
    // The curve on the rotating side ends at the new point, the other one still at the old point.
    QCOMPARE(f.element(32).attribute(QStringLiteral("point4")).toUInt(), twins.first());
    QCOMPARE(f.element(32).attribute(QStringLiteral("point1")), QStringLiteral("5"));
    QCOMPARE(f.element(33).attribute(QStringLiteral("point1")), QStringLiteral("10"));
    // Its look stays.
    QCOMPARE(f.element(32).attribute(QStringLiteral("color")), QStringLiteral("green"));
    QCOMPARE(f.element(32).attribute(QStringLiteral("penStyle")), QStringLiteral("dashLine"));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::crossedHelperLineIsSplit() const
{
    Fixture f;
    const QPointF pivot(10, 20);
    QPointF cross;
    QCOMPARE(QLineF(pivot, f.pos(10)).intersects(QLineF(f.pos(11), f.pos(12)), &cross), QLineF::BoundedIntersection);
    PivotCutRequest request = dartRequest(15);
    request.keepOldPosition = false; // else a hidden copy lies at the crossing too
    QVERIFY(f.apply(request));

    QVERIFY(f.lines(11, 12).isEmpty());
    const QVector<quint32> stay = f.pointsAt(cross);
    const QVector<quint32> turned = f.pointsAt(rotated(pivot, cross, 15));
    QCOMPARE(stay.size(), 1);
    QCOMPARE(turned.size(), 1);
    QVERIFY(stay.first() > 100 && turned.first() > 100);
    QCOMPARE(f.lines(turned.first(), 11).size(), 1);
    QCOMPARE(f.lines(stay.first(), 12).size(), 1);
    QVERIFY(same(f.pos(11), rotated(pivot, QPointF(14, 10), 15)));
    QCOMPARE(f.xy(12), QStringLiteral("16;24"));
    // Both halves look like the line they come from, and one of them is still line 22.
    const QDomElement a = f.element(f.lines(turned.first(), 11).first());
    const QDomElement b = f.element(f.lines(stay.first(), 12).first());
    for (const QDomElement &half : {a, b})
    {
        QCOMPARE(half.attribute(QStringLiteral("lineType")), QStringLiteral("dashLine"));
        QCOMPARE(half.attribute(QStringLiteral("lineColor")), QStringLiteral("blue"));
        QCOMPARE(half.attribute(QStringLiteral("lineWeight")), QStringLiteral("0.35"));
    }
    QVERIFY(a.attribute(QStringLiteral("id")) == QLatin1String("22")
            || b.attribute(QStringLiteral("id")) == QLatin1String("22"));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::splineHandlesRotate() const
{
    Fixture f;
    QVERIFY(f.apply(dartRequest(15)));
    QVERIFY(qAbs(f.element(32).attribute(QStringLiteral("angle1")).toDouble() - 265) < 1e-6);
    QVERIFY(qAbs(f.element(32).attribute(QStringLiteral("angle2")).toDouble() - 105) < 1e-6);
    QCOMPARE(f.element(32).attribute(QStringLiteral("length1")), QStringLiteral("2"));
    QCOMPARE(f.element(32).attribute(QStringLiteral("length2")), QStringLiteral("1.5"));
    // The curve on the other side keeps its handles.
    QCOMPARE(f.element(33).attribute(QStringLiteral("angle1")), QStringLiteral("270"));
    QCOMPARE(f.element(33).attribute(QStringLiteral("angle2")), QStringLiteral("110"));

    // Past 360 it wraps.
    Fixture g;
    QVERIFY(g.apply(dartRequest(120)));
    QVERIFY(qAbs(g.element(32).attribute(QStringLiteral("angle1")).toDouble() - 10) < 1e-6);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::overRotationAllowed() const
{
    Fixture f;
    PivotCutRequest request = dartRequest();
    request.angle = PivotCut::analyse(f.calc, request).closingAngle * 1.5;
    QString error;
    QVERIFY(f.apply(request, &error));
    QVERIFY(error.isEmpty());
    // The leg went past the other leg.
    QVERIFY(same(f.pos(3), rotated(QPointF(10, 20), QPointF(12.083778, 8.182307), 30)));
    QVERIFY(qAbs(turn(QLineF(QPointF(10, 20), f.pos(2)).angle(), QLineF(QPointF(10, 20), f.pos(3)).angle()) - 10)
            < 1e-4);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::cutOnCurveSplitsIt() const
{
    Fixture f;
    const QVector<QPointF> original = sample(f, f.element(31), 2000);
    const QPointF onCurve = original.at(900);

    PivotCutRequest request;
    request.pivot = 1;
    request.cutObject = 31;
    request.cutPos = onCurve + QPointF(0.05, 0.03); // a click is never exact
    request.sidePoint = 2;
    request.angle = 0; // look at the split alone first
    request.keepOldPosition = false;
    QVERIFY(f.apply(request));

    QVector<QDomElement> halves;
    for (QDomElement e = f.calc.firstChildElement(QStringLiteral("spline")); !e.isNull();
         e = e.nextSiblingElement(QStringLiteral("spline")))
    {
        const quint32 id = e.attribute(QStringLiteral("id")).toUInt();
        if (id == 31 || id > 100)
        {
            halves.append(e);
        }
    }
    QCOMPARE(halves.size(), 2);
    qreal length = 0;
    for (const QDomElement &half : qAsConst(halves))
    {
        QCOMPARE(half.attribute(QStringLiteral("type")), QStringLiteral("simpleInteractive"));
        QCOMPARE(half.attribute(QStringLiteral("color")), QStringLiteral("black"));
        const QVector<QPointF> points = sample(f, half, 50);
        for (const QPointF &p : points)
        {
            QVERIFY2(distance(p, original) < 1e-3, "a half left the original curve");
        }
        for (int i = 1; i < points.size(); ++i)
        {
            length += QLineF(points.at(i - 1), points.at(i)).length();
        }
    }
    qreal whole = 0;
    for (int i = 1; i < original.size(); ++i)
    {
        whole += QLineF(original.at(i - 1), original.at(i)).length();
    }
    QVERIFY(qAbs(length - whole) < 1e-2);
    // 9 -> stay point, turning twin -> 4: the neck side belongs to leg 2.
    QCOMPARE(f.element(31).attribute(QStringLiteral("point1")), QStringLiteral("9"));
    const quint32 stay = f.element(31).attribute(QStringLiteral("point4")).toUInt();
    QVERIFY(distance(f.pos(stay), original) < 1e-3);
    QVERIFY(QLineF(f.pos(stay), onCurve).length() < 0.1);
    const QDomElement second = halves.at(0).attribute(QStringLiteral("id")) == QLatin1String("31") ? halves.at(1)
                                                                                                    : halves.at(0);
    QCOMPARE(second.attribute(QStringLiteral("point4")), QStringLiteral("4"));
    const quint32 twin = second.attribute(QStringLiteral("point1")).toUInt();
    QVERIFY(twin != stay);
    QVERIFY(same(f.pos(twin), f.pos(stay)));

    // And with an angle the neck side turns.
    Fixture g;
    request.angle = -15;
    QVERIFY(g.apply(request));
    QVERIFY(same(g.pos(2), rotated(QPointF(10, 20), QPointF(7.916222, 8.182307), -15)));
    QVERIFY(same(g.pos(4), rotated(QPointF(10, 20), QPointF(4, 8), -15)));
    QCOMPARE(g.xy(9), QStringLiteral("0;12"));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::halfPlaneWithoutDart() const
{
    Fixture f;
    const PivotCutInfo info = PivotCut::analyse(f.calc, halfPlaneRequest());
    QVERIFY2(info.valid, qUtf8Printable(info.error));
    QVERIFY(!info.isDart);
    QCOMPARE(info.otherLeg, quint32(0));
    QSet<quint32> region;
    for (quint32 id : info.region)
    {
        region.insert(id);
    }
    QCOMPARE(region, (QSet<quint32>{6, 7, 14}));

    QHash<quint32, QPointF> before;
    for (quint32 id : f.pointIds())
    {
        before.insert(id, f.pos(id));
    }
    QVERIFY(f.apply(halfPlaneRequest(10)));
    const QPointF pivot = before.value(10);
    for (auto it = before.constBegin(); it != before.constEnd(); ++it)
    {
        const bool moves = region.contains(it.key());
        const QPointF expected = moves ? rotated(pivot, it.value(), 10) : it.value();
        QVERIFY2(same(f.pos(it.key()), expected), qPrintable(QString::number(it.key())));
    }
    // The curve from the pivot to the underarm follows as a whole.
    QVERIFY(qAbs(f.element(33).attribute(QStringLiteral("angle1")).toDouble() - 280) < 1e-6);
    QVERIFY(qAbs(f.element(33).attribute(QStringLiteral("angle2")).toDouble() - 120) < 1e-6);
    // The hem opens at M: 7 is now joined to the twin of 15.
    QVERIFY(f.lines(7, 15).isEmpty());
    QCOMPARE(f.lines(15, 8).size(), 1);
    const QVector<quint32> twins = f.pointsAt(rotated(pivot, before.value(15), 10));
    QCOMPARE(twins.size(), 1);
    QCOMPARE(f.lines(7, twins.first()).size(), 1);
    // The bust line 1-14 crossed the cut and was split there.
    QVERIFY(f.lines(1, 14).isEmpty());
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::groupsWritten() const
{
    Fixture f;
    QVERIFY(f.apply(dartRequest(15)));
    const QPointF pivot(10, 20);
    const quint32 twin = f.pointsAt(rotated(pivot, QPointF(19, 15), 15)).first();

    // What turned: the points, the shoulder line, the armhole curve, the leg, half of the helper.
    const QSet<quint32> turned = f.members(PivotCut::groupRotated());
    QVERIFY(!turned.contains(0));
    for (quint32 id : {quint32(3), quint32(5), quint32(11), twin, quint32(25), quint32(32), quint32(21)})
    {
        QVERIFY2(turned.contains(id), qPrintable(QString::number(id)));
    }
    for (quint32 id : {1, 2, 4, 10, 12, 20, 33, 26})
    {
        QVERIFY2(!turned.contains(id), qPrintable(QString::number(id)));
    }

    // The scissors line: one new dashed line from the pivot to the old cut point.
    const QSet<quint32> scissors = f.members(PivotCut::groupScissors());
    QCOMPARE(scissors.size(), 1);
    const QDomElement cut = f.element(*scissors.constBegin());
    QCOMPARE(cut.tagName(), QStringLiteral("line"));
    QCOMPARE(cut.attribute(QStringLiteral("firstPoint")), QStringLiteral("1"));
    QCOMPARE(cut.attribute(QStringLiteral("secondPoint")), QStringLiteral("10"));
    QCOMPARE(cut.attribute(QStringLiteral("lineType")), QStringLiteral("solidLine")); // like the dart legs

    // The other edge of the opening is a line of the rotated side, not a scissors line.
    QCOMPARE(f.lines(1, twin).size(), 1);
    QVERIFY(turned.contains(f.lines(1, twin).first()));
    QCOMPARE(f.element(f.lines(1, twin).first()).attribute(QStringLiteral("lineType")), QStringLiteral("solidLine"));

    QCOMPARE(f.members(PivotCut::groupPivot()), (QSet<quint32>{1}));

    // The old position: hidden copies at the old places.
    const QDomElement old = f.group(PivotCut::groupOldPosition());
    QCOMPARE(old.attribute(QStringLiteral("visible")), QStringLiteral("false"));
    const QSet<quint32> copies = f.members(PivotCut::groupOldPosition());
    QVERIFY(!copies.contains(0));
    int points = 0;
    int lines = 0;
    int splines = 0;
    for (quint32 id : copies)
    {
        QVERIFY(id > 100);
        const QDomElement e = f.element(id);
        QVERIFY(!e.isNull());
        if (e.tagName() == QLatin1String("point"))
        {
            ++points;
            QCOMPARE(e.attribute(QStringLiteral("showPointName")), QStringLiteral("false"));
        }
        lines += e.tagName() == QLatin1String("line") ? 1 : 0;
        splines += e.tagName() == QLatin1String("spline") ? 1 : 0;
    }
    QCOMPARE(points, 5);  // 3, 5, 11, the twin of 10 and the twin of the helper crossing
    QCOMPARE(lines, 3);   // 3-5, the leg 1-3, half of the helper
    QCOMPARE(splines, 1); // the armhole curve
    QCOMPARE(f.pointsAt(QPointF(12.083778, 8.182307)).size(), 1);
    QCOMPARE(f.pointsAt(QPointF(18, 10)).size(), 1);
    QVERIFY(copies.contains(f.pointsAt(QPointF(18, 10)).first()));

    // The new groups are complete groups, the user's own group is untouched.
    for (const QString &name : {PivotCut::groupRotated(), PivotCut::groupScissors(), PivotCut::groupPivot()})
    {
        const QDomElement g = f.group(name);
        QCOMPARE(g.attribute(QStringLiteral("visible")), QStringLiteral("true"));
        QVERIFY(g.attribute(QStringLiteral("id")).toUInt() > 100);
    }
    QCOMPARE(f.members(QStringLiteral("mine")), (QSet<quint32>{22}));
    QCOMPARE(PivotCut::groupRotated(), QString::fromUtf8("Mappe: Drehfl\xC3\xA4""che"));
    QCOMPARE(PivotCut::groupScissors(), QStringLiteral("Mappe: Schere"));
    QCOMPARE(PivotCut::groupOldPosition(), QStringLiteral("Mappe: Alte Lage"));
    QCOMPARE(PivotCut::groupPivot(), QStringLiteral("Mappe: Drehpunkt"));
    QCOMPARE(PivotCut::groupArea(), QString::fromUtf8("Mappe: Fl\xC3\xA4""che"));

    // Without the old position there is no such group and no copy.
    Fixture g;
    PivotCutRequest request = dartRequest(15);
    request.keepOldPosition = false;
    QVERIFY(g.apply(request));
    QVERIFY(g.group(PivotCut::groupOldPosition()).isNull());
    QVERIFY(g.pointsAt(QPointF(18, 10)).isEmpty());
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::notFreeIsRefused() const
{
    QString xml = QString::fromUtf8(bodice);
    xml.replace(QStringLiteral("<point id=\"15\" name=\"M\" type=\"single\" x=\"12\" y=\"40\"/>"),
                QStringLiteral("<point id=\"15\" name=\"M\" type=\"alongLine\" firstPoint=\"7\" secondPoint=\"8\" "
                               "length=\"8\" lineType=\"none\"/>"));
    const QByteArray bytes = xml.toUtf8();
    Fixture f(bytes.constData());
    QVERIFY(!f.element(15).hasAttribute(QStringLiteral("x")));
    const QString before = f.doc.toString();

    const PivotCutInfo info = PivotCut::analyse(f.calc, dartRequest());
    QVERIFY(!info.valid);
    QVERIFY(!info.error.isEmpty());

    QString error;
    QVERIFY(!f.apply(dartRequest(), &error));
    QVERIFY(!error.isEmpty());
    QCOMPARE(f.doc.toString(), before);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::selectionWins() const
{
    Fixture f;
    PivotCutRequest request = dartRequest(15);
    request.selection = {25}; // the shoulder line 3-5 alone
    const PivotCutInfo info = PivotCut::analyse(f.calc, request);
    QVERIFY(info.valid);
    QSet<quint32> region;
    for (quint32 id : info.region)
    {
        region.insert(id);
    }
    QCOMPARE(region, (QSet<quint32>{3, 5}));

    QVERIFY(f.apply(request));
    const QPointF pivot(10, 20);
    QVERIFY(same(f.pos(3), rotated(pivot, QPointF(12.083778, 8.182307), 15)));
    QVERIFY(same(f.pos(5), rotated(pivot, QPointF(18, 10), 15)));
    QCOMPARE(f.xy(11), QStringLiteral("14;10"));
    // The helper is not in the choice: it stays one line.
    QCOMPARE(f.lines(11, 12).size(), 1);

    // Points can be chosen too.
    Fixture g;
    request.selection = {11};
    QVERIFY(g.apply(request));
    QCOMPARE(g.xy(3), QStringLiteral("12.083778;8.182307"));
    QVERIFY(same(g.pos(11), rotated(pivot, QPointF(14, 10), 15)));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::angleForOpeningMatchesChord() const
{
    for (qreal opening : {2.0, 0.5, -1.0})
    {
        Fixture f;
        PivotCutRequest request = dartRequest();
        request.angle = PivotCut::angleForOpening(f.calc, request, opening);
        // Opening turns the same way as closing the dart.
        QVERIFY(opening > 0 ? request.angle > 0 : request.angle < 0);
        QVERIFY(f.apply(request));
        const QVector<quint32> twins = f.pointsAt(rotated(QPointF(10, 20), QPointF(19, 15), request.angle));
        QCOMPARE(twins.size(), 1);
        QVERIFY(qAbs(QLineF(f.pos(10), f.pos(twins.first())).length() - qAbs(opening)) < 1e-4);
    }
    // In the half plane case a positive opening turns away from the cut as well.
    Fixture f;
    QVERIFY(PivotCut::angleForOpening(f.calc, halfPlaneRequest(), 1) > 0);
    // More than the circle allows is half a turn.
    QCOMPARE(PivotCut::angleForOpening(f.calc, dartRequest(), 1000), 180.0);
    QCOMPARE(PivotCut::openingForAngle(f.calc, dartRequest(), 180), 2 * QLineF(10, 20, 19, 15).length());
    QVERIFY(qAbs(PivotCut::openingForAngle(f.calc, dartRequest(),
                                           PivotCut::angleForOpening(f.calc, dartRequest(), 1.25)) - 1.25) < 1e-9);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::unchangedOutside() const
{
    Fixture f;
    QHash<quint32, QString> before;
    for (quint32 id : f.pointIds())
    {
        before.insert(id, f.xy(id));
    }
    QVERIFY(f.apply(dartRequest(15)));
    const QSet<quint32> region{3, 5, 11};
    for (auto it = before.constBegin(); it != before.constEnd(); ++it)
    {
        if (region.contains(it.key()))
        {
            QVERIFY(f.xy(it.key()) != it.value());
        }
        else
        {
            QCOMPARE(f.xy(it.key()), it.value());
        }
    }
    // Names and label places stay as well.
    QCOMPARE(f.element(1).attribute(QStringLiteral("mx")), QStringLiteral("0.1"));
    QCOMPARE(f.element(3).attribute(QStringLiteral("name")), QStringLiteral("L2"));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::edgeThroughCutPointIsSplit() const
{
    // After baking, a point made "along a line" lies on a line that does not know it: hem 7-8 with M on it.
    QString xml = QString::fromUtf8(bodice);
    xml.remove(QStringLiteral("<line id=\"29\" firstPoint=\"15\" secondPoint=\"8\" lineType=\"solidLine\" "
                              "lineColor=\"black\"/>"));
    xml.replace(QStringLiteral("<line id=\"28\" firstPoint=\"7\" secondPoint=\"15\""),
                QStringLiteral("<line id=\"28\" firstPoint=\"7\" secondPoint=\"8\""));
    const QByteArray bytes = xml.toUtf8();
    Fixture f(bytes.constData());
    QCOMPARE(f.lines(7, 8).size(), 1);
    QVERIFY(f.apply(halfPlaneRequest(10)));

    QVERIFY(f.lines(7, 8).isEmpty());
    QCOMPARE(f.lines(15, 8).size(), 1);
    const QVector<quint32> twins = f.pointsAt(rotated(QPointF(19, 15), QPointF(12, 40), 10));
    QCOMPARE(twins.size(), 1);
    QCOMPARE(f.lines(7, twins.first()).size(), 1);
    // No point was added at M's own place.
    QCOMPARE(f.pointsAt(QPointF(12, 40)).size(), 2); // M and the hidden old place of its twin
    QVERIFY(f.members(PivotCut::groupOldPosition()).contains(f.pointsAt(QPointF(12, 40)).last()));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::cutOnLineSplitsIt() const
{
    Fixture f;
    PivotCutRequest request;
    request.pivot = 10;
    request.cutObject = 29; // hem 15-8
    request.cutPos = QPointF(6, 40.2);
    request.sidePoint = 7;
    request.angle = 10;
    QVERIFY(f.apply(request));
    const QVector<quint32> at = f.pointsAt(QPointF(6, 40));
    QCOMPARE(at.size(), 2); // the new cut point and the hidden old place of its twin
    const quint32 cut = at.first();
    QCOMPARE(f.lines(cut, 8).size(), 1);
    const QVector<quint32> twins = f.pointsAt(rotated(QPointF(19, 15), QPointF(6, 40), 10));
    QCOMPARE(twins.size(), 1);
    QCOMPARE(f.lines(15, twins.first()).size(), 1);
    // M is on the turning side here.
    QVERIFY(same(f.pos(15), rotated(QPointF(19, 15), QPointF(12, 40), 10)));
    // The new points carry names and show them.
    QVERIFY(!f.element(cut).attribute(QStringLiteral("name")).isEmpty());
    QVERIFY(f.element(cut).attribute(QStringLiteral("showPointName")) != QLatin1String("false"));
}

namespace
{
// A side seam as a path 1 - 2 - 3 - 4 running down, pivot 5 to its left, a point 6 right of the path's lower part.
const char *pathBlock = R"(<pattern><unit>cm</unit><draftBlock name="B">
  <calculation>
    <point id="1" name="A" type="single" x="10" y="0"/>
    <point id="2" name="B" type="single" x="11" y="10"/>
    <point id="3" name="C" type="single" x="11" y="20"/>
    <point id="4" name="D" type="single" x="10" y="30"/>
    <point id="5" name="P" type="single" x="0" y="15"/>
    <point id="6" name="E" type="single" x="0" y="30"/>
    <point id="7" name="Z" type="single" x="20" y="12"/>
    <spline id="10" type="pathInteractive" color="red" penStyle="dotLine">
      <pathPoint pSpline="1" angle1="90" angle2="270" length1="0" length2="3"/>
      <pathPoint pSpline="2" angle1="90" angle2="270" length1="3" length2="3"/>
      <pathPoint pSpline="3" angle1="90" angle2="270" length1="3" length2="3"/>
      <pathPoint pSpline="4" angle1="90" angle2="270" length1="3" length2="0"/>
    </spline>
    <line id="11" firstPoint="4" secondPoint="6" lineType="solidLine" lineColor="black"/>
    <line id="12" firstPoint="5" secondPoint="6" lineType="solidLine" lineColor="black"/>
    <arc id="13" type="simple" center="5" radius="4" angle1="300" angle2="60" color="black"/>
    <arc id="14" type="simple" center="7" radius="2" angle1="0" angle2="180" color="blue"/>
    <arc id="15" type="simple" center="3" radius="5" angle1="170" angle2="190" color="black"/>
    <elArc id="16" center="6" radius1="3" radius2="1" angle1="0" angle2="90" rotationAngle="15" color="black"/>
  </calculation>
  <modeling/><pieces/><groups/>
</draftBlock></pattern>)";
} // namespace

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::pathIsSplitAtTheCut() const
{
    Fixture f(pathBlock);
    const QVector<QPointF> original = sample(f, f.element(10), 2000);

    PivotCutRequest request;
    request.pivot = 5;
    request.cutObject = 10;
    request.cutPos = QPointF(11.2, 15);
    request.sidePoint = 4;
    request.angle = 0;
    request.keepOldPosition = false;
    QVERIFY(f.apply(request));

    QVector<QDomElement> halves;
    for (QDomElement e = f.calc.firstChildElement(QStringLiteral("spline")); !e.isNull();
         e = e.nextSiblingElement(QStringLiteral("spline")))
    {
        halves.append(e);
    }
    QCOMPARE(halves.size(), 2);
    int nodes = 0;
    for (const QDomElement &half : qAsConst(halves))
    {
        QCOMPARE(half.attribute(QStringLiteral("type")), QStringLiteral("pathInteractive"));
        QCOMPARE(half.attribute(QStringLiteral("color")), QStringLiteral("red"));
        QCOMPARE(half.attribute(QStringLiteral("penStyle")), QStringLiteral("dotLine"));
        nodes += half.elementsByTagName(QStringLiteral("pathPoint")).size();
        for (const QPointF &p : sample(f, half, 50))
        {
            QVERIFY2(distance(p, original) < 1e-3, "a half left the original path");
        }
    }
    QCOMPARE(nodes, 6);
    QCOMPARE(halves.at(0).attribute(QStringLiteral("id")), QStringLiteral("10"));

    // Turned: the lower half follows with its handles, the upper one stays.
    Fixture g(pathBlock);
    request.angle = -15;
    QVERIFY(g.apply(request));
    const QPointF pivot(0, 15);
    QCOMPARE(g.xy(1), QStringLiteral("10;0"));
    QCOMPARE(g.xy(2), QStringLiteral("11;10"));
    QVERIFY(same(g.pos(3), rotated(pivot, QPointF(11, 20), -15)));
    QVERIFY(same(g.pos(4), rotated(pivot, QPointF(10, 30), -15)));
    QDomElement lower = g.calc.firstChildElement(QStringLiteral("spline")).nextSiblingElement(QStringLiteral("spline"));
    const QVector<QPointF> turnedCurve = sample(g, lower, 50);
    QDomElement lowerBefore = halves.at(1);
    const QVector<QPointF> before = sample(f, lowerBefore, 50);
    QCOMPARE(turnedCurve.size(), before.size());
    for (int i = 0; i < before.size(); ++i)
    {
        QVERIFY(same(turnedCurve.at(i), rotated(pivot, before.at(i), -15), 1e-3));
    }
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::pathNodeHandlesRotate() const
{
    // The cut ends at node 3 of the path: the path is split at that node.
    Fixture f(pathBlock);
    PivotCutRequest request;
    request.pivot = 5;
    request.cutPoint = 3;
    request.sidePoint = 4;
    request.angle = -10;
    request.keepOldPosition = false;
    QVERIFY(f.apply(request));

    const QDomElement upper = f.element(10);
    QCOMPARE(upper.elementsByTagName(QStringLiteral("pathPoint")).size(), 3);
    QCOMPARE(upper.lastChildElement(QStringLiteral("pathPoint")).attribute(QStringLiteral("pSpline")),
             QStringLiteral("3"));
    QCOMPARE(upper.lastChildElement(QStringLiteral("pathPoint")).attribute(QStringLiteral("angle1")),
             QStringLiteral("90"));

    // Two nodes are left for the turning side: that is a curve between the twin of 3 and 4.
    QDomElement lower;
    for (QDomElement e = f.calc.firstChildElement(QStringLiteral("spline")); !e.isNull();
         e = e.nextSiblingElement(QStringLiteral("spline")))
    {
        if (e.attribute(QStringLiteral("id")) != QLatin1String("10"))
        {
            lower = e;
        }
    }
    QVERIFY(!lower.isNull());
    const QVector<QPointF> turnedCurve = sample(f, lower, 20);
    Fixture original(pathBlock);
    const QVector<QPointF> whole = sample(original, original.element(10), 20);
    const QVector<QPointF> lastSegment = whole.mid(42, 21);
    QCOMPARE(turnedCurve.size(), lastSegment.size());
    for (int i = 0; i < lastSegment.size(); ++i)
    {
        QVERIFY(same(turnedCurve.at(i), rotated(QPointF(0, 15), lastSegment.at(i), -10), 1e-3));
    }
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::arcsRotateAndSplit() const
{
    Fixture f(pathBlock);
    PivotCutRequest request;
    request.pivot = 5;
    request.cutPoint = 3; // cut line 5 -> 3: from (0, 15) to (11, 20)
    request.sidePoint = 4;
    request.angle = -10;
    request.keepOldPosition = false;
    QVERIFY(f.apply(request));

    // Arc 13 around the pivot crosses the cut: it becomes two arcs, the lower one turns.
    QVector<QDomElement> around;
    for (QDomElement e = f.calc.firstChildElement(QStringLiteral("arc")); !e.isNull();
         e = e.nextSiblingElement(QStringLiteral("arc")))
    {
        if (e.attribute(QStringLiteral("center")) == QLatin1String("5"))
        {
            around.append(e);
        }
    }
    QCOMPARE(around.size(), 2);
    const qreal cut = QLineF(QPointF(0, 15), QPointF(11, 20)).angle(); // about 335.6
    QCOMPARE(around.at(0).attribute(QStringLiteral("id")), QStringLiteral("13"));
    QVERIFY(qAbs(around.at(0).attribute(QStringLiteral("angle1")).toDouble() - 290) < 1e-4);
    QVERIFY(qAbs(around.at(0).attribute(QStringLiteral("angle2")).toDouble() - (cut - 10)) < 1e-4);
    QVERIFY(qAbs(around.at(1).attribute(QStringLiteral("angle1")).toDouble() - cut) < 1e-4);
    QVERIFY(qAbs(around.at(1).attribute(QStringLiteral("angle2")).toDouble() - 60) < 1e-4);
    QCOMPARE(around.at(1).attribute(QStringLiteral("radius")), QStringLiteral("4"));
    QCOMPARE(around.at(1).attribute(QStringLiteral("color")), QStringLiteral("black"));

    // Arc 14 lies on the other side: nothing happens to it.
    QCOMPARE(f.element(14).attribute(QStringLiteral("angle1")), QStringLiteral("0"));
    QCOMPARE(f.element(14).attribute(QStringLiteral("center")), QStringLiteral("7"));

    // Arc 15 lies on the turning side, its centre is the cut point, which stays: the arc turns around a twin.
    const QDomElement arc = f.element(15);
    QVERIFY(qAbs(arc.attribute(QStringLiteral("angle1")).toDouble() - 160) < 1e-4);
    QVERIFY(qAbs(arc.attribute(QStringLiteral("angle2")).toDouble() - 180) < 1e-4);
    const quint32 center = arc.attribute(QStringLiteral("center")).toUInt();
    QVERIFY(center != 3);
    QVERIFY(same(f.pos(center), rotated(QPointF(0, 15), QPointF(11, 20), -10)));
    QCOMPARE(f.xy(3), QStringLiteral("11;20"));

    // The elliptical arc turns with its centre.
    QVERIFY(qAbs(f.element(16).attribute(QStringLiteral("rotationAngle")).toDouble() - 5) < 1e-4);
    QCOMPARE(f.element(16).attribute(QStringLiteral("angle1")), QStringLiteral("0"));
    QVERIFY(same(f.pos(6), rotated(QPointF(0, 15), QPointF(0, 30), -10)));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::hingeCurveStaysRigid() const
{
    // In the half plane fixture curve 33 runs from the pivot to the underarm.
    Fixture f;
    const QVector<QPointF> before = sample(f, f.element(33), 20);
    QVERIFY(f.apply(halfPlaneRequest(25)));
    const QVector<QPointF> after = sample(f, f.element(33), 20);
    for (int i = 0; i < before.size(); ++i)
    {
        QVERIFY(same(after.at(i), rotated(QPointF(19, 15), before.at(i), 25), 1e-3));
    }
    QCOMPARE(f.element(33).attribute(QStringLiteral("point1")), QStringLiteral("10"));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::oldPositionIsLeftAlone() const
{
    // A second step must not take the hidden copies of the first one for pattern.
    Fixture f;
    QVERIFY(f.apply(dartRequest(15)));
    const QSet<quint32> copies = f.members(PivotCut::groupOldPosition());
    QString xml;
    QTextStream stream(&xml);
    for (quint32 id : copies)
    {
        f.element(id).save(stream, 0);
    }
    const PivotCutInfo info = PivotCut::analyse(f.calc, dartRequest(5));
    QVERIFY(info.valid);
    for (quint32 id : info.region)
    {
        QVERIFY(!copies.contains(id));
    }
    QVERIFY(f.apply(dartRequest(5)));
    QString after;
    QTextStream afterStream(&after);
    for (quint32 id : copies)
    {
        f.element(id).save(afterStream, 0);
    }
    QCOMPARE(after, xml);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::secondCutExtendsGroups() const
{
    Fixture f;
    QVERIFY(f.apply(dartRequest(15)));
    const int rotated = f.members(PivotCut::groupRotated()).size();
    const int old = f.members(PivotCut::groupOldPosition()).size();
    QVERIFY(f.apply(halfPlaneRequest(10)));

    int groups = 0;
    const QDomElement all = f.block.firstChildElement(QStringLiteral("groups"));
    for (QDomElement g = all.firstChildElement(); !g.isNull(); g = g.nextSiblingElement())
    {
        ++groups;
    }
    QCOMPARE(groups, 5); // the user's and the four of the folder
    QVERIFY(f.members(PivotCut::groupRotated()).size() > rotated);
    QVERIFY(f.members(PivotCut::groupOldPosition()).size() > old);
    QCOMPARE(f.members(PivotCut::groupScissors()).size(), 2);
    QCOMPARE(f.members(PivotCut::groupPivot()), (QSet<quint32>{1, 10}));
    QCOMPARE(f.group(PivotCut::groupOldPosition()).attribute(QStringLiteral("visible")), QStringLiteral("false"));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::errorsChangeNothing() const
{
    Fixture f;
    const QString before = f.doc.toString();
    QVector<PivotCutRequest> bad;
    PivotCutRequest r = dartRequest();
    r.pivot = 999;
    bad.append(r);
    r = dartRequest();
    r.cutPoint = 1; // the pivot itself
    bad.append(r);
    r = dartRequest();
    r.cutPoint = 0; // neither a point nor an object
    bad.append(r);
    r = dartRequest();
    r.sidePoint = 10; // on the cut line: no side
    bad.append(r);
    r = dartRequest();
    r.sidePoint = 0;
    bad.append(r);
    r = dartRequest();
    r.cutPoint = 0;
    r.cutObject = 5; // a point is no edge
    bad.append(r);
    r = dartRequest();
    r.selection = {1}; // only the pivot: nothing to turn
    bad.append(r);
    for (const PivotCutRequest &request : qAsConst(bad))
    {
        QVERIFY(!PivotCut::analyse(f.calc, request).valid);
        QString error;
        QVERIFY(!f.apply(request, &error));
        QVERIFY(!error.isEmpty());
        QCOMPARE(f.doc.toString(), before);
    }
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::snapAnglesPutLegOnLines() const
{
    Fixture f;
    const PivotCutInfo info = PivotCut::analyse(f.calc, dartRequest());
    // Lines through the pivot: the other leg (100), the bust line (180 and 0); the leg itself is at 80.
    QVector<qreal> expected{20, 100, -80};
    QCOMPARE(info.snapAngles.size(), expected.size());
    for (qreal angle : expected)
    {
        bool found = false;
        for (qreal snap : info.snapAngles)
        {
            found = found || qAbs(snap - angle) < 1e-4;
        }
        QVERIFY2(found, qPrintable(QString::number(angle)));
    }
    QVERIFY(qAbs(PivotCut::snapped(19.2, info.snapAngles, 1.5) - 20) < 1e-4);
    QVERIFY(qAbs(PivotCut::snapped(21.4, info.snapAngles, 1.5) - 20) < 1e-4);
    QCOMPARE(PivotCut::snapped(17.0, info.snapAngles, 1.5), 17.0);
    QCOMPARE(PivotCut::snapped(17.0, {}, 1.5), 17.0);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::clearFolderMarksRemovesCopies() const
{
    Fixture f;
    QVERIFY(f.apply(dartRequest(15)));
    const QSet<quint32> copies = f.members(PivotCut::groupOldPosition());
    const int pointsBefore = f.pointIds().size();
    QVERIFY(PivotCut::clearFolderMarks(f.block));
    f.calc = f.block.firstChildElement(QStringLiteral("calculation"));
    for (quint32 id : copies)
    {
        QVERIFY(f.element(id).isNull());
    }
    QCOMPARE(f.pointIds().size(), pointsBefore - 5);
    for (const QString &name : {PivotCut::groupRotated(), PivotCut::groupOldPosition(), PivotCut::groupPivot()})
    {
        QVERIFY(f.group(name).isNull());
    }
    // The cut line is pattern now (the new dart leg); only its mark goes.
    QVERIFY(f.group(PivotCut::groupScissors()).isNull());
    QCOMPARE(f.lines(1, 10).size(), 1);
    QCOMPARE(f.members(QStringLiteral("mine")), (QSet<quint32>{22}));
    QVERIFY(!PivotCut::clearFolderMarks(f.block));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::idsAndOrderStayValid() const
{
    QVector<QPair<const char *, PivotCutRequest>> cases;
    cases.append({bodice, dartRequest(15)});
    cases.append({bodice, halfPlaneRequest(10)});
    PivotCutRequest onCurve;
    onCurve.pivot = 1;
    onCurve.cutObject = 31;
    onCurve.cutPos = QPointF(2, 10);
    onCurve.sidePoint = 2;
    onCurve.angle = -20;
    cases.append({bodice, onCurve});
    PivotCutRequest path;
    path.pivot = 5;
    path.cutObject = 10;
    path.cutPos = QPointF(11.2, 15);
    path.sidePoint = 4;
    path.angle = -15;
    cases.append({pathBlock, path});
    path.cutObject = 0;
    path.cutPoint = 3;
    cases.append({pathBlock, path});

    // Files written by the program mix points and lines: here the hem 7-8 stands before the point M that lies on
    // it and where the cut ends, and before the pivot.
    QString mixed = QString::fromUtf8(bodice);
    const QString hem = QStringLiteral("<line id=\"28\" firstPoint=\"7\" secondPoint=\"15\" lineType=\"solidLine\" "
                                       "lineColor=\"black\"/>");
    QVERIFY(mixed.contains(hem));
    mixed.remove(hem);
    mixed.remove(QStringLiteral("<line id=\"29\" firstPoint=\"15\" secondPoint=\"8\" lineType=\"solidLine\" "
                                "lineColor=\"black\"/>"));
    mixed.replace(QStringLiteral("<point id=\"9\""),
                  QStringLiteral("<line id=\"28\" firstPoint=\"7\" secondPoint=\"8\" lineType=\"solidLine\" "
                                 "lineColor=\"black\"/><point id=\"9\""));
    const QByteArray mixedBytes = mixed.toUtf8();
    cases.append({mixedBytes.constData(), halfPlaneRequest(10)});

    // The lines chosen one by one, with a rest that goes, and with one that stays: the ends stand last in the file.
    PivotCutRequest chosen;
    chosen.pivot = 1;
    chosen.cutPoint = 10;
    chosen.angle = 20;
    chosen.edges = {{32, QPointF(18, 13)}, {25, QPointF(15, 9.08)}, {21, QPointF(11, 14)}};
    cases.append({bodice, chosen});
    QString outside = QString::fromUtf8(bodice);
    outside.replace(QStringLiteral("<point id=\"11\""),
                    QStringLiteral("<point id=\"40\" name=\"Out\" type=\"single\" x=\"19.774867\" y=\"10.545308\"/>"
                                   "<line id=\"25\" firstPoint=\"3\" secondPoint=\"40\"/><point id=\"11\""));
    outside.remove(QStringLiteral("<line id=\"25\" firstPoint=\"3\" secondPoint=\"5\" lineType=\"solidLine\" "
                                  "lineColor=\"black\"/>"));
    const QByteArray outsideBytes = outside.toUtf8();
    cases.append({outsideBytes.constData(), chosen});

    for (const auto &c : qAsConst(cases))
    {
        Fixture f(c.first);
        QVERIFY(f.apply(c.second));
        QSet<QString> ids;
        QSet<QString> names;
        QSet<QString> points;
        const QStringList references{QStringLiteral("firstPoint"), QStringLiteral("secondPoint"),
                                     QStringLiteral("point1"), QStringLiteral("point4"), QStringLiteral("center"),
                                     QStringLiteral("pSpline")};
        for (QDomElement e = f.calc.firstChildElement(); !e.isNull(); e = e.nextSiblingElement())
        {
            const QString id = e.attribute(QStringLiteral("id"));
            QVERIFY2(!ids.contains(id), qPrintable(id));
            ids.insert(id);
            if (e.tagName() == QLatin1String("point"))
            {
                QCOMPARE(e.attribute(QStringLiteral("type")), QStringLiteral("single"));
                QVERIFY(!names.contains(e.attribute(QStringLiteral("name"))));
                names.insert(e.attribute(QStringLiteral("name")));
                points.insert(id);
                continue;
            }
            QVector<QDomElement> holders{e};
            for (QDomElement child = e.firstChildElement(); !child.isNull(); child = child.nextSiblingElement())
            {
                holders.append(child);
            }
            for (const QDomElement &holder : qAsConst(holders))
            {
                for (const QString &reference : references)
                {
                    if (holder.hasAttribute(reference))
                    {
                        // A point must stand before what uses it: the file is read from top to bottom.
                        QVERIFY2(points.contains(holder.attribute(reference)), qPrintable(id));
                    }
                }
            }
        }
        const QDomElement groups = f.block.firstChildElement(QStringLiteral("groups"));
        for (QDomElement g = groups.firstChildElement(); !g.isNull(); g = g.nextSiblingElement())
        {
            QVERIFY(!ids.contains(g.attribute(QStringLiteral("id"))));
            ids.insert(g.attribute(QStringLiteral("id")));
            for (QDomElement item = g.firstChildElement(); !item.isNull(); item = item.nextSiblingElement())
            {
                QVERIFY(ids.contains(item.attribute(QStringLiteral("object"))));
            }
        }
        QVERIFY(FreeBlock::isFree(f.calc));
    }
}

namespace
{
// The bodice again, with what a real block has around it: a back piece that lies in the wedge of the cut, tied to
// the front by a helper line only; a mark inside the front; a point outside of it that belongs to nothing.
QByteArray blockWithNeighbours()
{
    QString xml = QString::fromUtf8(bodice);
    xml.replace(QStringLiteral("<line id=\"20\""),
                QStringLiteral("<point id=\"40\" name=\"R1\" type=\"single\" x=\"24\" y=\"2\"/>"
                               "<point id=\"41\" name=\"R2\" type=\"single\" x=\"30\" y=\"2\"/>"
                               "<point id=\"42\" name=\"R3\" type=\"single\" x=\"30\" y=\"8\"/>"
                               "<point id=\"43\" name=\"R4\" type=\"single\" x=\"24\" y=\"8\"/>"
                               "<point id=\"44\" name=\"Mark\" type=\"single\" x=\"15\" y=\"12\"/>"
                               "<point id=\"45\" name=\"Far\" type=\"single\" x=\"26\" y=\"5\"/>"
                               "<line id=\"50\" firstPoint=\"40\" secondPoint=\"41\" lineType=\"solidLine\"/>"
                               "<line id=\"51\" firstPoint=\"41\" secondPoint=\"42\" lineType=\"solidLine\"/>"
                               "<line id=\"52\" firstPoint=\"42\" secondPoint=\"43\" lineType=\"solidLine\"/>"
                               "<line id=\"53\" firstPoint=\"43\" secondPoint=\"40\" lineType=\"solidLine\"/>"
                               "<line id=\"54\" firstPoint=\"5\" secondPoint=\"43\" lineType=\"dashLine\"/>"
                               "<line id=\"20\""));
    return xml.toUtf8();
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::otherPieceInTheWedgeStays() const
{
    const QByteArray xml = blockWithNeighbours();
    Fixture f(xml.constData());
    // All of them lie between the cut and the dart leg as seen from the apex.
    for (quint32 id : {40, 41, 42, 43, 44, 45})
    {
        const qreal angle = QLineF(QPointF(10, 20), f.pos(id)).angle();
        QVERIFY2(angle > cutAngle && angle < 80, qPrintable(QString::number(id)));
    }
    const PivotCutInfo info = PivotCut::analyse(f.calc, dartRequest());
    QVERIFY(info.valid);
    QSet<quint32> region;
    for (quint32 id : info.region)
    {
        region.insert(id);
    }
    // The mark inside the front rotates with it; the other piece and the stray point do not.
    QCOMPARE(region, (QSet<quint32>{3, 5, 11, 44}));

    QVERIFY(f.apply(dartRequest(15)));
    for (quint32 id : {40, 41, 42, 43, 45})
    {
        Fixture original(xml.constData());
        QCOMPARE(f.xy(id), original.xy(id));
    }
    QVERIFY(same(f.pos(44), rotated(QPointF(10, 20), QPointF(15, 12), 15)));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::helperOutlineCountsWhenThereIsNoOther() const
{
    // A block drawn in dashed lines only still rotates as a whole side.
    QString xml = QString::fromUtf8(bodice);
    xml.replace(QStringLiteral("solidLine"), QStringLiteral("dashLine"));
    const QByteArray bytes = xml.toUtf8();
    Fixture f(bytes.constData());
    const PivotCutInfo info = PivotCut::analyse(f.calc, dartRequest());
    QVERIFY(info.valid);
    QSet<quint32> region;
    for (quint32 id : info.region)
    {
        region.insert(id);
    }
    QCOMPARE(region, (QSet<quint32>{3, 5, 11}));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::pickFindsPointThenCurve() const
{
    Fixture f;
    // A point wins over the lines that end in it.
    PivotCutPick pick = PivotCut::pick(f.calc, QPointF(10.2, 19.9), 0.5);
    QCOMPARE(pick.point, quint32(1));
    QCOMPARE(pick.pos, QPointF(10, 20));
    // Of two points in reach the nearer one.
    pick = PivotCut::pick(f.calc, QPointF(19.1, 19.9), 1.0);
    QCOMPARE(pick.point, quint32(14));
    // On a line.
    pick = PivotCut::pick(f.calc, QPointF(6, 40.2), 0.5);
    QCOMPARE(pick.point, quint32(0));
    QCOMPARE(pick.object, quint32(29));
    QVERIFY(same(pick.pos, QPointF(6, 40)));
    // On a curve.
    const QVector<QPointF> neckline = sample(f, f.element(31), 100);
    pick = PivotCut::pick(f.calc, neckline.at(40) + QPointF(0.1, 0.1), 0.5);
    QCOMPARE(pick.object, quint32(31));
    QVERIFY(distance(pick.pos, neckline) < 0.02);
    // Nothing in reach.
    pick = PivotCut::pick(f.calc, QPointF(5, 30), 0.5);
    QCOMPARE(pick.point, quint32(0));
    QCOMPARE(pick.object, quint32(0));
    // The hidden copies of an earlier step can't be clicked.
    QVERIFY(f.apply(dartRequest(15)));
    pick = PivotCut::pick(f.calc, QPointF(18, 10), 0.3); // where S was
    QCOMPARE(pick.point, quint32(0));
    QCOMPARE(pick.object, quint32(0));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::clicksBuildTheRequest() const
{
    Fixture f;
    PivotCutClicks clicks;
    QCOMPARE(clicks.step(), PivotCutClicks::Step::Pivot);
    QVERIFY(clicks.prompt().contains(QStringLiteral("pivot")));
    QString message;

    QVERIFY(clicks.click(f.calc, PivotCut::pick(f.calc, QPointF(10, 20), 0.5), &message));
    QCOMPARE(clicks.step(), PivotCutClicks::Step::Cut);
    QCOMPARE(clicks.pivotPos(), QPointF(10, 20));
    QVERIFY(clicks.prompt().contains(QStringLiteral("cut")));

    QVERIFY(clicks.click(f.calc, PivotCut::pick(f.calc, QPointF(19, 15), 0.5), &message));
    QCOMPARE(clicks.step(), PivotCutClicks::Step::Side);
    QCOMPARE(clicks.cutPos(), QPointF(19, 15));

    QVERIFY(clicks.click(f.calc, PivotCut::pick(f.calc, QPointF(12.083778, 8.182307), 0.5), &message));
    QCOMPARE(clicks.step(), PivotCutClicks::Step::Adjust);
    QCOMPARE(clicks.request().pivot, quint32(1));
    QCOMPARE(clicks.request().cutPoint, quint32(10));
    QCOMPARE(clicks.request().cutObject, quint32(0));
    QCOMPARE(clicks.request().sidePoint, quint32(3));
    QVERIFY(PivotCut::analyse(f.calc, clicks.request()).isDart);

    // A cut on a curve, and the part chosen by one of its lines: the shoulder 4-2, clicked near 4.
    clicks.reset();
    QCOMPARE(clicks.step(), PivotCutClicks::Step::Pivot);
    QVERIFY(clicks.click(f.calc, PivotCut::pick(f.calc, QPointF(10, 20), 0.5), &message));
    const QVector<QPointF> neckline = sample(f, f.element(31), 100);
    QVERIFY(clicks.click(f.calc, PivotCut::pick(f.calc, neckline.at(45), 0.5), &message));
    QCOMPARE(clicks.request().cutPoint, quint32(0));
    QCOMPARE(clicks.request().cutObject, quint32(31));
    QVERIFY(same(clicks.request().cutPos, neckline.at(45), 0.02));
    QVERIFY(clicks.click(f.calc, PivotCut::pick(f.calc, QPointF(5, 8.05), 0.3), &message));
    QCOMPARE(clicks.step(), PivotCutClicks::Step::Adjust);
    QCOMPARE(clicks.request().sidePoint, quint32(4));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::badClicksStayAtTheirStep() const
{
    Fixture f;
    PivotCutClicks clicks;
    QString message;
    // The pivot must be a point.
    QVERIFY(!clicks.click(f.calc, PivotCut::pick(f.calc, QPointF(6, 40), 0.5), &message));
    QVERIFY(!message.isEmpty());
    QCOMPARE(clicks.step(), PivotCutClicks::Step::Pivot);
    QVERIFY(clicks.click(f.calc, PivotCut::pick(f.calc, QPointF(10, 20), 0.5), &message));
    // The cut can't be nothing, and not the pivot.
    message.clear();
    QVERIFY(!clicks.click(f.calc, PivotCut::pick(f.calc, QPointF(5, 30), 0.5), &message));
    QVERIFY(!message.isEmpty());
    QVERIFY(!clicks.click(f.calc, PivotCut::pick(f.calc, QPointF(10, 20), 0.5), &message));
    QCOMPARE(clicks.step(), PivotCutClicks::Step::Cut);
    QVERIFY(clicks.click(f.calc, PivotCut::pick(f.calc, QPointF(19, 15), 0.5), &message));
    // The part can't be the pivot, the cut point, or nothing.
    for (const QPointF &place : {QPointF(10, 20), QPointF(19, 15), QPointF(5, 30)})
    {
        message.clear();
        QVERIFY(!clicks.click(f.calc, PivotCut::pick(f.calc, place, 0.5), &message));
        QVERIFY(!message.isEmpty());
        QCOMPARE(clicks.step(), PivotCutClicks::Step::Side);
    }
    QCOMPARE(clicks.request().sidePoint, quint32(0));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::dragTurnsAndSnaps() const
{
    const QPointF pivot(10, 20);
    const QPointF press(20, 20); // at 0 degrees
    const QVector<qreal> snaps{20, 100, -80};
    // Up on the screen is counter-clockwise: positive.
    const QPointF at30 = pivot + QLineF::fromPolar(7, 30).p2();
    QVERIFY(qAbs(PivotCutClicks::dragAngle(pivot, press, at30, 0, snaps, true) - 30) < 1e-9);
    QVERIFY(qAbs(PivotCutClicks::dragAngle(pivot, press, at30, 5, snaps, true) - 35) < 1e-9);
    // Close to "dart closed" it catches, with Alt it does not.
    const QPointF at19 = pivot + QLineF::fromPolar(7, 19).p2();
    QVERIFY(qAbs(PivotCutClicks::dragAngle(pivot, press, at19, 0, snaps, true) - 20) < 1e-9);
    QVERIFY(qAbs(PivotCutClicks::dragAngle(pivot, press, at19, 0, snaps, false) - 19) < 1e-9);
    // Back to where it was catches too.
    const QPointF at1 = pivot + QLineF::fromPolar(7, 359).p2();
    QCOMPARE(PivotCutClicks::dragAngle(pivot, press, at1, 0, snaps, true), 0.0);
    // Across the 0 / 360 seam the turn stays small.
    const QPointF below = pivot + QLineF::fromPolar(7, 350).p2();
    QVERIFY(qAbs(PivotCutClicks::dragAngle(pivot, pivot + QLineF::fromPolar(7, 10).p2(), below, 0, {}, true) + 20)
            < 1e-9);
    // A press on the pivot can't turn anything.
    QCOMPARE(PivotCutClicks::dragAngle(pivot, pivot, at30, 12, snaps, true), 12.0);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::previewShowsTheRotatedOutline() const
{
    Fixture f;
    const QString before = f.doc.toString();
    const PivotCutPreview preview = PivotCut::preview(f.block, dartRequest(15));
    QCOMPARE(f.doc.toString(), before); // looking changes nothing
    QVERIFY(preview.valid);
    const QPointF pivot(10, 20);
    QCOMPARE(preview.cut, QLineF(pivot, QPointF(19, 15)));
    QVERIFY(same(preview.opened.p1(), pivot));
    QVERIFY(same(preview.opened.p2(), rotated(pivot, QPointF(19, 15), 15)));
    // The shoulder line 3-5 is in it, at its new place.
    bool shoulder = false;
    for (const QPolygonF &line : preview.rotated)
    {
        QVERIFY(line.size() >= 2);
        shoulder = shoulder || (line.size() == 2 && same(line.first(), rotated(pivot, QPointF(12.083778, 8.182307), 15))
                                && same(line.last(), rotated(pivot, QPointF(18, 10), 15)));
    }
    QVERIFY(shoulder);
    QCOMPARE(preview.rotated.size(), 5); // shoulder, leg, armhole curve, half of the helper, the edge of the opening
    QVERIFY(!PivotCut::preview(f.block, PivotCutRequest()).valid);
}

namespace
{
/** The bodice with @p extra elements in front of the first line, and with each pair of @p changes replaced. */
QByteArray bodiceWith(const QString &extra, const QVector<QPair<QString, QString>> &changes = {})
{
    QString xml = QString::fromUtf8(bodice);
    for (const QPair<QString, QString> &change : changes)
    {
        Q_ASSERT(xml.contains(change.first));
        xml.replace(change.first, change.second);
    }
    xml.replace(QStringLiteral("<line id=\"20\""), extra + QStringLiteral("<line id=\"20\""));
    return xml.toUtf8();
}

const QString shoulder = QStringLiteral("<line id=\"25\" firstPoint=\"3\" secondPoint=\"5\"");
const QString shoulderTo40 = QStringLiteral("<line id=\"25\" firstPoint=\"3\" secondPoint=\"40\"");
// On the shoulder line 3-5, 1.8 beyond the point 5.
const QString point40 = QStringLiteral("<point id=\"40\" name=\"Out\" type=\"single\" x=\"19.774867\" y=\"10.545308\"/>");

/** The armhole, the shoulder and the dart leg: the part between the cut 1-10 and the leg 1-3. */
QVector<TraceEdge> armholeShoulderLeg()
{
    return {{32, QPointF(18, 13)}, {25, QPointF(15, 9.08)}, {21, QPointF(11, 14)}};
}

PivotCutRequest chosenRequest(qreal angle = 15)
{
    PivotCutRequest request;
    request.pivot = 1;
    request.cutPoint = 10;
    request.edges = armholeShoulderLeg();
    request.angle = angle;
    return request;
}

QString text(const QDomElement &e)
{
    QString result;
    QTextStream stream(&result);
    e.save(stream, 0);
    return result;
}

/** What is drawn, without ids and names: every line and curve as the places it runs through, sorted. */
QStringList drawn(const Fixture &f)
{
    QStringList list;
    const auto place = [](const QPointF &p)
    { return QStringLiteral("%1,%2").arg(qRound64(p.x() * 1000)).arg(qRound64(p.y() * 1000)); };
    for (QDomElement e = f.calc.firstChildElement(); !e.isNull(); e = e.nextSiblingElement())
    {
        QStringList places;
        if (e.tagName() == QLatin1String("line"))
        {
            places << place(f.pos(e.attribute(QStringLiteral("firstPoint")).toUInt()))
                   << place(f.pos(e.attribute(QStringLiteral("secondPoint")).toUInt()));
        }
        else if (e.tagName() == QLatin1String("spline"))
        {
            for (const QPointF &p : sample(f, e, 8))
            {
                places << place(p);
            }
        }
        else
        {
            continue;
        }
        if (places.first() > places.last())
        {
            std::reverse(places.begin(), places.end());
        }
        list << e.tagName() + QLatin1Char(' ') + places.join(QLatin1Char(' '));
    }
    list.sort();
    return list;
}

/** True if an element of the calculation uses point @p id. */
bool isUsed(const Fixture &f, quint32 id)
{
    const QString wanted = QString::number(id);
    for (QDomElement e = f.calc.firstChildElement(); !e.isNull(); e = e.nextSiblingElement())
    {
        for (const QString &attribute : {QStringLiteral("firstPoint"), QStringLiteral("secondPoint"),
                                         QStringLiteral("point1"), QStringLiteral("point4"), QStringLiteral("center")})
        {
            if (e.attribute(attribute) == wanted)
            {
                return true;
            }
        }
    }
    return false;
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::chosenLinesGiveTheAutomaticCut() const
{
    Fixture chosen;
    const PivotCutInfo info = PivotCut::analyse(chosen.calc, chosenRequest());
    QVERIFY2(info.valid, qUtf8Printable(info.error));
    QVERIFY(info.isDart);
    QCOMPARE(info.otherLeg, quint32(2));
    QVERIFY(qAbs(info.closingAngle - 20) < 1e-4);
    // The opening is measured the same way.
    QVERIFY(qAbs(PivotCut::angleForOpening(chosen.calc, chosenRequest(), 2)
                 - PivotCut::angleForOpening(chosen.calc, dartRequest(), 2)) < 1e-9);

    PivotCutRequest request = chosenRequest(info.closingAngle);
    request.keepOldPosition = false;
    QVERIFY(chosen.apply(request));
    PivotCutRequest automaticRequest = dartRequest(info.closingAngle);
    automaticRequest.keepOldPosition = false;
    Fixture automatic;
    QVERIFY(automatic.apply(automaticRequest));
    QCOMPARE(drawn(chosen), drawn(automatic));
    QVERIFY(chosen.element(3).isNull()); // one with the point 2 now
    QCOMPARE(chosen.members(PivotCut::groupRotated()).size(), automatic.members(PivotCut::groupRotated()).size());
    QCOMPARE(chosen.members(PivotCut::groupPivot()), QSet<quint32>{1});
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::onlyChosenLinesRotate() const
{
    // The armhole below the cut is one line with it, the other side of the block is joined at the pivot.
    Fixture f;
    QHash<quint32, QString> before;
    for (quint32 id : {2, 4, 6, 7, 8, 9, 12, 13, 14, 15, 20, 23, 24, 26, 27, 28, 29, 30, 31, 33, 1, 10})
    {
        before.insert(id, text(f.element(id)));
    }
    QVERIFY(f.apply(chosenRequest()));
    for (auto it = before.constBegin(); it != before.constEnd(); ++it)
    {
        QCOMPARE(text(f.element(it.key())), it.value());
    }
    const QPointF pivot(10, 20);
    QVERIFY(same(f.pos(5), rotated(pivot, QPointF(18, 10), 15)));
    QVERIFY(same(f.pos(3), rotated(pivot, QPointF(12.083778, 8.182307), 15)));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::chosenLineIsTrimmedAtItsNeighbour() const
{
    // The shoulder sticks out 1.8 beyond the armhole; its end is in a group of the user.
    const QByteArray xml = bodiceWith(point40, {{shoulder, shoulderTo40},
                                                {QStringLiteral("<item object=\"22\" tool=\"22\"/>"),
                                                 QStringLiteral("<item object=\"22\" tool=\"22\"/><item object=\"40\" "
                                                                "tool=\"40\"/>")}});
    Fixture f(xml.constData());
    PivotCutRequest request = chosenRequest();
    request.keepOldPosition = false;
    QVERIFY(f.apply(request));
    // It ends exactly on the point of the armhole now, which rotated.
    const QDomElement line = f.element(25);
    QCOMPARE(line.attribute(QStringLiteral("firstPoint")), QStringLiteral("3"));
    QCOMPARE(line.attribute(QStringLiteral("secondPoint")), f.element(32).attribute(QStringLiteral("point1")));
    QVERIFY(same(f.pos(line.attribute(QStringLiteral("secondPoint")).toUInt()),
                 rotated(QPointF(10, 20), QPointF(18, 10), 15)));
    // The loose rest is gone with its end, also from the group.
    QVERIFY(f.element(40).isNull());
    QVERIFY(!f.members(QStringLiteral("mine")).contains(40));
    // Apart from that it is the cut of the plain bodice.
    Fixture plain;
    QVERIFY(plain.apply(request));
    QCOMPARE(drawn(f), drawn(plain));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::throughLineIsSplitAndTheRestStays() const
{
    // The shoulder line runs on to 40, and another line goes on from there.
    const QByteArray xml = bodiceWith(point40
                                          + QStringLiteral("<point id=\"41\" name=\"On\" type=\"single\" x=\"25\" y=\"16\"/>"
                                                           "<line id=\"50\" firstPoint=\"40\" secondPoint=\"41\"/>"),
                                      {{shoulder, shoulderTo40}});
    Fixture f(xml.constData());
    const QString other = text(f.element(50));
    PivotCutRequest request = chosenRequest();
    request.keepOldPosition = false;
    QVERIFY(f.apply(request));
    QCOMPARE(text(f.element(50)), other);
    QCOMPARE(f.xy(40), QStringLiteral("19.774867;10.545308"));
    // The rest is a line of its own from the old corner to 40.
    int rests = 0;
    for (quint32 corner : f.pointsAt(QPointF(18, 10)))
    {
        rests += static_cast<int>(f.lines(corner, 40).size());
    }
    QCOMPARE(rests, 1);
    QVERIFY(same(f.pos(f.element(25).attribute(QStringLiteral("secondPoint")).toUInt()),
                 rotated(QPointF(10, 20), QPointF(18, 10), 15)));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::restWithSomethingOnItStays_data() const
{
    QTest::addColumn<QString>("extra");
    QTest::addColumn<bool>("stays");
    QTest::newRow("nothing") << QString() << false;
    QTest::newRow("a line crosses it")
        << QStringLiteral("<point id=\"41\" name=\"a\" type=\"single\" x=\"19\" y=\"8\"/>"
                          "<point id=\"42\" name=\"b\" type=\"single\" x=\"19\" y=\"11\"/>"
                          "<line id=\"50\" firstPoint=\"41\" secondPoint=\"42\"/>") << true;
    QTest::newRow("a line ends on it")
        << QStringLiteral("<point id=\"41\" name=\"a\" type=\"single\" x=\"19\" y=\"8\"/>"
                          "<point id=\"42\" name=\"b\" type=\"single\" x=\"19\" y=\"10.307235\"/>"
                          "<line id=\"50\" firstPoint=\"41\" secondPoint=\"42\"/>") << true;
    QTest::newRow("another point at its end carries a line")
        << QStringLiteral("<point id=\"41\" name=\"a\" type=\"single\" x=\"19.774867\" y=\"10.545308\"/>"
                          "<point id=\"42\" name=\"b\" type=\"single\" x=\"25\" y=\"16\"/>"
                          "<line id=\"50\" firstPoint=\"41\" secondPoint=\"42\"/>") << true;
    QTest::newRow("the centre of an arc")
        << QStringLiteral("<arc id=\"50\" type=\"simple\" center=\"40\" radius=\"1\" angle1=\"0\" angle2=\"40\"/>") << true;
    QTest::newRow("a line lies on it")
        << QStringLiteral("<line id=\"50\" firstPoint=\"5\" secondPoint=\"40\"/>") << true;
    QTest::newRow("a line at the corner only")
        << QStringLiteral("<point id=\"41\" name=\"a\" type=\"single\" x=\"22\" y=\"4\"/>"
                          "<line id=\"50\" firstPoint=\"5\" secondPoint=\"41\"/>") << false;
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::restWithSomethingOnItStays() const
{
    QFETCH(QString, extra);
    QFETCH(bool, stays);
    const QByteArray xml = bodiceWith(point40 + extra, {{shoulder, shoulderTo40}});
    Fixture f(xml.constData());
    const QString other = text(f.element(50));
    PivotCutRequest request = chosenRequest();
    request.keepOldPosition = false;
    QVERIFY(f.apply(request));
    QCOMPARE(text(f.element(50)), other);
    QCOMPARE(!f.element(40).isNull(), stays);
    if (stays)
    {
        QCOMPARE(f.xy(40), QStringLiteral("19.774867;10.545308"));
        int rests = 0;
        for (quint32 corner : f.pointsAt(QPointF(18, 10)))
        {
            for (quint32 id : f.lines(corner, 40))
            {
                rests += id == 50 ? 0 : 1;
            }
        }
        QCOMPARE(rests, 1);
    }

    // A pattern piece or another draft block may use the end, too.
    QByteArray used = bodiceWith(point40, {{shoulder, shoulderTo40},
                                           {QStringLiteral("<modeling/>"),
                                            QStringLiteral("<modeling><point id=\"90\" idObject=\"40\" "
                                                           "type=\"modeling\"/></modeling>")}});
    Fixture g(used.constData());
    QVERIFY(g.apply(request));
    QCOMPARE(g.xy(40), QStringLiteral("19.774867;10.545308"));
    used = bodiceWith(point40, {{shoulder, shoulderTo40},
                                {QStringLiteral("</draftBlock>"),
                                 QStringLiteral("</draftBlock><draftBlock name=\"Back\"><calculation><point id=\"91\" "
                                                "type=\"endLine\" length=\"Line_L2_Out\"/></calculation>"
                                                "</draftBlock>")}});
    Fixture h(used.constData());
    QVERIFY(h.apply(request));
    QCOMPARE(h.xy(40), QStringLiteral("19.774867;10.545308"));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::restBeyondTheCutStays() const
{
    // The whole armhole is one curve, and nothing hangs on its lower end: it is still the edge of the part that stays.
    const QByteArray xml = bodiceWith(QString(),
                                      {{QStringLiteral("<line id=\"27\" firstPoint=\"6\" secondPoint=\"7\" "
                                                       "lineType=\"solidLine\" lineColor=\"black\"/>"), QString()},
                                       {QStringLiteral("point1=\"5\" point4=\"10\" angle1=\"250\" angle2=\"90\""),
                                        QStringLiteral("point1=\"5\" point4=\"6\" angle1=\"280\" angle2=\"100\"")},
                                       {QStringLiteral("<spline id=\"33\" type=\"simpleInteractive\" point1=\"10\" "
                                                       "point4=\"6\" angle1=\"270\" angle2=\"110\" length1=\"2\" "
                                                       "length2=\"2\" color=\"black\"/>"), QString()}});
    Fixture f(xml.constData());
    const QVector<QPointF> whole = sample(f, f.element(32));
    PivotCutRequest request = chosenRequest();
    request.cutPoint = 0;
    request.cutObject = 32;
    request.cutPos = whole.at(100);
    request.keepOldPosition = false;
    QVERIFY(f.apply(request));
    QCOMPARE(f.xy(6), QStringLiteral("20;22"));
    int stayed = 0;
    for (QDomElement e = f.calc.firstChildElement(QStringLiteral("spline")); !e.isNull();
         e = e.nextSiblingElement(QStringLiteral("spline")))
    {
        if (e.attribute(QStringLiteral("point4")) == QLatin1String("6"))
        {
            ++stayed;
            const QVector<QPointF> rest = sample(f, e);
            QVERIFY(same(rest.first(), whole.at(100), 1e-3));
            for (const QPointF &p : rest)
            {
                QVERIFY(distance(p, whole) < 1e-3);
            }
        }
    }
    QCOMPARE(stayed, 1);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::chosenCurveIsTrimmedInShape() const
{
    // The armhole starts above the shoulder, the shoulder sticks out: they cross like an X.
    const QByteArray xml = bodiceWith(
        point40 + QStringLiteral("<point id=\"41\" name=\"Top\" type=\"single\" x=\"17.5\" y=\"7.5\"/>"),
        {{shoulder, shoulderTo40},
         {QStringLiteral("point1=\"5\" point4=\"10\""), QStringLiteral("point1=\"41\" point4=\"10\"")}});
    Fixture f(xml.constData());
    const QVector<QPointF> whole = sample(f, f.element(32), 2000);
    const QPointF a = f.pos(3);
    const QPointF b = f.pos(40);
    PivotCutRequest request = chosenRequest();
    request.keepOldPosition = false;
    QVERIFY(f.apply(request));
    QVERIFY(f.element(40).isNull());
    QVERIFY(f.element(41).isNull());
    QVERIFY(!f.element(5).isNull()); // it was not part of the outline, and nobody asked to remove it
    const QString corner = f.element(32).attribute(QStringLiteral("point1"));
    QCOMPARE(f.element(25).attribute(QStringLiteral("secondPoint")), corner);
    const QPointF pivot(10, 20);
    const QPointF back = rotated(pivot, f.pos(corner.toUInt()), -15);
    QVERIFY(distance(back, whole) < 1e-3);
    QVERIFY(distance(back, {a, b}) < 1e-3);
    const QVector<QPointF> kept = sample(f, f.element(32));
    for (const QPointF &p : kept)
    {
        QVERIFY(distance(rotated(pivot, p, -15), whole) < 1e-3);
    }
    QVERIFY(same(rotated(pivot, kept.last(), -15), QPointF(19, 15)));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::sharedCornerIsDuplicated() const
{
    // A sleeve line that stays begins at the shoulder point.
    const QByteArray xml = bodiceWith(QStringLiteral("<point id=\"41\" name=\"a\" type=\"single\" x=\"25\" y=\"8\"/>"
                                                     "<line id=\"50\" firstPoint=\"5\" secondPoint=\"41\"/>"));
    Fixture f(xml.constData());
    const QString line = text(f.element(50));
    QVERIFY(f.apply(chosenRequest()));
    QCOMPARE(text(f.element(50)), line);
    QCOMPARE(f.xy(5), QStringLiteral("18;10"));
    QCOMPARE(f.xy(41), QStringLiteral("25;8"));
    const QString twin = f.element(25).attribute(QStringLiteral("secondPoint"));
    QVERIFY(twin != QLatin1String("5"));
    QCOMPARE(f.element(32).attribute(QStringLiteral("point1")), twin);
    QVERIFY(same(f.pos(twin.toUInt()), rotated(QPointF(10, 20), QPointF(18, 10), 15)));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::clockwiseOrNotIsTheSame() const
{
    const QByteArray xml = bodiceWith(point40, {{shoulder, shoulderTo40}});
    Fixture one(xml.constData());
    Fixture two(xml.constData());
    Fixture three(xml.constData());
    PivotCutRequest request = chosenRequest();
    QVERIFY(one.apply(request));
    std::reverse(request.edges.begin(), request.edges.end());
    QVERIFY(two.apply(request));
    QCOMPARE(two.doc.toString(), one.doc.toString());
    // Begun in the middle: shoulder, leg, and at last the armhole.
    request.edges = {armholeShoulderLeg().at(1), armholeShoulderLeg().at(2), armholeShoulderLeg().at(0)};
    PivotCutRequest open = request;
    open.edges.removeLast();
    QVERIFY(!PivotCut::analyse(three.calc, open).valid);
    // Leg and armhole are both at the cut line: it closes the gap between them.
    QVERIFY(three.apply(request));
    QCOMPARE(three.doc.toString(), one.doc.toString());
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::openChainChangesNothing() const
{
    // The shoulder ends 2 short of the armhole.
    const QByteArray xml = bodiceWith(QStringLiteral("<point id=\"40\" name=\"Short\" type=\"single\" x=\"16\" y=\"9.38\"/>"),
                                      {{shoulder, shoulderTo40}});
    Fixture f(xml.constData());
    const QString before = f.doc.toString();
    QString error;
    QVERIFY(!f.apply(chosenRequest(), &error));
    QCOMPARE(f.doc.toString(), before);
    QVERIFY2(error.contains(QStringLiteral("S–A")) && error.contains(QStringLiteral("L2–Short")), qUtf8Printable(error));
    QVERIFY(!PivotCut::preview(f.block, chosenRequest()).valid);

    // The part does not come back to the pivot, or does not begin at the cut.
    Fixture g;
    const QString plain = g.doc.toString();
    PivotCutRequest request = chosenRequest();
    request.edges.removeLast();
    QVERIFY(!g.apply(request, &error));
    QVERIFY2(error.contains(QStringLiteral("L2–S")) && error.contains(QStringLiteral("pivot")), qUtf8Printable(error));
    request = chosenRequest();
    request.edges.removeFirst();
    QVERIFY(!g.apply(request, &error));
    QVERIFY2(error.contains(QStringLiteral("L2–S")) && error.contains(QStringLiteral("cut")), qUtf8Printable(error));
    // Something that is not there any more.
    request = chosenRequest();
    request.edges[1].object = 999;
    QVERIFY(!g.apply(request, &error));
    QVERIFY(!error.isEmpty());
    // The two legs do not surround anything with the cut.
    request.edges = {{21, QPointF(11, 14)}};
    QVERIFY(!g.apply(request, &error));
    QCOMPARE(g.doc.toString(), plain);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::insideRotatesAndCrossingLinesAreSplit() const
{
    // A mark inside, a small line inside, a mark outside, a line that leaves the part through the shoulder, an arc
    // that leaves through the cut.
    const QByteArray xml = bodiceWith(QStringLiteral(
        "<point id=\"40\" name=\"In\" type=\"single\" x=\"15\" y=\"12\"/>"
        "<point id=\"41\" name=\"a\" type=\"single\" x=\"14\" y=\"13\"/>"
        "<point id=\"42\" name=\"b\" type=\"single\" x=\"15\" y=\"14\"/>"
        "<point id=\"43\" name=\"Off\" type=\"single\" x=\"15\" y=\"5\"/>"
        "<point id=\"44\" name=\"c\" type=\"single\" x=\"16\" y=\"13\"/>"
        "<point id=\"45\" name=\"d\" type=\"single\" x=\"16\" y=\"6\"/>"
        "<point id=\"46\" name=\"m\" type=\"single\" x=\"13\" y=\"18.333333\"/>"
        "<line id=\"50\" firstPoint=\"41\" secondPoint=\"42\"/>"
        "<line id=\"51\" firstPoint=\"44\" secondPoint=\"45\"/>"
        "<arc id=\"52\" type=\"simple\" center=\"46\" radius=\"1\" angle1=\"-60\" angle2=\"120\"/>"));
    Fixture f(xml.constData());
    PivotCutRequest request = chosenRequest();
    request.keepOldPosition = false;
    QVERIFY(f.apply(request));
    const QPointF pivot(10, 20);
    QVERIFY(same(f.pos(40), rotated(pivot, QPointF(15, 12), 15)));
    QVERIFY(same(f.pos(41), rotated(pivot, QPointF(14, 13), 15)));
    QVERIFY(same(f.pos(42), rotated(pivot, QPointF(15, 14), 15)));
    QCOMPARE(f.xy(43), QStringLiteral("15;5"));
    QCOMPARE(f.xy(45), QStringLiteral("16;6"));
    QVERIFY(same(f.pos(44), rotated(pivot, QPointF(16, 13), 15)));
    // The line 44-45 was split at the shoulder: at x = 16 it is at y = 9.385509.
    const QPointF cross(16, 9.385509);
    const QVector<quint32> stayed = f.pointsAt(cross, 1e-3);
    const QVector<quint32> moved = f.pointsAt(rotated(pivot, cross, 15), 1e-3);
    QCOMPARE(stayed.size(), 1);
    QCOMPARE(moved.size(), 1);
    QCOMPARE(f.lines(45, stayed.first()).size(), 1);
    QCOMPARE(f.lines(44, moved.first()).size(), 1);
    // The arc became two that together sweep as far as the one did.
    qreal sweep = 0;
    int arcs = 0;
    for (QDomElement e = f.calc.firstChildElement(QStringLiteral("arc")); !e.isNull();
         e = e.nextSiblingElement(QStringLiteral("arc")))
    {
        ++arcs;
        qreal s = std::fmod(e.attribute(QStringLiteral("angle2")).toDouble()
                                - e.attribute(QStringLiteral("angle1")).toDouble() + 720, 360.0);
        sweep += s;
    }
    QCOMPARE(arcs, 2);
    QVERIFY(qAbs(sweep - 180) < 1e-3);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::linesOnTheOutline() const
{
    // On the leg lies a second, shorter line that ends in a line inside the part: both go. On the shoulder lies one
    // that a line of the part that stays hangs on: it stays.
    const QByteArray xml = bodiceWith(QStringLiteral(
        "<point id=\"40\" name=\"a\" type=\"single\" x=\"11.736482\" y=\"10.151922\"/>"
        "<point id=\"41\" name=\"b\" type=\"single\" x=\"15\" y=\"12\"/>"
        "<point id=\"42\" name=\"c\" type=\"single\" x=\"15\" y=\"4\"/>"
        "<line id=\"50\" firstPoint=\"1\" secondPoint=\"40\"/>"
        "<line id=\"51\" firstPoint=\"40\" secondPoint=\"41\"/>"
        "<line id=\"52\" firstPoint=\"3\" secondPoint=\"5\"/>"
        "<line id=\"53\" firstPoint=\"5\" secondPoint=\"42\"/>"));
    Fixture f(xml.constData());
    QCOMPARE(PivotCut::analyse(f.calc, chosenRequest()).otherLeg, quint32(2));
    const QByteArray twice = bodiceWith(QStringLiteral("<line id=\"50\" firstPoint=\"3\" secondPoint=\"1\"/>"
                                                       "<point id=\"40\" name=\"a\" type=\"single\" x=\"12.083778\" "
                                                       "y=\"8.182307\"/><line id=\"51\" firstPoint=\"1\" "
                                                       "secondPoint=\"40\"/>"));
    Fixture g(twice.constData());
    QCOMPARE(PivotCut::analyse(g.calc, chosenRequest()).otherLeg, quint32(2));
    const QString stays = text(f.element(52));
    QVERIFY(f.apply(chosenRequest()));
    const QPointF pivot(10, 20);
    QVERIFY(same(f.pos(40), rotated(pivot, QPointF(11.736482, 10.151922), 15)));
    QVERIFY(same(f.pos(41), rotated(pivot, QPointF(15, 12), 15)));
    QCOMPARE(f.lines(1, 40).size(), 1);
    QCOMPARE(text(f.element(52)), stays);
    QCOMPARE(f.xy(3), QStringLiteral("12.083778;8.182307"));
    QCOMPARE(f.xy(5), QStringLiteral("18;10"));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::chosenPartWithoutDart() const
{
    // From the armhole down to the hem: the side seam part, as the automatic way finds it.
    PivotCutRequest request = halfPlaneRequest(10);
    request.sidePoint = 0;
    request.keepOldPosition = false;
    request.edges = {{33, QPointF(19.5, 19)}, {27, QPointF(20, 30)}, {28, QPointF(16, 40)}};
    Fixture f;
    const PivotCutInfo info = PivotCut::analyse(f.calc, request);
    QVERIFY2(info.valid, qUtf8Printable(info.error));
    QVERIFY(!info.isDart);
    QCOMPARE(info.otherLeg, quint32(0));
    QVERIFY(qAbs(PivotCut::angleForOpening(f.calc, request, 2)
                 - PivotCut::angleForOpening(f.calc, halfPlaneRequest(), 2)) < 1e-9);
    QVERIFY(f.apply(request));
    PivotCutRequest automatic = halfPlaneRequest(10);
    automatic.keepOldPosition = false;
    Fixture g;
    QVERIFY(g.apply(automatic));
    // The bust line and the helper end inside the part in both; the chosen part is the same.
    for (quint32 id : {6, 7})
    {
        QVERIFY(same(f.pos(id), g.pos(id)));
    }
    QCOMPARE(f.xy(5), g.xy(5));
    QCOMPARE(f.xy(8), g.xy(8));
    QCOMPARE(f.element(33).attribute(QStringLiteral("angle1")), g.element(33).attribute(QStringLiteral("angle1")));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::chosenCutOnCurve() const
{
    // Cut to a place on the neckline: the neckline is trimmed at the cut, its other half stays.
    Fixture f;
    const QVector<QPointF> neckline = sample(f, f.element(31), 100);
    PivotCutRequest request;
    request.pivot = 1;
    request.cutObject = 31;
    request.cutPos = neckline.at(45);
    request.edges = {{20, QPointF(9, 14)}, {26, QPointF(6, 8.1)}, {31, neckline.at(80)}};
    const PivotCutInfo info = PivotCut::analyse(f.calc, request);
    QVERIFY2(info.valid, qUtf8Printable(info.error));
    QCOMPARE(info.otherLeg, quint32(3));
    QVERIFY(qAbs(info.closingAngle + 20) < 1e-4);
    request.angle = info.closingAngle;
    request.keepOldPosition = false;
    QVERIFY(f.apply(request));
    QVERIFY(f.element(2).isNull()); // one with the point 3 now
    QCOMPARE(f.element(26).attribute(QStringLiteral("secondPoint")), QStringLiteral("3"));

    PivotCutRequest automaticRequest = request;
    automaticRequest.edges.clear();
    automaticRequest.sidePoint = 2;
    Fixture automatic;
    QVERIFY(automatic.apply(automaticRequest));
    QCOMPARE(drawn(f), drawn(automatic));
    QCOMPARE(f.xy(9), QStringLiteral("0;12"));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::chosenCopiesTheOldPosition() const
{
    const QByteArray xml = bodiceWith(point40, {{shoulder, shoulderTo40}});
    Fixture f(xml.constData());
    QVERIFY(f.apply(chosenRequest()));
    const QDomElement old = f.group(PivotCut::groupOldPosition());
    QVERIFY(!old.isNull());
    QCOMPARE(old.attribute(QStringLiteral("visible")), QStringLiteral("false"));
    // The trimmed shoulder, at the place it had.
    int shoulders = 0;
    for (quint32 id : f.members(PivotCut::groupOldPosition()))
    {
        const QDomElement e = f.element(id);
        QVERIFY(!e.isNull());
        if (e.tagName() == QLatin1String("line")
            && same(f.pos(e.attribute(QStringLiteral("firstPoint")).toUInt()), QPointF(12.083778, 8.182307))
            && same(f.pos(e.attribute(QStringLiteral("secondPoint")).toUInt()), QPointF(18, 10)))
        {
            ++shoulders;
        }
    }
    QCOMPARE(shoulders, 1);
    QVERIFY(f.members(PivotCut::groupRotated()).contains(25));
    QCOMPARE(f.members(PivotCut::groupScissors()).size(), 1);
    // A second cut in the result works: the copies are left alone. Close it again.
    PivotCutRequest second = chosenRequest(-15);
    second.edges = {{32, f.pos(f.element(32).attribute(QStringLiteral("point1")).toUInt())},
                    {25, f.pos(3)}, {21, f.pos(3)}};
    second.cutPoint = f.element(32).attribute(QStringLiteral("point4")).toUInt();
    const PivotCutInfo info = PivotCut::analyse(f.calc, second);
    QVERIFY2(info.valid, qUtf8Printable(info.error));
    QVERIFY(f.apply(second));
    QVERIFY(same(f.pos(3), QPointF(12.083778, 8.182307)));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::choiceClicksToggleAndFinish() const
{
    Fixture f;
    PivotCutClicks clicks;
    QString message;
    clicks.setChooseLines(true);
    QCOMPARE(clicks.step(), PivotCutClicks::Step::Pivot);
    QVERIFY(clicks.click(f.calc, PivotCut::pick(f.calc, QPointF(10, 20), 0.5), &message));
    QVERIFY(clicks.click(f.calc, PivotCut::pick(f.calc, QPointF(19, 15), 0.5), &message));
    QCOMPARE(clicks.step(), PivotCutClicks::Step::Choose);
    const auto choose = [&](const QPointF &at)
    { return clicks.click(f.calc, PivotCut::pick(f.calc, at, 0.5, PivotCut::Pick::Lines), &message); };
    QVERIFY(!clicks.finish(f.calc, &message)); // nothing chosen yet
    QVERIFY(!message.isEmpty());
    QCOMPARE(clicks.step(), PivotCutClicks::Step::Choose);
    // Points are not in the way of the lines: a click on the corner takes a line.
    QVERIFY(PivotCut::pick(f.calc, QPointF(18, 10), 0.5, PivotCut::Pick::Lines).object != 0);
    QVERIFY(choose(QPointF(15, 9.08)));   // shoulder
    QVERIFY(choose(QPointF(11.04, 14.1))); // leg
    QVERIFY(choose(QPointF(5, 30.0)) == false); // nothing there
    QVERIFY(choose(QPointF(6, 40)));      // the hem by mistake
    QCOMPARE(clicks.chosen().size(), 3);
    QVERIFY(choose(QPointF(5, 40)));      // and out again
    QCOMPARE(clicks.chosen().size(), 2);
    QVERIFY(!clicks.finish(f.calc, &message)); // the armhole is missing
    QVERIFY2(message.contains(QStringLiteral("L2")), qUtf8Printable(message));
    QCOMPARE(clicks.step(), PivotCutClicks::Step::Choose);
    QVERIFY(clicks.back());
    QCOMPARE(clicks.chosen().size(), 1);
    QVERIFY(clicks.back());
    QVERIFY(!clicks.back());
    for (const TraceEdge &edge : armholeShoulderLeg())
    {
        QVERIFY(choose(edge.pos));
    }
    QCOMPARE(clicks.chosen().size(), 3);
    QVERIFY2(clicks.finish(f.calc, &message), qUtf8Printable(message));
    QCOMPARE(clicks.step(), PivotCutClicks::Step::Adjust);
    QCOMPARE(clicks.request().edges.size(), 3);
    QCOMPARE(PivotCut::analyse(f.calc, clicks.request()).otherLeg, quint32(2));
    // Back from the window to the choice, which is still there.
    QVERIFY(clicks.back());
    QCOMPARE(clicks.step(), PivotCutClicks::Step::Choose);
    QCOMPARE(clicks.chosen().size(), 3);
    clicks.reset();
    QCOMPARE(clicks.step(), PivotCutClicks::Step::Pivot);
    QVERIFY(clicks.chosen().isEmpty());
    QVERIFY(clicks.chooseLines()); // the switch is a setting, not part of one cut
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::choiceCanBeSwitchedAnyTime() const
{
    Fixture f;
    PivotCutClicks clicks;
    QString message;
    QVERIFY(!clicks.chooseLines()); // the automatic way is the default
    QVERIFY(clicks.click(f.calc, PivotCut::pick(f.calc, QPointF(10, 20), 0.5), &message));
    QVERIFY(clicks.click(f.calc, PivotCut::pick(f.calc, QPointF(19, 15), 0.5), &message));
    QCOMPARE(clicks.step(), PivotCutClicks::Step::Side);
    clicks.setChooseLines(true);
    QCOMPARE(clicks.step(), PivotCutClicks::Step::Choose);
    QVERIFY(clicks.click(f.calc, PivotCut::pick(f.calc, QPointF(15, 9.08), 0.5, PivotCut::Pick::Lines), &message));
    clicks.setChooseLines(false);
    QCOMPARE(clicks.step(), PivotCutClicks::Step::Side);
    QVERIFY(clicks.click(f.calc, PivotCut::pick(f.calc, QPointF(12.083778, 8.182307), 0.5), &message));
    QCOMPARE(clicks.step(), PivotCutClicks::Step::Adjust);
    QVERIFY(clicks.request().edges.isEmpty());
    clicks.setChooseLines(true);
    QCOMPARE(clicks.step(), PivotCutClicks::Step::Choose);
    QCOMPARE(clicks.request().sidePoint, quint32(0));
}

namespace
{
/** The bodice with one curve 32 as armhole, from the shoulder 5 to the underarm 6. */
QVector<QPair<QString, QString>> oneArmhole()
{
    return {{QStringLiteral("point1=\"5\" point4=\"10\" angle1=\"250\" angle2=\"90\""),
             QStringLiteral("point1=\"5\" point4=\"6\" angle1=\"280\" angle2=\"100\"")},
            {QStringLiteral("<spline id=\"33\" type=\"simpleInteractive\" point1=\"10\" point4=\"6\" angle1=\"270\" "
                            "angle2=\"110\" length1=\"2\" length2=\"2\" color=\"black\"/>"), QString()}};
}

QString pointAt(int id, const char *name, const QPointF &p)
{
    return QStringLiteral("<point id=\"%1\" name=\"%2\" type=\"single\" x=\"%3\" y=\"%4\"/>")
        .arg(id).arg(QLatin1String(name)).arg(p.x(), 0, 'f', 6).arg(p.y(), 0, 'f', 6);
}

/** The place in the middle of that armhole, or the one @p mm beside it, on one side or (negative) on the other. */
QPointF armholePlace(qreal mm = 0)
{
    const QByteArray xml = bodiceWith(QString(), oneArmhole());
    const Fixture f(xml.constData());
    const QVector<QPointF> curve = sample(f, f.element(32));
    if (qFuzzyIsNull(mm))
    {
        return curve.at(100);
    }
    QLineF across(curve.at(100), curve.at(101));
    across.setAngle(across.angle() + (mm < 0 ? -90 : 90));
    across.setLength(0.1 * qAbs(mm));
    return across.p2();
}

/** The lines on the stretch from the pivot 1 to @p place, in pattern order. The hidden copies do not count. */
QVector<quint32> tipLines(const Fixture &f, const QPointF &place)
{
    const QSet<quint32> hidden = f.members(PivotCut::groupOldPosition());
    const QPointF tip = f.pos(1);
    QVector<quint32> ids;
    for (QDomElement e = f.calc.firstChildElement(QStringLiteral("line")); !e.isNull();
         e = e.nextSiblingElement(QStringLiteral("line")))
    {
        const quint32 id = e.attribute(QStringLiteral("id")).toUInt();
        const QPointF a = f.pos(e.attribute(QStringLiteral("firstPoint")).toUInt());
        const QPointF b = f.pos(e.attribute(QStringLiteral("secondPoint")).toUInt());
        if (!hidden.contains(id) && distance(a, {tip, place}) < 1e-3 && distance(b, {tip, place}) < 1e-3)
        {
            ids.append(id);
        }
    }
    return ids;
}

const QString drawnCut = QStringLiteral("<line id=\"70\" firstPoint=\"1\" secondPoint=\"10\" lineType=\"dotLine\" "
                                        "lineWeight=\"0.5\" lineColor=\"green\"/>");

/** The bodice with one armhole curve and the cut point 10 @p mm beside it. */
QByteArray cutBeside(qreal mm, const QString &extra = QString())
{
    QVector<QPair<QString, QString>> changes = oneArmhole();
    const QPointF at = armholePlace(mm);
    changes.append({QStringLiteral("x=\"19\" y=\"15\""),
                    QStringLiteral("x=\"%1\" y=\"%2\"").arg(at.x(), 0, 'f', 6).arg(at.y(), 0, 'f', 6)});
    return bodiceWith(extra, changes);
}

QVector<TraceEdge> withCutLine(int at)
{
    QVector<TraceEdge> edges = armholeShoulderLeg();
    const QPointF cut = armholePlace(0.42);
    edges.insert(at, {70, QPointF(10, 20) + (cut - QPointF(10, 20)) * 0.4});
    return edges;
}

const QPointF tip(10, 20);
const QPointF stayingLeg(7.916222, 8.182307);
const QPointF turningLeg(12.083778, 8.182307);

/** Every point must stand before what hangs on it. */
bool orderIsValid(const Fixture &f)
{
    QSet<QString> read;
    for (QDomElement e = f.calc.firstChildElement(); !e.isNull(); e = e.nextSiblingElement())
    {
        for (const char *end : {"firstPoint", "secondPoint", "point1", "point4"})
        {
            const QString id = e.attribute(QLatin1String(end));
            if (!id.isEmpty() && !read.contains(id))
            {
                return false;
            }
        }
        read.insert(e.attribute(QStringLiteral("id")));
    }
    return true;
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::cutBesideTheEdgeIsClosed_data() const
{
    QTest::addColumn<qreal>("mm");
    QTest::addColumn<bool>("choose");
    for (qreal mm : {0.42, -0.42, 0.013, -0.95, 0.95})
    {
        for (bool choose : {true, false})
        {
            QTest::newRow(qPrintable(QStringLiteral("%1 mm, %2").arg(mm).arg(choose ? QStringLiteral("chosen")
                                                                                    : QStringLiteral("automatic"))))
                << mm << choose;
        }
    }
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::cutBesideTheEdgeIsClosed() const
{
    QFETCH(qreal, mm);
    QFETCH(bool, choose);
    // The cut point lies beside the armhole, with a line from the tip to it.
    const QByteArray xml = cutBeside(mm, drawnCut);
    Fixture f(xml.constData());
    const QVector<QPointF> whole = sample(f, f.element(32), 2000);
    PivotCutRequest request = choose ? chosenRequest(15) : dartRequest(15);
    if (choose)
    {
        request.edges = withCutLine(3);
    }
    const PivotCutInfo info = PivotCut::analyse(f.calc, request);
    QVERIFY2(info.valid, qUtf8Printable(info.error));
    QCOMPARE(info.otherLeg, quint32(2));
    QVERIFY(qAbs(info.closingAngle - 20) < 1e-4);
    request.keepOldPosition = false;
    QVERIFY(f.apply(request));
    QVERIFY(orderIsValid(f));

    // The point came to the curve, the curve is the same: its lower piece stays, the upper one turned.
    QVERIFY(QLineF(f.pos(10), armholePlace(mm)).length() <= 0.1);
    QVERIFY(distance(f.pos(10), whole) < 1e-3);
    int stayed = 0;
    int turned = 0;
    quint32 twin = 0;
    for (QDomElement e = f.calc.firstChildElement(QStringLiteral("spline")); !e.isNull();
         e = e.nextSiblingElement(QStringLiteral("spline")))
    {
        if (e.attribute(QStringLiteral("id")) == QLatin1String("31"))
        {
            continue;
        }
        const bool stays = e.attribute(QStringLiteral("point4")) == QLatin1String("6");
        (stays ? stayed : turned) += 1;
        for (const QPointF &p : sample(f, e))
        {
            QVERIFY(distance(stays ? p : rotated(tip, p, -15), whole) < 1e-3);
        }
        QCOMPARE(e.attribute(QStringLiteral("point1")), stays ? QStringLiteral("10") : QStringLiteral("5"));
        twin = stays ? twin : e.attribute(QStringLiteral("point4")).toUInt();
    }
    QCOMPARE(stayed, 1);
    QCOMPARE(turned, 1);
    QVERIFY(same(f.pos(twin), rotated(tip, f.pos(10), 15)));
    // The new dart: the line that was drawn and one like it.
    QCOMPARE(tipLines(f, f.pos(10)), QVector<quint32>{70});
    QCOMPARE(f.lines(1, 10), QVector<quint32>{70});
    const QVector<quint32> other = tipLines(f, f.pos(twin));
    QCOMPARE(other.size(), 1);
    QCOMPARE(f.lines(1, twin), other);
    for (const char *look : {"lineType", "lineWeight", "lineColor"})
    {
        QCOMPARE(f.element(other.first()).attribute(QLatin1String(look)), f.element(70).attribute(QLatin1String(look)));
    }
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::otherLinesAtTheCutPointStay() const
{
    // A line that ends at the cut point, 0.42 mm beside the armhole, must not move: the edge gets a point of its own.
    const QByteArray xml = cutBeside(0.42, drawnCut + pointAt(41, "Far", QPointF(26, 14))
                                               + QStringLiteral("<line id=\"71\" firstPoint=\"10\" secondPoint=\"41\"/>"));
    for (bool choose : {true, false})
    {
        Fixture f(xml.constData());
        const QString at = f.xy(10);
        const QVector<QPointF> whole = sample(f, f.element(32), 2000);
        PivotCutRequest request = choose ? chosenRequest() : dartRequest();
        request.keepOldPosition = false;
        QVERIFY(f.apply(request));
        QVERIFY(orderIsValid(f));
        QCOMPARE(f.xy(10), at);
        QCOMPARE(f.element(71).attribute(QStringLiteral("firstPoint")), QStringLiteral("10"));
        const quint32 cut = f.element(70).attribute(QStringLiteral("secondPoint")).toUInt();
        QVERIFY(cut != 10);
        QVERIFY(distance(f.pos(cut), whole) < 1e-3);
        QCOMPARE(tipLines(f, f.pos(cut)), QVector<quint32>{70});
        QCOMPARE(tipLines(f, rotated(tip, f.pos(cut), 15)).size(), 1);
    }
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::gapsBetweenNeighboursAreClosed() const
{
    // The shoulder ends 0.6 mm short of the armhole, the leg 0.5 mm beside the tip and 0.3 mm off the shoulder.
    const QByteArray xml = bodiceWith(pointAt(40, "Sx", QPointF(17.943, 9.982)) + pointAt(41, "Px", QPointF(10.05, 20))
                                          + pointAt(42, "Lx", QPointF(12.083778, 8.212307)),
                                      {{shoulder, shoulderTo40},
                                       {QStringLiteral("<line id=\"21\" firstPoint=\"1\" secondPoint=\"3\""),
                                        QStringLiteral("<line id=\"21\" firstPoint=\"41\" secondPoint=\"42\"")}});
    Fixture f(xml.constData());
    const QVector<QPointF> armhole = sample(f, f.element(32));
    PivotCutRequest request = chosenRequest();
    request.keepOldPosition = false;
    QString error;
    QVERIFY2(f.apply(request, &error), qUtf8Printable(error));
    QVERIFY(orderIsValid(f));
    const QDomElement turnedShoulder = f.element(25);
    const QDomElement leg = f.element(21);
    const auto at = [&f](const QDomElement &e, const char *end)
    { return f.pos(e.attribute(QLatin1String(end)).toUInt()); };
    // The ends meet exactly, and the curve kept its shape.
    QVERIFY(same(at(turnedShoulder, "secondPoint"), at(f.element(32), "point1"), 2e-6));
    QVERIFY(same(at(turnedShoulder, "firstPoint"), at(leg, "secondPoint"), 2e-6));
    QCOMPARE(leg.attribute(QStringLiteral("firstPoint")), QStringLiteral("1"));
    const QVector<QPointF> after = sample(f, f.element(32));
    for (int i = 0; i < after.size(); ++i)
    {
        QVERIFY(same(rotated(tip, after.at(i), -15), armhole.at(i), 1e-3));
    }
    QCOMPARE(f.xy(1), QStringLiteral("10;20"));
    // More than 1 mm is still open.
    const QByteArray open = bodiceWith(pointAt(40, "Sx", QPointF(17.88, 9.963)), {{shoulder, shoulderTo40}});
    Fixture g(open.constData());
    QVERIFY(!g.apply(request, &error));
    QVERIFY2(error.contains(QStringLiteral("Sx")), qUtf8Printable(error));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::cutLineMayBeChosenAnywhere() const
{
    const QByteArray xml = cutBeside(0.42, drawnCut);
    Fixture without(xml.constData());
    QVERIFY(without.apply(chosenRequest()));
    for (int at = 0; at <= 3; ++at)
    {
        for (bool reversed : {false, true})
        {
            Fixture f(xml.constData());
            PivotCutRequest request = chosenRequest();
            request.edges = withCutLine(at);
            if (reversed)
            {
                std::reverse(request.edges.begin(), request.edges.end());
            }
            QString error;
            QVERIFY2(f.apply(request, &error), qUtf8Printable(error));
            QCOMPARE(f.doc.toString(), without.doc.toString());
        }
    }
    // Alone it surrounds nothing.
    Fixture f(xml.constData());
    PivotCutRequest request = chosenRequest();
    request.edges = {withCutLine(0).first()};
    QString error;
    QVERIFY(!f.apply(request, &error));
    QVERIFY(!error.isEmpty());
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::shorterLineOnTheLegStandsForTheLeg() const
{
    // A second shoulder below the first, as for a seam: its leg lies on that of the dart.
    const QByteArray xml = bodiceWith(pointAt(40, "L2a", tip + (turningLeg - tip) * 0.8)
                                      + pointAt(41, "Sa", QPointF(17.6, 11.6))
                                      + QStringLiteral("<line id=\"50\" firstPoint=\"1\" secondPoint=\"40\"/>"
                                                       "<line id=\"51\" firstPoint=\"40\" secondPoint=\"41\"/>"));
    Fixture f(xml.constData());
    Fixture whole(xml.constData());
    const QString before = f.doc.toString();
    PivotCutRequest request = chosenRequest();
    QVERIFY(whole.apply(request));
    const QPointF click = tip + (turningLeg - tip) * 0.5;
    request.edges[2] = {50, click};
    QString error;
    QVERIFY2(f.apply(request, &error), qUtf8Printable(error));
    QCOMPARE(f.doc.toString(), whole.doc.toString());
    // Nothing is left at the old place, both lines are at the new one.
    QVERIFY(tipLines(f, turningLeg).isEmpty());
    QCOMPARE(tipLines(f, rotated(tip, turningLeg, 15)).size(), 2);
    QCOMPARE(f.lines(40, 41).size(), 1);
    // The line that is used is the one that is coloured, before and after the part is closed.
    Fixture g(xml.constData());
    for (bool closed : {true, false})
    {
        PivotCutRequest open = request;
        if (!closed)
        {
            open.edges = {request.edges.at(2)};
        }
        const QVector<QPolygonF> shown = PivotCut::chosenOutlines(g.calc, open);
        QCOMPARE(shown.size(), open.edges.size());
        QVERIFY(same(shown.last().first(), turningLeg) || same(shown.last().last(), turningLeg));
    }
    QCOMPARE(g.doc.toString(), before);
    // Clicking the long one as well says the same thing.
    Fixture twice(xml.constData());
    request.edges.append({21, click});
    QVERIFY2(twice.apply(request, &error), qUtf8Printable(error));
    QCOMPARE(twice.doc.toString(), whole.doc.toString());
    // A second click takes the line out, whichever of the two it finds.
    PivotCutClicks clicks;
    clicks.setChooseLines(true);
    QVERIFY(clicks.click(g.calc, PivotCut::pick(g.calc, tip, 0.5), &error));
    QVERIFY(clicks.click(g.calc, PivotCut::pick(g.calc, QPointF(19, 15), 0.5), &error));
    PivotCutPick pick;
    pick.object = 21;
    pick.pos = click;
    QVERIFY(clicks.click(g.calc, pick, &error));
    QCOMPARE(clicks.chosen().size(), 1);
    pick.object = 50;
    pick.pos = tip + (turningLeg - tip) * 0.6;
    QVERIFY(clicks.click(g.calc, pick, &error));
    QCOMPARE(clicks.chosen().size(), 0);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::secondArmholeTurnsWithTheFirst() const
{
    // The whole armhole is drawn twice, on points of its own, and cut in the middle.
    const QByteArray xml = cutBeside(0, pointAt(40, "S2", QPointF(18, 10)) + pointAt(41, "U2", QPointF(20, 22))
                                            + QStringLiteral("<spline id=\"50\" type=\"simpleInteractive\" point1=\"40\" "
                                                             "point4=\"41\" angle1=\"280\" angle2=\"100\" length1=\"2\" "
                                                             "length2=\"1.5\" color=\"blue\"/>"));
    Fixture f(xml.constData());
    const QVector<QPointF> whole = sample(f, f.element(32), 2000);
    PivotCutRequest request = chosenRequest();
    request.keepOldPosition = false;
    QVERIFY(f.apply(request));
    QVERIFY(orderIsValid(f));
    int turned = 0;
    int stayed = 0;
    for (QDomElement e = f.calc.firstChildElement(QStringLiteral("spline")); !e.isNull();
         e = e.nextSiblingElement(QStringLiteral("spline")))
    {
        if (e.attribute(QStringLiteral("color")) == QLatin1String("blue"))
        {
            const QVector<QPointF> points = sample(f, e);
            const bool stays = distance(points.at(100), whole) < 1e-3;
            QVERIFY(stays || distance(rotated(tip, points.at(100), -15), whole) < 1e-3);
            (stays ? stayed : turned) += 1;
            QVERIFY(same(points.last(), stays ? QPointF(20, 22) : rotated(tip, armholePlace(), 15), 1e-3));
        }
    }
    QCOMPARE(turned, 1);
    QCOMPARE(stayed, 1);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::chordOfTheArmholeTurnsWithIt() const
{
    // The armhole bends into the part, so its chord lies outside. It hangs on the part alone: it goes with it.
    const QByteArray bent = bodiceWith(
        pointAt(40, "Q", QPointF(15, 11))
        + QStringLiteral("<line id=\"70\" firstPoint=\"3\" secondPoint=\"5\" lineType=\"dotLine\"/>"
                         "<spline id=\"71\" type=\"pathInteractive\"><pathPoint pSpline=\"3\" angle1=\"135\" "
                         "angle2=\"315\" length1=\"0\" length2=\"1\"/><pathPoint pSpline=\"40\" angle1=\"180\" "
                         "angle2=\"0\" length1=\"1\" length2=\"1\"/><pathPoint pSpline=\"5\" angle1=\"210\" "
                         "angle2=\"30\" length1=\"1\" length2=\"0\"/></spline>"),
        {{shoulder, QStringLiteral("<line id=\"25\" firstPoint=\"4\" secondPoint=\"9\"")}});
    Fixture f(bent.constData());
    PivotCutRequest request = chosenRequest();
    request.edges[1] = {71, QPointF(15, 11)};
    request.keepOldPosition = false;
    QVERIFY(f.apply(request));
    QCOMPARE(f.lines(3, 5), QVector<quint32>{70});
    QVERIFY(same(f.pos(3), rotated(tip, turningLeg, 15)));
    QVERIFY(f.pointsAt(QPointF(18, 10)).isEmpty());
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::newDartHasTwoLegs() const
{
    // Nothing was drawn on the cut: both new legs look like the old ones, chosen or automatic.
    for (bool choose : {true, false})
    {
        Fixture f;
        QVERIFY(f.apply(choose ? chosenRequest() : dartRequest()));
        const QVector<quint32> here = tipLines(f, QPointF(19, 15));
        const QVector<quint32> there = tipLines(f, rotated(tip, QPointF(19, 15), 15));
        QCOMPARE(here.size(), 1);
        QCOMPARE(there.size(), 1);
        for (quint32 id : {here.first(), there.first()})
        {
            QCOMPARE(f.element(id).attribute(QStringLiteral("lineType")), QStringLiteral("solidLine"));
            QCOMPARE(f.element(id).attribute(QStringLiteral("lineColor")), QStringLiteral("black"));
        }
        QCOMPARE(f.members(PivotCut::groupScissors()), QSet<quint32>{here.first()});
        QVERIFY(f.members(PivotCut::groupRotated()).contains(there.first()));
    }
    // Drawn twice, and a third time beyond the edge: one line on each side is left, and the rest beyond the edge.
    const QByteArray xml = bodiceWith(
        drawnCut + pointAt(41, "B", QPointF(28, 10))
        + QStringLiteral("<line id=\"71\" firstPoint=\"10\" secondPoint=\"1\"/><line id=\"72\" firstPoint=\"41\" "
                         "secondPoint=\"1\"/>"));
    for (bool choose : {true, false})
    {
        Fixture f(xml.constData());
        QVERIFY(f.apply(choose ? chosenRequest() : dartRequest()));
        QVERIFY(orderIsValid(f));
        QCOMPARE(tipLines(f, QPointF(19, 15)), QVector<quint32>{70});
        QCOMPARE(tipLines(f, rotated(tip, QPointF(19, 15), 15)).size(), 1);
        QCOMPARE(f.lines(10, 41).size(), 1);
        QCOMPARE(f.members(PivotCut::groupScissors()), QSet<quint32>{70});
    }
    // A construction line over the tip and the edge is not the line of the cut: it stays one line.
    const QByteArray axis = bodiceWith(
        pointAt(41, "B", QPointF(28, 10)) + pointAt(42, "C", QPointF(1, 25))
        + QStringLiteral("<line id=\"71\" firstPoint=\"42\" secondPoint=\"41\" lineType=\"dashLine\"/>") + drawnCut);
    for (bool choose : {true, false})
    {
        Fixture f(axis.constData());
        QVERIFY(f.apply(choose ? chosenRequest() : dartRequest()));
        QCOMPARE(tipLines(f, QPointF(19, 15)), QVector<quint32>{70});
        QCOMPARE(f.lines(42, 41), QVector<quint32>{71});
    }
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::closedDartIsOneLine_data() const
{
    QTest::addColumn<bool>("choose");
    QTest::addColumn<qreal>("share");
    QTest::newRow("chosen, closed") << true << 1.0;
    QTest::newRow("automatic, closed") << false << 1.0;
    QTest::newRow("chosen, half") << true << 0.5;
    QTest::newRow("automatic, half") << false << 0.5;
    QTest::newRow("chosen, over") << true << 1.2;
    QTest::newRow("automatic, over") << false << 1.2;
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::closedDartIsOneLine() const
{
    QFETCH(bool, choose);
    QFETCH(qreal, share);
    // Second, lower shoulders on both sides with legs of their own.
    const QByteArray xml = bodiceWith(
        pointAt(40, "L1a", tip + (stayingLeg - tip) * 0.8) + pointAt(41, "L2a", tip + (turningLeg - tip) * 0.8)
        + pointAt(42, "Na", QPointF(4.5, 10)) + pointAt(43, "Sa", QPointF(17.6, 11.6))
        + QStringLiteral("<line id=\"50\" firstPoint=\"1\" secondPoint=\"40\"/><line id=\"51\" firstPoint=\"41\" "
                         "secondPoint=\"1\"/><line id=\"52\" firstPoint=\"42\" secondPoint=\"40\"/><line id=\"53\" "
                         "firstPoint=\"41\" secondPoint=\"43\"/>"));
    Fixture f(xml.constData());
    PivotCutRequest request = choose ? chosenRequest() : dartRequest();
    request.angle = PivotCut::analyse(f.calc, request).closingAngle * share;
    QVERIFY(f.apply(request));
    QVERIFY(orderIsValid(f));
    for (quint32 id : {25, 53, 26, 52})
    {
        QVERIFY(!f.element(id).isNull());
    }
    if (share != 1.0)
    {
        QCOMPARE(tipLines(f, stayingLeg).size(), 2);
        QCOMPARE(tipLines(f, f.pos(3)).size(), 2);
        QVERIFY(same(f.pos(3), rotated(tip, turningLeg, request.angle)));
        return;
    }
    QCOMPARE(tipLines(f, stayingLeg), QVector<quint32>{20});
    QVERIFY(f.element(3).isNull() && f.element(41).isNull());
    QCOMPARE(f.element(25).attribute(QStringLiteral("firstPoint")), QStringLiteral("2"));
    QCOMPARE(f.element(53).attribute(QStringLiteral("firstPoint")), QStringLiteral("40"));
    // The folder still knows the leg and the point of the part that rotated, and where both were.
    const QSet<quint32> turned = f.members(PivotCut::groupRotated());
    QVERIFY(turned.contains(20) && turned.contains(2) && !turned.contains(0) && !turned.contains(21) && !turned.contains(3));
    int copies = 0;
    for (quint32 id : f.members(PivotCut::groupOldPosition()))
    {
        const QDomElement e = f.element(id);
        QVERIFY(!e.isNull());
        copies += e.tagName() == QLatin1String("line")
                          && (e.attribute(QStringLiteral("firstPoint")) == QLatin1String("1")
                              || e.attribute(QStringLiteral("secondPoint")) == QLatin1String("1")) ? 1 : 0;
    }
    QCOMPARE(copies, 2);

    // Opened again at the point where the legs met: the dart is back, with one leg on each side.
    const quint32 armholeEnd = f.element(32).attribute(QStringLiteral("point4")).toUInt();
    PivotCutRequest again;
    again.pivot = 1;
    again.angle = -20;
    again.cutPoint = 2;
    again.sidePoint = 5;
    if (choose)
    {
        again.edges = {{25, f.pos(5)}, {32, f.pos(5)}, {f.lines(1, armholeEnd).first(), f.pos(armholeEnd)}};
    }
    QString error;
    QVERIFY2(f.apply(again, &error), qUtf8Printable(error));
    QVERIFY(orderIsValid(f));
    QVERIFY(same(f.pos(f.element(25).attribute(QStringLiteral("firstPoint")).toUInt()), turningLeg));
    QCOMPARE(tipLines(f, stayingLeg).size(), 1);
    QCOMPARE(tipLines(f, turningLeg).size(), 1);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::closedDartKeepsWhatIsNeeded() const
{
    // A piece uses the ends of both legs, and a dashed line joins them.
    const QByteArray piece = bodiceWith(
        QStringLiteral("<line id=\"50\" firstPoint=\"2\" secondPoint=\"3\" lineType=\"dashLine\"/>"),
        {{QStringLiteral("<modeling/>"),
          QStringLiteral("<modeling><point id=\"90\" idObject=\"3\" type=\"modeling\"/><point id=\"91\" idObject=\"2\" "
                         "type=\"modeling\"/></modeling>")}});
    for (bool choose : {true, false})
    {
        Fixture f(piece.constData());
        PivotCutRequest request = choose ? chosenRequest() : dartRequest();
        request.angle = PivotCut::analyse(f.calc, request).closingAngle;
        QVERIFY(f.apply(request));
        QVERIFY(!f.element(3).isNull());
        QVERIFY(!f.element(2).isNull());
        QCOMPARE(f.lines(1, 2), QVector<quint32>{20});
        QVERIFY(f.lines(1, 3).isEmpty());
    }
    // Another block measures the leg that rotates: this one is the line that is left, with its point.
    const QByteArray formula = bodiceWith(
        QString(), {{QStringLiteral("</draftBlock>"),
                     QStringLiteral("</draftBlock><draftBlock name=\"Back\"><calculation><point id=\"91\" type=\"endLine\" "
                                    "length=\"Line_L2_P\"/></calculation></draftBlock>")}});
    for (bool choose : {true, false})
    {
        Fixture f(formula.constData());
        PivotCutRequest request = choose ? chosenRequest() : dartRequest();
        request.angle = PivotCut::analyse(f.calc, request).closingAngle;
        QVERIFY(f.apply(request));
        QCOMPARE(tipLines(f, stayingLeg), QVector<quint32>{21});
        QCOMPARE(f.lines(1, 3), QVector<quint32>{21});
        QCOMPARE(f.element(3).attribute(QStringLiteral("name")), QStringLiteral("L2"));
    }
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::partOpensAtAClosedDart() const
{
    // The dart is closed to one line; now the part is turned back from it, with the cut still at the armhole.
    for (bool choose : {true, false})
    {
        Fixture f;
        PivotCutRequest request = choose ? chosenRequest() : dartRequest();
        request.angle = PivotCut::analyse(f.calc, request).closingAngle;
        QVERIFY(f.apply(request));
        PivotCutRequest back;
        back.pivot = 1;
        back.angle = -20;
        back.cutPoint = f.element(32).attribute(QStringLiteral("point4")).toUInt();
        back.sidePoint = 2;
        if (choose)
        {
            back.edges = {{32, f.pos(5)}, {25, f.pos(5)}, {20, f.pos(2)}};
        }
        QString error;
        QVERIFY2(f.apply(back, &error), qUtf8Printable(error));
        QVERIFY(orderIsValid(f));
        // Both sides have their leg, and the other half of the shoulder did not move.
        QCOMPARE(f.xy(4), QStringLiteral("4;8"));
        QVERIFY(same(f.pos(f.element(26).attribute(QStringLiteral("secondPoint")).toUInt()), stayingLeg));
        QVERIFY(same(f.pos(f.element(25).attribute(QStringLiteral("firstPoint")).toUInt()), turningLeg));
        QCOMPARE(tipLines(f, stayingLeg).size(), 1);
        QCOMPARE(tipLines(f, turningLeg).size(), 1);
    }
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::turningOnAddsNoThirdLeg() const
{
    // The part was turned by 8 already; turning it on from its edge of the opening leaves two legs, not three. The
    // automatic way finds a point of the seam shoulder on the closed leg that belongs to the other side: it stays.
    for (bool choose : {true, false})
    {
        Fixture f;
        QVERIFY(f.apply(choose ? chosenRequest(8) : dartRequest(8)));
        const quint32 armholeEnd = f.element(32).attribute(QStringLiteral("point4")).toUInt();
        PivotCutRequest on = choose ? chosenRequest(5) : dartRequest(5);
        on.cutPoint = armholeEnd;
        if (choose)
        {
            on.edges = {{32, f.pos(5)}, {25, f.pos(5)}, {21, f.pos(3)}};
        }
        QVERIFY(f.apply(on));
        QVERIFY(orderIsValid(f));
        const QPointF place = rotated(tip, QPointF(19, 15), 13);
        QCOMPARE(f.element(32).attribute(QStringLiteral("point4")).toUInt(), armholeEnd);
        QVERIFY(same(f.pos(armholeEnd), place));
        QCOMPARE(tipLines(f, place).size(), 1);
        QCOMPARE(tipLines(f, QPointF(19, 15)).size(), 1);
        QVERIFY(tipLines(f, rotated(tip, QPointF(19, 15), 8)).isEmpty());
        QCOMPARE(f.members(PivotCut::groupScissors()).size(), 1);
    }
    const QByteArray xml = bodiceWith(
        pointAt(40, "L1a", tip + (stayingLeg - tip) * 0.8) + pointAt(42, "Na", QPointF(4.5, 10))
        + QStringLiteral("<line id=\"50\" firstPoint=\"1\" secondPoint=\"40\"/><line id=\"52\" firstPoint=\"42\" "
                         "secondPoint=\"40\" lineType=\"solidLine\"/>"));
    Fixture f(xml.constData());
    QVERIFY(f.apply(dartRequest(20)));
    const QString at = f.xy(40);
    PivotCutRequest back = dartRequest(-10);
    back.cutPoint = f.element(32).attribute(QStringLiteral("point4")).toUInt();
    back.sidePoint = 2;
    QVERIFY(f.apply(back));
    QCOMPARE(f.xy(40), at);
    QVERIFY(same(f.pos(42), QPointF(4.5, 10)));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PivotCut::hiddenCopiesAreNoDuplicates() const
{
    // After a cut the hidden copies lie where the leg was: they are no leg, no edge and nothing to tidy up.
    Fixture f;
    QVERIFY(f.apply(chosenRequest(8)));
    const QSet<quint32> copies = f.members(PivotCut::groupOldPosition());
    QHash<quint32, QString> before;
    for (quint32 id : copies)
    {
        before.insert(id, text(f.element(id)));
    }
    PivotCutRequest back;
    back.pivot = 1;
    back.cutPoint = f.element(32).attribute(QStringLiteral("point4")).toUInt();
    back.angle = -8;
    back.edges = {{32, f.pos(5)}, {25, f.pos(5)}, {21, f.pos(3)}};
    QVERIFY(f.apply(back));
    for (quint32 id : copies)
    {
        QCOMPARE(text(f.element(id)), before.value(id));
        QVERIFY(f.members(PivotCut::groupOldPosition()).contains(id));
    }
    QCOMPARE(tipLines(f, turningLeg), QVector<quint32>{21});
}

//---------------------------------------------------------------------------------------------------------------------
/** The shoulder ends beside the armhole (0.05 mm), which runs on a little: both belong to the part that rotates. */
void TST_PivotCut::lineEndingOnACurveTakesItAlong() const
{
    QByteArray xml(bodice);
    xml.replace("<line id=\"25\" firstPoint=\"3\" secondPoint=\"5\"",
                "<point id=\"16\" name=\"S2\" type=\"single\" x=\"17.974\" y=\"11.557\"/>"
                "<point id=\"17\" name=\"S3\" type=\"single\" x=\"18.3\" y=\"13\"/>"
                "<line id=\"25\" firstPoint=\"3\" secondPoint=\"16\"");
    const int from = xml.indexOf("<spline id=\"32\"");
    xml.replace(from, xml.indexOf("/>", from) + 2 - from,
                "<spline id=\"32\" type=\"pathInteractive\" color=\"green\" penStyle=\"solidLine\">"
                "<pathPoint pSpline=\"5\" angle1=\"70\" length1=\"0\" angle2=\"250\" length2=\"1\"/>"
                "<pathPoint pSpline=\"17\" angle1=\"100\" length1=\"0.8\" angle2=\"280\" length2=\"0.6\"/>"
                "<pathPoint pSpline=\"10\" angle1=\"90\" length1=\"0.6\" angle2=\"270\" length2=\"0\"/></spline>");
    Fixture f(xml.constData());
    const QPointF end = f.pos(5);
    const QPointF shoulder = f.pos(16);
    QVERIFY(f.apply(dartRequest()));

    const QLineF was(f.pos(1), end);
    const QLineF is(f.pos(1), f.pos(5));
    QVERIFY(QLineF(end, f.pos(5)).length() > 1);
    QVERIFY(QLineF(shoulder, f.pos(16)).length() > 1);
    QVERIFY(qAbs(was.length() - is.length()) < 1e-4);
    QVERIFY(QLineF(QPointF(18.3, 13), f.pos(17)).length() > 1);
    QVERIFY(f.element(32).lastChildElement().attribute(QStringLiteral("pSpline")) != QLatin1String("10"));
    QCOMPARE(f.element(33).attribute(QStringLiteral("point1")), QStringLiteral("10"));
}

//---------------------------------------------------------------------------------------------------------------------
/**
 * Cuts a pattern file on disk, to prove the result on real data: the file written here must load in the program
 * (seamly2d --test). Skipped unless these environment variables are set:
 *   PIVOTCUT_IN, PIVOTCUT_OUT  pattern files (the input must be baked and independent)
 *   PIVOTCUT_REQUEST           e.g. "pivot=12;cutPoint=30;sidePoint=14;angle=close" or
 *                              "pivot=12;cutObject=40;x=10.5;y=3;sidePoint=14;angle=-8.5"; "angle=close*1.5" works too
 */
void TST_PivotCut::fileFromEnvironment() const
{
    const QString in = qEnvironmentVariable("PIVOTCUT_IN");
    const QString out = qEnvironmentVariable("PIVOTCUT_OUT");
    if (in.isEmpty() || out.isEmpty())
    {
        QSKIP("PIVOTCUT_IN / PIVOTCUT_OUT are not set.");
    }
    QHash<QString, QString> values;
    for (const QString &pair : qEnvironmentVariable("PIVOTCUT_REQUEST").split(QLatin1Char(';'), Qt::SkipEmptyParts))
    {
        values.insert(pair.section(QLatin1Char('='), 0, 0), pair.section(QLatin1Char('='), 1));
    }
    QFile file(in);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QDomDocument doc;
    QVERIFY(doc.setContent(&file));

    PivotCutRequest request;
    request.pivot = values.value(QStringLiteral("pivot")).toUInt();
    request.cutPoint = values.value(QStringLiteral("cutPoint")).toUInt();
    request.cutObject = values.value(QStringLiteral("cutObject")).toUInt();
    request.cutPos = QPointF(values.value(QStringLiteral("x")).toDouble(), values.value(QStringLiteral("y")).toDouble());
    request.sidePoint = values.value(QStringLiteral("sidePoint")).toUInt();
    request.keepOldPosition = values.value(QStringLiteral("old"), QStringLiteral("1")) != QLatin1String("0");

    // The block is the one that holds the pivot.
    QDomElement block;
    quint32 id = 0;
    QSet<QString> names;
    QVector<QDomElement> stack{doc.documentElement()};
    while (!stack.isEmpty())
    {
        const QDomElement e = stack.takeLast();
        for (QDomElement child = e.firstChildElement(); !child.isNull(); child = child.nextSiblingElement())
        {
            stack.append(child);
        }
        id = qMax(id, e.attribute(QStringLiteral("id")).toUInt());
        if (e.tagName() == QLatin1String("point"))
        {
            names.insert(e.attribute(QStringLiteral("name")));
            if (e.attribute(QStringLiteral("id")).toUInt() == request.pivot
                && e.parentNode().toElement().tagName() == QLatin1String("calculation"))
            {
                block = e.parentNode().parentNode().toElement();
            }
        }
    }
    QVERIFY2(!block.isNull(), "no draft block holds the pivot");
    const QDomElement calculation = block.firstChildElement(QStringLiteral("calculation"));

    const PivotCutInfo info = PivotCut::analyse(calculation, request);
    QVERIFY2(info.valid, qUtf8Printable(info.error));
    const QString angle = values.value(QStringLiteral("angle"));
    if (angle.startsWith(QLatin1String("close")))
    {
        QVERIFY2(info.otherLeg != 0, "no dart to close");
        request.angle = info.closingAngle * (angle.contains(QLatin1Char('*')) ? angle.section(QLatin1Char('*'), 1).toDouble()
                                                                             : 1.0);
    }
    else if (angle.startsWith(QLatin1String("open")))
    {
        request.angle = PivotCut::angleForOpening(calculation, request, angle.section(QLatin1Char('='), 1).toDouble());
    }
    else
    {
        request.angle = angle.toDouble();
    }
    qInfo("dart: %d, other leg: %u, closing angle: %f, angle used: %f, %d points rotate", info.isDart, info.otherLeg,
          info.closingAngle, request.angle, int(info.region.size()));

    int counter = 0;
    QString error;
    QVERIFY2(PivotCut::apply(block, request, [&id]() { return ++id; },
                             [&names, &counter]()
                             {
                                 QString name;
                                 do
                                 {
                                     name = QStringLiteral("S%1").arg(++counter);
                                 } while (names.contains(name));
                                 names.insert(name);
                                 return name;
                             },
                             &error),
             qUtf8Printable(error));
    QFile result(out);
    QVERIFY(result.open(QIODevice::WriteOnly | QIODevice::Truncate));
    result.write(doc.toByteArray(4));
}
