/******************************************************************************
 *   @file   tst_insertbakedblock.cpp
 **  @brief  Tests for taking a baked, independent draft block into another pattern.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#include "tst_insertbakedblock.h"

#include <QDir>
#include <QDomDocument>
#include <QFile>
#include <QSet>
#include <QtTest>

#include "../ifc/xml/draftblock_duplicator.h"
#include "../vtools/undocommands/insert_baked_block.h"

namespace
{
/** Short for the many tag and attribute names below. */
inline QString S(const char *text)
{
    return QString::fromUtf8(text);
}

// A baked, independent block with everything such a file can hold. Ids 1 to 60.
const char *sourceXml = R"(<pattern><version>0.7.6</version><unit>cm</unit>
<measurements>m.smis</measurements><variables/>
<draftBlock name="Bodice">
  <calculation>
    <point id="1" name="A" type="single" x="1" y="2" mx="0.1" my="0.2"/>
    <point id="2" name="B" type="single" x="11" y="2" mx="0.1" my="0.2"/>
    <point id="3" name="C" type="single" x="11" y="22" mx="0.1" my="0.2"/>
    <point id="4" name="D" type="single" x="1" y="22" mx="0.1" my="0.2" showPointName="false"/>
    <line id="5" firstPoint="1" secondPoint="2" lineColor="black" lineType="solidLine"/>
    <spline id="6" type="simpleInteractive" point1="2" point4="3" angle1="270" angle2="90"
            length1="3" length2="4" color="black"/>
    <spline id="7" type="pathInteractive" color="black">
      <pathPoint pSpline="3" angle1="0" angle2="180" length1="0" length2="2"/>
      <pathPoint pSpline="4" angle1="0" angle2="180" length1="2" length2="1"/>
      <pathPoint pSpline="1" angle1="270" angle2="90" length1="1" length2="0"/>
    </spline>
    <arc id="8" type="simple" center="1" radius="5" angle1="0" angle2="90" color="black"/>
    <elArc id="9" type="simple" center="2" radius1="5" radius2="3" angle1="0" angle2="90"
           rotationAngle="10" color="black"/>
    <line id="10" firstPoint="4" secondPoint="1" lineColor="black" lineType="dashLine"/>
  </calculation>
  <modeling>
    <point id="20" idObject="1" inUse="true" mx="0.1" my="0.2" type="modeling"/>
    <point id="21" idObject="2" inUse="true" mx="0.1" my="0.2" type="modeling"/>
    <spline id="22" idObject="6" inUse="true" type="modelingSpline"/>
    <point id="23" idObject="3" inUse="true" mx="0.1" my="0.2" type="modeling"/>
    <spline id="24" idObject="7" inUse="true" type="modelingPath"/>
    <point id="25" idObject="4" inUse="true" mx="0.1" my="0.2" type="modeling"/>
    <arc id="26" idObject="8" inUse="true" type="modeling"/>
    <point id="27" idObject="1" idTool="50" inUse="true" mx="0.1" my="0.2" type="modeling"/>
    <point id="28" idObject="3" idTool="50" inUse="true" mx="0.1" my="0.2" type="modeling"/>
    <path id="29" type="2" name="Internal" cut="false" inUse="true" lineType="solidLine">
      <nodes><node idObject="27" type="NodePoint"/><node idObject="28" type="NodePoint"/></nodes>
    </path>
    <point id="30" idObject="2" idTool="50" inUse="true" type="anchor"/>
    <point id="31" idObject="4" idTool="50" inUse="true" type="anchor"/>
    <path id="32" type="1" name="Seam" inUse="true">
      <nodes><node idObject="21" type="NodePoint"/><node idObject="23" type="NodePoint" before="1" after="1.5"/></nodes>
    </path>
  </modeling>
  <pieces>
    <piece id="50" name="Front" version="2" mx="3" my="4" width="1" seamAllowance="true" closed="1">
      <data letter="A" mx="10" my="20" width="6" height="4" fontSize="0" rotation="0" visible="true"
            centerAnchor="30" topLeftAnchor="30" bottomRightAnchor="31"/>
      <patternInfo mx="10" my="20" width="6" height="4" fontSize="0" rotation="0" visible="true" centerAnchor="31"/>
      <grainline mx="10" my="20" length="12" rotation="90" arrows="0" visible="true" topAnchor="30"
                 bottomAnchor="31"/>
      <nodes>
        <node idObject="20" type="NodePoint" notch="true" notchLength="0.5" notchWidth="0.25"/>
        <node idObject="21" type="NodePoint"/>
        <node idObject="22" type="NodeSpline" reverse="0"/>
        <node idObject="23" type="NodePoint" before="1" after="2"/>
        <node idObject="24" type="NodeSplinePath" reverse="0"/>
        <node idObject="26" type="NodeArc" reverse="0"/>
        <node idObject="25" type="NodePoint"/>
      </nodes>
      <csa><record start="21" path="32" end="23" reverse="0" includeAs="1"/></csa>
      <iPaths><record path="29"/></iPaths>
      <anchors><record>30</record><record>31</record></anchors>
    </piece>
  </pieces>
  <groups>
    <group id="60" name="Mappe: Schere" visible="true">
      <item object="5" tool="5"/><item object="1" tool="1"/><item object="6" tool="6"/>
    </group>
  </groups>
  <images><image id="40" name="photo" source="/tmp/photo.png" basepoint="1" xPos="1" yPos="2"/></images>
