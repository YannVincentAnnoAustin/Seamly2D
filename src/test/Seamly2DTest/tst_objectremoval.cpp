#include "tst_objectremoval.h"

#include "../vtools/tools/drawTools/free_geometry.h"
#include "../vtools/tools/drawTools/object_removal.h"
#include "../vwidgets/dependency_overlay.h"

#include <QDomDocument>
#include <QGraphicsPathItem>
#include <QGraphicsScene>
#include <QGraphicsSceneContextMenuEvent>
#include <QtTest>

namespace
{
/*
 * Points 1..9, lines 20.., curves 30.., arc 40. Lines 1-2, 2-3, 3-4; path 30 = 1-5-6-4; path 31 = 4-7-3;
 * simple curve 32 = 7-8; arc 40 around 9.
 */
const char *const calculationText = R"(
      <point id="1" name="A" type="single" x="0" y="0"/>
      <line id="20" firstPoint="1" secondPoint="2" lineType="solidLine"/>
      <point id="2" name="B" type="single" x="10" y="0"/>
      <point id="3" name="C" type="single" x="10" y="10"/>
      <point id="4" name="D" type="single" x="0" y="12"/>
      <point id="5" name="E" type="single" x="3" y="4"/>
      <point id="6" name="F" type="single" x="3" y="8"/>
      <point id="7" name="G" type="single" x="5" y="14"/>
      <point id="8" name="H" type="single" x="5" y="20"/>
      <point id="9" name="M" type="single" x="30" y="30"/>
      <line id="21" firstPoint="2" secondPoint="3" lineType="solidLine"/>
      <line id="22" firstPoint="3" secondPoint="4" lineType="solidLine"/>
      <spline id="30" type="pathInteractive" color="black" lineWeight="0.35" penStyle="dashLine">
        <pathPoint pSpline="1" angle1="135" angle2="315" length1="0" length2="1.5"/>
        <pathPoint pSpline="5" angle1="90" angle2="270" length1="1.5" length2="1.3"/>
        <pathPoint pSpline="6" angle1="90" angle2="270" length1="1.3" length2="1.5"/>
        <pathPoint pSpline="4" angle1="45" angle2="225" length1="1.5" length2="0"/>
      </spline>
      <spline id="31" type="pathInteractive" color="blue">
        <pathPoint pSpline="4" angle1="180" angle2="0" length1="0" length2="1"/>
        <pathPoint pSpline="7" angle1="180" angle2="0" length1="1" length2="1"/>
        <pathPoint pSpline="3" angle1="90" angle2="270" length1="1" length2="0"/>
      </spline>
      <spline id="32" type="simpleInteractive" point1="7" point4="8" angle1="270" angle2="90" length1="2" length2="2"/>
      <arc id="40" type="simple" center="9" radius="3" angle1="0" angle2="90"/>)";

QDomDocument pattern(const QString &inBlock = QString(), const QString &otherBlock = QString(),
                     const QString &extraCalculation = QString())
{
    QDomDocument doc;
    const QString text = QStringLiteral("<pattern><unit>cm</unit><draftBlock name=\"Base\"><calculation>")
                         + QString::fromUtf8(calculationText) + extraCalculation + QStringLiteral("</calculation>")
                         + (inBlock.isEmpty() ? QStringLiteral("<modeling/><pieces/><groups/>") : inBlock)
                         + QStringLiteral("</draftBlock>") + otherBlock + QStringLiteral("</pattern>");
    doc.setContent(text);
    return doc;
}

QDomElement blockOf(const QDomDocument &doc)
{
    return doc.documentElement().firstChildElement(QStringLiteral("draftBlock"));
}

QDomElement calculationOf(const QDomElement &block)
{
    return block.firstChildElement(QStringLiteral("calculation"));
}

QDomElement element(const QDomElement &block, quint32 id)
{
    for (QDomElement e = calculationOf(block).firstChildElement(); !e.isNull(); e = e.nextSiblingElement())
    {
        if (e.attribute(QStringLiteral("id")).toUInt() == id)
        {
            return e;
        }
    }
    return QDomElement();
}

QVector<quint32> idsIn(const QDomElement &block)
{
    QVector<quint32> ids;
    for (QDomElement e = calculationOf(block).firstChildElement(); !e.isNull(); e = e.nextSiblingElement())
    {
        ids.append(e.attribute(QStringLiteral("id")).toUInt());
    }
    return ids;
}

