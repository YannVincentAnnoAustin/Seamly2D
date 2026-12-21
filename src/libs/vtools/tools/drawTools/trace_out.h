/******************************************************************************
 *   @file   trace_out.h
 **  @brief  Traces a part out of a free draft block: an independent copy of its outline beside the block.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#ifndef TRACE_OUT_H
#define TRACE_OUT_H

#include <QCoreApplication>
#include <QDomElement>
#include <QPointF>
#include <QPolygonF>
#include <QRectF>
#include <QSet>
#include <QString>
#include <QVector>

#include <functional>

#include "operation/area_selection.h"

class VAbstractPattern;

/** One edge of the part to trace. */
struct TraceEdge
{
    quint32 object{0};   // id of a line, curve or arc of the block
    QPointF pos;         // a place on the stretch of it that belongs to the part (the click), pattern units
};

struct TraceRequest
{
    QVector<TraceEdge> edges;      // the edges around the part, one after the other, either way round
    QString            groupName;  // the name of the group the copy gets; empty: "Trace 1", "Trace 2", ...
    QVector<QRectF>    occupied;   // places the copy must stay clear of (the other draft blocks), pattern units
};

/** What a trace made. */
struct TraceResult
{
    QVector<quint32> corners;    // the new points where two edges meet, in the order of the edges
    QVector<quint32> points;     // every new point: the corners, the inner nodes of curves, the centres of arcs
    QVector<quint32> objects;    // the new lines, curves and arcs, in the order of the edges
    quint32          group{0};
    QString          groupName;
    QPointF          offset;     // how far the copy lies from the original, pattern units
};

/**
 * @brief The TraceOut class copies the outline of a part of a free draft block, the way a pattern maker traces a
 * yoke out of a back with a tracing wheel. The outline is given as the edges around the part. Where two edges that
 * follow each other cross or meet, the outline turns: the copy gets one new free point there, and of every edge only
 * the stretch between its two corners is copied (a curve keeps its shape, it is split by de Casteljau). The copy is
 * put to the right of the block and into a group of its own. The original is not changed in any way.
 *
 * It rewrites the DOM of the block only and uses nothing but free points, lines, splines and arcs: the file format
 * does not change.
 */
class TraceOut
{
    Q_DECLARE_TR_FUNCTIONS(TraceOut)
public:
    /**
     * The outline the edges of @p edges make, as a closed polygon in pattern units, at its place in the original.
     * @return false with @p error if the block is not independent or the edges do not close.
     */
    static bool outline(const QDomElement &calculation, const QVector<TraceEdge> &edges, QPolygonF *polygon,
                        QString *error);

    /** Adds the copy to @p draftBlock (calculation and groups). False with @p error set changes nothing. */
    static bool apply(QDomElement &draftBlock, const TraceRequest &request, const std::function<quint32()> &nextId,
                      const std::function<QString()> &newPointName, TraceResult *result, QString *error);

    /**
     * The edges that lie along @p contour, the closed border of an area as the flood fill of AreaSelection found
     * it (pattern units, one point per pixel), in the order of the contour. Only the objects in @p allowed are
     * looked at (empty: all lines, curves and arcs); @p tolerance is how far the contour may run beside an edge.
     * Lines that only cross the border or end on it are left out.
     */
    static QVector<TraceEdge> edgesAlongContour(const QDomElement &calculation, const QPolygonF &contour,
                                                const QSet<quint32> &allowed, qreal tolerance);

    /** Traces in draft block @p blockName of the open pattern, in one undo step. */
    static bool run(VAbstractPattern *doc, const QString &blockName, const TraceRequest &request,
                    TraceResult *result, QString *error);

    /** "Trace N" with the first N no group of @p patternRoot or of @p alsoIn has yet. */
    static QString freeGroupName(const QDomElement &patternRoot, const QDomElement &alsoIn);

    /**
     * If @p objectId (a point, line, curve or arc) is in a group of @p draftBlock whose lines, curves and arcs make
     * exactly one closed outline: that outline as the main path of a pattern piece (clockwise; the corner points
     * and the curves between them). Else empty. @p groupName gets the name of the group.
     */
    static QVector<AreaNode> groupOutline(const QDomElement &draftBlock, quint32 objectId,
                                          QString *groupName = nullptr);

    /** The distance between the block and the copy, in pattern units of @p element's pattern (5 cm). */
    static qreal gap(const QDomElement &element);
};

#endif // TRACE_OUT_H
