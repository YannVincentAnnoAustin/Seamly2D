/******************************************************************************
 *   @file   tst_blockcleanup.cpp
 **  @brief  Tests for BlockCleanup: outlines and darts of a free draft block stay, construction lines go.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#include "tst_blockcleanup.h"

#include "../ifc/xml/vabstractpattern.h"
#include "../vtools/tools/drawTools/block_cleanup.h"
#include "../vtools/tools/drawTools/pivot_cut.h"
#include "../vtools/undocommands/replace_block_content.h"

#include <QDomDocument>
#include <QTextStream>
#include <QUndoStack>
#include <QtTest>

#include <algorithm>

namespace
{
QString point(int id, const char *name, qreal x, qreal y)
{
    return QStringLiteral("<point id=\"%1\" name=\"%2\" type=\"single\" x=\"%3\" y=\"%4\" mx=\"0.1\" my=\"0.2\"/>\n")
        .arg(id).arg(QLatin1String(name)).arg(x).arg(y);
}

QString line(int id, int first, int second, const char *type = "solidLine")
{
    return QStringLiteral("<line id=\"%1\" firstPoint=\"%2\" secondPoint=\"%3\" lineType=\"%4\" lineWeight=\"0.35\" "
                          "lineColor=\"black\"/>\n").arg(id).arg(first).arg(second).arg(QLatin1String(type));
}

/**
 * A front, 20 x 40, y grows downwards: the corners 1 2 3 4, the neckline curve 15 from 5 to 6 in the corner 1, a waist
 * dart 20 21 22 23. Dashed: the waist line 30 through the dart, a box line 31 that only holds the loose point 7.
 */
QString front()
{
    return point(1, "A", 0, 0) + point(2, "B", 20, 0) + point(3, "C", 20, 40) + point(4, "D", 0, 40)
           + point(5, "E", 6, 0) + point(6, "F", 0, 7) + point(7, "G", 25, 0)
           + line(10, 5, 2) + line(11, 2, 3) + line(12, 3, 4) + line(13, 4, 6)
           + QStringLiteral("<spline id=\"15\" type=\"simpleInteractive\" point1=\"5\" point4=\"6\" angle1=\"270\" "
                            "angle2=\"0\" length1=\"3\" length2=\"3\" color=\"black\" penStyle=\"solidLine\" "
                            "lineWeight=\"0.35\"/>\n")
           + point(20, "T1", 10, 12) + point(21, "L", 8.5, 22) + point(22, "R", 11.5, 22) + point(23, "T2", 10, 33)
           + line(24, 20, 21) + line(25, 20, 22) + line(26, 21, 23) + line(27, 22, 23)
           + point(8, "W1", 0, 22) + point(9, "W2", 20, 22) + line(30, 8, 9, "dashLine") + line(31, 2, 7, "dashLine");
}

QString pattern(const QString &calculation, const QString &rest = QString(), const QString &others = QString())
{
    return QStringLiteral("<pattern><unit>cm</unit><variables/><draftBlock name=\"Front\">\n<calculation>\n%1"
                          "</calculation>\n%2</draftBlock>%3</pattern>").arg(calculation, rest, others);
}

/** A piece whose outline runs through the objects @p nodes ("p5" a point, "c15" a curve). */
QString piece(const QStringList &nodes)
{
    QString modeling = QStringLiteral("<modeling>");
    QString path;
    int id = 500;
    for (const QString &node : nodes)
    {
        const bool isPoint = node.startsWith(QLatin1Char('p'));
        modeling += isPoint ? QStringLiteral("<point id=\"%1\" idObject=\"%2\" type=\"modeling\" inUse=\"true\"/>")
                                  .arg(++id).arg(node.mid(1))
                            : QStringLiteral("<spline id=\"%1\" idObject=\"%2\" type=\"modelingSpline\" inUse=\"true\"/>")
                                  .arg(++id).arg(node.mid(1));
        path += QStringLiteral("<node idObject=\"%1\" type=\"%2\"/>")
                    .arg(id).arg(isPoint ? QStringLiteral("NodePoint") : QStringLiteral("NodeSpline"));
    }
    return modeling + QStringLiteral("</modeling><pieces><piece id=\"600\" name=\"Front\"><nodes>") + path
           + QStringLiteral("</nodes></piece></pieces>");
}

