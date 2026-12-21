#include "tst_pointdrag.h"

#include "../vtools/tools/drawTools/toolpoint/point_drag.h"
#include "../vpatterndb/vcontainer.h"
#include "../vgeometry/vpointf.h"
#include "../vgeometry/vspline.h"
#include "../vmisc/def.h"

#include <QDomDocument>
#include <QtTest>

namespace
{
const quint32 idA = 1; // (0, 0)
const quint32 idB = 2; // (10 cm, 0)
const quint32 idC = 3; // (0, 10 cm)
const quint32 idSpline = 4;

qreal cm(qreal value) { return ToPixel(value, Unit::Cm); }
QPointF cmPoint(qreal x, qreal y) { return QPointF(cm(x), cm(y)); }

struct Fixture
{
    Unit                       unit{Unit::Cm};
    QScopedPointer<VContainer> data{new VContainer(nullptr, &unit)};
    QDomDocument               doc;

    Fixture()
    {
        data->UpdateGObject(idA, new VPointF(0, 0, "A", 0, 0));
        data->UpdateGObject(idB, new VPointF(cm(10), 0, "B", 0, 0));
        data->UpdateGObject(idC, new VPointF(0, cm(10), "C", 0, 0));
        const VPointF a(0, 0, "A", 0, 0);
        const VPointF b(cm(10), 0, "B", 0, 0);
        data->UpdateGObject(idSpline, new VSpline(a, QPointF(cm(3), 0), QPointF(cm(7), 0), b));
    }

    QDomElement tool(const QString &type, const QMap<QString, QString> &attributes)
    {
        QDomElement element = doc.createElement(QStringLiteral("point"));
        element.setAttribute(QStringLiteral("type"), type);
        element.setAttribute(QStringLiteral("id"), QStringLiteral("10"));
        for (auto i = attributes.constBegin(); i != attributes.constEnd(); ++i)
        {
            element.setAttribute(i.key(), i.value());
        }
        return element;
    }
};
}

TST_PointDrag::TST_PointDrag(QObject *parent)
    : QObject(parent)
{}

void TST_PointDrag::endLineLengthAndAngle() const
{
    Fixture f;
    const QDomElement tool = f.tool(QStringLiteral("endLine"), {{"basePoint", "1"}, {"length", "2"}, {"angle", "0"}});
    const auto result = PointDrag::attributesFor(tool, f.data.data(), cmPoint(3, -4), false);
    QCOMPARE(result.value("length"), QStringLiteral("5"));
    QCOMPARE(result.value("angle"), QStringLiteral("53.1301"));
}

void TST_PointDrag::endLineSnapsTo45Degrees() const
{
    Fixture f;
    const QDomElement tool = f.tool(QStringLiteral("endLine"), {{"basePoint", "1"}, {"length", "2"}, {"angle", "0"}});
    const auto result = PointDrag::attributesFor(tool, f.data.data(), cmPoint(3, -3.2), true);
    QCOMPARE(result.value("angle"), QStringLiteral("45"));
}

void TST_PointDrag::alongLineProjectsOntoLine() const
{
    Fixture f;
    const QDomElement tool = f.tool(QStringLiteral("alongLine"), {{"firstPoint", "1"}, {"secondPoint", "2"},
                                                                 {"length", "1"}});
    const auto result = PointDrag::attributesFor(tool, f.data.data(), cmPoint(4, 2), false);
    QCOMPARE(result.value("length"), QStringLiteral("4"));
    QVERIFY(!result.contains("angle"));
}

void TST_PointDrag::alongLineBehindFirstPointIsNegative() const
{
    Fixture f;
    const QDomElement tool = f.tool(QStringLiteral("alongLine"), {{"firstPoint", "1"}, {"secondPoint", "2"},
                                                                 {"length", "1"}});
    const auto result = PointDrag::attributesFor(tool, f.data.data(), cmPoint(-2, 0), false);
    QCOMPARE(result.value("length"), QStringLiteral("-2"));
}

void TST_PointDrag::shoulderLengthFromShoulderPoint() const
{
    Fixture f;
    const QDomElement tool = f.tool(QStringLiteral("shoulder"), {{"p1Line", "1"}, {"p2Line", "2"}, {"pShoulder", "3"},
                                                                {"length", "1"}});
    const auto result = PointDrag::attributesFor(tool, f.data.data(), cmPoint(6, 1), false);
    QCOMPARE(result.value("length"), QStringLiteral("11.6619"));
}

