#include "tst_illustratorcontrols.h"

#include "../vwidgets/dependency_graph.h"
#include "../vwidgets/selection_rules.h"
#include "../vwidgets/smart_guides.h"
#include "../vwidgets/hover_label.h"
#include <QGraphicsScene>

#include <QDomDocument>
#include <QtTest>

namespace
{
QDomElement parse(QDomDocument &doc, const char *xml)
{
    doc.setContent(QString::fromUtf8(xml));
    return doc.documentElement();
}

const char *calculation = R"(<calculation>
    <point id="1" name="A" type="single" x="0" y="0"/>
    <point id="2" name="B" type="endLine" basePoint="1" length="3" angle="0"/>
    <point id="3" name="C" type="endLine" basePoint="1" length="2" angle="90"/>
    <line id="4" firstPoint="2" secondPoint="3"/>
    <operation id="5" type="rotation" center="1" angle="2">
      <source><item idObject="2"/></source>
      <destination><item idObject="6"/></destination>
    </operation>
    <point id="7" name="D" type="endLine" basePoint="6" length="1" angle="0"/>
  </calculation>)";
} // namespace

TST_IllustratorControls::TST_IllustratorControls(QObject *parent)
    : QObject(parent)
{}

void TST_IllustratorControls::rubberBandModeByDirection() const
{
    QCOMPARE(SelectionRules::rubberBandMode(QPoint(10, 10), QPoint(50, 50)), Qt::ContainsItemShape);
    QCOMPARE(SelectionRules::rubberBandMode(QPoint(10, 10), QPoint(5, 50)), Qt::IntersectsItemShape);
    QCOMPARE(SelectionRules::rubberBandMode(QPoint(10, 10), QPoint(10, 80)), Qt::ContainsItemShape);
}

void TST_IllustratorControls::groupMatesCollectsAllGroups() const
{
    QDomDocument doc;
    const QDomElement groups = parse(doc, R"(<groups>
        <group id="10" name="a" visible="false"><item object="1" tool="1"/><item object="2" tool="2"/></group>
        <group id="11" name="b"><item object="1" tool="1"/><item object="3" tool="3"/></group>
        <group id="12" name="c"><item object="8" tool="8"/></group>
      </groups>)");
    QCOMPARE(SelectionRules::groupMates(groups, 1), QSet<quint32>({1, 2, 3}));
    QCOMPARE(SelectionRules::groupMates(groups, 2), QSet<quint32>({1, 2}));
    QCOMPARE(SelectionRules::groupMates(groups, 5), QSet<quint32>({5}));
}

void TST_IllustratorControls::stepsBackWithinSameUndoIndex() const
{
    SelectionHistory history;
    history.record({1}, 3);
    history.record({1, 2}, 3);
    QVERIFY(history.canStepBack(3));
    QCOMPARE(history.stepBack(), QList<quint32>({1}));
    QVERIFY(!history.canStepBack(3));
}

void TST_IllustratorControls::patternChangeEndsSelectionUndo() const
{
    SelectionHistory history;
    history.record({1}, 3);
    history.record({2}, 3);
    QVERIFY(!history.canStepBack(4)); // the pattern changed since
    history.record({3}, 4);
    QVERIFY(!history.canStepBack(4)); // older selections are gone
}

void TST_IllustratorControls::ignoresDuplicates() const
{
    SelectionHistory history;
    history.record({1}, 0);
    history.record({1}, 0);
    QVERIFY(!history.canStepBack(0));
    QCOMPARE(history.current(), QList<quint32>({1}));
}

void TST_IllustratorControls::endLineParent() const
{
    QDomDocument doc;
    const DependencyGraph graph = DependencyGraph::build(parse(doc, calculation));
    QCOMPARE(graph.parentsOf(2), QSet<quint32>({1}));
    QCOMPARE(graph.parentsOf(4), QSet<quint32>({2, 3}));
}

void TST_IllustratorControls::childrenOfBasePoint() const
{
    QDomDocument doc;
    const DependencyGraph graph = DependencyGraph::build(parse(doc, calculation));
    QCOMPARE(graph.childrenOf(1), QSet<quint32>({2, 3, 5}));
    QCOMPARE(graph.childrenOf(2), QSet<quint32>({4, 5}));
}

void TST_IllustratorControls::operationResultsBelongToOperation() const
{
    QDomDocument doc;
    const DependencyGraph graph = DependencyGraph::build(parse(doc, calculation));
    QCOMPARE(graph.ownerOf(6), 5u);
    QCOMPARE(graph.parentsOf(7), QSet<quint32>({5}));
    QCOMPARE(graph.objectsOf(5), QSet<quint32>({5, 6}));
}

void TST_IllustratorControls::numericAttributesAreNotReferences() const
{
    QDomDocument doc;
    const DependencyGraph graph = DependencyGraph::build(parse(doc, calculation));
    // B has length="3" and an object with id 3 exists: that is not a link.
    QVERIFY(!graph.parentsOf(2).contains(3));
    QVERIFY(!graph.childrenOf(3).contains(2));
}

void TST_IllustratorControls::alignsHorizontally() const
{
    const GuideHit hit = SmartGuides::align(QPointF(10, 20.5), {QPointF(100, 20), QPointF(50, 80)}, 1.0);
    QVERIFY(!hit.hasX);
    QVERIFY(hit.hasY);
    QCOMPARE(hit.apply(QPointF(10, 20.5)), QPointF(10, 20));
    QCOMPARE(hit.fromY, QPointF(100, 20));
}

void TST_IllustratorControls::alignsBothAxes() const
{
    const GuideHit hit = SmartGuides::align(QPointF(49.6, 20.4), {QPointF(100, 20), QPointF(50, 80)}, 1.0);
    QVERIFY(hit.hasX && hit.hasY);
    QCOMPARE(hit.apply(QPointF(49.6, 20.4)), QPointF(50, 20));
}

void TST_IllustratorControls::nothingOutsideTolerance() const
{
    const GuideHit hit = SmartGuides::align(QPointF(10, 10), {QPointF(30, 30)}, 1.0);
    QVERIFY(!hit.hasX && !hit.hasY);
    QCOMPARE(hit.apply(QPointF(10, 10)), QPointF(10, 10));
}

//---------------------------------------------------------------------------------------------------------------------
// The pattern is rebuilt after baking: the scene deletes every item, the label must not keep a dead pointer.
void TST_IllustratorControls::hoverLabelSurvivesSceneClear() const
{
    QGraphicsScene scene;
    HoverLabel label;
    label.show(&scene, QPointF(1, 1), QStringLiteral("Point A1"));
    QCOMPARE(scene.items().size(), 2);
    scene.clear();
    label.show(&scene, QPointF(2, 2), QStringLiteral("Point A2"));
    QCOMPARE(scene.items().size(), 2);
    label.hide();
    scene.clear();
    label.hide();
}