struct Fixture
{
    QDomDocument doc;
    QDomElement  block;

    explicit Fixture(const QString &xml)
    {
        const bool ok = static_cast<bool>(doc.setContent(xml));
        Q_ASSERT(ok);
        Q_UNUSED(ok)
        block = doc.documentElement().firstChildElement(QStringLiteral("draftBlock"));
    }
};

QVector<quint32> sorted(QVector<quint32> ids)
{
    std::sort(ids.begin(), ids.end());
    return ids;
}

QString shown(const QVector<quint32> &ids)
{
    QStringList text;
    for (quint32 id : sorted(ids))
    {
        text << QString::number(id);
    }
    return text.join(QLatin1Char(' '));
}

QString edges(const CleanupPlan &plan) { return shown(plan.goingEdges()); }
QString points(const CleanupPlan &plan) { return shown(plan.goingPoints()); }

/** Every child of the calculation as text, by id. */
QMap<QString, QString> elements(const QDomElement &block)
{
    QMap<QString, QString> all;
    const QDomElement calculation = block.firstChildElement(QStringLiteral("calculation"));
    for (QDomElement e = calculation.firstChildElement(); !e.isNull(); e = e.nextSiblingElement())
    {
        QString text;
        QTextStream stream(&text);
        e.save(stream, 0);
        all.insert(e.attribute(QStringLiteral("id")), text);
    }
    return all;
}

/** The pattern document without the application: only what an undo command needs. */
class TestPattern : public VAbstractPattern
{
public:
    explicit TestPattern(const QString &xml) { setContent(xml); }

    void        CreateEmptyFile() override {}
    void        IncrementReferens(quint32) const override {}
    void        DecrementReferens(quint32) const override {}
    QStringList GetCurrentAlphabet() const override { return QStringList(); }
    QString     GenerateLabel(const LabelType &, const QString &) const override { return QString(); }
    QString     generateSuffix(const QString &) const override { return QString(); }
    void        UpdateToolData(const quint32 &, VContainer *) override {}
    void        LiteParseTree(const Document &) override {}
};

