#include "tst_freepoint.h"

#include "../vtools/tools/drawTools/toolpoint/free_point.h"
#include "../vtools/tools/drawTools/toolpoint/toolsinglepoint/basepoint_tool.h"

#include <QDomDocument>
#include <QtTest>

namespace
{
const char *pattern = R"(<pattern><draw><draftBlock name="B1">
  <calculation>
    <point id="1" name="A" type="single" x="0" y="0" mx="0.1" my="0.2"/>
    <point id="2" name="B" type="single" x="5" y="5"/>
    <point id="3" name="C" type="endLine" basePoint="1" length="10" angle="90" lineType="solidLine" lineWeight="0.35" lineColor="black" mx="1.5" my="-2" showPointName="false"/>
    <point id="4" name="D" type="alongLine" firstPoint="1" secondPoint="2" length="2" lineType="none" lineColor="black"/>
    <point id="5" name="E" type="endLine" basePoint="3" length="4" angle="0" lineType="none" lineColor="black"/>
    <spline id="6" type="simpleInteractive" point1="1" point4="2" angle1="0" angle2="180" length1="1" length2="1" color="black"/>
    <point id="7" name="F" type="cutSpline" spline="6" length="1" lineColor="black"/>
  </calculation>
  <modeling/>
  <pieces/>
</draftBlock></draw></pattern>)";

QDomElement calculationOf(QDomDocument &doc)
{
    doc.setContent(QString::fromUtf8(pattern));
    return doc.documentElement().firstChildElement(QStringLiteral("draw"))
        .firstChildElement(QStringLiteral("draftBlock")).firstChildElement(QStringLiteral("calculation"));
}

QDomElement byId(const QDomElement &parent, const QString &id)
{
    for (QDomElement e = parent.firstChildElement(); !e.isNull(); e = e.nextSiblingElement())
    {
        if (e.attribute(QStringLiteral("id")) == id)
        {
            return e;
        }
    }
    return QDomElement();
}

QString text(const QDomNode &node)
{
    QString s;
    QTextStream stream(&s);
    node.save(stream, 0);
    return s;
}
} // namespace

TST_FreePoint::TST_FreePoint(QObject *parent)
    : QObject(parent)
{}

void TST_FreePoint::keepsIdNameAndLabel() const
{
    QDomDocument doc;
    QDomElement calc = calculationOf(doc);
    QVERIFY(FreePoint::rewrite(calc, 3, QPointF(4.5, 7.25), []() { return 100u; }));
    const QDomElement point = byId(calc, QStringLiteral("3"));
    QCOMPARE(point.tagName(), QStringLiteral("point"));
    QCOMPARE(point.attribute(QStringLiteral("type")), QStringLiteral("single"));
    QCOMPARE(point.attribute(QStringLiteral("name")), QStringLiteral("C"));
    QCOMPARE(point.attribute(QStringLiteral("mx")), QStringLiteral("1.5"));
    QCOMPARE(point.attribute(QStringLiteral("my")), QStringLiteral("-2"));
    QCOMPARE(point.attribute(QStringLiteral("showPointName")), QStringLiteral("false"));
    QCOMPARE(point.attribute(QStringLiteral("x")), QStringLiteral("4.5"));
    QCOMPARE(point.attribute(QStringLiteral("y")), QStringLiteral("7.25"));
    QVERIFY(!point.hasAttribute(QStringLiteral("basePoint")));
    QVERIFY(!point.hasAttribute(QStringLiteral("length")));
    QVERIFY(!point.hasAttribute(QStringLiteral("lineType")));
    QCOMPARE(byId(calc, QStringLiteral("5")).attribute(QStringLiteral("basePoint")), QStringLiteral("3"));
}

void TST_FreePoint::keepsVisibleLine() const
{
    QDomDocument doc;
    QDomElement calc = calculationOf(doc);
    QVERIFY(FreePoint::rewrite(calc, 3, QPointF(4.5, 7.25), []() { return 100u; }));
    const QDomElement line = byId(calc, QStringLiteral("3")).nextSiblingElement();
    QCOMPARE(line.tagName(), QStringLiteral("line"));
    QCOMPARE(line.attribute(QStringLiteral("id")), QStringLiteral("100"));
    QCOMPARE(line.attribute(QStringLiteral("firstPoint")), QStringLiteral("1"));
    QCOMPARE(line.attribute(QStringLiteral("secondPoint")), QStringLiteral("3"));
    QCOMPARE(line.attribute(QStringLiteral("lineType")), QStringLiteral("solidLine"));
    QCOMPARE(line.attribute(QStringLiteral("lineWeight")), QStringLiteral("0.35"));
    QCOMPARE(line.attribute(QStringLiteral("lineColor")), QStringLiteral("black"));
}

void TST_FreePoint::noLineWhenInvisible() const
{
    QDomDocument doc;
    QDomElement calc = calculationOf(doc);
    bool called = false;
    QVERIFY(FreePoint::rewrite(calc, 4, QPointF(1, 1), [&called]() { called = true; return 100u; }));
    QVERIFY(!called);
    QCOMPARE(byId(calc, QStringLiteral("4")).nextSiblingElement().attribute(QStringLiteral("id")), QStringLiteral("5"));
}

void TST_FreePoint::refusesExcludedTypes() const
{
    QDomDocument doc;
    QDomElement calc = calculationOf(doc);
    const QString before = text(calc);
    QVERIFY(!FreePoint::rewrite(calc, 1, QPointF(1, 1), []() { return 100u; }));
    QVERIFY(!FreePoint::rewrite(calc, 7, QPointF(1, 1), []() { return 100u; }));
    QVERIFY(!FreePoint::rewrite(calc, 99, QPointF(1, 1), []() { return 100u; }));
    QCOMPARE(text(calc), before);
}

void TST_FreePoint::undoRestoresOriginal() const
{
    QDomDocument doc;
    const QDomElement calc = calculationOf(doc);
    const QDomElement block = calc.parentNode().toElement();
    const QString original = text(block);
    const QVector<DraftBlockSwap> swaps = FreePoint::swaps(block, {{3, QPointF(4.5, 7.25)}}, []() { return 100u; });
    QCOMPARE(swaps.size(), 1);
    QCOMPARE(swaps.first().name, QStringLiteral("B1"));
    QCOMPARE(text(swaps.first().before), original);
    QCOMPARE(text(block), original); // the document itself is untouched
    const QDomElement afterCalc = swaps.first().after.firstChildElement(QStringLiteral("calculation"));
    QCOMPARE(byId(afterCalc, QStringLiteral("3")).attribute(QStringLiteral("type")), QStringLiteral("single"));
    QCOMPARE(byId(afterCalc, QStringLiteral("100")).tagName(), QStringLiteral("line"));
    QVERIFY(FreePoint::swaps(block, {{7, QPointF(1, 1)}}, []() { return 100u; }).isEmpty());
}

void TST_FreePoint::originIsFirstPoint() const
{
    QDomDocument doc;
    QDomElement calc = calculationOf(doc);
    QVERIFY(FreePoint::rewrite(calc, 3, QPointF(4.5, 7.25), []() { return 100u; }));
    QVERIFY(BasePointTool::isBlockOrigin(byId(calc, QStringLiteral("1"))));
    QVERIFY(!BasePointTool::isBlockOrigin(byId(calc, QStringLiteral("2"))));
    QVERIFY(!BasePointTool::isBlockOrigin(byId(calc, QStringLiteral("3"))));
}
