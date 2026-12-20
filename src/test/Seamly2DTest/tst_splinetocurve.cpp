/***************************************************************************
 **  @file   tst_splinetocurve.cpp
 **
 **  @brief  Tests for replacing a spline path by one curve in the pattern file.
 **
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 **
 **  Seamly2D is distributed in the hope that it will be useful,
 **  but WITHOUT ANY WARRANTY; without even the implied warranty of
 **  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 **  GNU General Public License for more details.
 **
 **  You should have received a copy of the GNU General Public License
 **  along with Seamly2D. If not, see <http://www.gnu.org/licenses/>.
 **************************************************************************/

#include "tst_splinetocurve.h"

#include "../vtools/tools/drawTools/toolcurve/spline_to_curve.h"

#include <QDomDocument>
#include <QtTest>

namespace
{
const QVector<QPair<QString, QString>> renames{{QStringLiteral("SplPath_A_C"), QStringLiteral("Spl_A_C")}};

const char *pattern = R"(<pattern><draw><draftBlock name="B1">
  <calculation>
    <point id="1" name="A" type="single" x="0" y="0"/>
    <point id="2" name="B" type="single" x="5" y="5"/>
    <point id="3" name="C" type="single" x="10" y="0"/>
    <spline id="5" type="pathInteractive" color="blue" penStyle="dashLine" lineWeight="0.5">
      <pathPoint pSpline="1" angle1="180" length1="0" angle2="0" length2="2"/>
      <pathPoint pSpline="2" angle1="180" length1="2" angle2="0" length2="2"/>
      <pathPoint pSpline="3" angle1="180" length1="2" angle2="0" length2="0"/>
    </spline>
    <point id="6" name="D" type="cutSplinePath" splinePath="5" length="SplPath_A_C/2" direction="forward" lineColor="black"/>
    <point id="9" name="E" type="endLine" basePoint="1" angle="AngleLine_A_B" length="SplPath_D_C+C1LengthSplPath_A_C" lineType="none" lineColor="black" lineWeight="0.35"/>
  </calculation>
  <modeling>
    <spline id="7" idObject="5" type="modelingPath" inUse="true"/>
  </modeling>
  <pieces>
    <piece id="8" name="P"><nodes>
      <node type="NodePoint" idObject="1"/>
      <node type="NodeSplinePath" idObject="7" reverse="0"/>
    </nodes></piece>
  </pieces>
</draftBlock></draw></pattern>)";

SplineToCurveChange change()
{
    SplineToCurveChange c;
    c.pathId = 5;
    c.point1 = 1;
    c.point4 = 3;
    c.angle1 = QStringLiteral("45");
    c.angle2 = QStringLiteral("135");
    c.length1 = QStringLiteral("3.5");
    c.length2 = QStringLiteral("4");
    c.singleSegment = false;
    c.renames = renames;
    c.renames.append({QStringLiteral("SplPath_D_C"), QStringLiteral("Spl_D_C")});
    return c;
}

QDomElement byId(const QDomDocument &doc, const QString &tag, const QString &id)
{
    const QDomNodeList list = doc.elementsByTagName(tag);
    for (int i = 0; i < list.size(); ++i)
    {
        if (list.at(i).toElement().attribute(QStringLiteral("id")) == id)
        {
            return list.at(i).toElement();
        }
    }
    return QDomElement();
}
}

TST_SplineToCurve::TST_SplineToCurve(QObject *parent)
    : QObject(parent)
{}

void TST_SplineToCurve::renamesCurveVariables() const
{
    bool segmentUsed = false;
    QCOMPARE(SplineToCurve::renameCurveVariables(QStringLiteral("SplPath_A_C*2+Angle1SplPath_A_C-C2LengthSplPath_A_C"),
                                                 renames, false, &segmentUsed),
             QStringLiteral("Spl_A_C*2+Angle1Spl_A_C-C2LengthSpl_A_C"));
    QVERIFY(!segmentUsed);
}

void TST_SplineToCurve::leavesOtherNamesAlone() const
{
    bool segmentUsed = false;
    const QString formula = QStringLiteral("SplPath_A_C_1+SplPath_A_CD+#SplPath_A_C+XSplPath_A_C");
    QCOMPARE(SplineToCurve::renameCurveVariables(formula, renames, false, &segmentUsed), formula);
    QVERIFY(!segmentUsed);
}

