#include "tst_freeblock.h"

#include "../vtools/tools/drawTools/free_block.h"

#include <QDomDocument>
#include <QHash>
#include <QtTest>

namespace
{
const char *pattern = R"(<pattern><draw><draftBlock name="B1">
  <calculation>
    <point id="1" name="A" type="single" x="0" y="0" mx="0.1" my="0.2"/>
    <point id="2" name="B" type="single" x="5" y="5"/>
    <point id="3" name="C" type="endLine" basePoint="1" length="#len" angle="90" lineType="solidLine" lineWeight="0.35" lineColor="blue" mx="1.5" my="-2" showPointName="false"/>
    <point id="4" name="D" type="alongLine" firstPoint="1" secondPoint="2" length="2" lineType="none" lineColor="black"/>
    <spline id="6" type="simpleInteractive" point1="1" point4="2" angle1="0" angle2="180" length1="Line_A_B/3" length2="1" color="black"/>
    <point id="7" name="F" type="cutSpline" spline="6" length="1" lineColor="black"/>
    <point id="8" type="trueDarts" baseLineP1="1" baseLineP2="2" dartP1="3" dartP2="4" dartP3="7" point1="9" point2="10" name1="T1" name2="T2" mx1="0.3" my1="0.4" mx2="0.5" my2="0.6"/>
    <arc id="11" type="simple" center="1" radius="#rad" angle1="0" angle2="90" color="green" penStyle="dashLine"/>
    <point id="12" name="G" type="cutArc" arc="11" length="1" lineColor="black"/>
    <spline id="15" type="pathInteractive" color="black">
      <pathPoint pSpline="1" angle1="180" angle2="0" length1="0" length2="#h"/>
      <pathPoint pSpline="2" angle1="90" angle2="270" length1="1" length2="1"/>
      <pathPoint pSpline="3" angle1="90" angle2="270" length1="1" length2="0"/>
    </spline>
    <spline id="16" type="cubicBezier" point1="1" point2="4" point3="3" point4="2" color="red" penStyle="dashLine"/>
    <spline id="17" type="path" kCurve="1" color="black">
      <pathPoint pSpline="1" angle="10" kAsm1="1" kAsm2="1"/>
      <pathPoint pSpline="2" angle="20" kAsm1="1" kAsm2="1"/>
      <pathPoint pSpline="3" angle="30" kAsm1="1" kAsm2="1"/>
    </spline>
    <operation id="19" type="rotation" center="1" angle="45" suffix="r">
      <source><item idObject="1"/><item idObject="2"/><item idObject="6"/></source>
      <destination><item idObject="20" mx="0.7" my="0.8"/><item idObject="21" mx="1" my="1"/><item idObject="22" mx="2e+09" my="2e+09"/></destination>
    </operation>
    <operation id="29" type="moving" angle="0" length="3" suffix="m">
      <source><item idObject="6" color="red" lineType="dotLine"/></source>
      <destination><item idObject="30"/></destination>
    </operation>
    <operation id="39" type="mirrorByAxis" center="1" axisType="1" suffix="x">
      <source><item idObject="11"/></source>
      <destination><item idObject="40"/></destination>
    </operation>
  </calculation>
  <modeling><arc id="50" type="modeling" idObject="13"/></modeling>
  <pieces/>
  <groups><group id="60" name="g"><item object="20" tool="19"/><item object="9" tool="8"/><item object="3" tool="3"/></group></groups>
</draftBlock></draw></pattern>)";

class FakeGeometry : public BlockGeometry
{
public:
    QHash<quint32, QPointF>   points;
    QHash<quint32, QString>   names;
    QHash<quint32, FreeCurve> curves;
    QHash<quint32, FreeArc>   arcs;
    QHash<QString, QString>   values;
    mutable int               counter{0};

    FakeGeometry()
    {
        points = {{3, {0, -10}}, {4, {1.5, 1.5}}, {7, {2, 1}}, {9, {3, 3}}, {10, {4, 4}}, {12, {7, 7}},
                  {20, {0, 0}}, {21, {7, 0}}};
        names = {{20, QStringLiteral("Ar")}, {21, QStringLiteral("Br")}};
        FreeCurve c;
        c.nodes = {{QPointF(0, 0), 225, 45, 0, 1.5}, {QPointF(7, 0), 100, 280, 2.5, 0}};
        curves.insert(22, c);
        c.nodes = {{QPointF(3, 0), 180, 0, 0, 1}, {QPointF(8, 5), 180, 0, 1, 0}};
        curves.insert(30, c);
        c.nodes = {{QPointF(0, 0), 190, 10, 0, 1.1}, {QPointF(5, 5), 200, 20, 1.2, 0}};
        curves.insert(16, c);
        c.nodes = {{QPointF(0, 0), 190, 10, 0, 1.1}, {QPointF(5, 5), 200, 20, 1.2, 1.3}, {QPointF(0, -10), 210, 30, 1.4, 0}};
        curves.insert(17, c);
        FreeArc a;
        a.center = QPointF(0, 0);
        a.radius1 = 5;
        a.f1 = 270;
        a.f2 = 0;
        arcs.insert(40, a);
        a.f1 = 0;
        a.f2 = 30;
        arcs.insert(13, a);
        a.f1 = 30;
        a.f2 = 90;
        arcs.insert(14, a);
        values = {{QStringLiteral("Line_A_B/3"), QStringLiteral("2.357")}, {QStringLiteral("#rad"), QStringLiteral("5")},
                  {QStringLiteral("#h"), QStringLiteral("1.25")}};
    }

