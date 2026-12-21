/******************************************************************************
 *   @file   chosen_part.h
 **  @brief  The part "Cut and Pivot" rotates, given by the lines and curves the user clicked one after the other.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#ifndef CHOSEN_PART_H
#define CHOSEN_PART_H

#include <QDomElement>
#include <QPointF>
#include <QPolygonF>
#include <QSet>
#include <QString>
#include <QVector>

#include "edge_outline.h"

/** A chosen edge, cut to the stretch between its neighbours. */
struct ChosenEdge
{
    EdgeOutline::Edge edge;
    int               number{0};  // the place in the order of the clicks, from 1
    qreal             hint{0};    // the length along the edge up to the click
    qreal             from{0};    // where the stretch begins (nearer to the cut) and ends (nearer to the pivot)
    qreal             to{1};
    QPointF           fromPos;
    QPointF           toPos;

    qreal lo() const { return qMin(from, to); }
    qreal hi() const { return qMax(from, to); }
};

/** An object of the block, cut up where it enters or leaves the part. */
struct PartCrossing
{
    QVector<qreal> at;      // parameters, ascending
    QVector<bool>  inside;  // one more than at: whether that piece lies in the part
    bool           border{false}; // all of it runs along the outline: neither inside nor outside
};

/**
 * @brief The ChosenPart class works out the outline of the part that rotates: the cut from the pivot to the edge, then
 * the chosen edges, back to the pivot. Every edge is cut to the stretch between its neighbours; nothing is extended.
 * It only reads the block.
 */
class ChosenPart
{
public:
    /** @p ignored: objects that take no part (the hidden copies of earlier steps). */
    ChosenPart(const QDomElement &calculation, const QSet<quint32> &ignored);

    /**
     * Finds the outline. The edges may be given either way round and may begin anywhere on it; the result always runs
     * from the cut to the pivot. @return false with @p error if they do not close.
     */
    bool solve(const QVector<TraceEdge> &chosen, const QPointF &pivot, const QPointF &cut, QString *error);

    const QVector<ChosenEdge> &edges() const { return m_edges; }
    /** +1 if turning the part counter-clockwise takes it away from the cut, else -1. */
    int  opensTowards() const { return m_direction; }

    /** True if @p p lies in the part and not on its outline. */
    bool contains(const QPointF &p) const;
    /** True if @p p lies on one of the chosen stretches. */
    bool onChosenEdge(const QPointF &p) const;
    /** Where @p edge enters and leaves the part. */
    PartCrossing crossing(const EdgeOutline::Edge &edge) const;

    /**
     * True if what edge @p index has beyond its stretch, at its beginning (@p atFrom) or its end, belongs to nothing
     * else and can go. What lies beyond the cut or the pivot is the edge of the part that stays, so it never is.
     */
    bool isLooseRest(int index, bool atFrom) const;

    /** The index of the node of @p edge at @p u, or -1 if there is none. */
    static int nodeAt(const EdgeOutline::Edge &edge, qreal u);
    static quint32 nodeId(const EdgeOutline::Edge &edge, int node);

private:
    QDomElement          m_calc;
    QSet<quint32>        m_ignored;
    EdgeOutline::Block   m_block;
    QVector<ChosenEdge>  m_edges;
    EdgeOutline::Edge    m_cutLine;
    QPolygonF            m_outline;
    int                  m_direction{1};

    enum class Place { Inside, Outside, Border };
    Place   place(const QPointF &p) const;
    QString describe(const ChosenEdge &chosen) const;
    bool    arrange(const QVector<ChosenEdge> &order, const QPointF &pivot, const QPointF &cut);
    QString reason(const QVector<ChosenEdge> &clicked, const QPointF &pivot, const QPointF &cut) const;
    bool    reaches(const ChosenEdge &chosen, const QPointF &p, qreal *u = nullptr) const;
    bool    usedElsewhere(quint32 edge, const QVector<quint32> &points) const;
};

#endif // CHOSEN_PART_H
