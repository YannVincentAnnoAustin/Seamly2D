/***************************************************************************
 **  @file   tst_areaoutline.cpp
 **
 **  @brief  Tests for ordering the border of an Option+clicked shape into a pattern piece path.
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
#include "tst_areaoutline.h"

#include "../../libs/vtools/tools/drawTools/operation/area_selection.h"

#include <QtTest>

//---------------------------------------------------------------------------------------------------------------------
TST_AreaOutline::TST_AreaOutline(QObject *parent)
    : QObject(parent)
{}

//---------------------------------------------------------------------------------------------------------------------
void TST_AreaOutline::sortsPointsAlongTheOutline() const
{
    const QVector<AreaBorderItem> items = {
        {3, false, 50, 50}, {1, false, 0, 0}, {4, false, 75, 75}, {2, false, 25, 25}};

    const QVector<AreaNode> nodes = orderOutline(items, 100);

    QCOMPARE(nodes.size(), 4);
    QCOMPARE(nodes.at(0).id, 1u);
    QCOMPARE(nodes.at(1).id, 2u);
    QCOMPARE(nodes.at(2).id, 3u);
    QCOMPARE(nodes.at(3).id, 4u);
    QVERIFY(!nodes.at(0).isCurve);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_AreaOutline::curveRunningBackwardsIsReversed() const
{
    // point 1 at 5, curve 2 runs from 30 back to 10, point 3 at 30
    const QVector<AreaBorderItem> items = {{3, false, 30, 30}, {2, true, 30, 10}, {1, false, 10, 10}};

    const QVector<AreaNode> nodes = orderOutline(items, 100);

    QCOMPARE(nodes.size(), 3);
    QCOMPARE(nodes.at(0).id, 1u);
    QCOMPARE(nodes.at(1).id, 2u);
    QVERIFY(nodes.at(1).isCurve);
    QVERIFY(nodes.at(1).reverse);
    QCOMPARE(nodes.at(2).id, 3u);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_AreaOutline::curveAcrossTheOutlineStartIsNotReversed() const
{
    const QVector<AreaBorderItem> items = {{7, true, 95, 5}, {8, false, 50, 50}};

    const QVector<AreaNode> nodes = orderOutline(items, 100);

    QCOMPARE(nodes.size(), 2);
    const auto curve = std::find_if(nodes.cbegin(), nodes.cend(), [](const AreaNode &n) { return n.id == 7; });
    QVERIFY(curve != nodes.cend());
    QVERIFY(curve->isCurve);
    QVERIFY(!curve->reverse);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_AreaOutline::pointInsideACurveSpanIsDropped() const
{
    // a point cut out of the curve sits on the border between the curve's ends: the curve already covers it
    const QVector<AreaBorderItem> items = {{1, false, 10, 10}, {2, true, 10, 50}, {5, false, 30, 30},
                                           {3, false, 50, 50}};

    const QVector<AreaNode> nodes = orderOutline(items, 100);

    QCOMPARE(nodes.size(), 3);
    QCOMPARE(nodes.at(0).id, 1u);
    QCOMPARE(nodes.at(1).id, 2u);
    QCOMPARE(nodes.at(2).id, 3u);
}