void TST_PointDrag::cutSplineBackwardMeasuresFromEnd() const
{
    Fixture f;
    const QDomElement tool = f.tool(QStringLiteral("cutSpline"), {{"spline", "4"}, {"direction", "backward"},
                                                                 {"length", "1"}});
    const auto result = PointDrag::attributesFor(tool, f.data.data(), cmPoint(3, 0.5), false);
    QCOMPARE(result.value("length"), QStringLiteral("7"));
}

void TST_PointDrag::intersectionsCannotBeDragged() const
{
    QVERIFY(!PointDrag::canDrag(QStringLiteral("lineIntersect")));
    QVERIFY(PointDrag::canDrag(QStringLiteral("endLine")));
    QVERIFY(PointDrag::canDrag(QStringLiteral("cutArc")));
}

void TST_PointDrag::keepChildrenUsesChildPositionLookup() const
{
    // The dragged tool's own container does not know points created after it, so child positions come from a lookup.
    Fixture f;
    QDomElement root = f.doc.createElement(QStringLiteral("draftBlock"));
    f.doc.appendChild(root);
    QDomElement child = f.doc.createElement(QStringLiteral("point"));
    child.setAttribute(QStringLiteral("id"), QStringLiteral("11"));
    child.setAttribute(QStringLiteral("type"), QStringLiteral("endLine"));
    child.setAttribute(QStringLiteral("basePoint"), QStringLiteral("10"));
    child.setAttribute(QStringLiteral("length"), QStringLiteral("Line_A_B"));
    child.setAttribute(QStringLiteral("angle"), QStringLiteral("0"));
    root.appendChild(child);

    const auto changes = PointDrag::keepChildren(root, 10, cmPoint(0, 0), f.data.data(),
                                                 [](quint32 id) { return id == 11 ? cmPoint(0, 10) : QPointF(); });
    QCOMPARE(changes.size(), 2);
    QCOMPARE(changes.at(0).toolId, quint32(11));
    QCOMPARE(changes.at(0).attribute, QStringLiteral("length"));
    QCOMPARE(changes.at(0).oldValue, QStringLiteral("Line_A_B"));
    QCOMPARE(changes.at(0).newValue, QStringLiteral("10"));
    QCOMPARE(changes.at(1).newValue, QStringLiteral("270"));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PointDrag::dragModeIllustrator() const
{
    const int scheme = PointDrag::IllustratorKeys;
    DragMode mode = PointDrag::dragMode(Qt::AltModifier, scheme);
    QVERIFY(mode.makeFree && !mode.snap && !mode.keepChildren && !mode.snap45);
    mode = PointDrag::dragMode(Qt::ControlModifier, scheme);
    QVERIFY(!mode.makeFree && mode.snap && !mode.keepChildren && !mode.snap45);
    mode = PointDrag::dragMode(Qt::ControlModifier | Qt::AltModifier, scheme);
    QVERIFY(!mode.makeFree && !mode.snap && mode.keepChildren && !mode.snap45);
    mode = PointDrag::dragMode(Qt::ShiftModifier, scheme);
    QVERIFY(!mode.makeFree && !mode.snap && !mode.keepChildren && mode.snap45);
    mode = PointDrag::dragMode(Qt::NoModifier, scheme);
    QVERIFY(!mode.makeFree && !mode.snap && !mode.keepChildren && !mode.snap45);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PointDrag::dragModeClassic() const
{
    const int scheme = PointDrag::ClassicKeys;
    DragMode mode = PointDrag::dragMode(Qt::AltModifier, scheme);
    QVERIFY(!mode.makeFree && mode.snap && !mode.keepChildren);
    mode = PointDrag::dragMode(Qt::ControlModifier, scheme);
    QVERIFY(!mode.makeFree && !mode.snap && mode.keepChildren);
    mode = PointDrag::dragMode(Qt::ShiftModifier | Qt::AltModifier, scheme);
    QVERIFY(mode.makeFree && !mode.snap && !mode.snap45);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PointDrag::mayDragRules() const
{
    QVERIFY(PointDrag::mayDrag(QStringLiteral("single"), false));
    QVERIFY(!PointDrag::mayDrag(QStringLiteral("endLine"), false));
    QVERIFY(PointDrag::mayDrag(QStringLiteral("endLine"), true));
    QVERIFY(!PointDrag::mayDrag(QStringLiteral("trueDarts"), true));
}
