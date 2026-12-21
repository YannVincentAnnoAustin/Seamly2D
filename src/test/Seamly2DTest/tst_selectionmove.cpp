#include "tst_selectionmove.h"

#include "../ifc/xml/vabstractpattern.h"
#include "../vtools/tools/drawTools/selection_move.h"
#include "../vtools/undocommands/move_points.h"

#include <QTextStream>
#include <QUndoStack>
#include <QtTest>

namespace
{
const char *const pattern = R"(<?xml version="1.0" encoding="UTF-8"?>
<pattern>
  <draftBlock name="Base">
    <calculation>
      <point id="1" name="A" type="single" x="0" y="0"/>
      <point id="2" name="B" type="single" x="10.4415" y="60.123456"/>
      <point id="3" name="C" type="single" x="12.61092" y="41.1"/>
      <point id="4" name="D" type="endLine" basePoint="1" length="5" angle="0"/>
      <point id="5" name="E" type="single" x="-3" y="7"/>
      <point id="6" name="F" type="single" x="4" y="8"/>
      <line id="10" firstPoint="1" secondPoint="4"/>
      <line id="11" firstPoint="2" secondPoint="3"/>
      <spline id="12" type="simpleInteractive" point1="3" point4="2" angle1="271" angle2="90" length1="7" length2="8"/>
      <spline id="13" type="pathInteractive">
        <pathPoint pSpline="2" angle1="0" angle2="180" length1="0" length2="1"/>
        <pathPoint pSpline="5" angle1="0" angle2="180" length1="1" length2="1"/>
        <pathPoint pSpline="4" angle1="0" angle2="180" length1="1" length2="0"/>
      </spline>
      <spline id="14" type="cubicBezier" point1="1" point2="2" point3="3" point4="5"/>
      <arc id="15" type="simple" center="5" radius="3" angle1="0" angle2="90"/>
      <elArc id="16" type="simple" center="6" radius1="3" radius2="2" angle1="0" angle2="90"/>
    </calculation>
    <modeling/><pieces/><groups/>
  </draftBlock>
</pattern>)";

/** The pattern document without the application: only what an undo command needs. */
class TestPattern : public VAbstractPattern
{
public:
    TestPattern() { setContent(QString::fromUtf8(pattern)); }

    void        CreateEmptyFile() override {}
    void        IncrementReferens(quint32) const override {}
    void        DecrementReferens(quint32) const override {}
    QStringList GetCurrentAlphabet() const override { return QStringList(); }
    QString     GenerateLabel(const LabelType &, const QString &) const override { return QString(); }
    QString     generateSuffix(const QString &) const override { return QString(); }
    void        UpdateToolData(const quint32 &, VContainer *) override {}
    void        LiteParseTree(const Document &) override {}

    QDomElement calculation() const
    {
        return documentElement().firstChildElement(QStringLiteral("draftBlock"))
            .firstChildElement(QStringLiteral("calculation"));
    }

    QString text() const
    {
        QString result;
        QTextStream stream(&result);
        documentElement().save(stream, 1);
        return result;
    }
};

using Ids = QVector<quint32>;