RemovalContext context(const QSet<quint32> &usedInFormulas = {})
{
    RemovalContext c;
    auto id = QSharedPointer<quint32>::create(1000);
    c.nextId = [id]() { return (*id)++; };
    c.newPointName = []() { return QStringLiteral("New"); };
    c.usedInFormulas = usedInFormulas;
    return c;
}

using Set = QSet<quint32>;
using Ids = QVector<quint32>;
using Kind = RemovalObstacle::Kind;

FreeGeo::Bezier simpleCurve(const QDomElement &block, const QDomElement &spline)
{
    const QVector<FreeGeo::Node> nodes = FreeGeo::readNodes(spline);
    const auto at = [&block](quint32 id)
    {
        const QDomElement p = element(block, id);
        return QPointF(p.attribute(QStringLiteral("x")).toDouble(), p.attribute(QStringLiteral("y")).toDouble());
    };
    const QPointF first = at(nodes.first().id);
    const QPointF last = at(nodes.last().id);
    return {first, FreeGeo::polar(first, nodes.first().l2, nodes.first().a2),
            FreeGeo::polar(last, nodes.last().l1, nodes.last().a1), last};
}

/** An object of the drawing that opens a menu. */
class MenuItem : public QGraphicsPathItem
{
public:
    MenuItem()
    {
        QPainterPath path;
        path.addRect(-5, -5, 10, 10);
        setPath(path);
        setBrush(Qt::black);
        setPen(QPen(Qt::black, 20)); // the highlight only has an edge: under the click
    }
    int menus{0};

protected:
    void contextMenuEvent(QGraphicsSceneContextMenuEvent *event) override
    {
        ++menus;
        event->accept();
    }
};

