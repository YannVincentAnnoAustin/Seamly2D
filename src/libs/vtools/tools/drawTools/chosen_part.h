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
#include <QHash>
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
    bool              clicked{true}; // false: not the clicked line itself but one that lies on it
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
    /** Edge: it lies on a chosen stretch, as a line drawn a second time does. */
    enum class Side { Outside, Inside, Edge };

    QVector<qreal> at;             // parameters, ascending
    QVector<Side>  side;           // one more than at: where that piece lies
    bool           border{false};  // all of it runs along the outline: neither inside nor outside
    bool           onEdges{false}; // with border: along the chosen edges, not along the cut
};

/**
 * @brief The ChosenPart class works out the outline of the part that rotates: the cut from the pivot to the edge, then
 * the chosen edges, back to the pivot. Every edge is cut to the stretch between its neighbours. Gaps of up to 1 mm
 * between neighbours, and between an edge and the cut or the pivot, count as closed: pivotPos(), cutPos() and the ends of the
 * stretches say where they meet. A chosen line stands for every line that lies on it. A chosen line along the cut
 * says nothing new and does not count. It only reads the block.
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
    /** Where the outline has the pivot: moved onto the last edge if that is a curve or arc that ends beside it. */
    QPointF pivotPos() const { return m_pivotPos; }
    /** Where the outline has the cut: on the first edge. */
    QPointF cutPos() const { return m_cutPos; }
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

    /** The clicked line and the seen ones that lie on it at the click, or lie on it as a whole; the clicked one first. */
    QVector<EdgeOutline::Edge> sameLine(const TraceEdge &clicked) const;

    /** The index of the node of @p edge at @p u, or -1 if there is none. */
    static int nodeAt(const EdgeOutline::Edge &edge, qreal u);
    static quint32 nodeId(const EdgeOutline::Edge &edge, int node);

    /** Gaps up to this are closed, in millimetres. */
    static qreal gapInMm() { return 1.0; }
    /** What lies this near to each other is the same place, in millimetres: nothing is moved for it. */
    static qreal exactInMm() { return 0.005; }

private:
    /** One click with the lines it can stand for. */
    struct Choice
    {
        QVector<ChosenEdge> options;
    };

    QDomElement          m_calc;
    QSet<quint32>        m_ignored;
    QSet<quint32>        m_unseen;   // hidden by a group of the user
    EdgeOutline::Block   m_block;
    QVector<ChosenEdge>  m_edges;
    EdgeOutline::Edge    m_cutLine;
    QPointF              m_pivotPos;
    QPointF              m_cutPos;
    QPolygonF            m_outline;
    int                  m_direction{1};
    mutable QHash<quint64, QVector<EdgeOutline::Meeting>> m_meetings; // of two edges, found once

    enum class Place { Inside, Outside, Border };
    Place   place(const QPointF &p) const;
    QString describe(const ChosenEdge &chosen) const;
    bool    runsAlong(const EdgeOutline::Edge &edge, qreal hint, const EdgeOutline::Edge &other) const;
    bool    isCut(const ChosenEdge &chosen, const QPointF &pivot, const QPointF &cut) const;
    void    preferNeighbours(QVector<Choice> &choices) const;
    QVector<EdgeOutline::Meeting> places(const EdgeOutline::Edge &a, const EdgeOutline::Edge &b) const;
    bool    corner(const ChosenEdge &a, const ChosenEdge &b, EdgeOutline::Corner &result) const;
    QPointF meetingPlace(const EdgeOutline::Edge &a, qreal ua, const EdgeOutline::Edge &b, qreal ub) const;
    void    onNode(const EdgeOutline::Edge &edge, qreal &u) const;
    bool    search(const QVector<Choice> &order, QVector<ChosenEdge> &chain, const QPointF &pivot, const QPointF &cut,
                   qreal gap, int &budget);
    bool    close(const QVector<Choice> &choices, const QPointF &pivot, const QPointF &cut);
    bool    arrange(const QVector<ChosenEdge> &order, const QPointF &pivot, const QPointF &cut, qreal gap);
    QString reason(const QVector<Choice> &choices, const QPointF &pivot, const QPointF &cut) const;
    bool    reaches(const ChosenEdge &chosen, const QPointF &p, qreal gap, qreal *u = nullptr) const;
    bool    usedElsewhere(quint32 edge, const QVector<quint32> &points) const;
};

#endif // CHOSEN_PART_H
