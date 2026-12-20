/***************************************************************************
 **  @file   tst_svgframe.cpp
 **
 **  @brief  Tests for dropping SVG elements that lie completely outside the export frame.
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

#include "tst_svgframe.h"

#include "../vwidgets/svg_frame_filter.h"

#include <QDomDocument>
#include <QtTest>

TST_SvgFrame::TST_SvgFrame(QObject *parent)
    : QObject(parent)
{}

void TST_SvgFrame::dropsElementsOutside() const
{
    QDomDocument svg;
    QVERIFY(svg.setContent(QByteArray(R"svg(<svg viewBox="0 0 100 100">
        <path id="inside" d="M10,10 L20,20"/>
        <path id="partly" d="M50,50 C60,60 400,400 500,500"/>
        <path id="outside" d="M500,500 L600,600"/>
        <polyline id="far" points="-300,-300 -200,-250"/>
        <text id="label" x="900" y="10">P1</text>
        <circle id="dot" cx="99" cy="99" r="2"/>
        <rect id="SeamlyFrame" x="0" y="0" width="100" height="100" fill="none"/>
    </svg>)svg")));
    QCOMPARE(removeOutsideFrame(svg.documentElement(), QRectF(0, 0, 100, 100)), 3);
    const QString text = svg.toString();
    QVERIFY(text.contains("inside"));
    QVERIFY(text.contains("partly"));
    QVERIFY(text.contains("dot"));
    QVERIFY(text.contains("SeamlyFrame"));
    QVERIFY(!text.contains("id=\"outside\""));
    QVERIFY(!text.contains("far"));
    QVERIFY(!text.contains("label"));
}

void TST_SvgFrame::followsGroupTransforms() const
{
    QDomDocument svg;
    QVERIFY(svg.setContent(QByteArray(R"svg(<svg viewBox="0 0 100 100">
        <g id="moved" transform="matrix(1,0,0,1,1000,0)"><path d="M10,10 L20,20"/></g>
        <g id="back" transform="matrix(1,0,0,1,-1000,0)"><path id="kept" d="M1010,10 L1020,20"/></g>
    </svg>)svg")));
    QCOMPARE(removeOutsideFrame(svg.documentElement(), QRectF(0, 0, 100, 100)), 1);
    const QString text = svg.toString();
    QVERIFY(!text.contains("moved")); // empty group goes too
    QVERIFY(text.contains("kept"));
}
