/******************************************************************************
 *   @file   edge_outline.h
 **  @brief  Measuring along the lines, curves and arcs of a free draft block and finding where they meet.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#ifndef EDGE_OUTLINE_H
#define EDGE_OUTLINE_H

#include <QDomElement>
#include <QHash>
#include <QLineF>
#include <QPointF>
#include <QPolygonF>
#include <QRectF>
#include <QSet>
#include <QString>
#include <QVector>
#include <QtMath>

#include <algorithm>

#include "free_geometry.h"

/** One edge of the outline of a part. */
struct TraceEdge
{
    quint32 object{0};   // id of a line, curve or arc of the block
    QPointF pos;         // a place on the stretch of it that belongs to the part (the click), pattern units
};

/**
 * What "Trace Out" and "Cut and Pivot" share: both take edges the user points at and cut each of them to the stretch
 * between its neighbours. An edge is measured by a parameter u from 0 to its maxParam.
 */
namespace EdgeOutline
{
using namespace FreeGeo;

inline const QString aPenStyle = QStringLiteral("penStyle");
inline const QString typeNone  = QStringLiteral("none");

inline const int samplesPerSegment = 48;

inline qreal distance(const QPointF &a, const QPointF &b)
{
    return QLineF(a, b).length();
}

inline qreal cross(const QPointF &a, const QPointF &b)
{
    return a.x() * b.y() - a.y() * b.x();
}

/** The place on the segment @p a - @p b nearest to @p p, as a share of the segment. */
inline qreal footOn(const QPointF &a, const QPointF &b, const QPointF &p)
{
    const QPointF ab = b - a;
    const qreal length2 = QPointF::dotProduct(ab, ab);
    return length2 > 0 ? qBound(0.0, QPointF::dotProduct(p - a, ab) / length2, 1.0) : 0;
}

/** The distance between two segments; @p s and @p t get the shares where they are nearest. */
inline qreal segmentDistance(const QPointF &p1, const QPointF &p2, const QPointF &q1, const QPointF &q2, qreal &s, qreal &t)
{
    const QPointF r = p2 - p1;
    const QPointF d = q2 - q1;
    const qreal det = cross(r, d);
    if (qAbs(det) > 1e-14)
    {
        const qreal u = cross(q1 - p1, d) / det;
        const qreal v = cross(q1 - p1, r) / det;
        if (u >= 0 && u <= 1 && v >= 0 && v <= 1)
        {
            s = u;
            t = v;
            return 0;
        }
    }
    qreal best = -1;
    const auto take = [&best, &s, &t](qreal distance, qreal share1, qreal share2)
    {
        if (best < 0 || distance < best)
        {
            best = distance;
            s = share1;
            t = share2;
        }
    };
    qreal f = footOn(q1, q2, p1);
    take(distance(p1, q1 + d * f), 0, f);
    f = footOn(q1, q2, p2);
    take(distance(p2, q1 + d * f), 1, f);
    f = footOn(p1, p2, q1);
    take(distance(q1, p1 + r * f), f, 0);
    f = footOn(p1, p2, q2);
    take(distance(q2, p1 + r * f), f, 1);
    return best;
}

/** A line, curve or arc of the block with what is needed to measure along it. */
struct Edge
{
    enum class Kind { Line, Curve, Arc };

    quint32          id{0};
    Kind             kind{Kind::Line};
    QDomElement      element;
    QVector<Node>    nodes;      // curve
    QVector<QPointF> nodePos;    // line: its two ends; curve: its nodes
    QPointF          centre;     // arc
    qreal            radius{0};
    qreal            angle1{0};
    qreal            maxParam{1};   // line: 1; curve: number of segments; arc: its sweep in degrees

    QPolygonF        poly;       // sampled
    QVector<qreal>   param;      // the parameter of every sample
    QVector<qreal>   length;     // the length along the edge up to every sample
    QRectF           box;

