/******************************************************************************
 *   @file   tst_patternfolder.cpp
 **  @brief  Tests for PatternFolder: the sheets of the pattern folder and the Illustrator script.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#include "tst_patternfolder.h"

#include "../vtools/tools/drawTools/pattern_folder.h"
#include "../vtools/tools/drawTools/pivot_cut.h"

#include <QCryptographicHash>
#include <QDomDocument>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QLineF>
#include <QRegularExpression>
#include <QtMath>
#include <QtTest>

namespace
{
// Three steps. "Front" is the free front bodice of tst_pivotcut (apex 1 at (10, 20), shoulder dart 1-2 / 1-3,
// armhole 5-10-6), on which the tests cut from the armhole point 10 to the apex and turn the shoulder side.
// "Plain" has no folder groups. "Marked" has an area and a scissors line marked by hand.
const char *pattern = R"(<pattern><unit>cm</unit>
<draftBlock name="Front">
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
</draftBlock>
<draftBlock name="Plain">
  <calculation>
    <point id="200" name="Q1" type="single" x="50" y="0"/>
    <point id="201" name="Q2" type="single" x="60" y="0"/>
    <point id="202" name="Q3" type="single" x="60" y="10" showPointName="false"/>
    <line id="210" firstPoint="200" secondPoint="201" lineType="solidLine" lineColor="red"/>
    <line id="211" firstPoint="201" secondPoint="202" lineType="solidLine"/>
    <line id="212" firstPoint="202" secondPoint="200" lineType="none"/>
  </calculation>
  <modeling/><pieces/><groups/>
</draftBlock>
<draftBlock name="Marked &quot;Rock&quot; größer">
  <calculation>
    <point id="300" name="R1" type="single" x="100" y="0"/>
    <point id="301" name="R2" type="single" x="110" y="0"/>
    <point id="302" name="R3" type="single" x="110" y="10"/>
    <point id="303" name="R4" type="single" x="100" y="10"/>
    <point id="304" name="R5" type="single" x="120" y="0"/>
    <line id="310" firstPoint="300" secondPoint="301" lineType="solidLine"/>
    <line id="311" firstPoint="301" secondPoint="302" lineType="solidLine"/>
    <line id="312" firstPoint="302" secondPoint="303" lineType="solidLine"/>
    <line id="313" firstPoint="303" secondPoint="300" lineType="solidLine"/>
    <line id="314" firstPoint="301" secondPoint="304" lineType="solidLine"/>
    <line id="315" firstPoint="300" secondPoint="302" lineType="solidLine"/>
  </calculation>
  <modeling/><pieces/>
  <groups>
    <group id="360" name="Mappe: Fläche" visible="true">
      <item object="300" tool="300"/><item object="301" tool="301"/><item object="302" tool="302"/>
      <item object="303" tool="303"/>
      <item object="310" tool="310"/><item object="311" tool="311"/><item object="312" tool="312"/>
      <item object="313" tool="313"/>
    </group>
    <group id="361" name="Mappe: Schere" visible="true"><item object="315" tool="315"/></group>
  </groups>
</draftBlock>
</pattern>)";

const qreal pt = 72.0 / 2.54; // points per cm

struct Fixture
{
    QDomDocument doc;
    QDomElement  root;
    quint32      id{1000};
    int          names{0};

    explicit Fixture(bool cut = true, qreal angle = 20)
    {
        doc.setContent(QString::fromUtf8(pattern));
        root = doc.documentElement();
        if (cut)
        {
            PivotCutRequest request;
            request.pivot = 1;
            request.cutPoint = 10;
            request.sidePoint = 3;
            request.angle = angle;
            QDomElement front = block(0);
            QString error;
            const bool ok = PivotCut::apply(front, request, [this]() { return ++id; },
                                            [this]() { return QStringLiteral("N%1").arg(++names); }, &error);
            if (!ok)
            {
                qWarning("cut: %s", qUtf8Printable(error));
            }
        }
    }

    QDomElement block(int index) const
    {
        return PatternFolder::blocks(root).value(index);
    }

    QDomElement element(quint32 objectId) const
    {
        const QDomNodeList blocks = root.elementsByTagName(QStringLiteral("calculation"));
        const QString text = QString::number(objectId);
        for (int i = 0; i < blocks.size(); ++i)
        {
            for (QDomElement e = blocks.at(i).firstChildElement(); !e.isNull(); e = e.nextSiblingElement())
            {
                if (e.attribute(QStringLiteral("id")) == text)
                {
                    return e;
                }
            }
        }
        return QDomElement();
    }

    QPointF pos(quint32 pointId) const
    {
        const QDomElement e = element(pointId);
        return QPointF(e.attribute(QStringLiteral("x")).toDouble(), e.attribute(QStringLiteral("y")).toDouble());
    }

    QVector<FolderStep> steps(const FolderOptions &options = FolderOptions()) const
    {
        return PatternFolder::steps(root, options);
    }
};

/** Where a place of the pattern (cm) is on the sheet: found through two points that the sheet shows as a line. */
struct Placement
{
    QPointF offset;

    /** @p line is a path item of the sheet known to start or end at the pattern place @p at. */
    Placement(const QPainterPath &line, const QPointF &at, bool atEnd)
    {
        const QPainterPath::Element e = line.elementAt(atEnd ? line.elementCount() - 1 : 0);
        offset = QPointF(e.x, e.y) - at * pt;
    }

    QPointF map(const QPointF &units) const { return units * pt + offset; }
};

bool isNear(const QPointF &a, const QPointF &b, qreal tolerance = 0.01)
{
    return QLineF(a, b).length() <= tolerance;
}

QPointF start(const QPainterPath &path)
{
    return QPointF(path.elementAt(0).x, path.elementAt(0).y);
}

QPointF end(const QPainterPath &path)
{
    return path.currentPosition();
}

QPointF turned(const QPointF &pivot, const QPointF &p, qreal angle)
{
    QLineF line(pivot, p);
    line.setAngle(line.angle() + angle);
    return line.p2();
}

/** The dashed red line of the scissors layer. */
FolderItem scissorsLine(const FolderStep &step)
{
    for (const FolderItem &item : step.layer(QStringLiteral("scissors")).items)
    {
        if (!item.dash.isEmpty())
        {
            return item;
        }
    }
    return FolderItem();
}

QPainterPath line(qreal x1, qreal y1, qreal x2, qreal y2)
{
    QPainterPath path(QPointF(x1, y1));
    path.lineTo(x2, y2);
    return path;
}