/** One mouse move of drag number @p gesture. */
MovePoints *dragStep(TestPattern &doc, const QVector<PointAttributeChange> &start, const QPointF &delta, quint32 gesture)
{
    auto *command = new MovePoints(&doc, SelectionMove::shifted(start, delta), true);
    command->setGesture(gesture);
    return command;
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
TST_SelectionMove::TST_SelectionMove(QObject *parent)
    : QObject(parent)
{}

//---------------------------------------------------------------------------------------------------------------------
void TST_SelectionMove::selectedFreePoints() const
{
    const TestPattern doc;
    QCOMPARE(SelectionMove::freePoints(doc.calculation(), {1, 3}), Ids({1, 3}));
    QCOMPARE(SelectionMove::freePoints(doc.calculation(), {}), Ids());
}

//---------------------------------------------------------------------------------------------------------------------
void TST_SelectionMove::pointsOfLinesCurvesAndArcs() const
{
    const TestPattern doc;
    const QDomElement calc = doc.calculation();
    QCOMPARE(SelectionMove::freePoints(calc, {11}), Ids({2, 3}));
    QCOMPARE(SelectionMove::freePoints(calc, {12}), Ids({2, 3}));
    QCOMPARE(SelectionMove::freePoints(calc, {13}), Ids({2, 5})); // the inner node too
    QCOMPARE(SelectionMove::freePoints(calc, {14}), Ids({1, 2, 3, 5}));
    QCOMPARE(SelectionMove::freePoints(calc, {15}), Ids({5}));
    QCOMPARE(SelectionMove::freePoints(calc, {16}), Ids({6}));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_SelectionMove::constructedPointsStay() const
{
    const TestPattern doc;
    QCOMPARE(SelectionMove::freePoints(doc.calculation(), {4}), Ids());
    QCOMPARE(SelectionMove::freePoints(doc.calculation(), {4, 10}), Ids({1}));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_SelectionMove::everyPointOnlyOnce() const
{
    const TestPattern doc;
    QCOMPARE(SelectionMove::freePoints(doc.calculation(), {2, 3, 11, 12}), Ids({2, 3}));
    QCOMPARE(SelectionMove::positions(doc.calculation(), {2, 3}).size(), 4); // x and y of each
}

//---------------------------------------------------------------------------------------------------------------------
void TST_SelectionMove::shiftKeepsDistances() const
{
    const TestPattern doc;
    const QVector<PointAttributeChange> start = SelectionMove::positions(doc.calculation(), {2, 3});
    const QVector<PointAttributeChange> moved = SelectionMove::shifted(start, QPointF(2, -100.0 / 3.0));
    QCOMPARE(moved.at(0).toolId, quint32(2));
    QCOMPARE(moved.at(0).attribute, QStringLiteral("x"));
    QCOMPARE(moved.at(0).oldValue, QStringLiteral("10.4415"));
    QCOMPARE(moved.at(0).newValue, QStringLiteral("12.4415"));
    QCOMPARE(moved.at(1).attribute, QStringLiteral("y"));
    QCOMPARE(moved.at(1).newValue, QStringLiteral("26.790123"));
    QCOMPARE(moved.at(2).newValue, QStringLiteral("14.61092"));
    QCOMPARE(moved.at(3).newValue, QStringLiteral("7.766667"));
    // No rounding differs from point to point: the part keeps its shape.
    const qreal before = moved.at(1).oldValue.toDouble() - moved.at(3).oldValue.toDouble();
    const qreal after = moved.at(1).newValue.toDouble() - moved.at(3).newValue.toDouble();
    QVERIFY(qAbs(before - after) < 1e-9);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_SelectionMove::oneDragIsOneUndoStep() const
{
    TestPattern doc;
    const QString before = doc.text();
    const QVector<PointAttributeChange> start = SelectionMove::positions(doc.calculation(), {2, 3});
    QUndoStack stack;
    stack.push(dragStep(doc, start, QPointF(1, 1), 7));
    QTest::qWait(1100); // resting the mouse for more than a second does not split the drag
    stack.push(dragStep(doc, start, QPointF(5, 2), 7));
    QCOMPARE(stack.count(), 1);
    QCOMPARE(doc.elementById(2).attribute(QStringLiteral("x")), QStringLiteral("15.4415"));
    const QString after = doc.text();
    stack.undo();
    QCOMPARE(doc.text(), before);
    stack.redo();
    QCOMPARE(doc.text(), after);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_SelectionMove::twoDragsAreTwoUndoSteps() const
{
    TestPattern doc;
    QUndoStack stack;
    stack.push(dragStep(doc, SelectionMove::positions(doc.calculation(), {2, 3}), QPointF(1, 1), 7));
    const QString between = doc.text();
    stack.push(dragStep(doc, SelectionMove::positions(doc.calculation(), {2, 3}), QPointF(1, 1), 8));
    QCOMPARE(stack.count(), 2);
    stack.undo();
    QCOMPARE(doc.text(), between);
}