    bool point(quint32 id, QPointF &pos, QString &name) const override
    {
        if (!points.contains(id))
        {
            return false;
        }
        pos = points.value(id);
        name = names.value(id);
        return true;
    }
    bool curve(quint32 id, FreeCurve &curve) const override
    {
        curve = curves.value(id);
        return curves.contains(id);
    }
    bool arc(quint32 id, FreeArc &arc) const override
    {
        arc = arcs.value(id);
        return arcs.contains(id);
    }
    bool evaluate(const QDomElement &, const QString &formula, QString &number) const override
    {
        number = values.value(formula);
        return values.contains(formula);
    }
    QString newPointName() const override { return QStringLiteral("N%1").arg(++counter); }
};

struct Fixture
{
    QDomDocument doc;
    QDomElement  block;
    QDomElement  calculation;
    FakeGeometry geometry;
    quint32      next{100};

    Fixture()
    {
        doc.setContent(QString::fromUtf8(pattern));
        block = doc.documentElement().firstChildElement(QStringLiteral("draw"))
                    .firstChildElement(QStringLiteral("draftBlock"));
        calculation = block.firstChildElement(QStringLiteral("calculation"));
    }

    FreeBlock::Result run(const QSet<quint32> &used = {})
    {
        return FreeBlock::rewrite(calculation, geometry, used, [this]() { return next++; });
    }

    QDomElement byId(quint32 id) const
    {
        for (QDomElement e = calculation.firstChildElement(); !e.isNull(); e = e.nextSiblingElement())
        {
            if (e.attribute(QStringLiteral("id")).toUInt() == id)
            {
                return e;
            }
        }
        return QDomElement();
    }

    QString text() const
    {
        QString s;
        QTextStream stream(&s);
        block.save(stream, 0);
        return s;
    }
};

QString a(const QDomElement &e, const char *name)
{
    return e.attribute(QString::fromLatin1(name));
}
} // namespace

TST_FreeBlock::TST_FreeBlock(QObject *parent)
    : QObject(parent)
{}

void TST_FreeBlock::pointsBecomeSingle() const
{
    Fixture f;
    QVERIFY(f.run().changed);
    for (QDomElement e = f.calculation.firstChildElement(QStringLiteral("point")); !e.isNull();
         e = e.nextSiblingElement(QStringLiteral("point")))
    {
        QCOMPARE(a(e, "type"), QStringLiteral("single"));
        QVERIFY(e.hasAttribute(QStringLiteral("x")) && e.hasAttribute(QStringLiteral("y")));
        QVERIFY(!a(e, "name").isEmpty());
    }
    const QDomElement c = f.byId(3);
    QCOMPARE(a(c, "name"), QStringLiteral("C"));
    QCOMPARE(a(c, "x"), QStringLiteral("0"));
    QCOMPARE(a(c, "y"), QStringLiteral("-10"));
    QCOMPARE(a(c, "mx"), QStringLiteral("1.5"));
    QCOMPARE(a(c, "my"), QStringLiteral("-2"));
    QCOMPARE(a(c, "showPointName"), QStringLiteral("false"));
    QVERIFY(!c.hasAttribute(QStringLiteral("basePoint")));
    QVERIFY(!c.hasAttribute(QStringLiteral("length")));
    QCOMPARE(a(f.byId(7), "x"), QStringLiteral("2"));
    QVERIFY(FreeBlock::isFree(f.calculation));
}

void TST_FreeBlock::visibleLinesStay() const
{
    Fixture f;
    f.run();
    int lines = 0;
    for (QDomElement e = f.calculation.firstChildElement(QStringLiteral("line")); !e.isNull();
         e = e.nextSiblingElement(QStringLiteral("line")))
    {
        ++lines;
        QCOMPARE(a(e, "firstPoint"), QStringLiteral("1"));
        QCOMPARE(a(e, "secondPoint"), QStringLiteral("3"));
        QCOMPARE(a(e, "lineType"), QStringLiteral("solidLine"));
        QCOMPARE(a(e, "lineWeight"), QStringLiteral("0.35"));
        QCOMPARE(a(e, "lineColor"), QStringLiteral("blue"));
        QCOMPARE(a(e, "id"), QStringLiteral("100"));
    }
    QCOMPARE(lines, 1);
}