void TST_SplineToCurve::singleSegmentMapsToCurve() const
{
    bool segmentUsed = false;
    QCOMPARE(SplineToCurve::renameCurveVariables(QStringLiteral("Angle2SplPath_A_C_Seg_1/2"), renames, true,
                                                 &segmentUsed),
             QStringLiteral("Angle2Spl_A_C/2"));
    QVERIFY(!segmentUsed);
}

void TST_SplineToCurve::multiSegmentUseIsReported() const
{
    bool segmentUsed = false;
    SplineToCurve::renameCurveVariables(QStringLiteral("SplPath_A_C_Seg_2"), renames, false, &segmentUsed);
    QVERIFY(segmentUsed);
}

void TST_SplineToCurve::rewritesPatternElements() const
{
    QDomDocument doc;
    QVERIFY(doc.setContent(QByteArray(pattern)));
    QDomElement block = doc.elementsByTagName(QStringLiteral("draftBlock")).at(0).toElement();
    QCOMPARE(SplineToCurve::rewrite(block, change()), QString());

    const QDomElement spline = byId(doc, QStringLiteral("spline"), QStringLiteral("5"));
    QCOMPARE(spline.attribute("type"), QStringLiteral("simpleInteractive"));
    QCOMPARE(spline.attribute("point1"), QStringLiteral("1"));
    QCOMPARE(spline.attribute("point4"), QStringLiteral("3"));
    QCOMPARE(spline.attribute("angle1"), QStringLiteral("45"));
    QCOMPARE(spline.attribute("angle2"), QStringLiteral("135"));
    QCOMPARE(spline.attribute("length1"), QStringLiteral("3.5"));
    QCOMPARE(spline.attribute("length2"), QStringLiteral("4"));
    QCOMPARE(spline.attribute("color"), QStringLiteral("blue"));
    QCOMPARE(spline.attribute("penStyle"), QStringLiteral("dashLine"));
    QCOMPARE(spline.attribute("lineWeight"), QStringLiteral("0.5"));
    QVERIFY(!spline.hasAttribute("duplicate"));
    QCOMPARE(spline.elementsByTagName("pathPoint").size(), 0);

    const QDomElement cut = byId(doc, QStringLiteral("point"), QStringLiteral("6"));
    QCOMPARE(cut.attribute("type"), QStringLiteral("cutSpline"));
    QCOMPARE(cut.attribute("spline"), QStringLiteral("5"));
    QVERIFY(!cut.hasAttribute("splinePath"));
    QCOMPARE(cut.attribute("length"), QStringLiteral("Spl_A_C/2"));

    QCOMPARE(byId(doc, QStringLiteral("point"), QStringLiteral("9")).attribute("length"),
             QStringLiteral("Spl_D_C+C1LengthSpl_A_C"));
    QCOMPARE(byId(doc, QStringLiteral("spline"), QStringLiteral("7")).attribute("type"),
             QStringLiteral("modelingSpline"));
    QCOMPARE(doc.elementsByTagName("node").at(1).toElement().attribute("type"), QStringLiteral("NodeSpline"));
    QCOMPARE(doc.elementsByTagName("node").at(0).toElement().attribute("type"), QStringLiteral("NodePoint"));
}

void TST_SplineToCurve::refusesOperationSource() const
{
    QDomDocument doc;
    QVERIFY(doc.setContent(QByteArray(pattern)));
    QDomElement block = doc.elementsByTagName(QStringLiteral("draftBlock")).at(0).toElement();
    QDomElement operation = doc.createElement(QStringLiteral("operation"));
    QDomElement source = doc.createElement(QStringLiteral("source"));
    QDomElement item = doc.createElement(QStringLiteral("item"));
    item.setAttribute(QStringLiteral("idObject"), QStringLiteral("5"));
    source.appendChild(item);
    operation.appendChild(source);
    block.firstChildElement(QStringLiteral("calculation")).appendChild(operation);

    QVERIFY(!SplineToCurve::rewrite(block, change()).isEmpty());
    QCOMPARE(byId(doc, QStringLiteral("spline"), QStringLiteral("5")).attribute("type"),
             QStringLiteral("pathInteractive")); // untouched
}
