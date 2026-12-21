/******************************************************************************
 *   @file   tst_reorderdraftblocks.cpp
 **  @brief  Tests for the order of the draft blocks (steps).
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#include "tst_reorderdraftblocks.h"

#include "../ifc/xml/vabstractpattern.h"
#include "../vtools/undocommands/reorder_draft_blocks.h"

#include <QDomDocument>
#include <QSignalSpy>
#include <QUndoStack>
#include <QtTest>

namespace
{
// Base: stands alone.  Sleeve: stands alone.  Bodice: its point uses a point of Base (object id).
// Collar: a formula uses a line between two points of Sleeve.  Facing: a piece node uses the hidden half (id 33)
// of the curve that point 32 of Sleeve cuts.
const char *pattern = R"(<?xml version="1.0" encoding="UTF-8"?>
<pattern>
  <version>0.6.8</version>
  <unit>cm</unit>
  <measurements/>
  <increments><increment name="#ease" formula="Line_S_S1 + 1"/></increments>
  <draftBlock name="Base">
    <calculation>
      <point id="1" name="A" type="single" x="0" y="0"/>
      <point id="2" name="A1" type="endLine" basePoint="1" length="10" angle="0" lineType="solidLine"/>
    </calculation>
    <modeling/><pieces/><groups/>
  </draftBlock>
  <!-- a comment between two blocks -->
  <draftBlock name="Sleeve">
    <calculation>
      <point id="20" name="S" type="single" x="30" y="0"/>
      <point id="21" name="S1" type="endLine" basePoint="20" length="#ease" angle="0" lineType="solidLine"/>
      <spline id="31" type="simpleInteractive" point1="20" point4="21" angle1="0" angle2="180" length1="1" length2="1"/>
      <point id="32" name="S2" type="cutSpline" spline="31" length="2"/>
    </calculation>
    <modeling/><pieces/><groups/>
  </draftBlock>
  <draftBlock name="Bodice">
    <calculation>
      <point id="40" name="B" type="single" x="60" y="0"/>
      <point id="41" name="B1" type="alongLine" firstPoint="40" secondPoint="2" length="3" lineType="none"/>
    </calculation>
    <modeling/><pieces/><groups/>
  </draftBlock>
  <draftBlock name="Collar">
    <calculation>
      <point id="50" name="C" type="single" x="90" y="0"/>
      <point id="51" name="C1" type="endLine" basePoint="50" length="Line_S_S1 * 0.5 + height_waist_S" angle="0" lineType="solidLine"/>
    </calculation>
    <modeling/><pieces/><groups/>
  </draftBlock>
  <draftBlock name="Facing">
    <calculation>
      <point id="60" name="F" type="single" x="120" y="0"/>
    </calculation>
    <modeling>
      <spline id="61" type="modelingSpline" idObject="33" inUse="true"/>
    </modeling>
    <pieces><piece id="62" name="P"><nodes><node idObject="61" type="NodeSpline"/></nodes></piece></pieces>
    <groups/>
  </draftBlock>
</pattern>)";

const QStringList fileOrder{QStringLiteral("Base"), QStringLiteral("Sleeve"), QStringLiteral("Bodice"),
                            QStringLiteral("Collar"), QStringLiteral("Facing")};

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
};

QDomDocument load()
{
    QDomDocument doc;
    doc.setContent(QString::fromUtf8(pattern));
    return doc;
}

QStringList order(const QStringList &names, const QString &name, int to)
{
    return ReorderDraftBlocks::moved(names, static_cast<int>(names.indexOf(name)), to);
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
TST_ReorderDraftBlocks::TST_ReorderDraftBlocks(QObject *parent)
    : QObject(parent)
{}

//---------------------------------------------------------------------------------------------------------------------
void TST_ReorderDraftBlocks::movesBlock() const
{
    TestPattern doc;
    QCOMPARE(ReorderDraftBlocks::blockNames(doc.documentElement()), fileOrder);

    // Sleeve below Bodice: neither needs the other.
    const QStringList wanted = order(fileOrder, QStringLiteral("Sleeve"), 2);
    QString error;
    ReorderDraftBlocks *command = ReorderDraftBlocks::create(&doc, wanted, &error);
    QVERIFY2(command != nullptr, qUtf8Printable(error));
    QVERIFY(error.isEmpty());

    QSignalSpy parse(command, &ReorderDraftBlocks::NeedFullParsing);
    QUndoStack stack;
    stack.push(command);

    QCOMPARE(ReorderDraftBlocks::blockNames(doc.documentElement()),
             QStringList({QStringLiteral("Base"), QStringLiteral("Bodice"), QStringLiteral("Sleeve"),
                          QStringLiteral("Collar"), QStringLiteral("Facing")}));
    QCOMPARE(parse.count(), 1);
    // The blocks themselves are the same elements with the same content.
    QCOMPARE(doc.documentElement().elementsByTagName(QStringLiteral("point")).size(), 10);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_ReorderDraftBlocks::undoRestoresOrder() const
{
    TestPattern doc;
    const QString before = doc.toString(2);

    QString error;
    ReorderDraftBlocks *command = ReorderDraftBlocks::create(&doc, order(fileOrder, QStringLiteral("Bodice"), 1), &error);
    QVERIFY2(command != nullptr, qUtf8Printable(error));
    QSignalSpy parse(command, &ReorderDraftBlocks::NeedFullParsing);
    QUndoStack stack;
    stack.push(command);
    const QString after = doc.toString(2);
    QVERIFY(after != before);

    stack.undo();
    QCOMPARE(doc.toString(2), before);
    QCOMPARE(parse.count(), 2);

    stack.redo();
    QCOMPARE(doc.toString(2), after);
    QCOMPARE(parse.count(), 3);

    stack.undo();
    QCOMPARE(doc.toString(2), before);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_ReorderDraftBlocks::refusesDependencyViolation() const
{
    TestPattern doc;
    const QString before = doc.toString(2);

    // Bodice uses point A1 of Base.
    QString error;
    ReorderDraftBlocks *command = ReorderDraftBlocks::create(&doc, order(fileOrder, QStringLiteral("Bodice"), 0), &error);
    QVERIFY(command == nullptr);
    QVERIFY2(error.contains(QStringLiteral("\"Bodice\"")) && error.contains(QStringLiteral("\"Base\"")),
             qUtf8Printable(error));
    QCOMPARE(doc.toString(2), before);

    // The same when Base is moved down past Bodice.
    command = ReorderDraftBlocks::create(&doc, order(fileOrder, QStringLiteral("Base"), 4), &error);
    QVERIFY(command == nullptr);
    QVERIFY2(error.contains(QStringLiteral("\"Bodice\"")) && error.contains(QStringLiteral("\"Base\"")),
             qUtf8Printable(error));
    QCOMPARE(doc.toString(2), before);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_ReorderDraftBlocks::sameOrderIsNoCommand() const
{
    TestPattern doc;
    const QString before = doc.toString(2);
    QString error = QStringLiteral("old text");
    QVERIFY(ReorderDraftBlocks::create(&doc, fileOrder, &error) == nullptr);
    QVERIFY(error.isEmpty());
    QVERIFY(ReorderDraftBlocks::create(&doc, ReorderDraftBlocks::moved(fileOrder, 2, 2), &error) == nullptr);
    QVERIFY(error.isEmpty());
    QCOMPARE(doc.toString(2), before);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_ReorderDraftBlocks::movedRows() const
{
    const QStringList abc{QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c")};
    QCOMPARE(ReorderDraftBlocks::moved(abc, 0, 2), QStringList({QStringLiteral("b"), QStringLiteral("c"), QStringLiteral("a")}));
    QCOMPARE(ReorderDraftBlocks::moved(abc, 2, 1), QStringList({QStringLiteral("a"), QStringLiteral("c"), QStringLiteral("b")}));
    QCOMPARE(ReorderDraftBlocks::moved(abc, 0, 3), abc);
    QCOMPARE(ReorderDraftBlocks::moved(abc, -1, 1), abc);
    QCOMPARE(ReorderDraftBlocks::moved(abc, 1, -1), abc);
    QCOMPARE(ReorderDraftBlocks::moved(QStringList(), 0, 0), QStringList());
}

//---------------------------------------------------------------------------------------------------------------------
void TST_ReorderDraftBlocks::dependenciesFound() const
{
    const QDomDocument doc = load();
    const QMap<QString, QStringList> needs = ReorderDraftBlocks::dependencies(doc.documentElement());
    QCOMPARE(needs.size(), 5);
    QCOMPARE(needs.value(QStringLiteral("Base")), QStringList());
    QCOMPARE(needs.value(QStringLiteral("Sleeve")), QStringList());
    QCOMPARE(needs.value(QStringLiteral("Bodice")), QStringList({QStringLiteral("Base")}));
    // "height_waist_S" is a measurement, not a variable built from the point S.
    QCOMPARE(needs.value(QStringLiteral("Collar")), QStringList({QStringLiteral("Sleeve")}));
    QCOMPARE(needs.value(QStringLiteral("Facing")), QStringList({QStringLiteral("Sleeve")}));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_ReorderDraftBlocks::formulaDependencyIsRefused() const
{
    const QDomDocument doc = load();
    const QString error = ReorderDraftBlocks::check(doc.documentElement(), order(fileOrder, QStringLiteral("Collar"), 1));
    QVERIFY2(error.contains(QStringLiteral("\"Collar\"")) && error.contains(QStringLiteral("\"Sleeve\"")),
             qUtf8Printable(error));
    // Directly below Sleeve is fine.
    QVERIFY(ReorderDraftBlocks::check(doc.documentElement(), order(fileOrder, QStringLiteral("Collar"), 2)).isEmpty());
}

//---------------------------------------------------------------------------------------------------------------------
void TST_ReorderDraftBlocks::hiddenIdsBelongToTheirTool() const
{
    const QDomDocument doc = load();
    const QString error = ReorderDraftBlocks::check(doc.documentElement(), order(fileOrder, QStringLiteral("Facing"), 0));
    QVERIFY2(error.contains(QStringLiteral("\"Facing\"")) && error.contains(QStringLiteral("\"Sleeve\"")),
             qUtf8Printable(error));
    // Above Base only would be allowed for Facing if Sleeve were above it too; with Sleeve first it works.
    const QStringList wanted{QStringLiteral("Sleeve"), QStringLiteral("Facing"), QStringLiteral("Base"),
                             QStringLiteral("Bodice"), QStringLiteral("Collar")};
    QVERIFY(ReorderDraftBlocks::check(doc.documentElement(), wanted).isEmpty());
}

//---------------------------------------------------------------------------------------------------------------------
void TST_ReorderDraftBlocks::independentBlocksMoveFreely() const
{
    const QDomDocument doc = load();
    QVERIFY(ReorderDraftBlocks::check(doc.documentElement(), order(fileOrder, QStringLiteral("Sleeve"), 0)).isEmpty());
    QVERIFY(ReorderDraftBlocks::check(doc.documentElement(), order(fileOrder, QStringLiteral("Base"), 1)).isEmpty());
    QVERIFY(ReorderDraftBlocks::check(doc.documentElement(), order(fileOrder, QStringLiteral("Collar"), 4)).isEmpty());
}

//---------------------------------------------------------------------------------------------------------------------
void TST_ReorderDraftBlocks::existingViolationDoesNotBlockOtherMoves() const
{
    // A file in which Bodice already stands above Base (however that came about): other moves stay possible,
    // and Bodice may move further down, towards its right place.
    QDomDocument doc = load();
    const QStringList start{QStringLiteral("Bodice"), QStringLiteral("Base"), QStringLiteral("Sleeve"),
                            QStringLiteral("Collar"), QStringLiteral("Facing")};
    QVERIFY(ReorderDraftBlocks::apply(doc.documentElement(), start));
    QCOMPARE(ReorderDraftBlocks::blockNames(doc.documentElement()), start);

    QVERIFY(ReorderDraftBlocks::check(doc.documentElement(), order(start, QStringLiteral("Facing"), 3)).isEmpty());
    QVERIFY(ReorderDraftBlocks::check(doc.documentElement(), order(start, QStringLiteral("Bodice"), 1)).isEmpty());
}

//---------------------------------------------------------------------------------------------------------------------
void TST_ReorderDraftBlocks::wrongNamesAreRefused() const
{
    QDomDocument doc = load();
    const QString before = doc.toString(2);

    QStringList missing = fileOrder;
    missing.removeLast();
    QVERIFY(!ReorderDraftBlocks::check(doc.documentElement(), missing).isEmpty());
    QVERIFY(!ReorderDraftBlocks::apply(doc.documentElement(), missing));

    QStringList twice = fileOrder;
    twice[4] = QStringLiteral("Base");
    QVERIFY(!ReorderDraftBlocks::check(doc.documentElement(), twice).isEmpty());
    QVERIFY(!ReorderDraftBlocks::apply(doc.documentElement(), twice));

    QStringList unknown = fileOrder;
    unknown[0] = QStringLiteral("Nothing");
    QVERIFY(!ReorderDraftBlocks::check(doc.documentElement(), unknown).isEmpty());
    QVERIFY(!ReorderDraftBlocks::apply(doc.documentElement(), unknown));

    QCOMPARE(doc.toString(2), before);

    QDomDocument empty;
    empty.setContent(QStringLiteral("<pattern><version>0.6.8</version></pattern>"));
    QCOMPARE(ReorderDraftBlocks::blockNames(empty.documentElement()), QStringList());
    QVERIFY(ReorderDraftBlocks::check(empty.documentElement(), QStringList()).isEmpty());
    QVERIFY(ReorderDraftBlocks::dependencies(empty.documentElement()).isEmpty());
}

//---------------------------------------------------------------------------------------------------------------------
void TST_ReorderDraftBlocks::otherElementsKeepTheirPlace() const
{
    QDomDocument doc = load();
    QVERIFY(ReorderDraftBlocks::apply(doc.documentElement(), order(fileOrder, QStringLiteral("Sleeve"), 4)));

    // The comment between the first two blocks is still the node after the first block.
    const QDomElement first = doc.documentElement().firstChildElement(QStringLiteral("draftBlock"));
    QCOMPARE(first.attribute(QStringLiteral("name")), QStringLiteral("Base"));
    QVERIFY(first.nextSibling().isComment());
    QCOMPARE(first.nextSibling().nextSibling().toElement().attribute(QStringLiteral("name")), QStringLiteral("Bodice"));
    QVERIFY(doc.documentElement().elementsByTagName(QStringLiteral("placeholder")).isEmpty());
    QCOMPARE(doc.documentElement().firstChildElement().tagName(), QStringLiteral("version"));
    QCOMPARE(doc.documentElement().lastChildElement().attribute(QStringLiteral("name")), QStringLiteral("Sleeve"));
}