    Bezier bezier(int segment) const
    {
        const Node &from = nodes.at(segment);
        const Node &to = nodes.at(segment + 1);
        const QPointF p1 = nodePos.at(segment);
        const QPointF p4 = nodePos.at(segment + 1);
        return {p1, polar(p1, from.l2, from.a2), polar(p4, to.l1, to.a1), p4};
    }

    QPointF at(qreal u) const
    {
        u = qBound(0.0, u, maxParam);
        switch (kind)
        {
            case Kind::Line:
                return nodePos.at(0) + (nodePos.at(1) - nodePos.at(0)) * u;
            case Kind::Curve:
            {
                const int segment = qMin(static_cast<int>(std::floor(u)), static_cast<int>(nodes.size()) - 2);
                return bezier(segment).at(u - segment);
            }
            case Kind::Arc:
            default:
                return polar(centre, radius, angle1 + u);
        }
    }

    QPointF derivative(qreal u) const
    {
        const qreal h = maxParam * 1e-6;
        const qreal lo = qMax(0.0, u - h);
        const qreal hi = qMin(maxParam, u + h);
        return hi > lo ? (at(hi) - at(lo)) / (hi - lo) : QPointF();
    }

    void sample()
    {
        poly.clear();
        param.clear();
        int steps = 1;
        if (kind == Kind::Curve)
        {
            steps = samplesPerSegment * (static_cast<int>(nodes.size()) - 1);
        }
        else if (kind == Kind::Arc)
        {
            steps = qMax(8, qCeil(maxParam / 2.0));
        }
        for (int k = 0; k <= steps; ++k)
        {
            const qreal u = maxParam * k / steps;
            param.append(u);
            poly.append(at(u));
        }
        length.resize(poly.size());
        length[0] = 0;
        for (int k = 1; k < poly.size(); ++k)
        {
            length[k] = length.at(k - 1) + distance(poly.at(k - 1), poly.at(k));
        }
        box = poly.boundingRect();
    }

    qreal lengthAt(qreal u) const
    {
        u = qBound(0.0, u, maxParam);
        const int k = qBound(1, static_cast<int>(std::upper_bound(param.cbegin(), param.cend(), u) - param.cbegin()),
                             static_cast<int>(param.size()) - 1);
        const qreal span = param.at(k) - param.at(k - 1);
        const qreal share = span > 0 ? (u - param.at(k - 1)) / span : 0;
        return length.at(k - 1) + (length.at(k) - length.at(k - 1)) * share;
    }

    /** The parameter of the place nearest to @p p; @p away gets the distance. */
    qreal nearest(const QPointF &p, qreal *away = nullptr) const
    {
        qreal best = -1;
        qreal u = 0;
        for (int k = 1; k < poly.size(); ++k)
        {
            const qreal f = footOn(poly.at(k - 1), poly.at(k), p);
            const qreal d = distance(p, poly.at(k - 1) + (poly.at(k) - poly.at(k - 1)) * f);
            if (best < 0 || d < best)
            {
                best = d;
                u = param.at(k - 1) + (param.at(k) - param.at(k - 1)) * f;
            }
        }
        if (kind != Kind::Line)
        {
            // The samples are only near the curve: look for the place on the curve itself around the sample.
            const qreal step = maxParam / (poly.size() - 1);
            qreal lo = qMax(0.0, u - step);
            qreal hi = qMin(maxParam, u + step);
            for (int i = 0; i < 60; ++i)
            {
                const qreal m1 = lo + (hi - lo) / 3;
                const qreal m2 = hi - (hi - lo) / 3;
                if (distance(at(m1), p) < distance(at(m2), p))
                {
                    hi = m2;
                }
                else
                {
                    lo = m1;
                }
            }
            u = (lo + hi) / 2;
            best = distance(at(u), p);
        }
        if (away != nullptr)
        {
            *away = best;
        }
        return u;
    }

    /** The distance of @p p from the sampled edge: fast and good enough to tell "beside it" from "elsewhere". */
    qreal roughDistance(const QPointF &p) const
    {
        qreal best = -1;
        for (int k = 1; k < poly.size(); ++k)
        {
            const qreal f = footOn(poly.at(k - 1), poly.at(k), p);
            const qreal d = distance(p, poly.at(k - 1) + (poly.at(k) - poly.at(k - 1)) * f);
            if (best < 0 || d < best)
            {
                best = d;
            }
        }
        return best;
    }