</draftBlock>
<draftBlock name="Sleeve">
  <calculation>
    <point id="12" name="S" type="single" x="31" y="2" mx="0.1" my="0.2"/>
    <point id="13" name="T" type="single" x="41" y="12" mx="0.1" my="0.2"/>
    <line id="14" firstPoint="12" secondPoint="13" lineColor="black" lineType="solidLine"/>
    <line id="15" firstPoint="13" secondPoint="1" lineColor="black" lineType="solidLine"/>
  </calculation>
  <modeling/><pieces/><groups/><images/>
</draftBlock>
</pattern>)";

// The open pattern: a constructed block (not independent) whose ids overlap with the source and reach up to 107.
const char *targetXml = R"(<pattern><version>0.7.6</version><unit>cm</unit>
<measurements>own.smis</measurements>
<variables><variable name="#ease" formula="2"/></variables>
<draftBlock name="Bodice">
  <calculation>
    <point id="1" name="A" type="single" x="0" y="0" mx="0.1" my="0.2"/>
    <point id="2" name="A1" type="endLine" basePoint="1" angle="0" length="#ease+@bust" lineType="solidLine"/>
    <point id="3" name="S" type="endLine" basePoint="2" angle="270" length="Line_A_A1" lineType="solidLine"/>
    <operation id="100" type="rotation" center="1" angle="45" suffix="r">
      <source><item idObject="2"/><item idObject="3"/></source>
      <destination><item idObject="101"/><item idObject="102"/></destination>
    </operation>
  </calculation>
  <modeling><point id="105" idObject="1" inUse="true" type="modeling"/></modeling>
  <pieces><piece id="106" name="P"><nodes><node idObject="105" type="NodePoint"/></nodes></piece></pieces>
  <groups><group id="107" name="g"><item object="2" tool="2"/></group></groups>
</draftBlock>
</pattern>)";

QDomDocument load(const char *xml)
{
    QDomDocument doc;
    doc.setContent(QString::fromUtf8(xml));
    return doc;
}

QDomElement block(const QDomDocument &doc, const QString &name)
{
    for (QDomElement e = doc.documentElement().firstChildElement(S("draftBlock")); !e.isNull();
         e = e.nextSiblingElement(S("draftBlock")))
    {
        if (e.attribute(S("name")) == name)
        {
            return e;
        }
    }
    return QDomElement();
}

QStringList blockNames(const QDomDocument &doc)
{
    QStringList names;
    for (QDomElement e = doc.documentElement().firstChildElement(S("draftBlock")); !e.isNull();
         e = e.nextSiblingElement(S("draftBlock")))
    {
        names.append(e.attribute(S("name")));
    }
    return names;
}

/** The first element below @p root with this tag and, if given, this attribute value. */
QDomElement find(const QDomElement &root, const QString &tag, const QString &attribute = QString(),
                 const QString &value = QString())
{
    const QDomNodeList list = root.elementsByTagName(tag);
    for (int i = 0; i < list.size(); ++i)
    {
        const QDomElement e = list.at(i).toElement();
        if (attribute.isEmpty() || e.attribute(attribute) == value)
        {
            return e;
        }
    }
    return QDomElement();
}

/** Every id a reference below @p root holds. */
QSet<quint32> referencedIds(const QDomElement &root)
{
    QSet<quint32> ids;
    DraftBlockDuplicator::remapIds(root, [&ids](const QString &id)
    {
        ids.insert(id.toUInt());
        return id;
    });
    ids.remove(0);
    return ids;
}