QString textOf(const QDomElement &element)
{
    QString text;
    QTextStream stream(&text);
    element.save(stream, 0);
    return text;
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
TST_BlockCleanup::TST_BlockCleanup(QObject *parent)
    : QObject(parent)
{}

//---------------------------------------------------------------------------------------------------------------------
void TST_BlockCleanup::outlineAndDartStay() const
{
    const Fixture f(pattern(front()));
    const CleanupPlan plan = BlockCleanup::analyse(f.block);
    QCOMPARE(plan.rule, CleanupPlan::Rule::Outlines);
    QCOMPARE(edges(plan), QStringLiteral("30 31"));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_BlockCleanup::dashedAndNoneGo() const
{
    const Fixture f(pattern(front() + line(32, 5, 6, "none") + line(33, 8, 20, "dotLine") + line(34, 9, 23, "dashDotLine")
                            + line(35, 1, 4, "dashDotDotLine")));
    QCOMPARE(edges(BlockCleanup::analyse(f.block)), QStringLiteral("30 31 32 33 34 35"));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_BlockCleanup::loosePointsGo() const
{
    const Fixture f(pattern(front()));
    QCOMPARE(points(BlockCleanup::analyse(f.block)), QStringLiteral("1 7 8 9"));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_BlockCleanup::sharedPointStays() const
{
    // The dashed line 32 ends at the dart tip and at a corner: both points still carry the outline and the dart.
    const Fixture f(pattern(front() + line(32, 20, 3, "dashLine")));
    const CleanupPlan plan = BlockCleanup::analyse(f.block);
    QCOMPARE(edges(plan), QStringLiteral("30 31 32"));
    QCOMPARE(points(plan), QStringLiteral("1 7 8 9"));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_BlockCleanup::doublesGo() const
{
    // 40 is the side seam once more, 41 a part of it, 42 the neckline curve once more, the other way round.
    const Fixture f(pattern(front() + line(40, 3, 2) + line(41, 2, 9)
                            + QStringLiteral("<spline id=\"42\" type=\"simpleInteractive\" point1=\"6\" point4=\"5\" "
                                             "angle1=\"0\" angle2=\"270\" length1=\"3\" length2=\"3\" color=\"black\" "
                                             "penStyle=\"solidLine\" lineWeight=\"0.35\"/>\n")));
    const CleanupPlan plan = BlockCleanup::analyse(f.block);
    const QVector<quint32> going = plan.goingEdges();
    QVERIFY(going.contains(41));
    QCOMPARE(going.contains(40) + going.contains(11), 1);
    QCOMPARE(going.contains(42) + going.contains(15), 1);
    QCOMPARE(going.size(), 5);
    QVERIFY(plan.goingPoints().contains(9));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_BlockCleanup::shortLineWithAnEndStays() const
{
    // 41 lies on the side seam 11, but the solid line 43 ends at its lower end.
    const Fixture f(pattern(front() + line(41, 2, 9) + line(43, 9, 8)));
    const CleanupPlan plan = BlockCleanup::analyse(f.block);
    QCOMPARE(edges(plan), QStringLiteral("30 31"));
    QVERIFY(!plan.goingPoints().contains(9));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_BlockCleanup::strayLineGoes() const
{
    // Solid lines with free ends: 52 lies loose inside, 55 runs across the front and beyond it on both sides. The
    // corner line 58 sticks out as well, but the outline needs it.
    QString calculation = front() + point(50, "S1", 5, 25) + point(51, "S2", 5, 35) + line(52, 50, 51)
                          + point(53, "S3", -3, 10) + point(54, "S4", 24, 10) + line(55, 53, 54);
    calculation.replace(line(12, 3, 4), point(56, "S5", 23, 40) + point(57, "S6", -4, 40) + line(58, 56, 57));
    const Fixture f(pattern(calculation));
    const CleanupPlan plan = BlockCleanup::analyse(f.block);
    QCOMPARE(edges(plan), QStringLiteral("30 31 52 55"));
    QCOMPARE(points(plan), QStringLiteral("1 7 8 9 50 51 53 54"));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_BlockCleanup::lineAcrossADartGoes() const
{
    // A shoulder dart 60 61 62 in the top edge; the old shoulder line 65 runs through the open dart.
    QString calculation = front();
    calculation.replace(line(10, 5, 2),
                        point(60, "D1", 12, 0) + point(61, "D2", 14, 0) + point(62, "D3", 13, 8) + line(10, 5, 60)
                            + line(63, 60, 62) + line(64, 62, 61) + line(66, 61, 2)
                            + point(67, "O1", 20, 2) + point(68, "O2", 0, 9) + line(65, 67, 68));
    const Fixture f(pattern(calculation));
    QCOMPARE(edges(BlockCleanup::analyse(f.block)), QStringLiteral("30 31 65"));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_BlockCleanup::oldSeamBesideThePieceGoes() const
{
    // The hem was moved down by 1 cm: the side seam 11 and the centre 13 end at the new hem 72, the old one 12 is
    // left inside. In the other direction: the piece ends at the old hem, the new one sticks out.
    QString calculation = front();
    calculation.replace(line(11, 2, 3), point(70, "H1", 20, 41) + line(11, 2, 70))
        .replace(line(13, 4, 6), point(71, "H2", 0, 41) + line(13, 71, 6) + line(72, 70, 71));
    {
        const Fixture f(pattern(calculation, piece({"p5", "p2", "p70", "p71", "p6", "c15"})));
        const CleanupPlan plan = BlockCleanup::analyse(f.block);
        QCOMPARE(edges(plan), QStringLiteral("12 30 31"));
        QCOMPARE(points(plan), QStringLiteral("1 3 4 7 8 9"));
    }
    {
        const Fixture f(pattern(calculation, piece({"p5", "p2", "p3", "p4", "p6", "c15"})));
        QCOMPARE(edges(BlockCleanup::analyse(f.block)), QStringLiteral("30 31 72"));
    }
    {
        // Without a piece nobody knows which one it is.
        const Fixture f(pattern(calculation));
        QCOMPARE(edges(BlockCleanup::analyse(f.block)), QStringLiteral("30 31"));
    }
}

//---------------------------------------------------------------------------------------------------------------------
void TST_BlockCleanup::otherPartWithoutPieceStays() const
{
    // A back drawn over the front, 1 cm bigger all round, without a piece of its own: like trousers.
    const Fixture f(pattern(front() + point(80, "B1", -1, -1) + point(81, "B2", 21, -1) + point(82, "B3", 21, 41)
                                + point(83, "B4", -1, 41) + line(84, 80, 81) + line(85, 81, 82) + line(86, 82, 83)
                                + line(87, 83, 80),
                            piece({"p5", "p2", "p3", "p4", "p6", "c15"})));
    QCOMPARE(edges(BlockCleanup::analyse(f.block)), QStringLiteral("30 31"));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_BlockCleanup::dashedFoldLineClosesTheOutline() const
{
    // The centre front is the fold: drawn dash-dotted. Without it the front is open.
    QString calculation = front();
    calculation.replace(line(13, 4, 6), line(13, 4, 6, "dashDotLine"));
    const Fixture f(pattern(calculation));
    QCOMPARE(edges(BlockCleanup::analyse(f.block)), QStringLiteral("30 31"));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_BlockCleanup::openOutlineStays() const
{
    // No dart, and the outline is open at the centre front: nothing closes, but these are still the outlines.
    QString calculation = front();
    calculation.remove(line(13, 4, 6)).remove(line(24, 20, 21)).remove(line(25, 20, 22)).remove(line(26, 21, 23))
        .remove(line(27, 22, 23));
    const Fixture f(pattern(calculation));
    const CleanupPlan plan = BlockCleanup::analyse(f.block);
    QCOMPARE(plan.rule, CleanupPlan::Rule::Solid);
    QCOMPARE(edges(plan), QStringLiteral("30 31"));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_BlockCleanup::fewSolidLinesKeepTheDrawing() const
{
    // The outline is dashed, only the dart is solid; or nothing is solid at all.
    QString calculation = front();
    for (int id : {10, 11, 12, 13})
    {
        const int at = static_cast<int>(calculation.indexOf(QStringLiteral("<line id=\"%1\"").arg(id)));
        const int type = static_cast<int>(calculation.indexOf(QStringLiteral("solidLine"), at));
        calculation.replace(type, 9, QStringLiteral("dashLine"));
    }
    calculation.replace(QStringLiteral("penStyle=\"solidLine\""), QStringLiteral("penStyle=\"dashLine\""));
    calculation += line(32, 5, 6, "none") + line(33, 3, 2, "dashLine");
    for (const QString &text : {calculation, QString(calculation).replace(QLatin1String("solidLine"),
                                                                         QLatin1String("dotLine"))})
    {
        const Fixture f(pattern(text));
        const CleanupPlan plan = BlockCleanup::analyse(f.block);
        QCOMPARE(plan.rule, CleanupPlan::Rule::AllDrawn);
        const QVector<quint32> going = plan.goingEdges();
        QCOMPARE(going.size(), 2); // the invisible one and one of the two side seams
        QVERIFY(going.contains(32));
        QCOMPARE(going.contains(33) + going.contains(11), 1);
        QCOMPARE(points(plan), QStringLiteral("1"));
    }
}

//---------------------------------------------------------------------------------------------------------------------
void TST_BlockCleanup::pieceUseProtects() const
{
    // The piece uses the dashed curve 90 and the point 8 on the centre front.
    const Fixture f(pattern(front() + QStringLiteral("<spline id=\"90\" type=\"simpleInteractive\" point1=\"7\" "
                                                     "point4=\"9\" angle1=\"270\" angle2=\"90\" length1=\"3\" "
                                                     "length2=\"3\" color=\"black\" penStyle=\"dashLine\" "
                                                     "lineWeight=\"0.35\"/>\n"),
                            piece({"p5", "p2", "c90", "p3", "p4", "p8", "p6", "c15"})));
    CleanupPlan plan = BlockCleanup::analyse(f.block);
    QCOMPARE(edges(plan), QStringLiteral("30 31"));
    QCOMPARE(points(plan), QStringLiteral("1"));
    QCOMPARE(plan.lock(90), CleanupPlan::Lock::Piece);
    QCOMPARE(plan.lock(8), CleanupPlan::Lock::Piece);
    QString message;
    QVERIFY(!plan.toggle(90, &message));
    QVERIFY(!message.isEmpty());
    QCOMPARE(edges(plan), QStringLiteral("30 31"));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_BlockCleanup::otherBlockAndFormulaProtect() const
{
    const QString other = QStringLiteral(
        "<draftBlock name=\"Next\"><calculation>"
        "<point id=\"200\" name=\"N\" type=\"endLine\" basePoint=\"7\" angle=\"30\" length=\"Line_W1_W2/2\" "
        "lineType=\"none\" mx=\"31\" my=\"0\"/></calculation></draftBlock>");
    const Fixture f(pattern(front() + line(32, 8, 23, "dashLine"), QString(), other));
    const CleanupPlan plan = BlockCleanup::analyse(f.block);
    // The angle 30 and the offset 31 are no ids; 32 is not named.
    QCOMPARE(edges(plan), QStringLiteral("31 32"));
    QCOMPARE(plan.lock(7), CleanupPlan::Lock::OtherBlock);
    QCOMPARE(plan.lock(30), CleanupPlan::Lock::Formula);
    QCOMPARE(points(plan), QStringLiteral("1"));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_BlockCleanup::hiddenFolderCopiesAreLeftAlone() const
{
    // The hidden copy 100 of the side seam lies exactly on it: it stays, with its points, and is no double.
    const Fixture f(pattern(front() + point(101, "K1", 20, 0) + point(102, "K2", 20, 40) + line(100, 101, 102)
                                + line(103, 101, 4, "dashLine"),
                            QStringLiteral("<groups><group id=\"70\" name=\"%1\" visible=\"false\">"
                                           "<item object=\"100\" tool=\"100\"/><item object=\"101\" tool=\"101\"/>"
                                           "<item object=\"102\" tool=\"102\"/></group><group id=\"71\" name=\"%2\" "
                                           "visible=\"true\"><item object=\"30\" tool=\"30\"/></group></groups>")
                                .arg(PivotCut::groupOldPosition(), PivotCut::groupScissors())));
    CleanupPlan plan = BlockCleanup::analyse(f.block);
    // The dashed cut line of the folder sheet stays as well.
    QCOMPARE(edges(plan), QStringLiteral("31 103"));
    QCOMPARE(points(plan), QStringLiteral("1 7"));
    QCOMPARE(plan.lock(100), CleanupPlan::Lock::Hidden);
    QVERIFY(!plan.toggle(100));
    QVERIFY(plan.pick(QPointF(20, 20), 0.5) == 11);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_BlockCleanup::togglingALineAndAPoint() const
{
    const Fixture f(pattern(front()));
    CleanupPlan plan = BlockCleanup::analyse(f.block);
    QVERIFY(plan.toggle(30)); // the waist line stays, with its ends
    QCOMPARE(edges(plan), QStringLiteral("31"));
    QCOMPARE(points(plan), QStringLiteral("1 7"));
    for (quint32 id : {24, 25, 26, 27})
    {
        QVERIFY(plan.toggle(id)); // the dart goes, with its points
    }
    QCOMPARE(points(plan), QStringLiteral("1 7 20 21 22 23"));
    QVERIFY(plan.toggle(1)); // a loose point can be kept
    QCOMPARE(points(plan), QStringLiteral("7 20 21 22 23"));
    QVERIFY(plan.toggle(1));
    QVERIFY(plan.toggle(30));
    for (quint32 id : {24, 25, 26, 27})
    {
        QVERIFY(plan.toggle(id));
    }
    QCOMPARE(edges(plan), QStringLiteral("30 31"));
    QCOMPARE(points(plan), QStringLiteral("1 7 8 9"));

    QString message;
    QVERIFY(!plan.toggle(3, &message)); // the outline hangs on it
    QVERIFY(!message.isEmpty());
    QVERIFY(!plan.toggle(12345));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_BlockCleanup::clickPrefersTheLineThatStays() const
{
    const Fixture f(pattern(front() + line(40, 3, 2) + point(45, "M", 5, 22) + line(46, 5, 6, "none")));
    CleanupPlan plan = BlockCleanup::analyse(f.block);
    const quint32 stays = plan.edges.value(40).goes ? 11 : 40;
    QCOMPARE(plan.pick(QPointF(20.1, 10), 0.5), stays);
    QVERIFY(plan.toggle(stays));
    QCOMPARE(plan.pick(QPointF(20.1, 10), 0.5), stays); // a second click puts the same line back
    QCOMPARE(plan.pick(QPointF(3, 22.1), 0.5), quint32(30));
    QCOMPARE(plan.pick(QPointF(5.1, 22.1), 0.5), quint32(45)); // a point of its own on the waist line
    QCOMPARE(plan.pick(QPointF(0.1, 0.1), 0.5), quint32(1));
    QCOMPARE(plan.pick(QPointF(3, 28), 0.5), quint32(0));
    QCOMPARE(plan.pick(QPointF(20.1, 39.9), 0.5) == 3, false); // at a corner the line is meant

    // A double can't be shown red on top of the line that stays.
    plan.toggle(stays);
    QVERIFY(plan.uncovered(stays == 11 ? 40 : 11, 0.02).isEmpty());
    QCOMPARE(plan.uncovered(30, 0.02).size(), 1);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_BlockCleanup::arcKeepsItsCentre() const
{
    // The top edge is a solid arc around the point 95, which has no line of its own.
    QString calculation = front();
    calculation.replace(line(10, 5, 2),
                        point(95, "Z", 13, 0)
                            + QStringLiteral("<arc id=\"96\" type=\"simple\" center=\"95\" radius=\"7\" angle1=\"0\" "
                                             "angle2=\"180\" color=\"black\" penStyle=\"solidLine\" lineWeight=\"0.35\"/>"));
    const Fixture f(pattern(calculation));
    const CleanupPlan plan = BlockCleanup::analyse(f.block);
    QCOMPARE(edges(plan), QStringLiteral("30 31"));
    QCOMPARE(points(plan), QStringLiteral("1 7 8 9"));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_BlockCleanup::applyTouchesNothingElse() const
{
    Fixture f(pattern(front(), piece({"p5", "p2", "p3", "p4", "p6", "c15"})));
    const QMap<QString, QString> before = elements(f.block);
    const QString pieces = textOf(f.block.firstChildElement(QStringLiteral("pieces")));
    const CleanupPlan plan = BlockCleanup::analyse(f.block);
    QString error;
    QVERIFY2(BlockCleanup::apply(f.block, plan.going(), &error), qUtf8Printable(error));
    const QMap<QString, QString> after = elements(f.block);
    QCOMPARE(after.size(), before.size() - 2 - 4);
    for (auto i = after.constBegin(); i != after.constEnd(); ++i)
    {
        QCOMPARE(i.value(), before.value(i.key()));
    }
    QCOMPARE(textOf(f.block.firstChildElement(QStringLiteral("pieces"))), pieces);
    // Tidied once, there is nothing left to do.
    QVERIFY(BlockCleanup::analyse(f.block).going().isEmpty());
}

//---------------------------------------------------------------------------------------------------------------------
void TST_BlockCleanup::applyRefusesWhatIsStillNeeded() const
{
    Fixture f(pattern(front(), piece({"p5", "p2", "p3", "p4", "p6", "c15"})));
    const QMap<QString, QString> before = elements(f.block);
    QString error;
    QVERIFY(!BlockCleanup::apply(f.block, {20}, &error)); // the dart hangs on it
    QVERIFY(!error.isEmpty());
    QVERIFY(!BlockCleanup::apply(f.block, {15}, &error)); // the piece uses it
    QCOMPARE(elements(f.block), before);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_BlockCleanup::groupEntriesGoToo() const
{
    Fixture f(pattern(front(), QStringLiteral("<groups><group id=\"70\" name=\"all\" visible=\"true\">"
                                              "<item object=\"30\" tool=\"30\"/><item object=\"11\" tool=\"11\"/></group>"
                                              "<group id=\"71\" name=\"help\" visible=\"true\"><item object=\"31\" "
                                              "tool=\"31\"/><item object=\"7\" tool=\"7\"/></group><group id=\"72\" "
                                              "name=\"empty before\" visible=\"true\"/></groups>")));
    QVERIFY(BlockCleanup::apply(f.block, BlockCleanup::analyse(f.block).going()));
    const QDomNodeList groups = f.block.elementsByTagName(QStringLiteral("group"));
    QCOMPARE(groups.size(), 2);
    QCOMPARE(groups.at(0).toElement().attribute(QStringLiteral("id")), QStringLiteral("70"));
    QCOMPARE(groups.at(1).toElement().attribute(QStringLiteral("id")), QStringLiteral("72"));
    const QDomNodeList items = f.block.elementsByTagName(QStringLiteral("item"));
    QCOMPARE(items.size(), 1);
    QCOMPARE(items.at(0).toElement().attribute(QStringLiteral("object")), QStringLiteral("11"));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_BlockCleanup::firstElementStaysAPoint() const
{
    Fixture f(pattern(front()));
    QVERIFY(BlockCleanup::apply(f.block, BlockCleanup::analyse(f.block).going())); // point 1 is gone
    QDomElement first = f.block.firstChildElement(QStringLiteral("calculation")).firstChildElement();
    QCOMPARE(first.tagName(), QStringLiteral("point"));
    QCOMPARE(first.attribute(QStringLiteral("type")), QStringLiteral("single"));

    // A block of nothing but loose points keeps its first one.
    Fixture loose(pattern(point(1, "A", 0, 0) + point(2, "B", 5, 0)));
    const CleanupPlan plan = BlockCleanup::analyse(loose.block);
    QCOMPARE(points(plan), QStringLiteral("2"));
    QVERIFY(BlockCleanup::apply(loose.block, plan.going()));
    QCOMPARE(elements(loose.block).keys(), QStringList{QStringLiteral("1")});
}

//---------------------------------------------------------------------------------------------------------------------
void TST_BlockCleanup::undoPutsTheBlockBack() const
{
    TestPattern doc(pattern(front()));
    const QDomElement block = doc.getDraftBlockElement(QStringLiteral("Front"));
    const QMap<QString, QString> before = elements(block);
    QDomElement after = block.cloneNode(true).toElement();
    QVERIFY(BlockCleanup::apply(after, BlockCleanup::analyse(block).going()));
    QUndoStack stack;
    stack.push(new ReplaceBlockContent(&doc, {{QStringLiteral("Front"), block.cloneNode(true).toElement(), after}},
                                       QStringLiteral("clean up")));
    QCOMPARE(stack.count(), 1);
    QCOMPARE(elements(doc.getDraftBlockElement(QStringLiteral("Front"))).size(), before.size() - 6);
    stack.undo();
    QCOMPARE(elements(doc.getDraftBlockElement(QStringLiteral("Front"))), before);
    stack.redo();
    QCOMPARE(elements(doc.getDraftBlockElement(QStringLiteral("Front"))), elements(after));
}
