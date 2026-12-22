/******************************************************************************
 *   @file   pivot_cut.h
 **  @brief  Cuts a free draft block from the edge to a pivot point and rotates one side (dart transfer, fullness).
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#ifndef PIVOT_CUT_H
#define PIVOT_CUT_H

#include <QCoreApplication>
#include <QDomElement>
#include <QLineF>
#include <QPointF>
#include <QPolygonF>
#include <QString>
#include <QVector>

#include <functional>

#include "edge_outline.h"

class VAbstractPattern;

struct PivotCutRequest
{
    quint32 pivot{0};          // id of a free point
    quint32 cutPoint{0};       // id of a free point on the edge, or 0 when cutObject is used
    quint32 cutObject{0};      // id of a line / spline / arc to cut at cutPos when cutPoint == 0
    QPointF cutPos;            // pattern units
    quint32 sidePoint{0};      // a point of the part that rotates (a dart leg end, or any point of that side)
    qreal   angle{0};          // degrees, counter-clockwise as in the pattern file
    bool    keepOldPosition{true};
    QVector<quint32> selection; // if not empty: exactly these objects rotate (explicit choice wins)
    /**
     * If not empty: the edges of the part that rotates, clicked one after the other, either way round. With the cut
     * they are its outline: each is cut to the stretch between its neighbours, and what lies inside goes with them.
     * sidePoint and selection do not count then.
     */
    QVector<TraceEdge> edges;
};

struct PivotCutInfo            // what the tool learned about the situation, for the dialog and the preview
{
    bool    valid{false};
    QString error;
    bool    isDart{false};     // sidePoint is joined to the pivot by a line: its far end is a dart leg
    quint32 otherLeg{0};       // the leg that closes the dart: joined to the pivot, same length (±1 mm), not sidePoint
    qreal   closingAngle{0};   // angle that puts sidePoint's leg onto otherLeg
    QVector<quint32> region;   // point ids that rotate
    QVector<qreal>  snapAngles;// angles that put the leg onto another line through the pivot
};

/** What a cut would look like, in pattern units: for the overlay in the draft view. */
struct PivotCutPreview
{
    bool               valid{false};
    QLineF             cut;      // pivot -> cut point (the side that stays)
    QLineF             opened;   // pivot -> cut point of the side that rotates
    QVector<QPolygonF> rotated;  // the lines and curves that rotate, at their new place
};

/** What lies under a click: a point, else a line or curve. */
struct PivotCutPick
{
    quint32 point{0};
    quint32 object{0};
    QPointF pos;                 // the place on the point or object, pattern units
};

/**
 * @brief The PivotCut class does on a free draft block what a pattern maker does with scissors: cut from the edge to
 * a pivot point, then turn one side around the pivot. Closing a dart this way opens it at the cut (dart transfer);
 * without a dart it adds or removes fullness. It rewrites the DOM of the block only: points move, lines and curves
 * that cross the cut are split, nothing depends on anything afterwards. The file format does not change.
 *
 * Angles are those of the pattern file and of QLineF: 0 = +x, counter-clockwise on screen, y grows downwards.
 */
class PivotCut
{
    Q_DECLARE_TR_FUNCTIONS(PivotCut)
public:
    static PivotCutInfo analyse(const QDomElement &calculation, const PivotCutRequest &request);

    /** Rewrites @p draftBlock (calculation and groups) in place. False with @p error set changes nothing. */
    static bool apply(QDomElement &draftBlock, const PivotCutRequest &request,
                      const std::function<quint32()> &nextId, const std::function<QString()> &newPointName,
                      QString *error);

    /** The angle that moves the two sides of the cut point @p openingInUnits apart (negative: they overlap). */
    static qreal angleForOpening(const QDomElement &calculation, const PivotCutRequest &request, qreal openingInUnits);
    /** The reverse of angleForOpening. */
    static qreal openingForAngle(const QDomElement &calculation, const PivotCutRequest &request, qreal angle);

    /** @p angle, or the angle of @p snapAngles that is no more than @p tolerance degrees away. */
    static qreal snapped(qreal angle, const QVector<qreal> &snapAngles, qreal tolerance);

    /** What apply would do, without changing anything. */
    static PivotCutPreview preview(const QDomElement &draftBlock, const PivotCutRequest &request);

    /** The line, curve or arc @p object as points, in pattern units. */
    static QPolygonF outline(const QDomElement &calculation, quint32 object);

    /**
     * What to colour for each of the chosen edges of @p request: once they close, the stretch that rotates, on the line
     * that is used where several lie on each other; before that the longest of these.
     */
    static QVector<QPolygonF> chosenOutlines(const QDomElement &calculation, const PivotCutRequest &request);
    /** True if a click on the line or curve @p clicked stands for @p other too, because they lie on each other. */
    static bool isSameLine(const QDomElement &calculation, const TraceEdge &clicked, quint32 other);

    enum class Pick { Any, Lines };
    /**
     * The free point within @p radius of @p pos, else the nearest line or curve within it. With Pick::Lines points are
     * not looked at, and neither are lines and curves nobody can see.
     */
    static PivotCutPick pick(const QDomElement &calculation, const QPointF &pos, qreal radius, Pick what = Pick::Any);

    /**
     * Removes what a step left for the pattern folder: the hidden copies of the old position and the folder groups.
     * For a block that was duplicated to become the next step. @return true if something was removed.
     */
    static bool clearFolderMarks(QDomElement &draftBlock);

    /** Cuts and rotates in draft block @p blockName in one undo step. */
    static bool run(VAbstractPattern *doc, const QString &blockName, const PivotCutRequest &request, QString *error);

    /** The highest id used in @p element and below it. */
    static quint32 highestId(const QDomElement &element);
    /**
     * Gives point names nobody uses yet: not in the pattern @p patternRoot, not in @p alsoIn (a block that is not
     * part of the pattern yet; may be null), not as a variable of the open pattern.
     */
    static std::function<QString()> pointNames(const QDomElement &patternRoot, const QDomElement &alsoIn);

    // Names of the groups that carry the data for the pattern folder (shared with the export).
    static QString groupRotated();     // "Mappe: Drehfläche"
    static QString groupScissors();    // "Mappe: Schere"
    static QString groupOldPosition(); // "Mappe: Alte Lage"
    static QString groupPivot();       // "Mappe: Drehpunkt"
    static QString groupArea();        // "Mappe: Fläche"
};

#endif // PIVOT_CUT_H