/** Ids and point names are unique in the whole document and every reference has a target. */
QString checkDocument(const QDomDocument &doc)
{
    QSet<quint32> ids;
    for (const quint32 id : DraftBlockDuplicator::definedIds(doc.documentElement()))
    {
        if (ids.contains(id))
        {
            return S("id %1 is defined twice").arg(id);
        }
        ids.insert(id);
    }
    QSet<QString> names;
    QSet<QString> blocks;
    for (QDomElement e = doc.documentElement().firstChildElement(S("draftBlock")); !e.isNull();
         e = e.nextSiblingElement(S("draftBlock")))
    {
        if (blocks.contains(e.attribute(S("name"))))
        {
            return S("block name %1 is used twice").arg(e.attribute(S("name")));
        }
        blocks.insert(e.attribute(S("name")));
        for (const QString &name : DraftBlockDuplicator::blockNames(e).all())
        {
            if (names.contains(name))
            {
                return S("point name %1 is used twice").arg(name);
            }
            names.insert(name);
        }
    }
    const QStringList dangling = InsertBakedBlock::danglingReferences(doc.documentElement(), doc.documentElement());
    if (!dangling.isEmpty())
    {
        return S("references without target: %1").arg(dangling.join(S(", ")));
    }
    return QString();
}

InsertBakedBlock::Prepared insert(const QDomDocument &source, QDomDocument &target,
                                  InsertBakedBlock::Options options = InsertBakedBlock::Options())
{
    const InsertBakedBlock::Prepared prepared = InsertBakedBlock::prepare(source, target, options);
    if (prepared.error.isEmpty())
    {
        InsertBakedBlock::insertBlocks(target.documentElement(), prepared.blocks);
    }
    return prepared;
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
TST_InsertBakedBlock::TST_InsertBakedBlock(QObject *parent)
    : QObject(parent)
{}

//---------------------------------------------------------------------------------------------------------------------
void TST_InsertBakedBlock::idsAreRemapped() const
{
    const QDomDocument source = load(sourceXml);
    QDomDocument target = load(targetXml);
    const InsertBakedBlock::Prepared prepared = InsertBakedBlock::prepare(source, target, {});
    QVERIFY2(prepared.error.isEmpty(), qUtf8Printable(prepared.error));
    QCOMPARE(prepared.blocks.size(), 2);

    // The target uses ids up to 107 (102 only as the result of an operation): everything new lies behind.
    QCOMPARE(prepared.firstId, 108u);
    QCOMPARE(prepared.lastId, 108u + 59u);
    for (const QDomElement &b : prepared.blocks)
    {
        for (const quint32 id : DraftBlockDuplicator::definedIds(b))
        {
            QVERIFY2(id >= prepared.firstId && id <= prepared.lastId, qPrintable(QString::number(id)));
        }
        // No reference may still hold an id of the source file.
        for (const quint32 id : referencedIds(b))
        {
            QVERIFY2(id >= prepared.firstId && id <= prepared.lastId, qPrintable(QString::number(id)));
        }
    }
    // A caller that knows of more ids in use (objects in memory) gets its way.
    InsertBakedBlock::Options options;
    options.minFreeId = 5000;
    QCOMPARE(InsertBakedBlock::prepare(source, target, options).firstId, 5000u);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_InsertBakedBlock::referencesFollow() const
{
    const QDomDocument source = load(sourceXml);
    QDomDocument target = load(targetXml);
    const InsertBakedBlock::Prepared prepared = insert(source, target);
    QVERIFY2(prepared.error.isEmpty(), qUtf8Printable(prepared.error));
    const QDomElement b = block(target, S("Bodice 2"));
    QVERIFY(!b.isNull());
    const auto id = [](quint32 old) { return QString::number(old + 107); };

    const QDomElement line = find(b, S("line"));
    QCOMPARE(line.attribute("id"), id(5));
    QCOMPARE(line.attribute("firstPoint"), id(1));
    QCOMPARE(line.attribute("secondPoint"), id(2));

    const QDomElement spline = find(b, S("spline"), S("type"), S("simpleInteractive"));
    QCOMPARE(spline.attribute("point1"), id(2));
    QCOMPARE(spline.attribute("point4"), id(3));
    QCOMPARE(spline.attribute("angle1"), S("270"));
    QCOMPARE(spline.attribute("length2"), S("4"));

    const QDomNodeList pathPoints = b.elementsByTagName(S("pathPoint"));
    QCOMPARE(pathPoints.size(), 3);
    QCOMPARE(pathPoints.at(0).toElement().attribute("pSpline"), id(3));
    QCOMPARE(pathPoints.at(1).toElement().attribute("pSpline"), id(4));
    QCOMPARE(pathPoints.at(2).toElement().attribute("pSpline"), id(1));

    QCOMPARE(find(b, S("arc"), S("type"), S("simple")).attribute("center"), id(1));
    QCOMPARE(find(b, S("elArc")).attribute("center"), id(2));

    // modeling
    const QDomElement modeling = b.firstChildElement(S("modeling"));
    const QDomElement node = find(modeling, S("point"), S("id"), id(27));
    QCOMPARE(node.attribute("idObject"), id(1));
    QCOMPARE(node.attribute("idTool"), id(50));
    QCOMPARE(find(modeling, S("spline"), S("id"), id(24)).attribute("idObject"), id(7));
    QCOMPARE(find(modeling, S("arc")).attribute("idObject"), id(8));
    const QDomElement internal = find(modeling, S("path"), S("id"), id(29));
    QCOMPARE(internal.attribute("type"), S("2")); // not an id
    QCOMPARE(find(internal, S("node")).attribute("idObject"), id(27));

    // piece
    const QDomElement piece = find(b, S("piece"));
    QCOMPARE(piece.attribute("id"), id(50));
    QCOMPARE(piece.attribute("version"), S("2"));
    const QDomNodeList nodes = piece.firstChildElement(S("nodes")).elementsByTagName(S("node"));
    QCOMPARE(nodes.size(), 7);
    const QVector<quint32> expected{20, 21, 22, 23, 24, 26, 25};
    for (int i = 0; i < nodes.size(); ++i)
    {
        QCOMPARE(nodes.at(i).toElement().attribute("idObject"), id(expected.at(i)));
    }
    QCOMPARE(nodes.at(3).toElement().attribute("before"), S("1"));
    const QDomElement data = piece.firstChildElement(S("data"));
    QCOMPARE(data.attribute("centerAnchor"), id(30));
    QCOMPARE(data.attribute("topLeftAnchor"), id(30));
    QCOMPARE(data.attribute("bottomRightAnchor"), id(31));
    QCOMPARE(data.attribute("mx"), S("10"));
    QCOMPARE(piece.firstChildElement(S("patternInfo")).attribute("centerAnchor"), id(31));
    const QDomElement grainline = piece.firstChildElement(S("grainline"));
    QCOMPARE(grainline.attribute("topAnchor"), id(30));
    QCOMPARE(grainline.attribute("bottomAnchor"), id(31));
    const QDomElement csa = find(piece.firstChildElement(S("csa")), S("record"));
    QCOMPARE(csa.attribute("start"), id(21));
    QCOMPARE(csa.attribute("path"), id(32));
    QCOMPARE(csa.attribute("end"), id(23));
    QCOMPARE(csa.attribute("includeAs"), S("1"));
    QCOMPARE(find(piece.firstChildElement(S("iPaths")), S("record")).attribute("path"), id(29));
    const QDomNodeList anchors = piece.firstChildElement(S("anchors")).elementsByTagName(S("record"));
    QCOMPARE(anchors.size(), 2);
    QCOMPARE(anchors.at(0).toElement().text(), id(30));
    QCOMPARE(anchors.at(1).toElement().text(), id(31));

    // groups: the name stays, it is how the pattern folder finds its marks
    const QDomElement group = find(b, S("group"));
    QCOMPARE(group.attribute("id"), id(60));
    QCOMPARE(group.attribute("name"), S("Mappe: Schere"));
    const QDomNodeList items = group.elementsByTagName(S("item"));
    QCOMPARE(items.size(), 3);
    QCOMPARE(items.at(0).toElement().attribute("object"), id(5));
    QCOMPARE(items.at(0).toElement().attribute("tool"), id(5));
    QCOMPARE(items.at(2).toElement().attribute("object"), id(6));

    // a block that refers to the block before it still does
    const QDomElement sleeve = block(target, S("Sleeve"));
    const QDomNodeList lines = sleeve.elementsByTagName(S("line"));
    QCOMPARE(lines.at(1).toElement().attribute("firstPoint"), id(13));
    QCOMPARE(lines.at(1).toElement().attribute("secondPoint"), id(1));

    QCOMPARE(checkDocument(target), QString());
}

//---------------------------------------------------------------------------------------------------------------------
void TST_InsertBakedBlock::namesMadeUnique() const
{
    const QDomDocument source = load(sourceXml);
    QDomDocument target = load(targetXml);
    const InsertBakedBlock::Prepared prepared = insert(source, target);
    QVERIFY2(prepared.error.isEmpty(), qUtf8Printable(prepared.error));

    // "Bodice" exists, "Sleeve" does not.
    QCOMPARE(prepared.names, QStringList({S("Bodice 2"), S("Sleeve")}));
    QCOMPARE(blockNames(target), QStringList({S("Bodice"), S("Bodice 2"), S("Sleeve")}));

    // A and S exist in the open pattern, B, C, D, T do not: only the clashing names get a suffix.
    const QDomElement b = block(target, S("Bodice 2"));
    QStringList names;
    for (QDomElement e = b.firstChildElement("calculation").firstChildElement("point"); !e.isNull();
         e = e.nextSiblingElement("point"))
    {
        names.append(e.attribute("name"));
    }
    QCOMPARE(names, QStringList({S("A_2"), S("B"), S("C"), S("D")}));
    const QDomElement sleeve = block(target, S("Sleeve"));
    QCOMPARE(find(sleeve, S("point")).attribute("name"), S("S_2"));
    QCOMPARE(prepared.renamedPoints.size(), 2);
    // Names that only exist as results of an operation of the open pattern count, too.
    QDomDocument source2 = load(sourceXml);
    find(source2.documentElement(), S("point"), S("name"), S("B"))
        .setAttribute("name", S("A1r"));
    QDomDocument target2 = load(targetXml);
    const InsertBakedBlock::Prepared second = insert(source2, target2);
    QVERIFY(second.renamedPoints.contains(S("A1r -> A1r_2")));

    // Labels, the piece and the group keep their names.
    QCOMPARE(find(b, S("piece")).attribute("name"), S("Front"));
    QCOMPARE(checkDocument(target), QString());
}

//---------------------------------------------------------------------------------------------------------------------
void TST_InsertBakedBlock::insertTwiceStaysValid() const
{
    const QDomDocument source = load(sourceXml);
    QDomDocument target = load(targetXml);
    for (int round = 1; round <= 3; ++round)
    {
        const InsertBakedBlock::Prepared prepared = insert(source, target);
        QVERIFY2(prepared.error.isEmpty(), qUtf8Printable(prepared.error));
        QCOMPARE(checkDocument(target), QString());
    }
    QCOMPARE(blockNames(target),
             QStringList({S("Bodice"), S("Bodice 2"), S("Sleeve"),
                          S("Bodice 3"), S("Sleeve 2"), S("Bodice 4"),
                          S("Sleeve 3")}));
    // First time only A and S clash; the second time every name does and "_2" is taken for some: all get "_3".
    const QDomElement third = block(target, S("Bodice 3"));
    QStringList names;
    for (QDomElement e = third.firstChildElement("calculation").firstChildElement("point"); !e.isNull();
         e = e.nextSiblingElement("point"))
    {
        names.append(e.attribute("name"));
    }
    QCOMPARE(names, QStringList({S("A_3"), S("B_3"), S("C_3"), S("D_3")}));
    QCOMPARE(find(block(target, S("Bodice 4")), S("point")).attribute("name"),
             S("A_4"));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_InsertBakedBlock::undoRemovesBlock() const
{
    const QDomDocument source = load(sourceXml);
    QDomDocument target = load(targetXml);
    const QString before = target.toString(2);
    const InsertBakedBlock::Prepared prepared = InsertBakedBlock::prepare(source, target, {});
    QVERIFY2(prepared.error.isEmpty(), qUtf8Printable(prepared.error));
    QCOMPARE(target.toString(2), before); // preparing alone changes nothing

    InsertBakedBlock::insertBlocks(target.documentElement(), prepared.blocks);
    const QString inserted = target.toString(2);
    QVERIFY(inserted != before);
    InsertBakedBlock::removeBlocks(target.documentElement(), prepared.names);
    QCOMPARE(target.toString(2), before);
    // redo gives the same document again
    InsertBakedBlock::insertBlocks(target.documentElement(), prepared.blocks);
    QCOMPARE(target.toString(2), inserted);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_InsertBakedBlock::otherBlocksUntouched() const
{
    const QDomDocument source = load(sourceXml);
    QDomDocument target = load(targetXml);
    const QDomDocument untouched = load(targetXml);
    const auto text = [](const QDomNode &node)
    {
        QString out;
        QTextStream stream(&out);
        node.save(stream, 2);
        return out;
    };
    const InsertBakedBlock::Prepared prepared = insert(source, target);
    QVERIFY2(prepared.error.isEmpty(), qUtf8Printable(prepared.error));

    QCOMPARE(text(block(target, S("Bodice"))), text(block(untouched, S("Bodice"))));
    for (const QString &tag : {S("measurements"), S("variables"), S("unit"),
                               S("version")})
    {
        QCOMPARE(text(target.documentElement().firstChildElement(tag)),
                 text(untouched.documentElement().firstChildElement(tag)));
    }
    // The new blocks stand behind the existing one.
    QCOMPARE(blockNames(target).first(), S("Bodice"));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_InsertBakedBlock::sourceIsNotChanged() const
{
    const QDomDocument source = load(sourceXml);
    const QString before = source.toString(2);
    QDomDocument target = load(targetXml);
    InsertBakedBlock::Options options;
    options.scale = 10;
    options.place = true;
    options.topLeft = QPointF(100, 100);
    QVERIFY(insert(source, target, options).error.isEmpty());
    QCOMPARE(source.toString(2), before);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_InsertBakedBlock::notIndependentIsRefused() const
{
    QDomDocument target = load(targetXml);
    const QString before = target.toString(2);
    // The open pattern itself is a constructed block: as a source it must be refused.
    const InsertBakedBlock::Prepared prepared = InsertBakedBlock::prepare(load(targetXml), target, {});
    QVERIFY(prepared.blocks.isEmpty());
    QVERIFY2(prepared.error.contains(S("Bodice")), qUtf8Printable(prepared.error));
    QCOMPARE(target.toString(2), before);

    QDomDocument empty;
    empty.setContent(S("<pattern><unit>cm</unit></pattern>"));
    QVERIFY(!InsertBakedBlock::prepare(empty, target, {}).error.isEmpty());
}

//---------------------------------------------------------------------------------------------------------------------
void TST_InsertBakedBlock::leftFormulaIsRefused() const
{
    // The calculation is independent, but a seam allowance still needs a variable of the basic block's file.
    QDomDocument source = load(sourceXml);
    find(source.documentElement(), S("piece")).setAttribute("width", S("#seam"));
    QDomDocument target = load(targetXml);
    const InsertBakedBlock::Prepared prepared = InsertBakedBlock::prepare(source, target, {});
    QVERIFY(prepared.blocks.isEmpty());
    QVERIFY2(prepared.error.contains(S("#seam")), qUtf8Printable(prepared.error));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_InsertBakedBlock::danglingReferenceIsRefused() const
{
    QDomDocument source = load(sourceXml);
    find(source.documentElement(), S("line")).setAttribute("secondPoint", S("999"));
    QDomDocument target = load(targetXml);
    const InsertBakedBlock::Prepared prepared = InsertBakedBlock::prepare(source, target, {});
    QVERIFY(prepared.blocks.isEmpty());
    QVERIFY2(prepared.error.contains(S("999")), qUtf8Printable(prepared.error));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_InsertBakedBlock::blockIsPlaced() const
{
    const QDomDocument source = load(sourceXml);
    QCOMPARE(InsertBakedBlock::pointsRect(source.documentElement()), QRectF(QPointF(1, 2), QPointF(41, 22)));

    QDomDocument target = load(targetXml);
    InsertBakedBlock::Options options;
    options.place = true;
    options.topLeft = QPointF(200, -50);
    const InsertBakedBlock::Prepared prepared = insert(source, target, options);
    QVERIFY2(prepared.error.isEmpty(), qUtf8Printable(prepared.error));

    // Both blocks of the file moved by the same amount (199, -52): they keep their arrangement.
    const QDomElement a = find(block(target, S("Bodice 2")), S("point"));
    QCOMPARE(a.attribute("x").toDouble(), 200.0);
    QCOMPARE(a.attribute("y").toDouble(), -50.0);
    const QDomElement s = find(block(target, S("Sleeve")), S("point"));
    QCOMPARE(s.attribute("x").toDouble(), 230.0);
    QCOMPARE(s.attribute("y").toDouble(), -50.0);
    QCOMPARE(InsertBakedBlock::pointsRect(block(target, S("Bodice 2"))),
             QRectF(QPointF(200, -50), QPointF(210, -30)));
    // Label offsets, handles and the piece's place on the piece sheet are not positions in the draft.
    QCOMPARE(a.attribute("mx"), S("0.1"));
    QCOMPARE(find(block(target, S("Bodice 2")), S("piece")).attribute("mx"), S("3"));
    // The open pattern's own point did not move.
    QCOMPARE(find(block(target, S("Bodice")), S("point")).attribute("x"), S("0"));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_InsertBakedBlock::lengthsFollowTheUnit() const
{
    const QDomDocument source = load(sourceXml); // cm
    QDomDocument target = load(targetXml);       // pretend it is in mm
    InsertBakedBlock::Options options;
    options.scale = 10;
    const InsertBakedBlock::Prepared prepared = insert(source, target, options);
    QVERIFY2(prepared.error.isEmpty(), qUtf8Printable(prepared.error));
    const QDomElement b = block(target, S("Bodice 2"));

    const QDomElement c = find(b, S("point"), S("name"), S("C"));
    QCOMPARE(c.attribute("x").toDouble(), 110.0);
    QCOMPARE(c.attribute("y").toDouble(), 220.0);
    QCOMPARE(c.attribute("mx").toDouble(), 1.0);
    const QDomElement spline = find(b, S("spline"), S("type"), S("simpleInteractive"));
    QCOMPARE(spline.attribute("length1").toDouble(), 30.0);
    QCOMPARE(spline.attribute("length2").toDouble(), 40.0);
    QCOMPARE(spline.attribute("angle1"), S("270"));
    QCOMPARE(b.elementsByTagName(S("pathPoint")).at(1).toElement().attribute("length1").toDouble(), 20.0);
    QCOMPARE(find(b, S("arc"), S("type"), S("simple")).attribute("radius").toDouble(), 50.0);
    const QDomElement elArc = find(b, S("elArc"));
    QCOMPARE(elArc.attribute("radius1").toDouble(), 50.0);
    QCOMPARE(elArc.attribute("radius2").toDouble(), 30.0);
    QCOMPARE(elArc.attribute("rotationAngle"), S("10"));

    const QDomElement piece = find(b, S("piece"));
    QCOMPARE(piece.attribute("width").toDouble(), 10.0);
    QCOMPARE(piece.attribute("mx").toDouble(), 30.0);
    const QDomNodeList nodes = piece.firstChildElement(S("nodes")).elementsByTagName(S("node"));
    QCOMPARE(nodes.at(0).toElement().attribute("notchLength").toDouble(), 5.0);
    QCOMPARE(nodes.at(0).toElement().attribute("notchWidth").toDouble(), 2.5);
    QCOMPARE(nodes.at(3).toElement().attribute("before").toDouble(), 10.0);
    QCOMPARE(nodes.at(3).toElement().attribute("after").toDouble(), 20.0);
    const QDomElement data = piece.firstChildElement(S("data"));
    QCOMPARE(data.attribute("width").toDouble(), 60.0);
    QCOMPARE(data.attribute("height").toDouble(), 40.0);
    QCOMPARE(data.attribute("mx"), S("10")); // label positions are pixels
    const QDomElement grainline = piece.firstChildElement(S("grainline"));
    QCOMPARE(grainline.attribute("length").toDouble(), 120.0);
    QCOMPARE(grainline.attribute("rotation"), S("90"));
    // custom seam allowance path in modeling
    const QDomElement seam = find(b.firstChildElement(S("modeling")), S("path"),
                                  S("name"), S("Seam"));
    QCOMPARE(seam.elementsByTagName(S("node")).at(1).toElement().attribute("after").toDouble(), 15.0);

    // Scaling and placing together: the corner is given in the open pattern's unit.
    QDomDocument target2 = load(targetXml);
    options.place = true;
    options.topLeft = QPointF(500, 0);
    QVERIFY(insert(source, target2, options).error.isEmpty());
    QCOMPARE(InsertBakedBlock::pointsRect(block(target2, S("Bodice 2"))),
             QRectF(QPointF(500, 0), QPointF(600, 200)));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_InsertBakedBlock::imagesStayBehind() const
{
    const QDomDocument source = load(sourceXml);
    QDomDocument target = load(targetXml);
    QVERIFY(insert(source, target).error.isEmpty());
    const QDomElement b = block(target, S("Bodice 2"));
    QVERIFY(!b.firstChildElement(S("images")).isNull());
    QCOMPARE(b.elementsByTagName(S("image")).size(), 0);
}

//---------------------------------------------------------------------------------------------------------------------
/**
 * A union of pieces creates objects that have no element: the file only lists their ids as children of the union,
 * and the nodes of the united piece refer to them.
 */
void TST_InsertBakedBlock::unionChildrenAreObjects() const
{
    const char *xml = R"(<pattern><unit>cm</unit><draftBlock name="U">
  <calculation><point id="1" name="U1" type="single" x="0" y="0"/></calculation>
  <modeling>
    <tools id="10" type="union" indexD1="2" indexD2="3">
      <children><nodes><child>11</child><child>13</child></nodes></children>
    </tools>
    <point id="12" idObject="11" idTool="10" inUse="true" type="modeling"/>
    <point id="14" idObject="13" idTool="10" inUse="true" type="modeling"/>
  </modeling>
  <pieces><piece id="15" name="P" united="true"><nodes><node idObject="12" type="NodePoint"/>
    <node idObject="14" type="NodePoint"/></nodes></piece></pieces>
  <groups/></draftBlock></pattern>)";
    const QDomDocument source = load(xml);
    QDomDocument target = load(xml);
    // The target's highest id is 15; were the children not counted, a file ending in a union would hand out
    // their ids a second time.
    QDomElement last = find(target.documentElement(), S("child"));
    last.removeChild(last.firstChild());
    last.appendChild(target.createTextNode(S("40")));
    find(target.documentElement(), S("point"), S("id"), S("12"))
        .setAttribute("idObject", S("40"));

    const InsertBakedBlock::Prepared prepared = insert(source, target);
    QVERIFY2(prepared.error.isEmpty(), qUtf8Printable(prepared.error));
    QCOMPARE(prepared.firstId, 41u);
    const QDomElement b = block(target, S("U 2"));
    const QDomElement tools = find(b, S("tools"));
    QCOMPARE(tools.attribute("id"), S("50"));
    QCOMPARE(tools.attribute("indexD1"), S("2")); // an index, not an id
    const QDomNodeList children = b.elementsByTagName(S("child"));
    QCOMPARE(children.at(0).toElement().text(), S("51"));
    QCOMPARE(children.at(1).toElement().text(), S("53"));
    QCOMPARE(find(b, S("point"), S("id"), S("52")).attribute("idObject"),
             S("51"));
    QCOMPARE(checkDocument(target), QString());
}

//---------------------------------------------------------------------------------------------------------------------
/** The duplicator shares its id code with the insert: a copy inside one file must still come out the same. */
void TST_InsertBakedBlock::duplicatorStillRemaps() const
{
    const QDomDocument target = load(targetXml);
    DraftBlockDuplicator::Options options;
    options.sourceBlock = S("Bodice");
    options.newBlock = S("Copy");
    options.affix = S("k");
    const DraftBlockDuplicator::Result result = DraftBlockDuplicator::duplicate(target, options, 108);
    QVERIFY2(result.error.isEmpty(), qUtf8Printable(result.error));
    QCOMPARE(result.offset, 1000u);
    const QDomElement b = result.block;
    const QDomElement second = find(b, S("point"), S("name"), S("A1k"));
    QCOMPARE(second.attribute("id"), S("1002"));
    QCOMPARE(second.attribute("basePoint"), S("1001"));
    QCOMPARE(second.attribute("length"), S("#ease+@bust"));
    QCOMPARE(find(b, S("point"), S("name"), S("Sk")).attribute("length"),
             S("Line_Ak_A1k"));
    const QDomElement operation = find(b, S("operation"));
    QCOMPARE(operation.attribute("id"), S("1100"));
    QCOMPARE(operation.attribute("center"), S("1001"));
    const QDomNodeList items = operation.elementsByTagName(S("item"));
    QCOMPARE(items.at(0).toElement().attribute("idObject"), S("1002"));
    QCOMPARE(items.at(3).toElement().attribute("idObject"), S("1102"));
    QCOMPARE(find(b, S("node")).attribute("idObject"), S("1105"));
    const QDomElement item = find(b.firstChildElement(S("groups")), S("item"));
    QCOMPARE(item.attribute("object"), S("1002"));
    QCOMPARE(item.attribute("tool"), S("1002"));
    QCOMPARE(result.formulas, 1);
    QCOMPARE(result.foreignIds, 0);
}

//---------------------------------------------------------------------------------------------------------------------
/**
 * Real files: every *.sm2d in the folder SEAMLY_FREED_FILES (results of "seamly2d --bakeFree") is inserted into
 * every other one, twice. Skipped when the variable is not set.
 */
void TST_InsertBakedBlock::realFreedFiles() const
{
    const QString folder = QString::fromLocal8Bit(qgetenv("SEAMLY_FREED_FILES"));
    if (folder.isEmpty())
    {
        QSKIP("Set SEAMLY_FREED_FILES to a folder with baked, independent pattern files.");
    }
    const QStringList files = QDir(folder).entryList({S("*.sm2d")}, QDir::Files, QDir::Name);
    QVERIFY2(!files.isEmpty(), "No pattern files found.");
    QVector<QDomDocument> docs;
    for (const QString &name : files)
    {
        QFile file(QDir(folder).filePath(name));
        QVERIFY(file.open(QIODevice::ReadOnly));
        QDomDocument doc;
        QVERIFY2(doc.setContent(&file), qUtf8Printable(name));
        docs.append(doc);
    }
    int inserted = 0;
    for (int s = 0; s < docs.size(); ++s)
    {
        const QString sourceText = docs.at(s).toString(2);
        for (int t = 0; t < docs.size(); ++t)
        {
            const QByteArray what = (files.at(s) + S(" into ") + files.at(t)).toUtf8();
            QDomDocument target = docs.at(t).cloneNode(true).toDocument();
            QVERIFY2(checkDocument(target).isEmpty(), qUtf8Printable(files.at(t) + ": " + checkDocument(target)));
            const int blocksBefore = blockNames(target).size();
            for (int round = 0; round < 2; ++round)
            {
                InsertBakedBlock::Options options;
                options.place = true;
                options.topLeft = QPointF(1000, 0);
                const InsertBakedBlock::Prepared prepared = insert(docs.at(s), target, options);
                QVERIFY2(prepared.error.isEmpty(), (what + ": " + prepared.error.toUtf8()).constData());
                for (const QDomElement &b : prepared.blocks)
                {
                    // nothing refers to an id of the source file any more
                    for (const quint32 id : referencedIds(b))
                    {
                        QVERIFY2(id >= prepared.firstId && id <= prepared.lastId, what.constData());
                    }
                }
                const QString problem = checkDocument(target);
                QVERIFY2(problem.isEmpty(), (what + ": " + problem.toUtf8()).constData());
                ++inserted;
            }
            QCOMPARE(blockNames(target).size(), blocksBefore + 2 * blockNames(docs.at(s)).size());
        }
        QCOMPARE(docs.at(s).toString(2), sourceText);
    }
    qInfo("%d inserts of %d files checked.", inserted, int(files.size()));
}