    /** The stretch from @p from to @p to as points, in that direction. */
    QPolygonF stretch(qreal from, qreal to) const
    {
        const qreal lo = qMin(from, to);
        const qreal hi = qMax(from, to);
        QPolygonF points;
        points << at(lo);
        for (int k = 0; k < param.size(); ++k)
        {
            if (param.at(k) > lo && param.at(k) < hi)
            {
                points << poly.at(k);
            }
        }
        points << at(hi);
        if (from > to)
        {
            std::reverse(points.begin(), points.end());
        }
        return points;
    }
};

/** Where two edges cross or meet. */
struct Meeting
{
    qreal   ua{0};
    qreal   ub{0};
    QPointF pos;
};

/** The corner between an edge of the outline and the next one. */
struct Corner
{
    qreal   uOut{0};   // on the edge that ends here
    qreal   uIn{0};    // on the edge that starts here
    QPointF pos;
};

/** The free block as the tools that work on outlines read it. */
class Block
{
public:
    explicit Block(const QDomElement &calculation)
        : m_calc(calculation),
          m_mm(unitsPerMm(calculation)),
          m_tolerance(0.1 * m_mm)
    {
        for (QDomElement e = m_calc.firstChildElement(); !e.isNull(); e = e.nextSiblingElement())
        {
            const quint32 id = e.attribute(aId).toUInt();
            m_el.insert(id, e);
            if (e.tagName() == tagPoint && e.attribute(aType) == typeSingle)
            {
                m_pos.insert(id, QPointF(e.attribute(aX).toDouble(), e.attribute(aY).toDouble()));
            }
        }
    }

    qreal tolerance() const { return m_tolerance; }
    qreal mm() const { return m_mm; }
    const QHash<quint32, QPointF> &positions() const { return m_pos; }
    QDomElement element(quint32 id) const { return m_el.value(id); }

    static bool isEdge(const QDomElement &e)
    {
        return e.tagName() == tagLine || isCurve(e) || isArc(e);
    }

    /** Lines of type "none" are not drawn. */
    static bool isDrawn(const QDomElement &e)
    {
        return e.attribute(e.tagName() == tagLine ? aLineType : aPenStyle) != typeNone;
    }

    /** Reads the line, curve or arc @p id. @return false with @p error if it is none or can't be measured. */
    bool edge(quint32 id, Edge &edge, QString *error = nullptr) const;

    /** Every place where @p a and @p b cross or meet, an end that only comes near (0.1 mm) included. */
    QVector<Meeting> meetings(const Edge &a, const Edge &b) const;

private:
    QDomElement                 m_calc;
    qreal                       m_mm;
    qreal                       m_tolerance;
    QHash<quint32, QPointF>     m_pos;
    QHash<quint32, QDomElement> m_el;

    /** From a guess to the exact place. An end that lies on the other edge (or within the tolerance) is the place. */
    bool refine(const Edge &a, const Edge &b, qreal ua, qreal ub, Meeting &meeting) const;
};

/**
 * The corner between @p a and the edge @p b that follows it. They can meet more than once: the place nearest to the
 * lengths @p hintA and @p hintB along the edges (the clicks) counts. @return false if they do not meet.
 */
bool nearestCorner(const Block &block, const Edge &a, const Edge &b, qreal hintA, qreal hintB, Corner &corner);

/** One node of a part of a curve. */
struct GeoNode
{
    QPointF pos;
    Node    node;
    qreal   param{0};
};

/** The nodes of the stretch of @p edge from parameter @p lo to @p hi, split off by de Casteljau. */
QVector<GeoNode> subCurve(const Edge &edge, qreal lo, qreal hi);

/** The objects nobody sees: they are in groups, and every one of these groups is hidden. */
QSet<quint32> hiddenIds(const QDomElement &draftBlock);
} // namespace EdgeOutline

#endif // EDGE_OUTLINE_H