void TST_FreeBlock::trueDartsBecomeTwoPoints() const
{
    Fixture f;
    f.run();
    QVERIFY(f.byId(8).isNull());
    const QDomElement p1 = f.byId(9);
    const QDomElement p2 = f.byId(10);
    QCOMPARE(a(p1, "type"), QStringLiteral("single"));
    QCOMPARE(a(p1, "name"), QStringLiteral("T1"));
    QCOMPARE(a(p1, "mx"), QStringLiteral("0.3"));
    QCOMPARE(a(p1, "x"), QStringLiteral("3"));
    QCOMPARE(a(p2, "name"), QStringLiteral("T2"));
    QCOMPARE(a(p2, "my"), QStringLiteral("0.6"));
    QCOMPARE(a(p2, "y"), QStringLiteral("4"));
}

void TST_FreeBlock::cutArcHalvesKeptWhenUsed() const
{
    Fixture unused;
    unused.run();
    QVERIFY(unused.byId(13).isNull());
    QVERIFY(unused.byId(14).isNull());

    Fixture f;
    f.run({13});
    const QDomElement half = f.byId(13);
    QCOMPARE(half.tagName(), QStringLiteral("arc"));
    QCOMPARE(a(half, "type"), QStringLiteral("simple"));
    QCOMPARE(a(half, "center"), QStringLiteral("1"));
    QCOMPARE(a(half, "radius"), QStringLiteral("5"));
    QCOMPARE(a(half, "angle1"), QStringLiteral("0"));
    QCOMPARE(a(half, "angle2"), QStringLiteral("30"));
    QCOMPARE(a(half, "color"), QStringLiteral("green"));
    QCOMPARE(a(half, "penStyle"), QStringLiteral("dashLine"));
    QVERIFY(f.byId(14).isNull());
}

void TST_FreeBlock::orderKept() const
{
    Fixture f;
    f.run();
    QStringList ids;
    for (QDomElement e = f.calculation.firstChildElement(); !e.isNull(); e = e.nextSiblingElement())
    {
        ids.append(a(e, "id"));
    }
    // The line of C follows C; the two dart points stand where the dart tool stood.
    QCOMPARE(ids.mid(0, 9), QStringList({"1", "2", "3", "100", "4", "6", "7", "9", "10"}));
    QVERIFY(ids.indexOf(QStringLiteral("20")) < ids.indexOf(QStringLiteral("22")));
}

void TST_FreeBlock::alreadyFreeChangesNothing() const
{
    Fixture f;
    QVERIFY(f.run().changed);
    const QString before = f.text();
    const FreeBlock::Result again = f.run();
    QVERIFY(!again.changed);
    QVERIFY(again.error.isEmpty());
    QCOMPARE(f.text(), before);
}

void TST_FreeBlock::formulasBecomeNumbers() const
{
    Fixture f;
    f.run();
    QCOMPARE(a(f.byId(6), "length1"), QStringLiteral("2.357"));
    QCOMPARE(a(f.byId(6), "length2"), QStringLiteral("1"));
    QCOMPARE(a(f.byId(11), "radius"), QStringLiteral("5"));
    QCOMPARE(a(f.byId(15).firstChildElement(QStringLiteral("pathPoint")), "length2"), QStringLiteral("1.25"));
}

void TST_FreeBlock::olderCurvesGetHandles() const
{
    Fixture f;
    f.run();
    const QDomElement bezier = f.byId(16);
    QCOMPARE(a(bezier, "type"), QStringLiteral("simpleInteractive"));
    QCOMPARE(a(bezier, "point1"), QStringLiteral("1"));
    QCOMPARE(a(bezier, "point4"), QStringLiteral("2"));
    QCOMPARE(a(bezier, "angle1"), QStringLiteral("10"));
    QCOMPARE(a(bezier, "angle2"), QStringLiteral("200"));
    QCOMPARE(a(bezier, "length1"), QStringLiteral("1.1"));
    QCOMPARE(a(bezier, "length2"), QStringLiteral("1.2"));
    QCOMPARE(a(bezier, "color"), QStringLiteral("red"));
    QCOMPARE(a(bezier, "penStyle"), QStringLiteral("dashLine"));
    QVERIFY(!bezier.hasAttribute(QStringLiteral("point2")));

    const QDomElement path = f.byId(17);
    QCOMPARE(a(path, "type"), QStringLiteral("pathInteractive"));
    QStringList points;
    for (QDomElement child = path.firstChildElement(); !child.isNull(); child = child.nextSiblingElement())
    {
        points.append(a(child, "pSpline"));
        QVERIFY(!child.hasAttribute(QStringLiteral("kAsm1")));
    }
    QCOMPARE(points, QStringList({"1", "2", "3"}));
    QCOMPARE(a(path.lastChildElement(), "length1"), QStringLiteral("1.4"));
}