qreal area(const QPainterPath &path)
{
    const QPolygonF polygon = path.toFillPolygon();
    qreal sum = 0;
    for (int i = 0; i + 1 < polygon.size(); ++i)
    {
        sum += polygon.at(i).x() * polygon.at(i + 1).y() - polygon.at(i + 1).x() * polygon.at(i).y();
    }
    return qAbs(sum) / 2;
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
TST_PatternFolder::TST_PatternFolder(QObject *parent)
    : QObject(parent)
{}

//---------------------------------------------------------------------------------------------------------------------
void TST_PatternFolder::oneArtboardPerBlockInOrder() const
{
    Fixture f;
    QVector<FolderStep> steps = f.steps();
    QCOMPARE(steps.size(), 3);
    QCOMPARE(steps.at(0).title, QStringLiteral("Schritt 1"));
    QCOMPARE(steps.at(0).name, QStringLiteral("Front"));
    QCOMPARE(steps.at(1).title, QStringLiteral("Schritt 2"));
    QCOMPARE(steps.at(1).name, QStringLiteral("Plain"));
    QCOMPARE(steps.at(2).title, QStringLiteral("Schritt 3"));
    QCOMPARE(steps.at(2).name, QString::fromUtf8("Marked \"Rock\" größer"));
    for (const FolderStep &step : steps)
    {
        QVERIFY(step.width > 0 && step.height > 0);
    }

    // The order of the steps is the order of the draft blocks in the file.
    f.root.insertBefore(f.block(2), f.block(0));
    steps = f.steps();
    QCOMPARE(steps.at(0).name, QString::fromUtf8("Marked \"Rock\" größer"));
    QCOMPARE(steps.at(0).title, QStringLiteral("Schritt 1"));
    QCOMPARE(steps.at(1).name, QStringLiteral("Front"));

    // The script lists exactly these sheets, in this order.
    const QString jsx = PatternFolder::jsx(steps, FolderTarget());
    QCOMPARE(jsx.count(QStringLiteral("\"title\":")), 3);
    const int first = jsx.indexOf(QStringLiteral("\"title\":\"Schritt 1\""));
    const int second = jsx.indexOf(QStringLiteral("\"title\":\"Schritt 2\""));
    const int third = jsx.indexOf(QStringLiteral("\"title\":\"Schritt 3\""));
    QVERIFY(first > 0 && second > first && third > second);
    QVERIFY(jsx.indexOf(QStringLiteral("\"name\":\"Front\"")) > second);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PatternFolder::rotatedAreaIsOneClosedFilledPath() const
{
    const Fixture f;
    const FolderStep step = f.steps().at(0);
    const FolderLayer layer = step.layer(QStringLiteral("rotated"));
    QCOMPARE(layer.items.size(), 1);
    const FolderItem item = layer.items.first();
    QCOMPARE(item.fill, QStringLiteral("#F6C445"));
    QCOMPARE(item.opacity, 55.0);
    QVERIFY(item.stroke.isEmpty());

    // One figure, closed.
    const QPainterPath path = item.path;
    int moves = 0;
    for (int i = 0; i < path.elementCount(); ++i)
    {
        moves += path.elementAt(i).isMoveTo() ? 1 : 0;
    }
    QCOMPARE(moves, 1);
    QVERIFY(isNear(start(path), end(path)));

    // It is the paper that turned: pivot, new dart leg, shoulder, armhole down to the cut, back to the pivot.
    const Placement at(scissorsLine(step).path, QPointF(10, 20), false);
    const QPointF pivot(10, 20);
    QVERIFY(path.contains(at.map(turned(pivot, QPointF(15, 12), 20))));  // between shoulder and apex
    QVERIFY(!path.contains(at.map(QPointF(5, 30))));                     // the part that stayed
    QVERIFY(!path.contains(at.map(QPointF(8, 12))));                     // beyond the other dart leg
    // The helper 11-12 was split at the cut; its loose half must not add a spike or a hole.
    const qreal wedge = area(path) / (pt * pt);
    QVERIFY2(wedge > 40 && wedge < 75, qPrintable(QString::number(wedge)));
    // The border runs through the pivot and through the turned twin of the cut point.
    const QPolygonF outline = path.toFillPolygon();
    bool throughPivot = false;
    bool throughTwin = false;
    for (const QPointF &p : outline)
    {
        throughPivot = throughPivot || isNear(p, at.map(pivot));
        throughTwin = throughTwin || isNear(p, at.map(turned(pivot, QPointF(19, 15), 20)));
    }
    QVERIFY(throughPivot);
    QVERIFY(throughTwin);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PatternFolder::scissorsLineCarriesSymbolAt45Percent() const
{
    const Fixture f;
    const FolderStep step = f.steps().at(0);
    const FolderLayer layer = step.layer(QStringLiteral("scissors"));

    // The cut: red, dashed, from the pivot to the cut point.
    const FolderItem cut = scissorsLine(step);
    QCOMPARE(cut.stroke, QStringLiteral("#E94F37"));
    QVERIFY(cut.fill.isEmpty());
    QVERIFY(cut.dash.size() >= 2);
    const QLineF cutLine(start(cut.path), end(cut.path));
    QVERIFY(qAbs(cutLine.length() - QLineF(QPointF(10, 20), QPointF(19, 15)).length() * pt) < 0.01);

    // The symbol: two blades (straight lines) and two finger rings (closed), red, drawn as paths.
    QVector<QLineF> blades;
    int rings = 0;
    for (const FolderItem &item : layer.items)
    {
        QVERIFY(!item.isText);
        QCOMPARE(item.stroke, QStringLiteral("#E94F37"));
        if (!item.dash.isEmpty())
        {
            continue;
        }
        if (item.path.elementCount() == 2)
        {
            blades.append(QLineF(start(item.path), end(item.path)));
        }
        else
        {
            QVERIFY(isNear(start(item.path), end(item.path)));
            ++rings;
        }
    }
    QCOMPARE(blades.size(), 2);
    QCOMPARE(rings, 2);

    // The blades cross on the line, at 45 % of its length counted from the edge (the cut point, not the pivot).
    QPointF crossing;
    QCOMPARE(blades.at(0).intersects(blades.at(1), &crossing), QLineF::BoundedIntersection);
    const Placement at(cut.path, QPointF(10, 20), false);
    const QPointF edge = at.map(QPointF(19, 15));
    const QPointF pivot = at.map(QPointF(10, 20));
    const QPointF wanted = edge + (pivot - edge) * 0.45;
    QVERIFY2(isNear(crossing, wanted), qPrintable(QStringLiteral("%1 %2 / %3 %4").arg(crossing.x()).arg(crossing.y())
                                                    .arg(wanted.x()).arg(wanted.y())));
    // The tips point to the pivot.
    for (const QLineF &blade : qAsConst(blades))
    {
        QVERIFY(QLineF(blade.p2(), pivot).length() < QLineF(blade.p1(), pivot).length());
    }
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PatternFolder::hiddenOldPositionIsExported() const
{
    const Fixture f;
    // The group is hidden in Seamly.
    QDomElement old;
    const QDomElement groups = f.block(0).firstChildElement(QStringLiteral("groups"));
    for (QDomElement g = groups.firstChildElement(); !g.isNull(); g = g.nextSiblingElement())
    {
        if (g.attribute(QStringLiteral("name")) == QString::fromUtf8("Mappe: Alte Lage"))
        {
            old = g;
        }
    }
    QVERIFY(!old.isNull());
    QCOMPARE(old.attribute(QStringLiteral("visible")), QStringLiteral("false"));
    int oldEdges = 0;
    for (quint32 id : PatternFolder::members(f.block(0), PivotCut::groupOldPosition()))
    {
        oldEdges += f.element(id).tagName() == QLatin1String("point") ? 0 : 1;
    }
    QVERIFY(oldEdges >= 3);

    const FolderStep step = f.steps().at(0);
    const FolderLayer layer = step.layer(QStringLiteral("oldPosition"));
    QCOMPARE(layer.items.size(), oldEdges);
    for (const FolderItem &item : layer.items)
    {
        QCOMPARE(item.stroke, QStringLiteral("#999999"));
        QVERIFY(item.dash.size() >= 2);
        QVERIFY(item.fill.isEmpty());
    }
    // The shoulder line 3-5 where it was before the step.
    const Placement at(scissorsLine(step).path, QPointF(10, 20), false);
    bool found = false;
    for (const FolderItem &item : layer.items)
    {
        found = found || (item.path.elementCount() == 2 && isNear(start(item.path), at.map(QPointF(12.083778, 8.182307)))
                          && isNear(end(item.path), at.map(QPointF(18, 10))));
    }
    QVERIFY(found);

    // Neither the old position nor the cut are drawn again as part of the black pattern.
    int edges = 0;
    const QDomElement calc = f.block(0).firstChildElement(QStringLiteral("calculation"));
    for (QDomElement e = calc.firstChildElement(); !e.isNull(); e = e.nextSiblingElement())
    {
        edges += e.tagName() == QLatin1String("point") ? 0 : 1;
    }
    QCOMPARE(step.layer(QStringLiteral("pattern")).items.size(), edges - oldEdges - 1);
    for (const FolderItem &item : step.layer(QStringLiteral("pattern")).items)
    {
        QCOMPARE(item.stroke, QStringLiteral("#000000"));
    }
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PatternFolder::blockWithoutGroupsIsPlain() const
{
    const Fixture f;
    const FolderStep step = f.steps().at(1);
    QCOMPARE(step.layers.size(), 2);
    QCOMPARE(step.layers.at(0).key, QStringLiteral("pattern"));
    QCOMPARE(step.layers.at(1).key, QStringLiteral("title"));

    // Black, whatever colour the lines have in Seamly; a line without a pen is not drawn.
    const FolderLayer drawing = step.layers.at(0);
    QCOMPARE(drawing.items.size(), 2);
    for (const FolderItem &item : drawing.items)
    {
        QCOMPARE(item.stroke, QStringLiteral("#000000"));
        QVERIFY(item.fill.isEmpty());
        QVERIFY(item.dash.isEmpty());
    }
    QVERIFY(qAbs(QLineF(start(drawing.items.at(0).path), end(drawing.items.at(0).path)).length() - 10 * pt) < 0.01);

    // The title: "Schritt N" and the name of the block.
    const FolderLayer title = step.layers.at(1);
    QCOMPARE(title.items.size(), 2);
    QVERIFY(title.items.at(0).isText && title.items.at(1).isText);
    QCOMPARE(title.items.at(0).text, QStringLiteral("Schritt 2"));
    QVERIFY(title.items.at(0).bold);
    QCOMPARE(title.items.at(1).text, QStringLiteral("Plain"));

    // The same sheet for a block that was never cut.
    const Fixture untouched(false);
    const FolderStep front = untouched.steps().at(0);
    QCOMPARE(front.layers.size(), 2);
    QCOMPARE(front.layer(QStringLiteral("pattern")).items.size(), 14);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PatternFolder::plainExportScriptIsUnchanged() const
{
    // The script the plain export fills in is the one of before the pattern folder ...
    QFile resource(QStringLiteral(":/illustrator/seamly_to_illustrator.jsx"));
    QVERIFY(resource.open(QIODevice::ReadOnly));
    const QByteArray scriptBytes = resource.readAll().replace("\r\n", "\n");
    QCOMPARE(QString::fromLatin1(QCryptographicHash::hash(scriptBytes, QCryptographicHash::Sha1).toHex()),
             QStringLiteral("5748e302a775a9f0c7857d7c54be93f84f99cf8e"));
    const QString script = QString::fromUtf8(scriptBytes);

    // ... and it is filled in byte for byte as before.
    IllustratorBlock front;
    front.name = QString::fromUtf8("Vorderteil \"groß\"");
    front.svg = QStringLiteral("/tmp/Seamly2D-Illustrator/20261221-101500/block_01.svg");
    front.width = 623.62204724409446;
    front.height = 1247.25;
    IllustratorBlock back;
    back.name = QStringLiteral("Back");
    back.svg = QStringLiteral("/tmp/Seamly2D-Illustrator/20261221-101500/block_02.svg");
    back.width = 500;
    back.height = 0.5;

    const QString existing = PatternFolder::blocksJsx(script, false, QString::fromUtf8("/Users/yann/Mappe/Blüse.ai"),
                                                      56.692913385826778, {front, back});
    const QString config = QString::fromUtf8(
        "{\"blocks\":[{\"height\":1247.25,\"name\":\"Vorderteil \\\"groß\\\"\","
        "\"svg\":\"/tmp/Seamly2D-Illustrator/20261221-101500/block_01.svg\",\"width\":623.6220472440945},"
        "{\"height\":0.5,\"name\":\"Back\",\"svg\":\"/tmp/Seamly2D-Illustrator/20261221-101500/block_02.svg\","
        "\"width\":500}],\"file\":\"/Users/yann/Mappe/Blüse.ai\",\"gap\":56.69291338582678,\"newDocument\":false}");
    QString expected = script;
    expected.replace(QStringLiteral("/*@CONFIG@*/null"), config);
    QVERIFY(expected != script);
    QCOMPARE(existing, expected);

    const QString fresh = PatternFolder::blocksJsx(script, true, QString(), 28.5, {back});
    expected = script;
    expected.replace(QStringLiteral("/*@CONFIG@*/null"),
                     QStringLiteral("{\"blocks\":[{\"height\":0.5,\"name\":\"Back\","
                                    "\"svg\":\"/tmp/Seamly2D-Illustrator/20261221-101500/block_02.svg\","
                                    "\"width\":500}],\"file\":\"\",\"gap\":28.5,\"newDocument\":true}"));
    QCOMPARE(fresh, expected);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PatternFolder::pivotIsMarkedAndLabelled() const
{
    const Fixture f;
    const FolderStep step = f.steps().at(0);
    const FolderLayer layer = step.layer(QStringLiteral("pivot"));
    QCOMPARE(layer.items.size(), 3);
    const Placement at(scissorsLine(step).path, QPointF(10, 20), false);
    const QPointF pivot = at.map(QPointF(10, 20));

    // A ring (white inside), a dot, and the word.
    const FolderItem ring = layer.items.at(0);
    const FolderItem dot = layer.items.at(1);
    const FolderItem label = layer.items.at(2);
    QVERIFY(!ring.isText && !dot.isText && label.isText);
    QVERIFY(isNear(ring.path.boundingRect().center(), pivot, 0.05));
    QVERIFY(isNear(dot.path.boundingRect().center(), pivot, 0.05));
    QVERIFY(ring.path.boundingRect().width() > dot.path.boundingRect().width() * 2);
    QCOMPARE(ring.stroke, QStringLiteral("#000000"));
    QCOMPARE(ring.fill, QStringLiteral("#FFFFFF"));
    QCOMPARE(dot.fill, QStringLiteral("#000000"));
    QCOMPARE(label.text, QStringLiteral("Drehpunkt"));
    QVERIFY(label.pos.x() > pivot.x() && QLineF(label.pos, pivot).length() < 30);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PatternFolder::arrowTurnsFromOldToNewLeg() const
{
    for (qreal angle : {20.0, -15.0})
    {
        const Fixture f(true, angle);
        const FolderStep step = f.steps().at(0);
        const FolderLayer layer = step.layer(QStringLiteral("arrow"));
        QCOMPARE(layer.items.size(), 2); // the arc and its head
        const Placement at(scissorsLine(step).path, QPointF(10, 20), false);
        const QPointF pivot = at.map(QPointF(10, 20));

        const FolderItem arc = layer.items.at(0);
        QCOMPARE(arc.stroke, QStringLiteral("#000000"));
        QVERIFY(arc.fill.isEmpty());
        const QLineF from(pivot, start(arc.path));
        const QLineF to(pivot, end(arc.path));
        // An arc around the pivot ...
        QVERIFY(from.length() > 20);
        QVERIFY(qAbs(from.length() - to.length()) < 0.01);
        QVERIFY(qAbs(QLineF(pivot, arc.path.pointAtPercent(0.5)).length() - from.length()) < 0.05);
        // ... as wide as the turn, in its direction ...
        qreal sweep = from.angleTo(to);
        sweep = sweep > 180 ? sweep - 360 : sweep;
        QVERIFY2(qAbs(sweep - angle) < 0.01, qPrintable(QString::number(sweep)));
        // ... that starts on a leg of the old position and ends on the same leg after the turn.
        bool onOldLeg = false;
        for (const FolderItem &old : step.layer(QStringLiteral("oldPosition")).items)
        {
            for (const QPointF &p : {start(old.path), end(old.path)})
            {
                const QLineF leg(pivot, p);
                const qreal between = leg.angleTo(from);
                onOldLeg = onOldLeg || (leg.length() > 1 && qMin(between, 360 - between) < 0.01);
            }
        }
        QVERIFY(onOldLeg);

        // The head: a filled triangle whose tip is the end of the arc.
        const FolderItem head = layer.items.at(1);
        QCOMPARE(head.fill, QStringLiteral("#000000"));
        QVERIFY(isNear(start(head.path), end(arc.path)));
        QVERIFY(isNear(start(head.path), end(head.path)));
    }

    // Without the old position nobody knows how far it turned: no arrow.
    Fixture f(false);
    PivotCutRequest request;
    request.pivot = 1;
    request.cutPoint = 10;
    request.sidePoint = 3;
    request.angle = 20;
    request.keepOldPosition = false;
    QDomElement front = f.block(0);
    QString error;
    QVERIFY(PivotCut::apply(front, request, [&f]() { return ++f.id; }, []() { return QStringLiteral("X"); }, &error));
    const FolderStep step = f.steps().at(0);
    QVERIFY(step.layer(QStringLiteral("arrow")).items.isEmpty());
    QVERIFY(step.layer(QStringLiteral("oldPosition")).items.isEmpty());
    QCOMPARE(step.layer(QStringLiteral("rotated")).items.size(), 1);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PatternFolder::handColouredAreaIsFilled() const
{
    const Fixture f;
    const FolderStep step = f.steps().at(2);
    const FolderLayer layer = step.layer(QStringLiteral("area"));
    QCOMPARE(layer.items.size(), 1);
    const FolderItem item = layer.items.first();
    QVERIFY(!item.fill.isEmpty());
    QVERIFY(item.fill != QStringLiteral("#F6C445"));
    QVERIFY(item.stroke.isEmpty());
    QVERIFY(isNear(start(item.path), end(item.path)));
    QVERIFY(qAbs(area(item.path) - 100 * pt * pt) < 1);
    // Below the black pattern.
    QCOMPARE(step.layers.first().key, QStringLiteral("area"));
    // The marked lines stay part of the pattern.
    QCOMPARE(step.layer(QStringLiteral("pattern")).items.size(), 5);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PatternFolder::openAreaIsStrokedInstead() const
{
    Fixture f;
    // Take one side out of the group: nothing closes any more.
    QDomElement group = f.block(2).firstChildElement(QStringLiteral("groups")).firstChildElement();
    for (QDomElement item = group.firstChildElement(); !item.isNull(); item = item.nextSiblingElement())
    {
        if (item.attribute(QStringLiteral("object")) == QLatin1String("313"))
        {
            group.removeChild(item);
            break;
        }
    }
    const FolderLayer layer = f.steps().at(2).layer(QStringLiteral("area"));
    QCOMPARE(layer.items.size(), 3);
    for (const FolderItem &item : layer.items)
    {
        QVERIFY(item.fill.isEmpty());
        QVERIFY(!item.stroke.isEmpty());
        QVERIFY(item.strokeWidth > 2);
    }
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PatternFolder::handMarkedScissorsLineStartsAtItsFirstPoint() const
{
    const Fixture f;
    const FolderStep step = f.steps().at(2);
    const FolderLayer layer = step.layer(QStringLiteral("scissors"));
    QCOMPARE(layer.items.size(), 5); // line, two blades, two rings
    const FolderItem cut = scissorsLine(step);
    QVector<QLineF> blades;
    for (const FolderItem &item : layer.items)
    {
        if (item.dash.isEmpty() && item.path.elementCount() == 2)
        {
            blades.append(QLineF(start(item.path), end(item.path)));
        }
    }
    QCOMPARE(blades.size(), 2);
    QPointF crossing;
    QCOMPARE(blades.at(0).intersects(blades.at(1), &crossing), QLineF::BoundedIntersection);
    QVERIFY(isNear(crossing, start(cut.path) + (end(cut.path) - start(cut.path)) * 0.45));
    // No pivot, no arrow.
    QVERIFY(step.layer(QStringLiteral("pivot")).items.isEmpty());
    QVERIFY(step.layer(QStringLiteral("arrow")).items.isEmpty());
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PatternFolder::sheetHoldsEverything() const
{
    const Fixture f;
    FolderOptions options;
    options.margin = 3; // cm
    for (const FolderStep &step : f.steps(options))
    {
        const QRectF sheet(-0.001, -0.001, step.width + 0.002, step.height + 0.002);
        QRectF drawing;
        for (const FolderLayer &layer : step.layers)
        {
            for (const FolderItem &item : layer.items)
            {
                if (item.isText)
                {
                    QVERIFY2(sheet.contains(item.pos), qPrintable(step.name + QLatin1Char(' ') + item.text));
                }
                else
                {
                    const QRectF r = item.path.boundingRect(); // may be flat: a horizontal line
                    QVERIFY2(sheet.contains(r.topLeft()) && sheet.contains(r.bottomRight()),
                             qPrintable(step.name + QLatin1Char(' ') + layer.key));
                    drawing = drawing.united(item.path.boundingRect());
                }
            }
        }
        // The margin around the drawing, and room for the title above it.
        QVERIFY(drawing.left() >= 3 * pt - 0.01);
        QVERIFY(step.width - drawing.right() >= 3 * pt - 0.01);
        QVERIFY(step.height - drawing.bottom() >= 3 * pt - 0.01);
        const FolderLayer title = step.layer(QStringLiteral("title"));
        QVERIFY(drawing.top() >= title.items.last().pos.y() + 3 * pt - 0.01);
    }

    // Layers from the bottom to the top.
    QStringList keys;
    const FolderStep front = f.steps().at(0);
    for (const FolderLayer &layer : front.layers)
    {
        keys.append(layer.key);
        QVERIFY(!layer.name.isEmpty());
    }
    QCOMPARE(keys, QStringList({QStringLiteral("rotated"), QStringLiteral("oldPosition"), QStringLiteral("pattern"),
                                QStringLiteral("scissors"), QStringLiteral("arrow"), QStringLiteral("pivot"),
                                QStringLiteral("title")}));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PatternFolder::pointNamesOnlyWhenAsked() const
{
    const Fixture f;
    QVERIFY(f.steps().at(1).layer(QStringLiteral("names")).items.isEmpty());

    FolderOptions options;
    options.pointNames = true;
    const FolderLayer names = f.steps(options).at(1).layer(QStringLiteral("names"));
    QCOMPARE(names.items.size(), 2); // Q3 hides its name
    QCOMPARE(names.items.at(0).text, QStringLiteral("Q1"));
    QCOMPARE(names.items.at(1).text, QStringLiteral("Q2"));

    // The hidden copies of the old position have no names on the sheet.
    const FolderLayer front = f.steps(options).at(0).layer(QStringLiteral("names"));
    const QVector<quint32> old = PatternFolder::members(f.block(0), PivotCut::groupOldPosition());
    QStringList expected;
    const QDomElement calc = f.block(0).firstChildElement(QStringLiteral("calculation"));
    for (QDomElement e = calc.firstChildElement(QStringLiteral("point")); !e.isNull();
         e = e.nextSiblingElement(QStringLiteral("point")))
    {
        if (!old.contains(e.attribute(QStringLiteral("id")).toUInt())
            && e.attribute(QStringLiteral("showPointName")) != QLatin1String("false"))
        {
            expected.append(e.attribute(QStringLiteral("name")));
        }
    }
    QStringList shown;
    for (const FolderItem &item : front.items)
    {
        shown.append(item.text);
    }
    QCOMPARE(shown, expected);
    QVERIFY(shown.size() >= 15 && shown.contains(QStringLiteral("P")));
    QVERIFY(old.size() > 3);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PatternFolder::jsxIsPlainAsciiAndKeepsOrder() const
{
    const Fixture f;
    FolderTarget target;
    target.newDocument = false;
    target.file = QString::fromUtf8("/Users/yann/Mappe/Blüse \"1\".ai");
    target.gap = 40;
    const QString jsx = PatternFolder::jsx(f.steps(), target);

    // ExtendScript reads a script file in the encoding of the system unless told otherwise: keep to ASCII.
    for (const QChar c : jsx)
    {
        QVERIFY2(c.unicode() < 128, qPrintable(QString::number(c.unicode())));
    }
    QVERIFY(jsx.contains(QStringLiteral("Marked \\\"Rock\\\" gr\\u00f6\\u00dfer")));
    QVERIFY(jsx.contains(QStringLiteral("\"file\":\"/Users/yann/Mappe/Bl\\u00fcse \\\"1\\\".ai\"")));
    QVERIFY(jsx.contains(QStringLiteral("\"newDocument\":false")));
    QVERIFY(jsx.contains(QStringLiteral("\"gap\":40")));
    QVERIFY(jsx.contains(QStringLiteral("Drehpunkt")));
    QVERIFY(jsx.contains(QStringLiteral("[246,196,69]")));  // #F6C445
    QVERIFY(jsx.contains(QStringLiteral("[233,79,55]")));   // #E94F37
    QVERIFY(jsx.contains(QStringLiteral("[153,153,153]"))); // #999999
    QVERIFY(jsx.contains(QStringLiteral("\"opacity\":55")));

    // The layers of the document, from the bottom to the top, each once.
    const QRegularExpressionMatch match
        = QRegularExpression(QStringLiteral("\"layers\":\\[(\"[^\\]]*\")\\],\"steps\"")).match(jsx);
    QVERIFY(match.hasMatch());
    QCOMPARE(match.captured(1).count(QLatin1Char(',')) + 1, 9);
    QVERIFY(match.captured(1).startsWith(QLatin1Char('"') + f.steps().at(2).layer(QStringLiteral("area")).name));
    QVERIFY(match.captured(1).endsWith(f.steps().at(0).layer(QStringLiteral("title")).name + QLatin1Char('"')));

    // Nothing is drawn with a font: the scissors are paths. Text is only the title, the name and the pivot label.
    QCOMPARE(jsx.count(QStringLiteral("\"text\":")), 3 * 2 + 1);
    // The same input gives the same script.
    QCOMPARE(PatternFolder::jsx(f.steps(), target), jsx);
}

//---------------------------------------------------------------------------------------------------------------------
/**
 * Runs the script for real: in Node.js, against a stand-in for Illustrator's objects (illustrator/
 * mock_illustrator.js). Skipped where there is no Node.js.
 */
void TST_PatternFolder::scriptRunsInAMockIllustrator() const
{
    const QString node = QStandardPaths::findExecutable(QStringLiteral("node"));
    const QString mock = QFINDTESTDATA("illustrator/mock_illustrator.js");
    if (node.isEmpty() || mock.isEmpty())
    {
        QSKIP("Node.js or the mock was not found.");
    }
    QTemporaryDir folder;
    QVERIFY(folder.isValid());

    const Fixture f;
    const QVector<FolderStep> steps = f.steps();
    const auto run = [&](const FolderTarget &target, QJsonObject &report)
    {
        const QString path = folder.filePath(QStringLiteral("folder.jsx"));
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        {
            return false;
        }
        file.write(PatternFolder::jsx(steps, target).toUtf8());
        file.close();
        QProcess process;
        process.start(node, {mock, path});
        if (!process.waitForFinished(60000) || process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0)
        {
            qWarning("node: %s", process.readAllStandardError().constData());
            return false;
        }
        report = QJsonDocument::fromJson(process.readAllStandardOutput()).object();
        return !report.isEmpty();
    };

    QJsonObject report;
    QVERIFY(run(FolderTarget(), report));
    // The same answer the plain export gives: "OK:<sheets>:<documents>".
    QCOMPARE(report.value(QStringLiteral("result")).toString(), QStringLiteral("OK:3:1"));
    QVERIFY(report.value(QStringLiteral("ascii")).toBool());
    QVERIFY(report.value(QStringLiteral("es3")).toBool());
    const QJsonObject document = report.value(QStringLiteral("documents")).toArray().at(0).toObject();

    // One artboard per step, named after it, from left to right in the order of the steps, at full size.
    const QJsonArray boards = document.value(QStringLiteral("artboards")).toArray();
    QCOMPARE(boards.size(), 3);
    qreal right = -1e9;
    for (int i = 0; i < steps.size(); ++i)
    {
        const QJsonObject board = boards.at(i).toObject();
        const QJsonArray rect = board.value(QStringLiteral("rect")).toArray();
        QCOMPARE(board.value(QStringLiteral("name")).toString(), steps.at(i).title + QLatin1Char(' ') + steps.at(i).name);
        QVERIFY(qAbs(rect.at(2).toDouble() - rect.at(0).toDouble() - steps.at(i).width) < 0.01);
        QVERIFY(qAbs(rect.at(1).toDouble() - rect.at(3).toDouble() - steps.at(i).height) < 0.01);
        QVERIFY(rect.at(0).toDouble() > right);
        right = rect.at(2).toDouble();
    }

    // The layers lie in their order whatever step needs which one first, and hold what the sheets describe.
    QStringList layers;
    for (const QJsonValue &value : document.value(QStringLiteral("layers")).toArray())
    {
        layers.append(value.toString());
    }
    QHash<QString, int> wanted;
    QHash<QString, QStringList> sheets;
    QStringList order{QStringLiteral("Layer 1")};
    for (const QString &key : {QStringLiteral("area"), QStringLiteral("rotated"), QStringLiteral("oldPosition"),
                               QStringLiteral("pattern"), QStringLiteral("scissors"), QStringLiteral("arrow"),
                               QStringLiteral("pivot"), QStringLiteral("title")})
    {
        for (const FolderStep &step : steps)
        {
            const FolderLayer layer = step.layer(key);
            if (!layer.items.isEmpty())
            {
                wanted[layer.name] += static_cast<int>(layer.items.size());
                sheets[layer.name].append(step.title + QLatin1Char(' ') + step.name);
                if (!order.contains(layer.name))
                {
                    order.append(layer.name);
                }
            }
        }
    }
    QCOMPARE(layers, order);
    QCOMPARE(layers.size(), 9);
    for (const QString &name : qAsConst(order))
    {
        QCOMPARE(document.value(QStringLiteral("items")).toObject().value(name).toInt(), wanted.value(name));
        QStringList groups;
        for (const QJsonValue &value : document.value(QStringLiteral("groups")).toObject().value(name).toArray())
        {
            groups.append(value.toString());
        }
        QCOMPARE(groups, sheets.value(name)); // one group per sheet in every layer it uses
    }

    // A file that is not there is reported, not ignored.
    FolderTarget missing;
    missing.newDocument = false;
    missing.file = QStringLiteral("/nowhere/at all.ai");
    QVERIFY(run(missing, report));
    QCOMPARE(report.value(QStringLiteral("result")).toString(), QStringLiteral("ERR:file not found: /nowhere/at all.ai"));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PatternFolder::closedOutlinesDropLooseEnds() const
{
    // A square with a tail, a line into it that ends nowhere, and a diagonal that divides it.
    const QVector<QPainterPath> edges{line(0, 0, 10, 0),  line(10, 10, 10, 0), line(10, 10, 0, 10), line(0, 10, 0, 0),
                                      line(10, 0, 20, 0), line(0, 0, 4, 5),    line(0, 0, 10.0004, 10)};
    const QVector<QPainterPath> outlines = PatternFolder::closedOutlines(edges, 0.001);
    QCOMPARE(outlines.size(), 1);
    QVERIFY(qAbs(area(outlines.first()) - 100) < 0.01);
    QVERIFY(isNear(start(outlines.first()), end(outlines.first()), 0.001));
    QVERIFY(!outlines.first().contains(QPointF(15, 0.0)));

    // Two figures apart give two outlines; open chains give none.
    QVector<QPainterPath> two = edges;
    two << line(30, 0, 40, 0) << line(40, 0, 35, 8) << line(35, 8, 30, 0) << line(50, 0, 60, 0) << line(60, 0, 60, 9);
    QCOMPARE(PatternFolder::closedOutlines(two, 0.001).size(), 2);
    QVERIFY(PatternFolder::closedOutlines({line(0, 0, 1, 0), line(1, 0, 1, 1)}, 0.001).isEmpty());
    QVERIFY(PatternFolder::closedOutlines({}, 0.001).isEmpty());
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PatternFolder::closedOutlinesJoinWhereLinesMeet() const
{
    // A side that runs on past both corners, and sides that end on it: a point set on a line.
    QVector<QPainterPath> outlines = PatternFolder::closedOutlines(
        {line(0, -5, 0, 15), line(0, 0, 10, 0), line(10, 0, 10, 10), line(10, 10, 0, 10)}, 0.001);
    QCOMPARE(outlines.size(), 1);
    QVERIFY(qAbs(area(outlines.first()) - 100) < 0.01);

    // Four lines that cross like "#": the field in the middle.
    outlines = PatternFolder::closedOutlines(
        {line(-3, 0, 13, 0), line(-3, 10, 13, 10), line(0, -3, 0, 13), line(10, -3, 10, 13)}, 0.001);
    QCOMPARE(outlines.size(), 1);
    QVERIFY(qAbs(area(outlines.first()) - 100) < 0.01);

    // A line that ends on a curve cuts the curve there; both parts stay curves.
    QPainterPath curve(QPointF(0, 0));
    curve.cubicTo(0, 20, 20, 20, 20, 0);
    const QPointF onCurve = curve.pointAtPercent(0.5); // (10, 15)
    outlines = PatternFolder::closedOutlines({curve, line(0, 0, 10, 0), line(10, 0, onCurve.x(), onCurve.y())}, 0.001);
    QCOMPARE(outlines.size(), 1);
    QVERIFY(outlines.first().contains(QPointF(4, 6)));
    QVERIFY(!outlines.first().contains(QPointF(16, 6)));
    int curves = 0;
    for (int i = 0; i < outlines.first().elementCount(); ++i)
    {
        curves += outlines.first().elementAt(i).isCurveTo() ? 1 : 0;
    }
    QCOMPARE(curves, 1);
    // The half that is left follows the curve.
    QPainterPath whole = curve;
    whole.lineTo(0, 0);
    QVERIFY(qAbs(area(outlines.first()) - area(whole) / 2) < 0.05);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PatternFolder::closedOutlinesKeepCurves() const
{
    // A half disc: the curve stays a curve (no polygon), whichever way its edge was drawn.
    QPainterPath curve(QPointF(10, 0));
    curve.cubicTo(10, 13.3, 0, 13.3, 0, 0);
    const QVector<QPainterPath> outlines = PatternFolder::closedOutlines({line(0, 0, 10, 0), curve}, 0.001);
    QCOMPARE(outlines.size(), 1);
    int curves = 0;
    for (int i = 0; i < outlines.first().elementCount(); ++i)
    {
        curves += outlines.first().elementAt(i).isCurveTo() ? 1 : 0;
    }
    QCOMPARE(curves, 1);
    QVERIFY(outlines.first().contains(QPointF(5, 5)));
    QVERIFY(qAbs(area(outlines.first()) - area(PatternFolder::closedOutlines({curve.toReversed(), line(10, 0, 0, 0)},
                                                                             0.001).value(0))) < 0.01);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PatternFolder::rotationNeedsTwoPoints() const
{
    const QPointF pivot(3, 4);
    const QVector<QPointF> before{QPointF(10, 4), QPointF(3, 12), QPointF(20, 20)};
    QVector<QPointF> after;
    for (const QPointF &p : before)
    {
        after.append(turned(pivot, p, -33.5));
    }
    after.append(QPointF(100, 100));
    qreal angle = 0;
    QPointF from;
    QVERIFY(PatternFolder::rotation(pivot, before, after, 0.001, &angle, &from));
    QVERIFY(qAbs(angle + 33.5) < 1e-6);
    QCOMPARE(from, QPointF(20, 20));

    // One point alone could be chance; points that did not turn together are no rotation.
    QVERIFY(!PatternFolder::rotation(pivot, {before.at(0)}, {after.at(0)}, 0.001, &angle, &from));
    QVERIFY(!PatternFolder::rotation(pivot, before, {turned(pivot, before.at(0), 10), turned(pivot, before.at(1), 25)},
                                     0.001, &angle, &from));
    QVERIFY(!PatternFolder::rotation(pivot, {}, after, 0.001, &angle, &from));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PatternFolder::domGeometryReadsFreeObjects() const
{
    QDomDocument doc;
    doc.setContent(QStringLiteral(
        "<pattern><unit>mm</unit><draftBlock name=\"a\"><calculation>"
        "<point id=\"1\" name=\"A\" type=\"single\" x=\"1\" y=\"2\"/>"
        "<point id=\"2\" name=\"B\" type=\"single\" x=\"11\" y=\"2\"/>"
        "<point id=\"3\" name=\"C\" type=\"endLine\" basePoint=\"1\" length=\"5\" angle=\"0\"/>"
        "<spline id=\"4\" type=\"pathInteractive\">"
        "<pathPoint pSpline=\"1\" angle1=\"180\" angle2=\"0\" length1=\"0\" length2=\"3\"/>"
        "<pathPoint pSpline=\"2\" angle1=\"170\" angle2=\"350\" length1=\"2\" length2=\"1\"/>"
        "<pathPoint pSpline=\"1\" angle1=\"90\" angle2=\"270\" length1=\"4\" length2=\"0\"/></spline>"
        "<spline id=\"5\" type=\"simpleInteractive\" point1=\"1\" point4=\"2\" angle1=\"30\" angle2=\"200\" "
        "length1=\"3\" length2=\"4\"/>"
        "<spline id=\"6\" type=\"simpleInteractive\" point1=\"1\" point4=\"2\" angle1=\"30\" angle2=\"200\" "
        "length1=\"#x\" length2=\"4\"/>"
        "<arc id=\"7\" type=\"simple\" center=\"1\" radius=\"5\" angle1=\"10\" angle2=\"100\"/>"
        "<elArc id=\"8\" type=\"simple\" center=\"2\" radius1=\"5\" radius2=\"3\" angle1=\"0\" angle2=\"90\" "
        "rotationAngle=\"15\"/>"
        "</calculation></draftBlock></pattern>"));
    const DomBlockGeometry geometry(doc.documentElement());

    QPointF pos;
    QString name;
    QVERIFY(geometry.point(2, pos, name));
    QCOMPARE(pos, QPointF(11, 2));
    QCOMPARE(name, QStringLiteral("B"));
    QVERIFY(!geometry.point(3, pos, name)); // hangs on a tool
    QVERIFY(!geometry.point(99, pos, name));

    FreeCurve curve;
    QVERIFY(geometry.curve(4, curve));
    QCOMPARE(curve.nodes.size(), 3);
    QCOMPARE(curve.nodes.at(1).pos, QPointF(11, 2));
    QCOMPARE(curve.nodes.at(1).angle1, 170.0);
    QCOMPARE(curve.nodes.at(1).length2, 1.0);
    QVERIFY(geometry.curve(5, curve));
    QCOMPARE(curve.nodes.size(), 2);
    QCOMPARE(curve.nodes.at(0).angle2, 30.0);
    QCOMPARE(curve.nodes.at(0).length2, 3.0);
    QCOMPARE(curve.nodes.at(1).angle1, 200.0);
    QCOMPARE(curve.nodes.at(1).length1, 4.0);
    QVERIFY(!geometry.curve(6, curve)); // a formula
    QVERIFY(!geometry.curve(7, curve));

    FreeArc arc;
    QVERIFY(geometry.arc(7, arc));
    QVERIFY(!arc.elliptical);
    QCOMPARE(arc.center, QPointF(1, 2));
    QCOMPARE(arc.radius1, 5.0);
    QCOMPARE(arc.f1, 10.0);
    QCOMPARE(arc.f2, 100.0);
    QVERIFY(geometry.arc(8, arc));
    QVERIFY(arc.elliptical);
    QCOMPARE(arc.radius2, 3.0);
    QCOMPARE(arc.rotation, 15.0);

    // On the sheet: the arc is a quarter of a circle of 5 mm, the curves start and end at their points.
    const FolderStep step = PatternFolder::steps(doc.documentElement()).at(0);
    const FolderLayer drawing = step.layer(QStringLiteral("pattern"));
    QCOMPARE(drawing.items.size(), 4); // 4, 5, 7, 8; not the curve with the formula
    const qreal mm = 72.0 / 25.4;
    const QPointF a = start(drawing.items.at(1).path); // curve 5 starts at A, the centre of the arc
    const QPainterPath quarter = drawing.items.at(2).path;
    for (qreal t : {0.0, 0.2, 0.5, 0.77, 1.0})
    {
        QVERIFY(qAbs(QLineF(a, quarter.pointAtPercent(t)).length() - 5 * mm) < 0.001);
    }
    QVERIFY(qAbs(QLineF(a, start(quarter)).angle() - 10) < 1e-6);
    QVERIFY(qAbs(QLineF(a, end(quarter)).angle() - 100) < 1e-6);
    QVERIFY(qAbs(QLineF(a, quarter.pointAtPercent(0.5)).angle() - 55) < 1e-3);
    QVERIFY(qAbs(QLineF(start(drawing.items.at(1).path), end(drawing.items.at(1).path)).length() - 10 * mm) < 0.001);
    QVERIFY(isNear(start(drawing.items.at(0).path), end(drawing.items.at(0).path), 0.001));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PatternFolder::addToGroupCreatesAndExtends() const
{
    Fixture f(false);
    QDomElement plain = f.block(1);
    quint32 id = 500;
    const auto nextId = [&id]() { return ++id; };
    const QString before = f.doc.toString();

    QVERIFY(!PatternFolder::addToGroup(plain, PivotCut::groupScissors(), {}, nextId));
    QCOMPARE(f.doc.toString(), before);

    QVERIFY(PatternFolder::addToGroup(plain, PivotCut::groupScissors(), {210}, nextId));
    QCOMPARE(PatternFolder::members(plain, PivotCut::groupScissors()), QVector<quint32>({210}));
    const QDomElement group = plain.firstChildElement(QStringLiteral("groups")).firstChildElement();
    QCOMPARE(group.tagName(), QStringLiteral("group"));
    QCOMPARE(group.attribute(QStringLiteral("name")), QString::fromUtf8("Mappe: Schere"));
    QCOMPARE(group.attribute(QStringLiteral("id")), QStringLiteral("501"));
    QCOMPARE(group.attribute(QStringLiteral("visible")), QStringLiteral("true"));
    QCOMPARE(group.firstChildElement().attribute(QStringLiteral("object")), QStringLiteral("210"));
    QCOMPARE(group.firstChildElement().attribute(QStringLiteral("tool")), QStringLiteral("210"));

    // Again: nothing to do. One more: the same group grows.
    QVERIFY(!PatternFolder::addToGroup(plain, PivotCut::groupScissors(), {210}, nextId));
    QVERIFY(PatternFolder::addToGroup(plain, PivotCut::groupScissors(), {210, 211}, nextId));
    QCOMPARE(PatternFolder::members(plain, PivotCut::groupScissors()), QVector<quint32>({210, 211}));
    QCOMPARE(id, quint32(501));
    QCOMPARE(plain.firstChildElement(QStringLiteral("groups")).childNodes().size(), 1);

    // The sheet shows both.
    QCOMPARE(f.steps().at(1).layer(QStringLiteral("scissors")).items.size(), 10);
    QCOMPARE(f.steps().at(1).layer(QStringLiteral("pattern")).items.size(), 0);

    // A block without a groups element gets one, after the pieces (the order the file format wants).
    QDomElement front = f.block(0);
    front.removeChild(front.firstChildElement(QStringLiteral("groups")));
    QVERIFY(PatternFolder::addToGroup(front, PivotCut::groupArea(), {20, 21}, nextId));
    QCOMPARE(front.lastChildElement().tagName(), QStringLiteral("groups"));
    QCOMPARE(front.lastChildElement().previousSiblingElement().tagName(), QStringLiteral("pieces"));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_PatternFolder::borderObjectsAddJoiningLines() const
{
    const Fixture f(false);
    const DomBlockGeometry geometry(f.root);
    // The square of "Marked" as the area selection gives it: its corners. The lines between them come along (the
    // diagonal too: it lies inside, the sheet fills the outer border); the tail 301-304 does not.
    const QDomElement calc = f.block(2).firstChildElement(QStringLiteral("calculation"));
    QCOMPARE(PatternFolder::borderObjects(calc, {300, 301, 302, 303}, geometry),
             QVector<quint32>({300, 301, 302, 303, 310, 311, 312, 313, 315}));
    QCOMPARE(PatternFolder::borderObjects(calc, {302, 0, 302}, geometry), QVector<quint32>({302}));
    QVERIFY(PatternFolder::borderObjects(calc, {}, geometry).isEmpty());

    // Front, the paper above the bust line and left of the dart: the area selection names the points on its border,
    // among them B1 (13), which only sits on the line 8-9, and the neck curve 31, but no lines.
    const QDomElement front = f.block(0).firstChildElement(QStringLiteral("calculation"));
    const QVector<quint32> border = PatternFolder::borderObjects(front, {13, 9, 31, 4, 2, 1}, geometry);
    QCOMPARE(border, QVector<quint32>({13, 9, 31, 4, 2, 1, 20, 23, 26, 30}));

    // What the sheet makes of it: one closed area, although the line 8-9 runs on past B1.
    Fixture g(false);
    QDomElement block = g.block(0);
    quint32 id = 900;
    QVERIFY(PatternFolder::addToGroup(block, PivotCut::groupArea(), border, [&id]() { return ++id; }));
    const FolderStep step = g.steps().at(0);
    const FolderLayer layer = step.layer(QStringLiteral("area"));
    QCOMPARE(layer.items.size(), 1);
    QVERIFY(!layer.items.first().fill.isEmpty());
    const qreal size = area(layer.items.first().path) / (pt * pt);
    QVERIFY2(size > 85 && size < 105, qPrintable(QString::number(size)));
    // It ends at the bust line: nothing of the paper below it.
    const Placement at(step.layer(QStringLiteral("pattern")).items.first().path, QPointF(10, 20), false); // line 20
    QVERIFY(layer.items.first().path.contains(at.map(QPointF(3, 15))));
    QVERIFY(!layer.items.first().path.contains(at.map(QPointF(3, 25))));
}
