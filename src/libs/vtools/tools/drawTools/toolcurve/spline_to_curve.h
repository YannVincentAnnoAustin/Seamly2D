/***************************************************************************
 **  @file   spline_to_curve.h
 **
 **  @brief  Replaces a spline (spline path) by one curve of about the same shape.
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

#ifndef SPLINE_TO_CURVE_H
#define SPLINE_TO_CURVE_H

#include <QCoreApplication>
#include <QDomElement>
#include <QPair>
#include <QString>
#include <QVector>

class QWidget;
class VAbstractPattern;
class VContainer;

/** Everything the pattern file needs to replace spline path @p pathId by a curve. Values are as written in XML. */
struct SplineToCurveChange
{
    quint32 pathId{0};
    quint32 point1{0};
    quint32 point4{0};
    QString angle1;
    QString angle2;
    QString length1;
    QString length2;
    quint32 duplicate{0};
    bool    singleSegment{false};                ///< the path has one segment, so "<name>_Seg_1" is the whole curve
    QVector<QPair<QString, QString>> renames;    ///< curve names in formulas: old spline path name -> new curve name
};

class SplineToCurve
{
    Q_DECLARE_TR_FUNCTIONS(SplineToCurve)

public:
    /**
     * Asks with a preview whether to convert, then replaces the spline path by a curve with the same id, so pieces,
     * groups and intersections keep pointing at it. One undo step. Returns true if it converted.
     */
    static bool run(VAbstractPattern *doc, const VContainer *data, quint32 splinePathId, QWidget *parent);

    /**
     * Rewrites the elements below @p root (one draft block): the tool element, cut points, modeling copies, piece
     * nodes and formulas. Nothing changes and an error text comes back when the path cannot be converted.
     */
    static QString rewrite(QDomElement root, const SplineToCurveChange &change, bool *changed = nullptr);

    /**
     * Renames the curve variables of @p renames in @p formula (length, Angle1/2, C1/C2Length). Segment variables map
     * to the curve only for a single segment; otherwise @p segmentUsed is set and they stay.
     */
    static QString renameCurveVariables(const QString &formula, const QVector<QPair<QString, QString>> &renames,
                                        bool singleSegment, bool *segmentUsed);
};

#endif // SPLINE_TO_CURVE_H