const QString pieceOf(const QString &node)
{
    return QStringLiteral("<modeling>%1</modeling><pieces><piece id=\"900\" name=\"Front\"><nodes>"
                          "<node idObject=\"800\" type=\"x\"/></nodes></piece></pieces><groups/>").arg(node);
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
TST_ObjectRemoval::TST_ObjectRemoval(QObject *parent)
    : QObject(parent)
{}

//---------------------------------------------------------------------------------------------------------------------
void TST_ObjectRemoval::pointTakesWhatEndsAtIt() const
{
    const QDomDocument doc = pattern();
    QDomElement block = blockOf(doc);
    const RemovalResult result = ObjectRemoval::remove(block, {4}, context());
    QVERIFY(result.changed);
    QCOMPARE(result.removed, Set({4, 22, 30, 31}));
    QVERIFY(result.kept.isEmpty());
    // The other ends stay, also the inner nodes of the curves.
    QCOMPARE(idsIn(block), Ids({1, 20, 2, 3, 5, 6, 7, 8, 9, 21, 32, 40}));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_ObjectRemoval::centreTakesTheArc() const
{
    const QDomDocument doc = pattern();
    QDomElement block = blockOf(doc);
    QCOMPARE(ObjectRemoval::remove(block, {9}, context()).removed, Set({9, 40}));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_ObjectRemoval::lineAloneLeavesItsPoints() const
{
    const QDomDocument doc = pattern();
    QDomElement block = blockOf(doc);
    QCOMPARE(ObjectRemoval::remove(block, {21, 30, 40}, context()).removed, Set({21, 30, 40}));
    QCOMPARE(idsIn(block), Ids({1, 20, 2, 3, 4, 5, 6, 7, 8, 9, 22, 31, 32}));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_ObjectRemoval::innerNodeLeavesTheCurve() const
{
    const QDomDocument doc = pattern();
    QDomElement block = blockOf(doc);
    const RemovalResult result = ObjectRemoval::remove(block, {5}, context());
    QCOMPARE(result.removed, Set({5}));
    const QDomElement curve = element(block, 30);
    QCOMPARE(curve.attribute(QStringLiteral("type")), QStringLiteral("pathInteractive"));
    const QVector<FreeGeo::Node> nodes = FreeGeo::readNodes(curve);
    QCOMPARE(nodes.size(), 3);
    QCOMPARE(nodes.at(0).id, 1u);
    QCOMPARE(nodes.at(1).id, 6u);
    QCOMPARE(nodes.at(0).a2, 315.0); // the direction at the ends stays
    QCOMPARE(nodes.at(1).a1, 90.0);
    QVERIFY(nodes.at(0).l2 > 1.5);
    QCOMPARE(nodes.at(1).l2, 1.5); // the other side of the next node is untouched
}

//---------------------------------------------------------------------------------------------------------------------
void TST_ObjectRemoval::splitCurveBecomesWholeAgain() const
{
    // One cubic curve split at t = 0.3 gives a path of two pieces; without the node the first curve comes back.
    const FreeGeo::Bezier whole{QPointF(0, 0), QPointF(1, 5), QPointF(6, 9), QPointF(12, 8)};
    FreeGeo::Node before{50, 0, 0, 0, 0};
    before.a2 = QLineF(whole.p1, whole.p2).angle();
    before.a1 = FreeGeo::norm360(before.a2 + 180);
    FreeGeo::Node middle{51, 0, 0, 0, 0};
    FreeGeo::Node after{52, 0, 0, 0, 0};
    after.a1 = QLineF(whole.p4, whole.p3).angle();
    after.a2 = FreeGeo::norm360(after.a1 + 180);
    FreeGeo::splitSegment(whole, 0.3, before, middle, after);
    const QPointF m = whole.at(0.3);
    QDomDocument doc = pattern(QString(), QString(),
        QStringLiteral("<point id=\"50\" type=\"single\" x=\"0\" y=\"0\"/>"
                       "<point id=\"51\" type=\"single\" x=\"%1\" y=\"%2\"/>"
                       "<point id=\"52\" type=\"single\" x=\"12\" y=\"8\"/>"
                       "<spline id=\"60\" type=\"pathInteractive\" color=\"red\" lineWeight=\"0.5\"/>")
            .arg(m.x(), 0, 'f', 9).arg(m.y(), 0, 'f', 9));
    QDomElement block = blockOf(doc);
    QDomElement path = element(block, 60);
    FreeGeo::writeNodes(path, {before, middle, after});

    QCOMPARE(ObjectRemoval::remove(block, {51}, context()).removed, Set({51}));
    const QDomElement curve = element(block, 60); // the same id
    QCOMPARE(curve.attribute(QStringLiteral("type")), QStringLiteral("simpleInteractive"));
    QCOMPARE(curve.attribute(QStringLiteral("point1")), QStringLiteral("50"));
    QCOMPARE(curve.attribute(QStringLiteral("point4")), QStringLiteral("52"));
    QCOMPARE(curve.attribute(QStringLiteral("color")), QStringLiteral("red"));
    QCOMPARE(curve.attribute(QStringLiteral("lineWeight")), QStringLiteral("0.5"));
    QVERIFY(curve.firstChildElement().isNull());
    const FreeGeo::Bezier fitted = simpleCurve(block, curve);
    QVERIFY2(QLineF(fitted.p2, whole.p2).length() < 0.05, qPrintable(QString::number(QLineF(fitted.p2, whole.p2).length())));
    QVERIFY(QLineF(fitted.p3, whole.p3).length() < 0.05);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_ObjectRemoval::severalNodesInARow() const
{
    const QDomDocument doc = pattern();
    QDomElement block = blockOf(doc);
    QCOMPARE(ObjectRemoval::remove(block, {5, 6}, context()).removed, Set({5, 6}));
    const QDomElement curve = element(block, 30);
    QCOMPARE(curve.attribute(QStringLiteral("type")), QStringLiteral("simpleInteractive"));
    QCOMPARE(curve.attribute(QStringLiteral("angle1")).toDouble(), 315.0);
    QCOMPARE(curve.attribute(QStringLiteral("angle2")).toDouble(), 45.0);
    // Still bulges to the right as far as before, give or take 3 mm.
    QVERIFY(qAbs(simpleCurve(block, curve).at(0.5).x() - 3) < 0.3);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_ObjectRemoval::curveOfAPieceStaysAPath() const
{
    // The piece refers to a curve of the kind "path": it must stay one.
    const QDomDocument doc = pattern(pieceOf(QStringLiteral(
        "<spline id=\"800\" idObject=\"31\" inUse=\"true\" type=\"modelingPath\"/>")));
    QDomElement block = blockOf(doc);
    const RemovalResult result = ObjectRemoval::remove(block, {7}, context());
    QCOMPARE(result.removed, Set({7, 32}));
    const QDomElement curve = element(block, 31);
    QCOMPARE(curve.attribute(QStringLiteral("type")), QStringLiteral("pathInteractive"));
    QCOMPARE(FreeGeo::readNodes(curve).size(), 2);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_ObjectRemoval::wholePartGoes() const
{
    const QString part = QStringLiteral(
        "<point id=\"70\" type=\"single\" x=\"50\" y=\"0\"/><point id=\"71\" type=\"single\" x=\"60\" y=\"0\"/>"
        "<point id=\"72\" type=\"single\" x=\"55\" y=\"5\"/><line id=\"73\" firstPoint=\"70\" secondPoint=\"71\"/>"
        "<spline id=\"74\" type=\"pathInteractive\"><pathPoint pSpline=\"70\"/><pathPoint pSpline=\"72\"/>"
        "<pathPoint pSpline=\"71\"/></spline>");
    const QString groups = QStringLiteral(
        "<modeling/><pieces/><groups><group id=\"75\" name=\"Trace 1\"><item object=\"70\" tool=\"70\"/>"
        "<item object=\"71\" tool=\"71\"/><item object=\"72\" tool=\"72\"/><item object=\"73\" tool=\"73\"/>"
        "<item object=\"74\" tool=\"74\"/></group></groups>");
    const QDomDocument doc = pattern(groups, QString(), part);
    QDomElement block = blockOf(doc);
    const Ids before = idsIn(blockOf(pattern()));
    const RemovalResult result = ObjectRemoval::remove(block, {70, 71, 72, 73, 74}, context());
    QCOMPARE(result.removed.size(), 5);
    QCOMPARE(idsIn(block), before);
    QVERIFY(block.firstChildElement(QStringLiteral("groups")).firstChildElement().isNull());
}

//---------------------------------------------------------------------------------------------------------------------
void TST_ObjectRemoval::centreOutsideTheSelectionGoesWithThePart() const
{
    // The centre of an arc often lies far outside the rubber band around a traced part.
    const QString part = QStringLiteral(
        "<point id=\"70\" type=\"single\" x=\"50\" y=\"0\"/><point id=\"71\" type=\"single\" x=\"99\" y=\"99\"/>"
        "<arc id=\"73\" type=\"simple\" center=\"71\" radius=\"9\" angle1=\"0\" angle2=\"9\"/>");
    const QString groups = QStringLiteral(
        "<modeling/><pieces/><groups><group id=\"75\" name=\"Trace 1\"><item object=\"70\" tool=\"70\"/>"
        "<item object=\"71\" tool=\"71\"/><item object=\"73\" tool=\"73\"/></group></groups>");
    const QDomDocument doc = pattern(groups, QString(), part);
    QDomElement block = blockOf(doc);
    QCOMPARE(ObjectRemoval::remove(block, {70, 73}, context()).removed, Set({70, 71, 73}));
    QVERIFY(block.firstChildElement(QStringLiteral("groups")).firstChildElement().isNull());

    // The arc alone leaves its centre.
    const QDomDocument again = pattern(groups, QString(), part);
    block = blockOf(again);
    QCOMPARE(ObjectRemoval::remove(block, {73}, context()).removed, Set({73}));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_ObjectRemoval::pieceProtects() const
{
    const QDomDocument doc = pattern(pieceOf(QStringLiteral(
        "<point id=\"800\" idObject=\"2\" inUse=\"true\" type=\"modeling\"/>")));
    QDomElement block = blockOf(doc);
    const RemovalResult result = ObjectRemoval::remove(block, {2, 3}, context());
    QCOMPARE(result.kept.size(), 1);
    QCOMPARE(result.kept.first().id, 2u);
    QCOMPARE(result.kept.first().obstacle.kind, Kind::Piece);
    QCOMPARE(result.kept.first().obstacle.users, QStringList({QStringLiteral("Front")}));
    QCOMPARE(result.removed, Set({3, 21, 22, 31})); // the rest goes
    QVERIFY(!element(block, 20).isNull());          // the line of the point that stayed stays too

    // Through an internal path of the piece.
    const QString withPath = QStringLiteral(
        "<modeling><point id=\"801\" idObject=\"1\" inUse=\"true\" type=\"modeling\"/>"
        "<path id=\"800\" inUse=\"true\" name=\"Dart\"><nodes><node idObject=\"801\"/></nodes></path></modeling>"
        "<pieces><piece id=\"900\" name=\"Back\"><iPaths><record path=\"800\"/></iPaths></piece></pieces><groups/>");
    const QDomDocument second = pattern(withPath);
    block = blockOf(second);
    const RemovalResult kept = ObjectRemoval::remove(block, {1}, context());
    QVERIFY(!kept.changed);
    QCOMPARE(kept.kept.first().obstacle.users, QStringList({QStringLiteral("Back")}));

    // As the anchor of a label or as an anchor point.
    const QString withAnchors = QStringLiteral(
        "<modeling><point id=\"801\" idObject=\"1\" inUse=\"true\" type=\"modeling\"/>"
        "<point id=\"802\" idObject=\"2\" inUse=\"true\" type=\"anchor\"/></modeling>"
        "<pieces><piece id=\"900\" name=\"Back\"><data centerAnchor=\"801\"/><anchors><record>802</record></anchors>"
        "</piece></pieces><groups/>");
    const QDomDocument third = pattern(withAnchors);
    block = blockOf(third);
    QCOMPARE(ObjectRemoval::remove(block, {1, 2}, context()).kept.size(), 2);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_ObjectRemoval::protectedLineProtectsItsPoint() const
{
    const QDomDocument doc = pattern(pieceOf(QStringLiteral(
        "<spline id=\"800\" idObject=\"32\" inUse=\"true\" type=\"modelingSpline\"/>")));
    QDomElement block = blockOf(doc);
    const QString before = doc.toString();
    const RemovalResult result = ObjectRemoval::remove(block, {8}, context());
    QVERIFY(!result.changed);
    QCOMPARE(result.kept.size(), 1);
    QCOMPARE(result.kept.first().id, 8u);
    QCOMPARE(result.kept.first().because, 32u);
    QCOMPARE(result.kept.first().obstacle.users, QStringList({QStringLiteral("Front")}));
    QCOMPARE(doc.toString(), before);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_ObjectRemoval::deletedPieceDoesNotProtect() const
{
    const QDomDocument doc = pattern(QStringLiteral(
        "<modeling><point id=\"800\" idObject=\"2\" inUse=\"false\" type=\"modeling\"/></modeling><pieces/><groups/>"));
    QDomElement block = blockOf(doc);
    QCOMPARE(ObjectRemoval::remove(block, {2}, context()).removed, Set({2, 20, 21}));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_ObjectRemoval::otherDraftBlockProtects() const
{
    const QDomDocument doc = pattern(QString(), QStringLiteral(
        "<draftBlock name=\"Sleeve\"><calculation><point id=\"500\" type=\"endLine\" basePoint=\"2\" length=\"20\"/>"
        "<point id=\"501\" type=\"cutSpline\" spline=\"32\" length=\"1\"/></calculation></draftBlock>"));
    QDomElement block = blockOf(doc);
    const RemovalResult result = ObjectRemoval::remove(block, {2, 7, 20}, context());
    QCOMPARE(result.removed, Set({20})); // length="20" is no reference
    QCOMPARE(result.kept.size(), 2);
    for (const RemovalKept &kept : result.kept)
    {
        QCOMPARE(kept.obstacle.kind, Kind::DraftBlock);
        QCOMPARE(kept.obstacle.users, QStringList({QStringLiteral("Sleeve")}));
    }
}

//---------------------------------------------------------------------------------------------------------------------
void TST_ObjectRemoval::operationProtects() const
{
    const QDomDocument doc = pattern(QString(), QString(), QStringLiteral(
        "<operation id=\"600\" type=\"moving\"><source><item idObject=\"32\"/></source>"
        "<destination><item idObject=\"601\"/></destination></operation>"));
    QDomElement block = blockOf(doc);
    const RemovalResult result = ObjectRemoval::remove(block, {32, 600}, context());
    QVERIFY(!result.changed);
    QCOMPARE(result.kept.size(), 2);
    QCOMPARE(result.kept.first().obstacle.kind, Kind::Tool);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_ObjectRemoval::formulaProtects() const
{
    const QDomDocument doc = pattern();
    QDomElement block = blockOf(doc);
    // Line 20 and curve 30: no end point and no inner node of theirs may go either.
    const RemovalResult result = ObjectRemoval::remove(block, {1, 5, 9, 20}, context({20, 30}));
    QCOMPARE(result.removed, Set({9, 40}));
    QCOMPARE(result.kept.size(), 3);
    for (const RemovalKept &kept : result.kept)
    {
        QCOMPARE(kept.obstacle.kind, Kind::Formula);
    }
}

//---------------------------------------------------------------------------------------------------------------------
void TST_ObjectRemoval::firstPointGoes() const
{
    const QDomDocument doc = pattern(QString(), QString(), QString());
    QDomElement block = blockOf(doc);
    // Without A and its line the first element is B, a free point.
    QCOMPARE(ObjectRemoval::remove(block, {1}, context()).removed, Set({1, 20, 30}));
    QCOMPARE(idsIn(block).first(), 2u);

    // The first element left is a line: the next free point is put before it.
    QDomDocument second;
    second.setContent(QStringLiteral(
        "<pattern><draftBlock name=\"Base\"><calculation><point id=\"1\" type=\"single\" x=\"0\" y=\"0\"/>"
        "<arc id=\"2\" type=\"simple\" center=\"4\" radius=\"1\" angle1=\"0\" angle2=\"9\"/>"
        "<line id=\"3\" firstPoint=\"4\" secondPoint=\"5\"/><point id=\"4\" type=\"single\" x=\"1\" y=\"0\"/>"
        "<point id=\"5\" type=\"single\" x=\"2\" y=\"0\"/></calculation></draftBlock></pattern>"));
    block = blockOf(second);
    QCOMPARE(ObjectRemoval::remove(block, {1}, context()).removed, Set({1}));
    QCOMPARE(idsIn(block), Ids({4, 2, 3, 5}));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_ObjectRemoval::lastPointChangesNothing() const
{
    const QDomDocument doc = pattern();
    QDomElement block = blockOf(doc);
    const QString before = doc.toString();
    const RemovalResult result = ObjectRemoval::remove(block, {1, 2, 3, 4, 5, 6, 7, 8, 9}, context());
    QVERIFY(result.wouldBeEmpty);
    QVERIFY(!result.changed);
    QCOMPARE(doc.toString(), before);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_ObjectRemoval::groupsLoseTheirEntries() const
{
    const QDomDocument doc = pattern(QStringLiteral(
        "<modeling/><pieces/><groups><group id=\"75\" name=\"One\"><item object=\"4\" tool=\"4\"/>"
        "<item object=\"22\" tool=\"22\"/></group><group id=\"76\" name=\"Two\"><item object=\"4\" tool=\"4\"/>"
        "<item object=\"1\" tool=\"1\"/></group><group id=\"77\" name=\"Empty\"/></groups>"));
    QDomElement block = blockOf(doc);
    ObjectRemoval::remove(block, {4}, context());
    QStringList names;
    const QDomElement groups = block.firstChildElement(QStringLiteral("groups"));
    for (QDomElement g = groups.firstChildElement(); !g.isNull(); g = g.nextSiblingElement())
    {
        names << g.attribute(QStringLiteral("name")) + QString::number(g.childNodes().size());
    }
    // "One" got empty and goes. "Empty" was empty before: the user made it so.
    QCOMPARE(names, QStringList({QStringLiteral("Two1"), QStringLiteral("Empty0")}));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_ObjectRemoval::hiddenOldPositionStays() const
{
    // The hidden copies of "Cut and Pivot" hang on the pivot (point 1), which is visible.
    const QDomDocument doc = pattern(QStringLiteral(
        "<modeling/><pieces/><groups><group id=\"75\" name=\"Mappe: Alte Lage\" visible=\"false\">"
        "<item object=\"80\" tool=\"80\"/><item object=\"81\" tool=\"81\"/><item object=\"82\" tool=\"82\"/></group>"
        "</groups>"), QString(), QStringLiteral(
        "<point id=\"80\" type=\"single\" x=\"9\" y=\"9\"/><line id=\"81\" firstPoint=\"80\" secondPoint=\"1\"/>"
        "<spline id=\"82\" type=\"simpleInteractive\" point1=\"1\" point4=\"80\"/>"));
    QDomElement block = blockOf(doc);
    const RemovalResult result = ObjectRemoval::remove(block, {1}, context());
    QCOMPARE(result.removed, Set({1, 20, 30}));
    QVERIFY(result.kept.isEmpty());
    // They got a point of their own at the same place, in the same group.
    const QDomElement own = element(block, 1000);
    QCOMPARE(own.attribute(QStringLiteral("x")), QStringLiteral("0"));
    QCOMPARE(own.attribute(QStringLiteral("name")), QStringLiteral("New"));
    QCOMPARE(element(block, 81).attribute(QStringLiteral("secondPoint")), QStringLiteral("1000"));
    QCOMPARE(element(block, 82).attribute(QStringLiteral("point1")), QStringLiteral("1000"));
    const QDomElement group = block.firstChildElement(QStringLiteral("groups")).firstChildElement();
    QCOMPARE(group.childNodes().size(), 4);
    // A reference only points backwards.
    const Ids order = idsIn(block);
    QVERIFY(order.indexOf(1000) < order.indexOf(81));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_ObjectRemoval::unknownIdsAreIgnored() const
{
    const QDomDocument doc = pattern();
    QDomElement block = blockOf(doc);
    const RemovalResult result = ObjectRemoval::remove(block, {12345}, context());
    QVERIFY(!result.changed && !result.wouldBeEmpty && result.kept.isEmpty() && result.removed.isEmpty());
}

//---------------------------------------------------------------------------------------------------------------------
void TST_ObjectRemoval::removeUnusedTakesOnlyTheGiven() const
{
    const QDomDocument doc = pattern(QStringLiteral(
        "<modeling/><pieces/><groups><group id=\"75\" name=\"One\"><item object=\"601\" tool=\"600\"/></group>"
        "</groups>"), QString(), QStringLiteral("<operation id=\"600\" type=\"moving\"/>"));
    QDomElement block = blockOf(doc);
    QVERIFY(ObjectRemoval::removeUnused(block, {600, 32}));
    QVERIFY(element(block, 600).isNull() && element(block, 32).isNull() && !element(block, 8).isNull());
    QVERIFY(block.firstChildElement(QStringLiteral("groups")).firstChildElement().isNull());
    QVERIFY(!ObjectRemoval::removeUnused(block, {600}));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_ObjectRemoval::messageNamesObjectsAndUsers() const
{
    const QDomDocument doc = pattern();
    const QDomElement calculation = calculationOf(blockOf(doc));
    QCOMPARE(ObjectRemoval::label(calculation, 1), QStringLiteral("A"));
    QCOMPARE(ObjectRemoval::label(calculation, 21), QString::fromUtf8("line B\xE2\x80\x93""C"));
    QCOMPARE(ObjectRemoval::label(calculation, 31), QString::fromUtf8("curve D\xE2\x80\x93""C"));
    QCOMPARE(ObjectRemoval::label(calculation, 40), QStringLiteral("arc around M"));

    const RemovalObstacle front{Kind::Piece, {QStringLiteral("Front")}};
    const QString text = ObjectRemoval::keptText(calculation, {{1, 1, front}, {8, 32, front},
                                                               {2, 2, {Kind::Formula, {}}}}, false);
    const QStringList lines = text.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    QCOMPARE(lines.size(), 3);
    QVERIFY(lines.at(1).contains(QStringLiteral("Front")) && lines.at(1).contains(QStringLiteral("A, H")));
    QVERIFY(lines.at(2).contains(QStringLiteral("formula")) && lines.at(2).contains(QStringLiteral("B")));
    QVERIFY(ObjectRemoval::keptText(calculation, {{1, 1, front}}, true) != ObjectRemoval::keptText(calculation, {{1, 1, front}}, false));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_ObjectRemoval::rightClickPassesTheHighlight() const
{
    // Selecting a point highlights what is joined to it. The highlight lies on top and must not take the click.
    QGraphicsScene scene;
    auto *item = new MenuItem();
    scene.addItem(item);
    DependencyOverlay overlay;
    overlay.show(&scene, {item}, {});
    QCOMPARE(scene.items().size(), 2);
    QGraphicsSceneContextMenuEvent event(QEvent::GraphicsSceneContextMenu);
    event.setScenePos(QPointF(5, 0));
    QCoreApplication::sendEvent(&scene, &event);
    QCOMPARE(item->menus, 1);
    overlay.clear();
}