void TST_FreeBlock::unevaluableFormulaAborts() const
{
    Fixture f;
    f.geometry.values.remove(QStringLiteral("#rad"));
    const QString before = f.text();
    const FreeBlock::Result result = f.run();
    QVERIFY(!result.changed);
    QVERIFY(result.error.contains(QStringLiteral("#rad")));
    QCOMPARE(f.text(), before);
}

void TST_FreeBlock::operationBecomesObjects() const
{
    Fixture f;
    f.run();
    QVERIFY(f.calculation.firstChildElement(QStringLiteral("operation")).isNull());
    const QDomElement p = f.byId(20);
    QCOMPARE(a(p, "type"), QStringLiteral("single"));
    QCOMPARE(a(p, "name"), QStringLiteral("Ar"));
    QCOMPARE(a(p, "mx"), QStringLiteral("0.7"));
    QCOMPARE(a(f.byId(21), "x"), QStringLiteral("7"));

    const QDomElement s = f.byId(22);
    QCOMPARE(s.tagName(), QStringLiteral("spline"));
    QCOMPARE(a(s, "type"), QStringLiteral("simpleInteractive"));
    QCOMPARE(a(s, "point1"), QStringLiteral("20"));
    QCOMPARE(a(s, "point4"), QStringLiteral("21"));
    QCOMPARE(a(s, "angle1"), QStringLiteral("45"));
    QCOMPARE(a(s, "angle2"), QStringLiteral("100"));
    QCOMPARE(a(s, "length1"), QStringLiteral("1.5"));
    QCOMPARE(a(s, "length2"), QStringLiteral("2.5"));
    QCOMPARE(a(s, "color"), QStringLiteral("black"));
}

void TST_FreeBlock::missingEndPointsAreCreated() const
{
    Fixture f;
    f.run();
    const QDomElement s = f.byId(30);
    QCOMPARE(a(s, "type"), QStringLiteral("simpleInteractive"));
    const QDomElement p1 = f.byId(a(s, "point1").toUInt());
    const QDomElement p4 = f.byId(a(s, "point4").toUInt());
    QCOMPARE(a(p1, "type"), QStringLiteral("single"));
    QCOMPARE(a(p1, "x"), QStringLiteral("3"));
    QCOMPARE(a(p4, "x"), QStringLiteral("8"));
    QCOMPARE(a(p4, "y"), QStringLiteral("5"));
    QVERIFY(a(p1, "name").startsWith(QLatin1Char('N')));
    QVERIFY(a(p1, "name") != a(p4, "name"));
    QVERIFY(a(p1, "id").toUInt() >= 100);
    // The look given to the copy wins.
    QCOMPARE(a(s, "color"), QStringLiteral("red"));
    QCOMPARE(a(s, "penStyle"), QStringLiteral("dotLine"));
}

void TST_FreeBlock::arcCopyGetsCenter() const
{
    Fixture f;
    f.run();
    const QDomElement arc = f.byId(40);
    QCOMPARE(arc.tagName(), QStringLiteral("arc"));
    QCOMPARE(a(arc, "radius"), QStringLiteral("5"));
    QCOMPARE(a(arc, "angle1"), QStringLiteral("270"));
    QCOMPARE(a(arc, "angle2"), QStringLiteral("0"));
    const QDomElement center = f.byId(a(arc, "center").toUInt());
    QCOMPARE(a(center, "type"), QStringLiteral("single"));
    QCOMPARE(a(center, "x"), QStringLiteral("0"));
    QCOMPARE(a(arc, "color"), QStringLiteral("green"));
    QCOMPARE(a(arc, "penStyle"), QStringLiteral("dashLine"));
}

void TST_FreeBlock::groupsFollowTheirObjects() const
{
    Fixture f;
    f.run();
    FreeBlock::fixGroups(f.block);
    QStringList tools;
    const QDomElement group = f.block.firstChildElement(QStringLiteral("groups")).firstChildElement();
    for (QDomElement item = group.firstChildElement(); !item.isNull(); item = item.nextSiblingElement())
    {
        tools.append(a(item, "tool"));
    }
    QCOMPARE(tools, QStringList({"20", "9", "3"}));
}

void TST_FreeBlock::referencedIdsFindsPieceNodes() const
{
    Fixture f;
    const QSet<quint32> ids = FreeBlock::referencedIds(f.doc.documentElement());
    QVERIFY(ids.contains(13));
    QVERIFY(ids.contains(20));
    QVERIFY(ids.contains(11));
    QVERIFY(!ids.contains(14));
}
