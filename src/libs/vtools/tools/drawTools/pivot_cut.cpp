/******************************************************************************
 *   @file   pivot_cut.cpp
 **  @brief  Cuts a free draft block from the edge to a pivot point and rotates one side (dart transfer, fullness).
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#include "pivot_cut.h"

#include <QDomDocument>
#include <QHash>
#include <QScopedPointer>
#include <QSet>
#include <QStringList>
#include <QtMath>

#include <algorithm>
#include <cmath>

#include "block_use.h"
#include "chosen_part.h"
#include "free_block.h"
#include "free_geometry.h"

namespace
{
using namespace FreeGeo;

/** The side of the pivot that rotates, as a wedge that starts at the cut ray. */
struct Wedge
{
    QPointF pivot;
    qreal   cutAngle{0};
    int     dir{1};          // +1: the wedge opens counter-clockwise from the cut ray
    qreal   width{180};      // degrees
    bool    halfPlane{true};
    qreal   tolerance{1e-3};

    /** The distance of @p p from the ray at @p angle if @p p lies along it, else a negative number. */
    qreal offRay(const QPointF &p, qreal angle) const
    {
        const QPointF d = QLineF::fromPolar(1, angle).p2();
        const QPointF v = p - pivot;
        if (QPointF::dotProduct(v, d) <= 0)
        {
            return -1;
        }
        return qAbs(v.x() * d.y() - v.y() * d.x());
    }

    bool contains(const QPointF &p) const
    {
        if (QLineF(pivot, p).length() <= tolerance)
        {
            return false;
        }
        const qreal onCut = offRay(p, cutAngle);
        if (onCut >= 0 && onCut <= tolerance)
        {
            return false;
        }
        const qreal delta = norm360(dir * (QLineF(pivot, p).angle() - cutAngle));
        if (halfPlane)
        {
            const qreal behind = offRay(p, cutAngle + 180);
            return !(behind >= 0 && behind <= tolerance) && delta < 180;
        }
        const qreal onEdge = offRay(p, cutAngle + dir * width);
        if (onEdge >= 0 && onEdge <= tolerance)
        {
            return true; // on the dart leg: it rotates with the leg
        }
        return delta < width;
    }
};

QString unknown(quint32 id)
{
    return PivotCut::tr("The object %1 is not in this draft block.").arg(id);
}

/**
 * Does the work on one draft block. prepare() only reads; cut() changes the calculation and the groups of the block
 * it was given, so it gets a copy.
 */
class Cutter
{
public:
    Cutter(const QDomElement &calculation, const PivotCutRequest &request)
        : m_calc(calculation),
          m_block(calculation.parentNode().toElement()),
          m_doc(calculation.ownerDocument()),
          m_request(request),
          m_mm(unitsPerMm(calculation)),
          m_tolerance(0.01 * m_mm)
    {}

    PivotCutInfo     info;
    Wedge            wedge;
    QPointF          pivotPos;
    QPointF          cutPos;       // where the cut meets the edge
    quint32          newCutPoint{0};
    QVector<quint32> rotatedObjects;

    //-----------------------------------------------------------------------------------------------------------------
    bool prepare()
    {
        info = PivotCutInfo();
        if (m_calc.isNull())
        {
            return fail(PivotCut::tr("There is no draft block to cut."));
        }
        if (!FreeBlock::isFree(m_calc))
        {
            return fail(PivotCut::tr("This draft block is not independent yet. Bake the measurements with "
                                     "'Make everything independent' first."));
        }
        readOldPosition();
        index();

        if (!m_pos.contains(m_request.pivot) || m_ignored.contains(m_request.pivot))
        {
            return fail(PivotCut::tr("Choose a point as pivot."));
        }
        pivotPos = m_pos.value(m_request.pivot);
        m_oldPivotPos = pivotPos;

        m_cut = m_request.cutPoint;
        if (m_cut != 0)
        {
            if (!m_pos.contains(m_cut) || m_ignored.contains(m_cut))
            {
                return fail(unknown(m_cut));
            }
            cutPos = m_pos.value(m_cut);
        }
        else if (!locateCut())
        {
            return false;
        }
        m_oldCutPos = cutPos;
        if (QLineF(pivotPos, cutPos).length() <= m_tolerance)
        {
            return fail(PivotCut::tr("The cut must start away from the pivot."));
        }
        if (!m_request.edges.isEmpty())
        {
            return prepareChosen();
        }
        if (!m_pos.contains(m_request.sidePoint) || m_ignored.contains(m_request.sidePoint)
            || m_request.sidePoint == m_request.pivot)
        {
            return fail(PivotCut::tr("Choose a point of the part that rotates."));
        }
        snapCut();
        if (!side())
        {
            return false;
        }
        region();
        if (m_region.isEmpty())
        {
            return fail(PivotCut::tr("There is nothing to rotate."));
        }
        info.region = sorted(m_region);
        info.valid = true;
        return true;
    }

    //-----------------------------------------------------------------------------------------------------------------
    bool cut(const std::function<quint32()> &nextId, const std::function<QString()> &newPointName)
    {
        m_nextId = nextId;
        m_newName = newPointName;
        if (!prepare())
        {
            return false;
        }
        if (m_cut == 0)
        {
            // The cut meets a line or curve between its ends: it gets a point there.
            m_cut = newPoint(cutPos, true, m_el.value(m_request.cutObject), true);
            m_split.insert(m_cut);
        }
        closeGaps();
        newCutPoint = m_cut;
        if (!m_part.isNull())
        {
            separateChosen();
        }
        else
        {
            // Points on the cut belong to neither side; a twin takes the side that rotates.
            m_region.remove(m_cut);
            seam();
            splitCrossings();
            decideArcs();
            twins();
            shareSidePoint();
        }
        cutLegs();
        collectRotated();
        if (m_request.keepOldPosition)
        {
            keepOldPosition();
        }
        rotate();
        groups();
        closeDart();
        return true;
    }

    quint32 twinOfCutPoint() const { return m_twin.value(m_cut, 0); }

    /** The outline of a line, curve or arc of the block, in pattern units. */
    QPolygonF outline(const QDomElement &e) const
    {
        QPolygonF points;
        if (e.tagName() == tagLine)
        {
            points << m_pos.value(e.attribute(aFirstPoint).toUInt()) << m_pos.value(e.attribute(aSecondPoint).toUInt());
        }
        else if (isCurve(e))
        {
            const QVector<Node> nodes = readNodes(e);
            for (int i = 0; i + 1 < nodes.size(); ++i)
            {
                const Bezier b = bezier(nodes.at(i), nodes.at(i + 1));
                for (int k = (i == 0 ? 0 : 1); k <= 24; ++k)
                {
                    points << b.at(k / 24.0);
                }
            }
        }
        else if (isPlainArc(e))
        {
            const QPointF c = m_pos.value(e.attribute(aCenter).toUInt());
            const qreal r = e.attribute(aRadius).toDouble();
            const qreal a1 = e.attribute(aAngle1).toDouble();
            const qreal sweep = arcSweep(e);
            const int steps = qMax(2, qCeil(sweep / 4));
            for (int k = 0; k <= steps; ++k)
            {
                points << polar(c, r, a1 + sweep * k / steps);
            }
        }
        return points;
    }

    QDomElement element(quint32 id) const { return m_el.value(id); }
    QPointF     position(quint32 id) const { return m_pos.value(id); }
    bool        hasPoint(quint32 id) const { return m_pos.contains(id) && !m_ignored.contains(id); }
    bool        ignored(quint32 id) const { return m_ignored.contains(id); }
    QSet<quint32> ignoredObjects() const { return m_ignored; }

    //-----------------------------------------------------------------------------------------------------------------
    /** Reads the block without judging the request: enough for outline() and the hit test. */
    void read()
    {
        readOldPosition();
        index();
    }

private:
    QDomElement     m_calc;
    QDomElement     m_block;
    QDomDocument    m_doc;
    PivotCutRequest m_request;
    qreal           m_mm;
    qreal           m_tolerance;

    QHash<quint32, QPointF>     m_pos;      // every free point
    QHash<quint32, QDomElement> m_el;       // every element of the calculation
    QSet<quint32>               m_ignored;  // the hidden copies of earlier steps
    QSet<quint32>               m_region;   // points that rotate
    QSet<quint32>               m_seam;     // points on the cut
    QSet<quint32>               m_split;    // points made by a split
    QHash<quint32, quint32>     m_twin;     // point on the cut -> its twin on the rotating side
    QSet<quint32>               m_turningArcs;
    QVector<QPolygonF>          m_envelope; // the outline of the paper that rotates, before the cut
    QVector<quint32>            m_oldCopies;
    quint32                     m_cut{0};
    quint32                     m_scissors{0};
    quint32                     m_dartLine{0};
    std::function<quint32()>    m_nextId;
    std::function<QString()>    m_newName;
    QScopedPointer<ChosenPart>  m_part;     // the part the user chose edge by edge
    QScopedPointer<BlockUse>    m_use;      // what lies outside the block and needs something of it
    QPointF                     m_oldPivotPos;  // before a gap was closed
    QPointF                     m_oldCutPos;

    bool fail(const QString &message)
    {
        info.valid = false;
        info.error = message;
        return false;
    }

    static QVector<quint32> sorted(const QSet<quint32> &set)
    {
        QVector<quint32> list;
        list.reserve(set.size());
        for (quint32 id : set)
        {
            list.append(id);
        }
        std::sort(list.begin(), list.end());
        return list;
    }

    QDomElement group(const QString &name) const
    {
        const QDomElement groups = m_block.firstChildElement(tagGroups);
        for (QDomElement g = groups.firstChildElement(tagGroup); !g.isNull(); g = g.nextSiblingElement(tagGroup))
        {
            if (g.attribute(aName) == name)
            {
                return g;
            }
        }
        return QDomElement();
    }

    void readOldPosition()
    {
        m_ignored.clear();
        const QDomElement old = group(PivotCut::groupOldPosition());
        for (QDomElement item = old.firstChildElement(tagItem); !item.isNull(); item = item.nextSiblingElement(tagItem))
        {
            m_ignored.insert(item.attribute(aObject).toUInt());
        }
    }

    void index()
    {
        m_pos.clear();
        m_el.clear();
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

    /** The lines, curves and arcs that take part, in file order. */
    QVector<QDomElement> objects() const
    {
        QVector<QDomElement> list;
        for (QDomElement e = m_calc.firstChildElement(); !e.isNull(); e = e.nextSiblingElement())
        {
            if ((e.tagName() == tagLine || isCurve(e) || isArc(e)) && !m_ignored.contains(e.attribute(aId).toUInt()))
            {
                list.append(e);
            }
        }
        return list;
    }

    Bezier bezier(const Node &from, const Node &to) const
    {
        const QPointF p1 = m_pos.value(from.id);
        const QPointF p4 = m_pos.value(to.id);
        return {p1, polar(p1, from.l2, from.a2), polar(p4, to.l1, to.a1), p4};
    }

    static qreal arcSweep(const QDomElement &e)
    {
        return FreeGeo::arcSweep(e);
    }

    //-----------------------------------------------------------------------------------------------------------------
    /** Where the click on cutObject meets it. An end of the object counts as that point. */
    bool locateCut()
    {
        const QDomElement e = m_el.value(m_request.cutObject);
        if (m_request.cutObject == 0)
        {
            return fail(PivotCut::tr("Choose where to cut: a point on the edge, or a line or curve."));
        }
        if (e.isNull() || m_ignored.contains(m_request.cutObject))
        {
            return fail(unknown(m_request.cutObject));
        }
        const QPointF click = m_request.cutPos;
        if (e.tagName() == tagLine)
        {
            const QPointF a = m_pos.value(e.attribute(aFirstPoint).toUInt());
            const QPointF b = m_pos.value(e.attribute(aSecondPoint).toUInt());
            const QPointF ab = b - a;
            const qreal length2 = QPointF::dotProduct(ab, ab);
            const qreal t = length2 > 0 ? qBound(0.0, QPointF::dotProduct(click - a, ab) / length2, 1.0) : 0;
            cutPos = a + ab * t;
            m_cutParam = t;
        }
        else if (isCurve(e))
        {
            const QVector<Node> nodes = readNodes(e);
            if (nodes.size() < 2)
            {
                return fail(unknown(m_request.cutObject));
            }
            qreal best = -1;
            for (int i = 0; i + 1 < nodes.size(); ++i)
            {
                const Bezier b = bezier(nodes.at(i), nodes.at(i + 1));
                qreal t = 0;
                const qreal d = nearest(b, click, t);
                if (best < 0 || d < best)
                {
                    best = d;
                    m_cutSegment = i;
                    m_cutParam = t;
                    cutPos = b.at(t);
                }
            }
        }
        else if (isPlainArc(e))
        {
            const QPointF c = m_pos.value(e.attribute(aCenter).toUInt());
            const qreal a1 = e.attribute(aAngle1).toDouble();
            const qreal sweep = arcSweep(e);
            qreal rel = norm360(QLineF(c, click).angle() - a1);
            if (rel > sweep)
            {
                rel = (rel - sweep) < (360 - rel) ? sweep : 0; // the nearer end
            }
            m_cutParam = rel;
            cutPos = polar(c, e.attribute(aRadius).toDouble(), a1 + rel);
        }
        else
        {
            return fail(PivotCut::tr("This object can't be cut. Choose a point, a line, a curve or an arc."));
        }
        // On an end: that point is the cut point.
        for (quint32 id : endIds(e))
        {
            if (QLineF(m_pos.value(id), cutPos).length() <= m_tolerance)
            {
                m_cut = id;
                cutPos = m_pos.value(id);
                break;
            }
        }
        return true;
    }

    int   m_cutSegment{0};
    qreal m_cutParam{0};

    /** The parameter of the place on @p b nearest to @p p; returns the distance. */
    static qreal nearest(const Bezier &b, const QPointF &p, qreal &t)
    {
        return nearestOn(b, p, t);
    }

    //-----------------------------------------------------------------------------------------------------------------
    /** Dart or half plane, and which way the side opens from the cut. */
    bool side()
    {
        const QPointF sidePos = m_pos.value(m_request.sidePoint);
        wedge.pivot = pivotPos;
        wedge.tolerance = m_tolerance;
        wedge.cutAngle = QLineF(pivotPos, cutPos).angle();
        if (QLineF(pivotPos, sidePos).length() <= m_tolerance)
        {
            return fail(PivotCut::tr("Choose a point of the part that rotates."));
        }
        const qreal sideAngle = QLineF(pivotPos, sidePos).angle();
        const qreal onCutLine = qAbs(QPointF::dotProduct(sidePos - pivotPos, normal()));
        if (onCutLine <= m_tolerance)
        {
            return fail(PivotCut::tr("The point of the part that rotates must not lie on the cut line."));
        }

        QVector<quint32> spokes;
        for (const QPair<quint32, quint32> &spoke : linesThroughPivot())
        {
            if (spoke.second == m_request.sidePoint)
            {
                info.isDart = true;
                m_dartLine = spoke.first;
            }
            else if (!spokes.contains(spoke.second) && !isCutLine(m_el.value(spoke.first)))
            {
                spokes.append(spoke.second);
            }
        }

        wedge.dir = turn(wedge.cutAngle, sideAngle) >= 0 ? 1 : -1;
        if (!info.isDart)
        {
            wedge.halfPlane = true;
            wedge.width = 180;
            return true;
        }

        findOtherLeg(sidePos, spokes);
        wedge.halfPlane = false;
        if (info.otherLeg != 0 && qAbs(info.closingAngle) > 1e-9)
        {
            // The side between the cut and this leg is the one without the other leg in it.
            const qreal otherAngle = QLineF(pivotPos, m_pos.value(info.otherLeg)).angle();
            const qreal toSide = norm360(sideAngle - wedge.cutAngle);
            const qreal toOther = norm360(otherAngle - wedge.cutAngle);
            const bool ccwHasOther = toOther > 1e-9 && toOther < toSide;
            const bool cwHasOther = (360 - toOther) > 1e-9 && (360 - toOther) < (360 - toSide);
            if (ccwHasOther != cwHasOther)
            {
                wedge.dir = ccwHasOther ? -1 : 1;
            }
        }
        wedge.width = norm360(wedge.dir * (sideAngle - wedge.cutAngle));
        return true;
    }

    /** The lines that end at the pivot (dart legs and helpers), each with the point at its other end. */
    QVector<QPair<quint32, quint32>> linesThroughPivot() const
    {
        QVector<QPair<quint32, quint32>> list;
        for (const QDomElement &e : objects())
        {
            if (e.tagName() != tagLine)
            {
                continue;
            }
            const quint32 a = e.attribute(aFirstPoint).toUInt();
            const quint32 b = e.attribute(aSecondPoint).toUInt();
            if (a != m_request.pivot && b != m_request.pivot)
            {
                continue;
            }
            const quint32 farEnd = a == m_request.pivot ? b : a;
            if (farEnd == m_request.sidePoint
                || (farEnd != m_request.pivot && m_pos.contains(farEnd)
                    && QLineF(pivotPos, m_pos.value(farEnd)).length() > m_tolerance))
            {
                list.append({e.attribute(aId).toUInt(), farEnd});
            }
        }
        return list;
    }

    /** Which of @p spokes closes the dart whose leg ends at @p sidePos, and the angles that put it onto each. */
    void findOtherLeg(const QPointF &sidePos, const QVector<quint32> &spokes)
    {
        // The other leg is as long as this one. A dart often has a centre line of nearly that length too: the
        // better match in length wins, the smaller turn decides between equals.
        const qreal legLength = QLineF(pivotPos, sidePos).length();
        qreal bestTurn = 1e9;
        qreal bestDifference = 1e9;
        for (quint32 farEnd : spokes)
        {
            const QLineF spoke(pivotPos, m_pos.value(farEnd));
            const qreal t = turn(QLineF(pivotPos, sidePos).angle(), spoke.angle());
            info.snapAngles.append(t);
            const qreal difference = qRound(qAbs(spoke.length() - legLength) / (0.05 * m_mm)) * 0.05 * m_mm;
            if (farEnd == m_cut || difference > m_mm)
            {
                continue;
            }
            if (difference < bestDifference || (qFuzzyCompare(difference + 1, bestDifference + 1) && qAbs(t) < bestTurn))
            {
                bestDifference = difference;
                bestTurn = qAbs(t);
                info.otherLeg = farEnd;
                info.closingAngle = t;
            }
        }
    }

    //-----------------------------------------------------------------------------------------------------------------
    /** The part the user chose edge by edge: its outline, whether it has a dart leg, and what rotates. */
    bool prepareChosen()
    {
        m_part.reset(new ChosenPart(m_calc, m_ignored));
        QString problem;
        if (!m_part->solve(m_request.edges, pivotPos, cutPos, &problem))
        {
            return fail(problem);
        }
        pivotPos = m_part->pivotPos();
        cutPos = m_part->cutPos();
        wedge.pivot = pivotPos;
        wedge.cutAngle = QLineF(pivotPos, cutPos).angle();
        wedge.dir = m_part->opensTowards();

        const QVector<ChosenEdge> &edges = m_part->edges();
        if (edges.last().edge.kind == EdgeOutline::Edge::Kind::Line)
        {
            // The outline comes back to the pivot on a line: that is a dart leg.
            info.isDart = true;
            QVector<quint32> spokes;
            for (const QPair<quint32, quint32> &spoke : linesThroughPivot())
            {
                const bool chosen = std::any_of(edges.cbegin(), edges.cend(), [&spoke](const ChosenEdge &one)
                                                { return one.edge.id == spoke.first; })
                                    || isCutLine(m_el.value(spoke.first));
                if (!chosen && !spokes.contains(spoke.second) && !m_part->contains(m_pos.value(spoke.second)))
                {
                    spokes.append(spoke.second);
                }
            }
            // A line drawn a second time on the leg is not the other leg, unless the dart is closed and there is none.
            const qreal legAngle = QLineF(pivotPos, edges.last().fromPos).angle();
            QVector<quint32> apart;
            for (quint32 farEnd : qAsConst(spokes))
            {
                if (qAbs(turn(legAngle, QLineF(pivotPos, m_pos.value(farEnd)).angle())) > 0.1)
                {
                    apart.append(farEnd);
                }
            }
            findOtherLeg(edges.last().fromPos, apart);
            if (info.otherLeg == 0)
            {
                info.snapAngles.clear();
                findOtherLeg(edges.last().fromPos, spokes);
            }
        }

        m_region.clear();
        for (auto it = m_pos.constBegin(); it != m_pos.constEnd(); ++it)
        {
            if (!m_ignored.contains(it.key()) && it.key() != m_request.pivot && it.key() != m_cut
                && (m_part->contains(it.value()) || m_part->onChosenEdge(it.value())))
            {
                m_region.insert(it.key());
            }
        }
        info.region = sorted(m_region);
        info.valid = true;
        return true;
    }

    //-----------------------------------------------------------------------------------------------------------------
    const BlockUse &use()
    {
        if (m_use.isNull())
        {
            m_use.reset(new BlockUse(m_calc));
        }
        return *m_use;
    }

    bool neededOutside(quint32 point) { return use().needsPoint(point, m_el.value(point).attribute(aName)); }

    /** True if @p e is a line somebody can see: not one of type "none", not in a hidden group. */
    bool isSeenLine(const QDomElement &e, const QSet<quint32> &hidden) const
    {
        return e.tagName() == tagLine && EdgeOutline::Block::isDrawn(e) && !hidden.contains(e.attribute(aId).toUInt());
    }

    /** How near two places must be to count as one, before anything is moved for it. */
    qreal exact() const { return ChosenPart::exactInMm() * m_mm; }
    qreal gap() const { return ChosenPart::gapInMm() * m_mm; }

    /** True if @p e is a line from the pivot to the place of the cut (up to 1 mm beside it), as the user chose it. */
    bool isCutLine(const QDomElement &e) const
    {
        if (e.tagName() != tagLine)
        {
            return false;
        }
        const quint32 a = e.attribute(aFirstPoint).toUInt();
        const quint32 b = e.attribute(aSecondPoint).toUInt();
        const auto joins = [this](quint32 atPivot, quint32 atCut)
        {
            return (atPivot == m_request.pivot
                    || QLineF(m_pos.value(atPivot), m_oldPivotPos).length() <= m_tolerance)
                   && QLineF(m_pos.value(atCut), m_oldCutPos).length() <= gap()
                   && QLineF(m_oldPivotPos, m_oldCutPos).length() > 2 * gap();
        };
        return joins(a, b) || joins(b, a);
    }

    void setPosition(quint32 id, const QPointF &pos)
    {
        QDomElement p = m_el.value(id);
        p.setAttribute(aX, number(pos.x()));
        p.setAttribute(aY, number(pos.y()));
        m_pos.insert(id, pos);
    }

    /** The objects that hang on the point @p id. */
    QVector<QDomElement> hangingOn(quint32 id) const
    {
        QVector<QDomElement> list;
        for (const QDomElement &e : objects())
        {
            if (pointsOf(e).contains(id))
            {
                list.append(e);
            }
        }
        return list;
    }

    //-----------------------------------------------------------------------------------------------------------------
    /**
     * A cut point up to 1 mm beside the edge counts as on it: cutPos becomes the place on the edge. The edge is a solid
     * line or a curve; only if there is none, any line that shows.
     */
    void snapCut()
    {
        if (m_request.cutPoint == 0)
        {
            return; // the click was on an object, so the place is on it
        }
        const EdgeOutline::Block block(m_calc);
        const QSet<quint32> hidden = EdgeOutline::hiddenIds(m_block);
        qreal best[2] = {-1, -1};
        QPointF place[2];
        int here[2] = {0, 0}; // how many pieces of edge meet at the cut point; two make an edge that goes through it
        for (const QDomElement &e : objects())
        {
            const quint32 id = e.attribute(aId).toUInt();
            EdgeOutline::Edge edge;
            if (hidden.contains(id) || !EdgeOutline::Block::isDrawn(e) || endIds(e).contains(m_request.pivot)
                || !block.edge(id, edge) || edge.roughDistance(cutPos) > 2 * gap())
            {
                continue;
            }
            const int kind = isCurve(e) || e.attribute(aLineType) == QLatin1String("solidLine") ? 0 : 1;
            qreal away = 0;
            const qreal u = edge.nearest(cutPos, &away);
            if (away <= exact())
            {
                const bool atEnd = edge.lengthAt(u) <= m_tolerance || edge.length.constLast() - edge.lengthAt(u) <= m_tolerance;
                here[kind] += atEnd ? 1 : 2;
            }
            else if (away <= gap() && (best[kind] < 0 || away < best[kind]))
            {
                best[kind] = away;
                place[kind] = edge.at(u);
                for (const QPointF &node : qAsConst(edge.nodePos))
                {
                    if (QLineF(node, place[kind]).length() <= 0.2 * m_mm)
                    {
                        place[kind] = node;
                    }
                }
            }
        }
        if (here[0] >= 2)
        {
            return;
        }
        if (best[0] >= 0)
        {
            cutPos = place[0];
        }
        else if (here[0] + here[1] == 0 && best[1] >= 0)
        {
            cutPos = place[1];
        }
    }

    //-----------------------------------------------------------------------------------------------------------------
    /** Puts the pivot and the cut point where the outline has them, if they were up to 1 mm beside it. */
    void closeGaps()
    {
        if (QLineF(m_pos.value(m_request.pivot), pivotPos).length() > exact())
        {
            setPosition(m_request.pivot, pivotPos);
        }
        if (QLineF(m_pos.value(m_cut), cutPos).length() <= exact())
        {
            return;
        }
        // The point moves if only the cut hangs on it. Else it stays with the rest, and the edge gets its own point.
        const quint32 old = m_cut;
        const QVector<QDomElement> users = hangingOn(old);
        const bool alone = std::all_of(users.cbegin(), users.cend(),
                                       [this](const QDomElement &e) { return isCutLine(e) || isOnOutline(e); });
        if (alone || neededOutside(old))
        {
            setPosition(old, cutPos);
            return;
        }
        QVector<QDomElement> lines;
        for (const QDomElement &e : users)
        {
            if (isCutLine(e))
            {
                lines.append(e);
            }
        }
        m_cut = existingAt(cutPos);
        if (m_cut == 0)
        {
            m_cut = newPoint(cutPos, true, m_el.value(old), false);
        }
        for (QDomElement &e : lines)
        {
            standBefore(m_cut, e);
            retarget(e, old, m_cut);
        }
    }

    /** True if @p e is a chosen edge or lies on the outline of the chosen part. */
    bool isOnOutline(const QDomElement &e) const
    {
        if (m_part.isNull())
        {
            return false;
        }
        const quint32 id = e.attribute(aId).toUInt();
        for (const ChosenEdge &one : m_part->edges())
        {
            if (one.edge.id == id)
            {
                return true;
            }
        }
        EdgeOutline::Edge edge;
        return EdgeOutline::Block(m_calc).edge(id, edge) && m_part->crossing(edge).border;
    }

    /** A point that is not the pivot at @p pos, or 0. */
    quint32 existingAt(const QPointF &pos) const
    {
        quint32 found = 0;
        for (auto it = m_pos.constBegin(); it != m_pos.constEnd(); ++it)
        {
            if (!m_ignored.contains(it.key()) && it.key() != m_request.pivot && it.key() != m_cut
                && QLineF(it.value(), pos).length() <= exact() && (found == 0 || it.key() < found))
            {
                found = it.key();
            }
        }
        return found;
    }

    /**
     * Lets the ends of two neighbours meet at @p pos: @p idA and @p idB are their points there, 0 where an edge has none
     * and gets one. An end beside the place comes to it, with its point if nothing else hangs on that.
     */
    void joinCorner(ChosenEdge &a, quint32 &idA, ChosenEdge &b, quint32 &idB, const QPointF &pos)
    {
        using Kind = EdgeOutline::Edge::Kind;
        const auto beside = [&](quint32 id) { return id != 0 && QLineF(m_pos.value(id), pos).length() > exact(); };
        for (quint32 id : {idA, idB})
        {
            if (!beside(id) || id == m_request.pivot || id == m_cut)
            {
                continue;
            }
            const QVector<QDomElement> users = hangingOn(id);
            if (neededOutside(id) || std::all_of(users.cbegin(), users.cend(),
                                                 [this](const QDomElement &e) { return isOnOutline(e); }))
            {
                setPosition(id, pos);
            }
        }
        const bool detachA = beside(idA);
        const bool detachB = beside(idB);
        const bool splitA = idA == 0 && a.edge.kind != Kind::Arc;
        const bool splitB = idB == 0 && b.edge.kind != Kind::Arc;
        if (!detachA && !detachB && !splitA && !splitB)
        {
            return;
        }
        quint32 point = idA != 0 && !detachA ? idA : (idB != 0 && !detachB ? idB : 0);
        if (point == 0)
        {
            point = pointAt(pos, a.edge.element);
        }
        const auto attach = [this, point](ChosenEdge &one, quint32 old)
        {
            standBefore(point, one.edge.element);
            retarget(one.edge.element, old, point);
            for (Node &node : one.edge.nodes)
            {
                node.id = node.id == old ? point : node.id;
            }
        };
        if (detachA)
        {
            attach(a, idA);
        }
        if (detachB)
        {
            attach(b, idB);
        }
        idA = detachA || splitA ? point : idA;
        idB = detachB || splitB ? point : idB;
    }

    /** The points @p e hangs on, the centre of an arc included. */
    static QVector<quint32> pointsOf(const QDomElement &e)
    {
        return isArc(e) ? QVector<quint32>{e.attribute(aCenter).toUInt()} : endIds(e);
    }

    /** Lets @p e hang on point @p to where it hung on @p from. */
    static void retarget(QDomElement &e, quint32 from, quint32 to)
    {
        const QString old = QString::number(from);
        for (const QString &attribute : {aFirstPoint, aSecondPoint, aPoint1, aPoint4, aCenter})
        {
            if (e.hasAttribute(attribute) && e.attribute(attribute) == old)
            {
                e.setAttribute(attribute, QString::number(to));
            }
        }
        for (QDomElement c = e.firstChildElement(tagPathPoint); !c.isNull(); c = c.nextSiblingElement(tagPathPoint))
        {
            if (c.attribute(aPSpline) == old)
            {
                c.setAttribute(aPSpline, QString::number(to));
            }
        }
    }

    /** The point at @p pos, the pivot and the cut point first; a new one before @p ref if there is none. */
    quint32 pointAt(const QPointF &pos, const QDomElement &ref)
    {
        for (quint32 id : {m_request.pivot, m_cut})
        {
            if (QLineF(m_pos.value(id), pos).length() <= m_tolerance)
            {
                return id;
            }
        }
        for (auto it = m_pos.constBegin(); it != m_pos.constEnd(); ++it)
        {
            if (!m_ignored.contains(it.key()) && QLineF(it.value(), pos).length() <= m_tolerance)
            {
                return it.key();
            }
        }
        return newPoint(pos, false, ref, true);
    }

    /**
     * Cuts @p edge at the parameters @p at (ascending), at the points @p ids. The piece @p keeper keeps the element and
     * its id, the others become new ones; the pieces in @p dropped are not made. @return the pieces in order.
     */
    QVector<QDomElement> cutUp(const EdgeOutline::Edge &edge, const QVector<qreal> &at, const QVector<quint32> &ids,
                               int keeper, const QSet<int> &dropped = {})
    {
        using Kind = EdgeOutline::Edge::Kind;
        QDomElement original = edge.element;
        const int count = static_cast<int>(at.size()) + 1;
        QVector<QDomElement> pieces(count);
        if (count == 1)
        {
            pieces[0] = original;
            return pieces;
        }
        for (quint32 id : ids)
        {
            if (edge.kind != Kind::Arc)
            {
                standBefore(id, original);
            }
        }
        for (int i = 0; i < count; ++i)
        {
            if (i != keeper && !dropped.contains(i))
            {
                pieces[i] = sibling(original);
            }
        }
        pieces[keeper] = original;
        const QString first = original.attribute(aFirstPoint);
        const QString second = original.attribute(aSecondPoint);
        for (int i = 0; i < count; ++i)
        {
            QDomElement &piece = pieces[i];
            if (piece.isNull())
            {
                continue;
            }
            const bool begins = i == 0;
            const bool ends = i == count - 1;
            if (edge.kind == Kind::Line)
            {
                piece.setAttribute(aFirstPoint, begins ? first : QString::number(ids.at(i - 1)));
                piece.setAttribute(aSecondPoint, ends ? second : QString::number(ids.at(i)));
            }
            else if (edge.kind == Kind::Curve)
            {
                const QVector<EdgeOutline::GeoNode> part = EdgeOutline::subCurve(edge, begins ? 0 : at.at(i - 1),
                                                                                 ends ? edge.maxParam : at.at(i));
                QVector<Node> nodes;
                for (const EdgeOutline::GeoNode &node : part)
                {
                    nodes.append(node.node);
                }
                if (!begins)
                {
                    nodes.first().id = ids.at(i - 1);
                }
                if (!ends)
                {
                    nodes.last().id = ids.at(i);
                }
                writeNodes(piece, nodes);
            }
            else
            {
                if (!begins)
                {
                    piece.setAttribute(aAngle1, number(norm360(edge.angle1 + at.at(i - 1))));
                }
                if (!ends)
                {
                    piece.setAttribute(aAngle2, number(norm360(edge.angle1 + at.at(i))));
                }
            }
        }
        return pieces;
    }

    /**
     * Makes the chosen part a piece of paper of its own: trims its edges, splits what crosses its outline, and gives
     * it its own points where it shared some with what stays.
     */
    void separateChosen()
    {
        using Kind = EdgeOutline::Edge::Kind;
        using Side = PartCrossing::Side;
        QVector<ChosenEdge> edges = m_part->edges();
        const int n = static_cast<int>(edges.size());

        // What can go is decided before anything changes.
        QVector<QPair<bool, bool>> loose;
        for (int i = 0; i < n; ++i)
        {
            const ChosenEdge &one = edges.at(i);
            const auto hasRest = [&one](qreal u)
            { return u > 0 && u < one.edge.maxParam; };
            loose.append({hasRest(one.from) && m_part->isLooseRest(i, true),
                          hasRest(one.to) && m_part->isLooseRest(i, false)});
        }

        // The point of every corner: the one an edge has there already, so the other edge ends exactly on it.
        const auto own = [](const EdgeOutline::Edge &edge, qreal u) -> quint32
        {
            const int node = ChosenPart::nodeAt(edge, u);
            return node < 0 ? 0 : ChosenPart::nodeId(edge, node);
        };
        QVector<quint32> fromIds(n, 0);
        QVector<quint32> toIds(n, 0);
        for (int i = 0; i < n; ++i)
        {
            fromIds[i] = own(edges.at(i).edge, edges.at(i).from);
            toIds[i] = own(edges.at(i).edge, edges.at(i).to);
        }
        for (int i = 0; i + 1 < n; ++i)
        {
            joinCorner(edges[i], toIds[i], edges[i + 1], fromIds[i + 1], edges.at(i).toPos);
        }
        fromIds[0] = fromIds.at(0) == 0 ? m_cut : fromIds.at(0);
        toIds[n - 1] = toIds.at(n - 1) == 0 ? m_request.pivot : toIds.at(n - 1);

        QSet<quint32> turning; // the objects that rotate
        QSet<quint32> orphans; // points of the rests that go
        const quint32 end = toIds.at(n - 1);
        if (edges.last().edge.kind == Kind::Line && end != m_request.pivot
            && QLineF(m_pos.value(end), pivotPos).length() > exact())
        {
            // The leg ends beside the pivot: now it ends on it.
            if (neededOutside(end))
            {
                setPosition(end, pivotPos);
            }
            else
            {
                standBefore(m_request.pivot, edges.last().edge.element);
                retarget(edges.last().edge.element, end, m_request.pivot);
                toIds[n - 1] = m_request.pivot;
                orphans.insert(end);
            }
        }
        for (int i = 0; i < n; ++i)
        {
            const ChosenEdge &one = edges.at(i);
            const bool forward = one.from < one.to;
            QVector<qreal> at;
            QVector<quint32> ids;
            QSet<int> dropped;
            int keeper = 0;
            if (one.lo() > 0)
            {
                at.append(one.lo());
                ids.append(forward ? fromIds.at(i) : toIds.at(i));
                keeper = 1;
                if (forward ? loose.at(i).first : loose.at(i).second)
                {
                    dropped.insert(0);
                }
            }
            if (one.hi() < one.edge.maxParam)
            {
                at.append(one.hi());
                ids.append(forward ? toIds.at(i) : fromIds.at(i));
                if (forward ? loose.at(i).second : loose.at(i).first)
                {
                    dropped.insert(static_cast<int>(at.size()));
                }
            }
            if (!dropped.isEmpty())
            {
                for (quint32 id : pointsOf(one.edge.element))
                {
                    orphans.insert(id);
                }
            }
            cutUp(one.edge, at, ids, keeper, dropped);
            turning.insert(one.edge.id);
        }

        // Everything else: what lies inside goes with the part, what crosses its outline is split there.
        const EdgeOutline::Block block(m_calc);
        QVector<QDomElement> along; // what lies on the outline without being chosen
        struct Mixed                // what lies on a chosen edge and runs on outside the part
        {
            EdgeOutline::Edge edge;
            PartCrossing      crossing;
        };
        QVector<Mixed> mixed;
        QSet<quint32> onEdges;      // of along: on the chosen edges, not on the cut
        // Cuts @p edge up; the pieces inside and on the chosen edges go with the part.
        const auto split = [&](const EdgeOutline::Edge &edge, const PartCrossing &crossing, bool edgeTurns)
        {
            QVector<qreal> at;
            QVector<bool> turns;
            for (int k = 0; k < crossing.side.size(); ++k)
            {
                const bool goes = crossing.side.at(k) == Side::Inside || (crossing.side.at(k) == Side::Edge && edgeTurns);
                if (turns.isEmpty() || turns.constLast() != goes)
                {
                    if (k > 0)
                    {
                        at.append(crossing.at.at(k - 1));
                    }
                    turns.append(goes);
                }
            }
            QVector<quint32> ids;
            for (qreal u : qAsConst(at))
            {
                const quint32 node = own(edge, u);
                ids.append(node != 0 || edge.kind == Kind::Arc ? node : pointAt(edge.at(u), edge.element));
            }
            const QVector<QDomElement> pieces = cutUp(edge, at, ids, 0);
            for (int k = 0; k < pieces.size(); ++k)
            {
                if (turns.at(k))
                {
                    turning.insert(pieces.at(k).attribute(aId).toUInt());
                }
            }
        };
        for (const QDomElement &e : objects())
        {
            const quint32 id = e.attribute(aId).toUInt();
            if (turning.contains(id))
            {
                continue;
            }
            EdgeOutline::Edge edge;
            if (!block.edge(id, edge))
            {
                // An elliptical arc or one given by its length can't be split: its centre decides.
                if (isArc(e) && m_part->contains(m_pos.value(e.attribute(aCenter).toUInt())))
                {
                    turning.insert(id);
                }
                continue;
            }
            if (isCutLine(e))
            {
                along.append(e); // see cutLegs()
                continue;
            }
            const PartCrossing crossing = m_part->crossing(edge);
            if (crossing.border)
            {
                along.append(e);
                if (crossing.onEdges)
                {
                    onEdges.insert(id);
                }
            }
            else if (crossing.side.contains(Side::Edge) && crossing.side.contains(Side::Outside))
            {
                along.append(e);
                mixed.append({edge, crossing});
            }
            else
            {
                split(edge, crossing, true);
            }
        }

        QSet<quint32> moving;
        QSet<quint32> staying;
        const auto sortPoints = [&]()
        {
            moving.clear();
            staying.clear();
            for (const QDomElement &e : objects())
            {
                const bool turns = turning.contains(e.attribute(aId).toUInt());
                if (!turns && along.contains(e))
                {
                    continue;
                }
                for (quint32 id : pointsOf(e))
                {
                    (turns ? moving : staying).insert(id);
                }
            }
        };
        sortPoints();
        // A line drawn a second time on a chosen one (a dart leg with a shorter one on it) goes with the part, unless
        // the part that stays hangs on it: the other leg of a closed dart lies there too.
        const auto belongsToRest = [&](quint32 id)
        { return id != m_request.pivot && id != m_cut && staying.contains(id); };
        for (const QDomElement &e : qAsConst(along))
        {
            const QVector<quint32> points = pointsOf(e);
            if (onEdges.contains(e.attribute(aId).toUInt())
                && std::none_of(points.cbegin(), points.cend(), belongsToRest))
            {
                turning.insert(e.attribute(aId).toUInt());
            }
        }
        for (const Mixed &one : qAsConst(mixed))
        {
            const bool arc = one.edge.kind == Kind::Arc;
            const int last = static_cast<int>(one.edge.nodePos.size()) - 1;
            const bool held = !arc
                              && ((one.crossing.side.constFirst() == Side::Edge
                                   && belongsToRest(ChosenPart::nodeId(one.edge, 0)))
                                  || (one.crossing.side.constLast() == Side::Edge
                                      && belongsToRest(ChosenPart::nodeId(one.edge, last))));
            split(one.edge, one.crossing, !held);
        }
        along.clear();
        takeHelpersAlong(edges, turning);
        sortPoints();
        keepLegOfTheRest(edges.last().edge.element, staying, turning);
        for (quint32 id : sorted(orphans))
        {
            if (!moving.contains(id) && !staying.contains(id) && id != m_request.pivot && id != m_cut
                && !neededOutside(id))
            {
                removePoint(id);
            }
        }

        // The part gets its own points where something else hangs on them; those stay with what stays.
        m_region.clear();
        moving.insert(m_cut);
        moving.remove(m_request.pivot);
        for (quint32 id : sorted(moving))
        {
            if (id != m_cut && !staying.contains(id))
            {
                m_region.insert(id);
                continue;
            }
            const quint32 twin = newPoint(m_pos.value(id), id == m_cut, m_el.value(id), false);
            m_twin.insert(id, twin);
            m_region.insert(twin);
            for (QDomElement e : objects())
            {
                if (turning.contains(e.attribute(aId).toUInt()))
                {
                    retarget(e, id, twin);
                }
            }
        }
        // Marks nothing hangs on.
        for (auto it = m_pos.constBegin(); it != m_pos.constEnd(); ++it)
        {
            const quint32 id = it.key();
            if (!moving.contains(id) && !staying.contains(id) && !m_ignored.contains(id) && id != m_request.pivot
                && (m_part->contains(it.value()) || m_part->onChosenEdge(it.value())))
            {
                m_region.insert(id);
            }
        }

        m_turningArcs.clear();
        for (quint32 id : qAsConst(turning))
        {
            if (isArc(m_el.value(id)))
            {
                m_turningArcs.insert(id);
            }
        }
    }

    /**
     * A line outside the part whose ends both hang on it alone (the chord of an armhole) goes with it, as in the
     * automatic way.
     */
    void takeHelpersAlong(const QVector<ChosenEdge> &edges, QSet<quint32> &turning) const
    {
        QHash<quint32, int> uses; // by what does not rotate
        QSet<quint32> moving;
        QVector<QDomElement> staying;
        for (const QDomElement &e : objects())
        {
            const bool turns = turning.contains(e.attribute(aId).toUInt());
            for (quint32 id : pointsOf(e))
            {
                if (turns)
                {
                    moving.insert(id);
                }
                else
                {
                    ++uses[id];
                }
            }
            if (!turns)
            {
                staying.append(e);
            }
        }
        for (const QDomElement &e : qAsConst(staying))
        {
            if (e.tagName() != tagLine)
            {
                continue;
            }
            const QVector<quint32> ends = pointsOf(e);
            const bool hangsOnPart = std::all_of(ends.cbegin(), ends.cend(), [&](quint32 id)
            {
                return id != m_request.pivot && id != m_cut && moving.contains(id) && uses.value(id) == 1
                       && std::any_of(edges.cbegin(), edges.cend(), [&](const ChosenEdge &one)
                                      { return pointsOf(m_el.value(one.edge.id)).contains(id); });
            });
            if (hangsOnPart)
            {
                turning.insert(e.attribute(aId).toUInt());
            }
        }
    }

    /** True if the dart was closed before: its legs lie on each other, or are one line. */
    bool wasClosed() const { return info.isDart && (info.otherLeg == 0 || qAbs(info.closingAngle) <= 0.1); }

    /** True if @p e belongs to the outline of the paper, not to its helper lines. */
    static bool isPaperEdge(const QDomElement &e)
    {
        return isCurve(e) || (e.tagName() == tagLine && e.attribute(aLineType) == QLatin1String("solidLine"));
    }

    /**
     * The part opens along its last edge @p leg, a line to the pivot that is also the edge of what stays (a closed dart
     * has one line for both): the part that stays keeps a line there.
     */
    void keepLegOfTheRest(const QDomElement &leg, const QSet<quint32> &staying, const QSet<quint32> &turning)
    {
        if (leg.tagName() != tagLine || !wasClosed())
        {
            return;
        }
        const quint32 first = leg.attribute(aFirstPoint).toUInt();
        const quint32 end = first == m_request.pivot ? leg.attribute(aSecondPoint).toUInt() : first;
        if (!staying.contains(end))
        {
            return;
        }
        bool edge = false;
        for (const QDomElement &e : hangingOn(end))
        {
            const QVector<quint32> points = pointsOf(e);
            if (turning.contains(e.attribute(aId).toUInt()))
            {
                continue;
            }
            if (e.tagName() == tagLine && points.contains(m_request.pivot))
            {
                return; // there is one
            }
            edge = edge || isPaperEdge(e);
        }
        if (edge)
        {
            sibling(leg);
        }
    }

    /**
     * The automatic way for the same case: the end of the leg is one point for both sides, so the side that rotates
     * gets a point and a leg of its own. Other points on the leg stay if only the side that stays hangs on them.
     */
    void shareSidePoint()
    {
        const quint32 side = m_request.sidePoint;
        if (!wasClosed() || !m_request.selection.isEmpty() || !inRegion(side) || m_dartLine == 0)
        {
            return;
        }
        const qreal legAngle = QLineF(pivotPos, m_pos.value(side)).angle();
        for (quint32 id : sorted(m_region))
        {
            const qreal off = wedge.offRay(m_pos.value(id), legAngle);
            if (off < 0 || off > 0.1 * m_mm)
            {
                continue;
            }
            QVector<QDomElement> going;
            bool stays = false;
            for (const QDomElement &e : hangingOn(id))
            {
                const QVector<quint32> points = pointsOf(e);
                if (isArc(e) ? m_turningArcs.contains(e.attribute(aId).toUInt())
                             : std::any_of(points.cbegin(), points.cend(),
                                           [this, id](quint32 other) { return other != id && inRegion(other); }))
                {
                    going.append(e);
                }
                else if (!isArc(e) && !points.contains(m_request.pivot))
                {
                    stays = stays || isPaperEdge(e);
                }
            }
            if (!stays)
            {
                continue;
            }
            m_region.remove(id);
            if (id == side)
            {
                going.append(sibling(m_el.value(m_dartLine)));
            }
            if (going.isEmpty())
            {
                continue;
            }
            const quint32 twin = newPoint(m_pos.value(id), id == side, m_el.value(id), false);
            for (QDomElement &e : going)
            {
                standBefore(twin, e);
                retarget(e, id, twin);
            }
            m_region.insert(twin);
        }
    }

    /** Lets the groups list @p by instead of @p id, or nothing if @p by is 0. */
    void replaceInGroups(quint32 id, quint32 by)
    {
        const QString old = QString::number(id);
        const QString fresh = QString::number(by);
        const QDomElement groups = m_block.firstChildElement(tagGroups);
        for (QDomElement g = groups.firstChildElement(tagGroup); !g.isNull(); g = g.nextSiblingElement(tagGroup))
        {
            bool present = by == 0;
            for (QDomElement item = g.firstChildElement(tagItem); !item.isNull(); item = item.nextSiblingElement(tagItem))
            {
                present = present || item.attribute(aObject) == fresh;
            }
            QDomElement item = g.firstChildElement(tagItem);
            while (!item.isNull())
            {
                const QDomElement next = item.nextSiblingElement(tagItem);
                if (item.attribute(aObject) == old)
                {
                    if (present)
                    {
                        g.removeChild(item);
                    }
                    else
                    {
                        item.setAttribute(aObject, fresh);
                        item.setAttribute(aTool, fresh);
                        present = true;
                    }
                }
                item = next;
            }
        }
    }

    /** Removes the object @p id from the block. In the groups @p by takes its place, if there is one. */
    void removeObject(quint32 id, quint32 by = 0)
    {
        m_calc.removeChild(m_el.value(id));
        m_el.remove(id);
        m_pos.remove(id);
        m_region.remove(id);
        const int at = static_cast<int>(rotatedObjects.indexOf(id));
        if (at >= 0)
        {
            rotatedObjects.removeAt(at);
            if (by != 0 && !rotatedObjects.contains(by))
            {
                rotatedObjects.insert(at, by);
            }
        }
        replaceInGroups(id, by);
    }

    /** Removes the point @p id, which nothing uses, from the block and from its groups. */
    void removePoint(quint32 id) { removeObject(id); }

    /** True if a formula measures the line @p e. */
    bool isMeasured(const QDomElement &e)
    {
        return use().refers(e.attribute(aId).toUInt())
               || use().measures(m_el.value(e.attribute(aFirstPoint).toUInt()).attribute(aName),
                                 m_el.value(e.attribute(aSecondPoint).toUInt()).attribute(aName));
    }

    //-----------------------------------------------------------------------------------------------------------------
    /**
     * The new dart has one line on each side of the opening. A line the user drew from the pivot to the cut becomes the
     * one that stays; groups() gives it its counterpart. What else is drawn on the cut goes. Without such a line the
     * two get the look of the old dart legs.
     */
    void cutLegs()
    {
        const QSet<quint32> hidden = EdgeOutline::hiddenIds(m_block);
        const qreal length = QLineF(pivotPos, cutPos).length();
        const qreal beside = 0.1 * m_mm;
        // A line from the pivot that runs on over the edge, or from the edge over the pivot, is split there first. One
        // that runs on over both is a construction line of the block: it stays as it is.
        const QVector<QDomElement> before = objects();
        for (const QDomElement &e : before)
        {
            if (!isSeenLine(e, hidden) || isCutLine(e))
            {
                continue;
            }
            const QPointF a = m_pos.value(e.attribute(aFirstPoint).toUInt());
            const QPointF b = m_pos.value(e.attribute(aSecondPoint).toUInt());
            const qreal ab = QLineF(a, b).length();
            const auto off = [&](const QPointF &p)
            { return qAbs((b.x() - a.x()) * (p.y() - a.y()) - (b.y() - a.y()) * (p.x() - a.x())) / ab; };
            const qreal lo = qMin(along(a), along(b));
            const qreal hi = qMax(along(a), along(b));
            const bool fromCutLine = qAbs(lo) <= beside || qAbs(hi - length) <= beside;
            if (!fromCutLine || ab <= beside || ab < length - beside || lo > beside || hi < length - beside || off(pivotPos) > 0.5 * beside
                || off(cutPos) > 0.5 * beside || inRegion(e.attribute(aFirstPoint).toUInt())
                || inRegion(e.attribute(aSecondPoint).toUInt()))
            {
                continue;
            }
            QDomElement first = e;
            QDomElement second;
            const bool towardsCut = along(a) < along(b);
            const quint32 one = towardsCut ? m_request.pivot : m_cut;
            const quint32 two = towardsCut ? m_cut : m_request.pivot;
            if (QLineF(a, m_pos.value(one)).length() > beside)
            {
                standBefore(one, first);
                first = splitLine(first, one);
            }
            if (QLineF(b, m_pos.value(two)).length() > beside)
            {
                standBefore(two, first);
                second = splitLine(first, two);
            }
        }

        QVector<QDomElement> whole;
        QVector<QDomElement> parts;
        qreal covered = 0;
        for (const QDomElement &e : objects())
        {
            if (!isSeenLine(e, hidden))
            {
                continue;
            }
            const QPointF a = m_pos.value(e.attribute(aFirstPoint).toUInt());
            const QPointF b = m_pos.value(e.attribute(aSecondPoint).toUInt());
            const qreal lo = qMin(along(a), along(b));
            const qreal hi = qMax(along(a), along(b));
            if (isCutLine(e) || (qAbs(across(a)) <= beside && qAbs(across(b)) <= beside && qAbs(lo) <= beside
                                 && qAbs(hi - length) <= beside))
            {
                whole.append(e);
            }
            else if (qAbs(across(a)) <= 0.5 * beside && qAbs(across(b)) <= 0.5 * beside && lo >= -beside
                     && hi <= length + beside)
            {
                parts.append(e);
                covered += hi - lo;
            }
        }
        QDomElement look;
        if (!whole.isEmpty())
        {
            // One a formula measures can't go, so it is the one.
            std::stable_partition(whole.begin(), whole.end(), [&before](const QDomElement &e)
                                  { return before.contains(e); });
            const auto measured = std::find_if(whole.cbegin(), whole.cend(),
                                               [this](const QDomElement &e) { return isMeasured(e); });
            QDomElement line = measured != whole.cend() ? *measured : whole.first();
            m_scissors = line.attribute(aId).toUInt();
            for (const QPair<quint32, QPointF> &end :
                 {qMakePair(m_request.pivot, m_oldPivotPos), qMakePair(m_cut, m_oldCutPos)})
            {
                // It may hang on a point of its own there.
                const quint32 a = line.attribute(aFirstPoint).toUInt();
                const quint32 b = line.attribute(aSecondPoint).toUInt();
                if (a == end.first || b == end.first)
                {
                    continue;
                }
                const quint32 other = QLineF(m_pos.value(a), end.second).length() < QLineF(m_pos.value(b), end.second).length()
                                          ? a : b;
                if (measured != whole.cend())
                {
                    setPosition(other, m_pos.value(end.first));
                    continue;
                }
                standBefore(end.first, line);
                retarget(line, other, end.first);
            }
        }
        else if (covered >= 0.9 * length)
        {
            look = *std::max_element(parts.cbegin(), parts.cend(), [this](const QDomElement &a, const QDomElement &b)
                                     { return lengthOf(a) < lengthOf(b); });
        }
        else if (!m_part.isNull() && isSeenLine(m_part->edges().last().edge.element, hidden))
        {
            look = m_part->edges().last().edge.element;
        }
        else if (m_part.isNull() && isSeenLine(m_el.value(m_dartLine), hidden))
        {
            look = m_el.value(m_dartLine);
        }
        if (m_scissors == 0)
        {
            QDomElement line = m_doc.createElement(tagLine);
            m_scissors = m_nextId();
            line.setAttribute(aId, QString::number(m_scissors));
            line.setAttribute(aFirstPoint, QString::number(m_request.pivot));
            line.setAttribute(aSecondPoint, QString::number(m_cut));
            line.setAttribute(aLineType, look.attribute(aLineType, QStringLiteral("solidLine")));
            line.setAttribute(aLineWeight, look.attribute(aLineWeight, QStringLiteral("0.35")));
            line.setAttribute(aLineColor, look.attribute(aLineColor, QStringLiteral("black")));
            m_calc.appendChild(line);
            m_el.insert(m_scissors, line);
        }
        for (const QDomElement &e : whole + parts)
        {
            const quint32 id = e.attribute(aId).toUInt();
            if (id != m_scissors && !isMeasured(e))
            {
                removeObject(id, m_scissors);
            }
        }
    }

    qreal lengthOf(const QDomElement &line) const
    {
        return QLineF(m_pos.value(line.attribute(aFirstPoint).toUInt()),
                      m_pos.value(line.attribute(aSecondPoint).toUInt())).length();
    }

    //-----------------------------------------------------------------------------------------------------------------
    /**
     * If the rotation closed the old dart, its legs lie on each other: one line from the pivot to the edge is enough,
     * and one point where two of them meet, unless something needs the other one.
     */
    void closeDart()
    {
        if (info.otherLeg == 0 || qAbs(info.closingAngle) <= 0.1 || !m_pos.contains(info.otherLeg))
        {
            return;
        }
        const qreal together = 0.1 * m_mm;
        const QLineF leg(pivotPos, m_pos.value(info.otherLeg));
        if (qAbs(qDegreesToRadians(turn(m_request.angle, info.closingAngle))) * leg.length() > together)
        {
            return;
        }
        const QPointF d = (leg.p2() - leg.p1()) / leg.length();
        const auto reach = [&](quint32 id) { return QPointF::dotProduct(m_pos.value(id) - pivotPos, d); };
        const auto onLeg = [&](quint32 id)
        {
            const QPointF v = m_pos.value(id) - pivotPos;
            return qAbs(v.x() * d.y() - v.y() * d.x()) <= 0.1 * m_mm && reach(id) >= -together;
        };
        // What was drawn before the cut, on the ray of the leg.
        const QSet<quint32> hidden = EdgeOutline::hiddenIds(m_block) + QSet<quint32>(m_oldCopies.cbegin(), m_oldCopies.cend());
        QVector<QDomElement> lines;
        for (const QDomElement &e : objects())
        {
            if (isSeenLine(e, hidden) && onLeg(e.attribute(aFirstPoint).toUInt())
                && onLeg(e.attribute(aSecondPoint).toUInt()) && lengthOf(e) > together)
            {
                lines.append(e);
            }
        }
        // The legs: lines from the pivot, one that rotated and one that stayed, that end together.
        const auto farEnd = [&](const QDomElement &e) -> quint32
        {
            const quint32 a = e.attribute(aFirstPoint).toUInt();
            const quint32 b = e.attribute(aSecondPoint).toUInt();
            return a == m_request.pivot ? b : (b == m_request.pivot ? a : 0);
        };
        qreal legLength = 0;
        for (const QDomElement &a : qAsConst(lines))
        {
            for (const QDomElement &b : qAsConst(lines))
            {
                const quint32 turned = farEnd(a);
                const quint32 stayed = farEnd(b);
                if (turned != 0 && stayed != 0 && inRegion(turned) && !inRegion(stayed)
                    && qAbs(reach(turned) - reach(stayed)) <= gap())
                {
                    legLength = qMax(legLength, qMax(reach(turned), reach(stayed)));
                }
            }
        }
        if (legLength <= 0)
        {
            return;
        }
        // The one that stays: a measured one first, then the longest, then the one of the part that did not move.
        QDomElement keep;
        const auto better = [&](const QDomElement &a, const QDomElement &b)
        {
            const bool measuredA = isMeasured(a);
            if (measuredA != isMeasured(b))
            {
                return measuredA;
            }
            const qreal longer = reach(farEnd(a)) - reach(farEnd(b));
            return qAbs(longer) > together ? longer > 0 : !inRegion(farEnd(a)) && inRegion(farEnd(b));
        };
        for (const QDomElement &e : qAsConst(lines))
        {
            const quint32 end = farEnd(e);
            if (end != 0 && reach(end) <= legLength + together && reach(end) >= legLength - gap()
                && (keep.isNull() || better(e, keep)))
            {
                keep = e;
            }
        }
        const quint32 keepId = keep.attribute(aId).toUInt();
        QSet<quint32> ends;
        for (const QDomElement &e : qAsConst(lines))
        {
            const quint32 a = e.attribute(aFirstPoint).toUInt();
            const quint32 b = e.attribute(aSecondPoint).toUInt();
            if (qMax(reach(a), reach(b)) > legLength + together)
            {
                continue; // it runs on beyond the edge
            }
            ends << a << b;
            if (e.attribute(aId).toUInt() != keepId && !isMeasured(e))
            {
                removeObject(e.attribute(aId).toUInt(), keepId);
            }
        }
        ends.remove(m_request.pivot);
        for (quint32 turned : sorted(ends))
        {
            for (quint32 stayed : sorted(ends))
            {
                if (inRegion(turned) && m_pos.contains(stayed) && !inRegion(stayed)
                    && QLineF(m_pos.value(turned), m_pos.value(stayed)).length() <= together
                    && (merge(turned, stayed) || merge(stayed, turned)))
                {
                    break;
                }
            }
        }
    }

    /** Lets everything hang on @p into that hangs on @p id, which lies there too, and removes @p id. */
    bool merge(quint32 id, quint32 into)
    {
        if (neededOutside(id) || id == m_cut || m_twin.value(m_cut) == id)
        {
            return false;
        }
        const QVector<QDomElement> users = hangingOn(id);
        for (const QDomElement &e : users)
        {
            if (pointsOf(e).contains(into) && (e.tagName() != tagLine || isMeasured(e)))
            {
                return false;
            }
        }
        for (QDomElement e : users)
        {
            if (pointsOf(e).contains(into))
            {
                removeObject(e.attribute(aId).toUInt()); // the line across the dart: it has no length any more
                continue;
            }
            standBefore(into, e);
            retarget(e, id, into);
        }
        const bool turned = inRegion(id);
        removeObject(id, into);
        if (!turned)
        {
            m_region.insert(into);
        }
        return true;
    }

    /** Unit vector across the cut. */
    QPointF normal() const
    {
        const QLineF cut(pivotPos, cutPos);
        const QPointF d = (cutPos - pivotPos) / cut.length();
        return QPointF(-d.y(), d.x());
    }

    /** Signed distance of @p p from the line of the cut. */
    qreal across(const QPointF &p) const
    {
        return QPointF::dotProduct(p - pivotPos, normal());
    }

    /** Distance of @p p along the cut, from the pivot. */
    qreal along(const QPointF &p) const
    {
        const QLineF cut(pivotPos, cutPos);
        return QPointF::dotProduct(p - pivotPos, (cutPos - pivotPos) / cut.length());
    }

    bool onCut(const QPointF &p) const
    {
        const qreal u = along(p);
        return qAbs(across(p)) <= m_tolerance && u >= -m_tolerance
               && u <= QLineF(pivotPos, cutPos).length() + m_tolerance;
    }

    //-----------------------------------------------------------------------------------------------------------------
    void region()
    {
        m_region.clear();
        if (!m_request.selection.isEmpty())
        {
            // The user's own choice: the chosen points and the points of the chosen lines and curves.
            for (quint32 id : m_request.selection)
            {
                if (m_ignored.contains(id))
                {
                    continue;
                }
                if (m_pos.contains(id))
                {
                    m_region.insert(id);
                }
                for (quint32 end : endIds(m_el.value(id)))
                {
                    m_region.insert(end);
                }
            }
            for (quint32 id : sorted(m_region))
            {
                if (!m_pos.contains(id) || onCut(m_pos.value(id)))
                {
                    m_region.remove(id);
                }
            }
            m_region.remove(m_request.pivot);
            return;
        }
        // Everything on that side of the pivot ...
        QSet<quint32> inWedge;
        for (auto it = m_pos.constBegin(); it != m_pos.constEnd(); ++it)
        {
            if (!m_ignored.contains(it.key()) && it.key() != m_request.pivot && wedge.contains(it.value()))
            {
                inWedge.insert(it.key());
            }
        }
        inWedge.remove(info.otherLeg); // it stays, even when the dart is closed already and the legs lie together
        inWedge.remove(m_cut);

        // ... that belongs to the same piece of paper. A draft block often holds several pieces side by side
        // (front and back), tied together by helper lines only. The paper is what hangs together with the clicked
        // point through curves and solid lines, and what lies inside of that as seen from the pivot.
        QHash<quint32, QVector<quint32>> outline;
        QHash<quint32, QVector<quint32>> all;
        QVector<QPair<quint32, quint32>> touching;
        const QVector<QDomElement> list = objects();
        for (const QDomElement &e : list)
        {
            const QVector<quint32> ids = endIds(e);
            const bool solid = isCurve(e) || e.attribute(aLineType) == QLatin1String("solidLine");
            for (int i = 0; i + 1 < ids.size(); ++i)
            {
                all[ids.at(i)].append(ids.at(i + 1));
                all[ids.at(i + 1)].append(ids.at(i));
                if (solid)
                {
                    outline[ids.at(i)].append(ids.at(i + 1));
                    outline[ids.at(i + 1)].append(ids.at(i));
                }
            }
        }
        // An edge may end on another one between its nodes, or up to 1 mm beside it (a shoulder on an armhole that runs
        // on a little): they hang together there, too.
        const EdgeOutline::Block block(m_calc);
        const QSet<quint32> hidden = EdgeOutline::hiddenIds(m_block);
        for (const QDomElement &e : list)
        {
            const quint32 edgeId = e.attribute(aId).toUInt();
            EdgeOutline::Edge edge;
            if (hidden.contains(edgeId) || isPlainArc(e) || !isPaperEdge(e) || !EdgeOutline::Block::isDrawn(e)
                || !block.edge(edgeId, edge))
            {
                continue;
            }
            const QVector<quint32> ids = endIds(e);
            for (auto it = outline.constBegin(), end = outline.constEnd(); it != end; ++it)
            {
                const quint32 id = it.key();
                if (!inWedge.contains(id) || ids.contains(id) || edge.roughDistance(m_pos.value(id)) > 2 * gap())
                {
                    continue;
                }
                qreal away = 0;
                const qreal u = edge.nearest(m_pos.value(id), &away);
                if (away > gap())
                {
                    continue;
                }
                const int segment = qBound(0, static_cast<int>(std::floor(u)), static_cast<int>(ids.size()) - 2);
                touching.append({id, ids.at(segment)});
                touching.append({id, ids.at(segment + 1)});
            }
        }
        for (const QPair<quint32, quint32> &link : qAsConst(touching))
        {
            outline[link.first].append(link.second);
            outline[link.second].append(link.first);
        }
        const auto walk = [&inWedge, this](const QHash<quint32, QVector<quint32>> &links)
        {
            QSet<quint32> reached{m_request.sidePoint};
            QVector<quint32> todo{m_request.sidePoint};
            while (!todo.isEmpty())
            {
                const quint32 at = todo.takeLast();
                for (quint32 next : links.value(at))
                {
                    if (inWedge.contains(next) && !reached.contains(next))
                    {
                        reached.insert(next);
                        todo.append(next);
                    }
                }
            }
            return reached;
        };
        bool solidOnly = true;
        m_region = walk(outline);
        if (m_region.size() < 2)
        {
            solidOnly = false; // the clicked point hangs on helper lines only: then they are the outline
            m_region = walk(all);
        }
        m_region.intersect(inWedge + QSet<quint32>{m_request.sidePoint});

        m_envelope.clear();
        for (const QDomElement &e : list)
        {
            if (solidOnly && !isCurve(e) && e.attribute(aLineType) != QLatin1String("solidLine"))
            {
                continue;
            }
            bool touches = false;
            for (quint32 id : endIds(e))
            {
                touches = touches || m_region.contains(id);
            }
            if (touches)
            {
                m_envelope.append(outlineOf(e));
            }
        }
        for (quint32 id : sorted(inWedge))
        {
            if (!m_region.contains(id) && enclosed(m_pos.value(id)))
            {
                m_region.insert(id);
            }
        }
        // What hangs on the paper alone (the end of a helper line that sticks out) goes with it.
        bool grown = true;
        while (grown)
        {
            grown = false;
            for (quint32 id : sorted(inWedge))
            {
                if (m_region.contains(id) || all.value(id).isEmpty())
                {
                    continue;
                }
                bool onlyPaper = true;
                for (quint32 other : all.value(id))
                {
                    onlyPaper = onlyPaper && (m_region.contains(other) || other == m_request.pivot
                                              || (m_pos.contains(other) && onCut(m_pos.value(other))));
                }
                if (onlyPaper)
                {
                    m_region.insert(id);
                    grown = true;
                }
            }
        }
        if (info.isDart || inWedge.contains(m_request.sidePoint))
        {
            m_region.insert(m_request.sidePoint);
        }
        m_region.remove(info.otherLeg);
        m_region.remove(m_cut);
    }

    /** True if @p p is no farther from the pivot than the outline of the rotating paper in that direction. */
    bool enclosed(const QPointF &p) const
    {
        const qreal distance = QLineF(pivotPos, p).length();
        if (distance <= m_tolerance)
        {
            return false;
        }
        const QPointF d = (p - pivotPos) / distance;
        for (const QPolygonF &line : m_envelope)
        {
            for (int i = 1; i < line.size(); ++i)
            {
                // Ray pivot + t * d against the segment a + s * (b - a).
                const QPointF a = line.at(i - 1) - pivotPos;
                const QPointF ab = line.at(i) - line.at(i - 1);
                const qreal det = d.x() * (-ab.y()) - d.y() * (-ab.x());
                if (qAbs(det) < 1e-12)
                {
                    continue;
                }
                const qreal t = (a.x() * (-ab.y()) - a.y() * (-ab.x())) / det;
                const qreal u = (d.x() * a.y() - d.y() * a.x()) / det;
                if (u >= -1e-9 && u <= 1 + 1e-9 && t >= distance - m_mm)
                {
                    return true;
                }
            }
        }
        return false;
    }

    /** True if @p p lies on the paper that rotates (for arcs, which hang on no point of their own). */
    bool onPaper(const QPointF &p) const
    {
        if (!wedge.contains(p))
        {
            return false;
        }
        if (enclosed(p))
        {
            return true;
        }
        for (quint32 id : m_region)
        {
            if (QLineF(m_pos.value(id), p).length() <= m_mm)
            {
                return true;
            }
        }
        return false;
    }

    QPolygonF outlineOf(const QDomElement &e) const { return outline(e); }

    bool inRegion(quint32 id) const { return m_region.contains(id); }

    //-----------------------------------------------------------------------------------------------------------------
    /** A new free point. It is put before @p ref (or after it), so everything that uses it comes later in the file. */
    quint32 newPoint(const QPointF &pos, bool showName, const QDomElement &ref, bool before)
    {
        const quint32 id = m_nextId();
        QDomElement p = m_doc.createElement(tagPoint);
        p.setAttribute(aId, QString::number(id));
        p.setAttribute(aType, typeSingle);
        p.setAttribute(aName, m_newName());
        p.setAttribute(aX, number(pos.x()));
        p.setAttribute(aY, number(pos.y()));
        p.setAttribute(aMx, QStringLiteral("0.132292"));
        p.setAttribute(aMy, QStringLiteral("0.264583"));
        if (!showName)
        {
            p.setAttribute(aShowName, QStringLiteral("false"));
        }
        if (ref.isNull())
        {
            m_calc.appendChild(p);
        }
        else if (before)
        {
            m_calc.insertBefore(p, ref);
        }
        else
        {
            m_calc.insertAfter(p, ref);
        }
        m_el.insert(id, p);
        m_pos.insert(id, pos);
        return id;
    }

    /** A copy of @p e with a new id, placed right after it. Path nodes are not copied. */
    QDomElement sibling(const QDomElement &e)
    {
        QDomElement copy = e.cloneNode(false).toElement();
        const quint32 id = m_nextId();
        copy.setAttribute(aId, QString::number(id));
        m_calc.insertAfter(copy, e);
        m_el.insert(id, copy);
        return copy;
    }

    void seam()
    {
        m_seam.clear();
        for (auto it = m_pos.constBegin(); it != m_pos.constEnd(); ++it)
        {
            if (!m_ignored.contains(it.key()) && onCut(it.value()))
            {
                m_seam.insert(it.key());
            }
        }
        m_seam.insert(m_request.pivot);
        m_seam.insert(m_cut);
        for (quint32 id : sorted(m_seam))
        {
            m_region.remove(id);
        }
    }

    /**
     * The file is read from top to bottom: a point must stand before what hangs on it. A free point depends on
     * nothing, so it can move up in front of @p object.
     */
    void standBefore(quint32 pointId, const QDomElement &object)
    {
        const QDomElement point = m_el.value(pointId);
        for (QDomElement e = object.nextSiblingElement(); !e.isNull(); e = e.nextSiblingElement())
        {
            if (e == point)
            {
                m_calc.insertBefore(point, object);
                return;
            }
        }
    }

    /** The point on the cut at @p pos; a new one before @p ref if there is none. */
    quint32 seamPoint(const QPointF &pos, const QDomElement &ref)
    {
        if (QLineF(pos, pivotPos).length() <= m_tolerance)
        {
            standBefore(m_request.pivot, ref);
            return m_request.pivot;
        }
        if (QLineF(pos, cutPos).length() <= m_tolerance)
        {
            standBefore(m_cut, ref);
            return m_cut;
        }
        for (quint32 id : sorted(m_seam))
        {
            if (QLineF(pos, m_pos.value(id)).length() <= m_tolerance)
            {
                standBefore(id, ref);
                return id;
            }
        }
        const quint32 id = newPoint(pos, false, ref, true);
        m_seam.insert(id);
        m_split.insert(id);
        return id;
    }

    /**
     * Where @p b crosses the cut between its ends. Looks for a change of side; touching does not count.
     * @return false if it does not cross.
     */
    bool crossing(const Bezier &b, qreal &t) const
    {
        const int steps = 96;
        const qreal length = QLineF(pivotPos, cutPos).length();
        qreal previous = across(b.at(0));
        for (int k = 1; k <= steps; ++k)
        {
            const qreal current = across(b.at(static_cast<qreal>(k) / steps));
            if ((previous < 0) != (current < 0))
            {
                qreal lo = (k - 1.0) / steps;
                qreal hi = static_cast<qreal>(k) / steps;
                const bool loNegative = previous < 0;
                for (int i = 0; i < 60; ++i)
                {
                    const qreal mid = (lo + hi) / 2;
                    if ((across(b.at(mid)) < 0) == loNegative)
                    {
                        lo = mid;
                    }
                    else
                    {
                        hi = mid;
                    }
                }
                const qreal root = (lo + hi) / 2;
                const QPointF x = b.at(root);
                const qreal u = along(x);
                if (u >= -m_tolerance && u <= length + m_tolerance && QLineF(x, b.p1).length() > m_tolerance
                    && QLineF(x, b.p4).length() > m_tolerance)
                {
                    t = root;
                    return true;
                }
            }
            previous = current;
        }
        return false;
    }

    /** Splits the curve @p e inside segment @p segment at @p t, at point @p pointId. @return the second part. */
    QDomElement splitCurve(QDomElement &e, int segment, qreal t, quint32 pointId)
    {
        const QVector<Node> nodes = readNodes(e);
        Node before = nodes.at(segment);
        Node after = nodes.at(segment + 1);
        Node middle;
        middle.id = pointId;
        splitSegment(bezier(before, after), t, before, middle, after);

        QVector<Node> first = nodes.mid(0, segment);
        first << before << middle;
        QVector<Node> second;
        second << middle << after;
        second += nodes.mid(segment + 2);

        QDomElement other = sibling(e);
        writeNodes(e, first);
        writeNodes(other, second);
        return other;
    }

    /** Splits the path @p e at its node @p index. @return the second part. */
    QDomElement splitPathAtNode(QDomElement &e, int index)
    {
        const QVector<Node> nodes = readNodes(e);
        QDomElement other = sibling(e);
        writeNodes(e, nodes.mid(0, index + 1));
        writeNodes(other, nodes.mid(index));
        return other;
    }

    QDomElement splitLine(QDomElement &e, quint32 pointId)
    {
        QDomElement other = sibling(e);
        other.setAttribute(aFirstPoint, QString::number(pointId));
        e.setAttribute(aSecondPoint, QString::number(pointId));
        return other;
    }

    QDomElement splitArc(QDomElement &e, qreal angle)
    {
        QDomElement other = sibling(e);
        other.setAttribute(aAngle1, number(norm360(angle)));
        e.setAttribute(aAngle2, number(norm360(angle)));
        return other;
    }

    //-----------------------------------------------------------------------------------------------------------------
    /** Every line and curve that crosses the cut with one side in the region is split there. */
    void splitCrossings()
    {
        // First the object the user clicked, at the new cut point.
        if (m_request.cutPoint == 0 && m_split.contains(m_cut))
        {
            QDomElement e = m_el.value(m_request.cutObject);
            if (e.tagName() == tagLine)
            {
                splitLine(e, m_cut);
            }
            else if (isCurve(e))
            {
                splitCurve(e, m_cutSegment, m_cutParam, m_cut);
            }
            else if (isPlainArc(e))
            {
                splitArc(e, e.attribute(aAngle1).toDouble() + m_cutParam);
            }
        }

        QVector<QDomElement> queue = objects();
        const bool geometric = m_request.selection.isEmpty();
        for (int q = 0; q < queue.size(); ++q)
        {
            QDomElement e = queue.at(q);
            if (e.tagName() == tagLine)
            {
                const quint32 first = e.attribute(aFirstPoint).toUInt();
                const quint32 second = e.attribute(aSecondPoint).toUInt();
                if (inRegion(first) == inRegion(second))
                {
                    continue;
                }
                const QPointF a = m_pos.value(first);
                const QPointF b = m_pos.value(second);
                const qreal da = across(a);
                const qreal db = across(b);
                if (qAbs(da) <= m_tolerance || qAbs(db) <= m_tolerance || (da < 0) == (db < 0))
                {
                    continue;
                }
                const QPointF x = a + (b - a) * (da / (da - db));
                const qreal u = along(x);
                if (u < -m_tolerance || u > QLineF(pivotPos, cutPos).length() + m_tolerance)
                {
                    continue;
                }
                splitLine(e, seamPoint(x, e));
            }
            else if (isCurve(e))
            {
                const QVector<Node> nodes = readNodes(e);
                for (int k = 0; k + 1 < nodes.size(); ++k)
                {
                    if (k > 0 && m_seam.contains(nodes.at(k).id) && nodes.at(k).id != m_request.pivot
                        && inRegion(nodes.at(k - 1).id) != inRegion(nodes.at(k + 1).id))
                    {
                        queue.append(splitPathAtNode(e, k));
                        break;
                    }
                    if (inRegion(nodes.at(k).id) == inRegion(nodes.at(k + 1).id))
                    {
                        continue;
                    }
                    qreal t = 0;
                    const Bezier b = bezier(nodes.at(k), nodes.at(k + 1));
                    if (crossing(b, t))
                    {
                        queue.append(splitCurve(e, k, t, seamPoint(b.at(t), e)));
                        break;
                    }
                }
            }
            else if (geometric && isPlainArc(e))
            {
                qreal angle = 0;
                if (arcCrossing(e, angle))
                {
                    queue.append(splitArc(e, angle));
                }
            }
        }
    }

    QPointF arcMiddle(const QDomElement &e) const
    {
        const QPointF c = m_pos.value(e.attribute(aCenter).toUInt());
        return polar(c, e.attribute(aRadius).toDouble(), e.attribute(aAngle1).toDouble() + arcSweep(e) / 2);
    }

    /** The angle at which the arc @p e crosses the cut from one side of the region to the other. */
    bool arcCrossing(const QDomElement &e, qreal &angle) const
    {
        const QPointF c = m_pos.value(e.attribute(aCenter).toUInt());
        const qreal r = e.attribute(aRadius).toDouble();
        if (r <= m_tolerance)
        {
            return false;
        }
        const qreal a1 = e.attribute(aAngle1).toDouble();
        const qreal sweep = arcSweep(e);
        const qreal margin = qRadiansToDegrees(m_tolerance / r);
        // Circle against the line of the cut.
        const qreal length = QLineF(pivotPos, cutPos).length();
        const QPointF d = (cutPos - pivotPos) / length;
        const qreal foot = QPointF::dotProduct(c - pivotPos, d);
        const qreal off = across(c);
        if (qAbs(off) >= r)
        {
            return false;
        }
        const qreal half = qSqrt(r * r - off * off);
        QVector<qreal> hits;
        for (qreal u : {foot - half, foot + half})
        {
            if (u < -m_tolerance || u > length + m_tolerance)
            {
                continue;
            }
            const qreal rel = norm360(QLineF(c, pivotPos + d * u).angle() - a1);
            if (rel > margin && rel < sweep - margin)
            {
                hits.append(rel);
            }
        }
        std::sort(hits.begin(), hits.end());
        for (qreal rel : qAsConst(hits))
        {
            const QPointF firstMiddle = polar(c, r, a1 + rel / 2);
            const QPointF secondMiddle = polar(c, r, a1 + rel + (sweep - rel) / 2);
            if (onPaper(firstMiddle) != onPaper(secondMiddle))
            {
                angle = a1 + rel;
                return true;
            }
        }
        return false;
    }

    //-----------------------------------------------------------------------------------------------------------------
    /** Which arcs rotate. An arc hangs on its centre only, so its own place decides. */
    void decideArcs()
    {
        m_turningArcs.clear();
        for (const QDomElement &e : objects())
        {
            if (!isArc(e))
            {
                continue;
            }
            const quint32 id = e.attribute(aId).toUInt();
            const quint32 center = e.attribute(aCenter).toUInt();
            bool turns = false;
            if (!m_request.selection.isEmpty())
            {
                turns = m_request.selection.contains(id);
            }
            else if (isPlainArc(e))
            {
                turns = inRegion(center) ? wedge.contains(arcMiddle(e)) : onPaper(arcMiddle(e));
            }
            else
            {
                turns = inRegion(center);
            }
            if (turns)
            {
                m_turningArcs.insert(id);
            }
        }
    }

    /** Points on the cut get a twin that takes everything of the rotating side; arcs get a centre of their side. */
    void twins()
    {
        for (quint32 s : sorted(m_seam))
        {
            if (s == m_request.pivot || QLineF(m_pos.value(s), pivotPos).length() <= m_tolerance)
            {
                continue;
            }
            const QString from = QString::number(s);
            QVector<QDomElement> lines;
            QVector<QPair<QDomElement, int>> curveNodes;
            QVector<QDomElement> arcs;
            for (const QDomElement &e : objects())
            {
                if (e.tagName() == tagLine)
                {
                    const quint32 a = e.attribute(aFirstPoint).toUInt();
                    const quint32 b = e.attribute(aSecondPoint).toUInt();
                    if ((a == s && inRegion(b)) || (b == s && inRegion(a)))
                    {
                        lines.append(e);
                    }
                }
                else if (isCurve(e))
                {
                    const QVector<Node> nodes = readNodes(e);
                    for (int k = 0; k < nodes.size(); ++k)
                    {
                        if (nodes.at(k).id != s)
                        {
                            continue;
                        }
                        const bool previous = k == 0 || inRegion(nodes.at(k - 1).id);
                        const bool next = k == nodes.size() - 1 || inRegion(nodes.at(k + 1).id);
                        if (previous && next && nodes.size() > 1)
                        {
                            curveNodes.append({e, k});
                        }
                    }
                }
                else if (isArc(e) && e.attribute(aCenter) == from
                         && m_turningArcs.contains(e.attribute(aId).toUInt()))
                {
                    arcs.append(e);
                }
            }
            if (lines.isEmpty() && curveNodes.isEmpty() && arcs.isEmpty() && s != m_cut)
            {
                continue;
            }
            const quint32 twin = newPoint(m_pos.value(s), s == m_cut, m_el.value(s), false);
            const QString to = QString::number(twin);
            m_twin.insert(s, twin);
            m_region.insert(twin);
            for (QDomElement &line : lines)
            {
                for (const QString &attribute : {aFirstPoint, aSecondPoint})
                {
                    if (line.attribute(attribute) == from)
                    {
                        line.setAttribute(attribute, to);
                    }
                }
            }
            for (QPair<QDomElement, int> &entry : curveNodes)
            {
                QVector<Node> nodes = readNodes(entry.first);
                nodes[entry.second].id = twin;
                writeNodes(entry.first, nodes);
            }
            for (QDomElement &arc : arcs)
            {
                arc.setAttribute(aCenter, to);
            }
        }

        // Arcs whose centre is on the other side than they are: the centre gets a copy on the arc's side.
        for (QDomElement &e : objects())
        {
            if (!isArc(e))
            {
                continue;
            }
            const quint32 center = e.attribute(aCenter).toUInt();
            const bool turns = m_turningArcs.contains(e.attribute(aId).toUInt());
            if (center == m_request.pivot || !m_pos.contains(center) || turns == inRegion(center))
            {
                continue;
            }
            const quint32 copy = newPoint(m_pos.value(center), false, m_el.value(center), false);
            if (turns)
            {
                m_region.insert(copy);
            }
            e.setAttribute(aCenter, QString::number(copy));
        }
    }

    //-----------------------------------------------------------------------------------------------------------------
    /** True if every point of @p ids rotates or is the pivot, and at least one rotates. */
    bool rigid(const QVector<quint32> &ids) const
    {
        bool any = false;
        for (quint32 id : ids)
        {
            if (inRegion(id))
            {
                any = true;
            }
            else if (id != m_request.pivot)
            {
                return false;
            }
        }
        return any;
    }

    void collectRotated()
    {
        rotatedObjects.clear();
        for (const QDomElement &e : objects())
        {
            const quint32 id = e.attribute(aId).toUInt();
            if (isArc(e) ? m_turningArcs.contains(id) : rigid(endIds(e)))
            {
                rotatedObjects.append(id);
            }
        }
    }

    /** Hidden copies of what is about to rotate, at the place it has now. */
    void keepOldPosition()
    {
        QHash<quint32, quint32> copyOf;
        const auto copyPoint = [this, &copyOf](quint32 id)
        {
            if (!inRegion(id))
            {
                return id; // the pivot
            }
            if (!copyOf.contains(id))
            {
                const quint32 copy = newPoint(m_pos.value(id), false, QDomElement(), false);
                copyOf.insert(id, copy);
                m_oldCopies.append(copy);
            }
            return copyOf.value(id);
        };
        const auto remap = [&copyPoint](QDomElement &holder, const QString &attribute)
        {
            if (holder.hasAttribute(attribute))
            {
                holder.setAttribute(attribute, QString::number(copyPoint(holder.attribute(attribute).toUInt())));
            }
        };

        QVector<QDomElement> copies;
        for (quint32 id : qAsConst(rotatedObjects))
        {
            QDomElement copy = m_el.value(id).cloneNode(true).toElement();
            for (const QString &attribute : {aFirstPoint, aSecondPoint, aPoint1, aPoint4, aCenter})
            {
                remap(copy, attribute);
            }
            for (QDomElement c = copy.firstChildElement(tagPathPoint); !c.isNull();
                 c = c.nextSiblingElement(tagPathPoint))
            {
                remap(c, aPSpline);
            }
            copies.append(copy);
        }
        // The points were appended while mapping; the copies of the lines and curves follow them.
        for (QDomElement &copy : copies)
        {
            const quint32 id = m_nextId();
            copy.setAttribute(aId, QString::number(id));
            m_calc.appendChild(copy);
            m_el.insert(id, copy);
            m_oldCopies.append(id);
        }
    }

    void rotate()
    {
        const qreal angle = m_request.angle;
        for (const QDomElement &object : objects())
        {
            QDomElement e = object;
            const quint32 id = e.attribute(aId).toUInt();
            if (m_oldCopies.contains(id))
            {
                continue;
            }
            if (isCurve(e))
            {
                QVector<Node> nodes = readNodes(e);
                bool changed = false;
                for (int k = 0; k < nodes.size(); ++k)
                {
                    Node &node = nodes[k];
                    // At the pivot a handle follows the side it points to.
                    const bool atPivot = node.id == m_request.pivot;
                    const bool towardsPrevious = inRegion(node.id) || (atPivot && k > 0 && inRegion(nodes.at(k - 1).id));
                    const bool towardsNext = inRegion(node.id)
                                             || (atPivot && k + 1 < nodes.size() && inRegion(nodes.at(k + 1).id));
                    if (towardsPrevious)
                    {
                        node.a1 = norm360(node.a1 + angle);
                        changed = true;
                    }
                    if (towardsNext)
                    {
                        node.a2 = norm360(node.a2 + angle);
                        changed = true;
                    }
                }
                if (changed)
                {
                    writeNodes(e, nodes);
                }
            }
            else if (isArc(e) && m_turningArcs.contains(id))
            {
                if (e.tagName() == tagElArc)
                {
                    e.setAttribute(aRotation, number(norm360(e.attribute(aRotation).toDouble() + angle)));
                }
                else
                {
                    e.setAttribute(aAngle1, number(norm360(e.attribute(aAngle1).toDouble() + angle)));
                    if (e.hasAttribute(aAngle2))
                    {
                        e.setAttribute(aAngle2, number(norm360(e.attribute(aAngle2).toDouble() + angle)));
                    }
                }
            }
        }
        for (quint32 id : sorted(m_region))
        {
            const QPointF moved = rotatedAround(pivotPos, m_pos.value(id), angle);
            QDomElement p = m_el.value(id);
            p.setAttribute(aX, number(moved.x()));
            p.setAttribute(aY, number(moved.y()));
            m_pos.insert(id, moved);
        }
    }

    //-----------------------------------------------------------------------------------------------------------------
    QDomElement groupForWriting(const QString &name, bool visible)
    {
        QDomElement groups = m_block.firstChildElement(tagGroups);
        if (groups.isNull())
        {
            groups = m_doc.createElement(tagGroups);
            QDomElement after = m_block.firstChildElement(QStringLiteral("pieces"));
            if (after.isNull())
            {
                after = m_block.firstChildElement(QStringLiteral("modeling"));
            }
            if (after.isNull())
            {
                after = m_calc;
            }
            m_block.insertAfter(groups, after);
        }
        QDomElement g = group(name);
        if (g.isNull())
        {
            g = m_doc.createElement(tagGroup);
            g.setAttribute(aId, QString::number(m_nextId()));
            g.setAttribute(aName, name);
            g.setAttribute(aVisible, visible ? QStringLiteral("true") : QStringLiteral("false"));
            g.setAttribute(QStringLiteral("locked"), QStringLiteral("false"));
            g.setAttribute(QStringLiteral("groupColor"), QStringLiteral("black"));
            g.setAttribute(aLineType, QStringLiteral("solidLine"));
            g.setAttribute(aLineWeight, QStringLiteral("0.35"));
            groups.appendChild(g);
        }
        return g;
    }

    void addToGroup(const QString &name, const QVector<quint32> &ids, bool visible = true)
    {
        if (ids.isEmpty())
        {
            return;
        }
        QDomElement g = groupForWriting(name, visible);
        QSet<QString> present;
        for (QDomElement item = g.firstChildElement(tagItem); !item.isNull(); item = item.nextSiblingElement(tagItem))
        {
            present.insert(item.attribute(aObject));
        }
        for (quint32 id : ids)
        {
            const QString text = QString::number(id);
            if (present.contains(text))
            {
                continue;
            }
            present.insert(text);
            QDomElement item = m_doc.createElement(tagItem);
            item.setAttribute(aObject, text);
            item.setAttribute(aTool, text);
            g.appendChild(item);
        }
    }

    /** True if an edge of the side that rotates ends at the cut, but none of the side that stays. */
    bool isOpenAlready() const
    {
        const QVector<QDomElement> turned = hangingOn(m_twin.value(m_cut));
        const QVector<QDomElement> stayed = hangingOn(m_cut);
        return std::any_of(turned.cbegin(), turned.cend(), [](const QDomElement &e) { return isPaperEdge(e); })
               && std::all_of(stayed.cbegin(), stayed.cend(), [this](const QDomElement &e)
                              { return e.attribute(aId).toUInt() == m_scissors; });
    }

    void groups()
    {
        if (m_block.isNull())
        {
            return;
        }
        // The other edge of the opening belongs to the side that rotated. With the cut line it makes the new dart.
        QVector<quint32> scissors{m_scissors};
        if (m_twin.contains(m_cut) && isOpenAlready())
        {
            // The paper was cut here before: only the side that rotates has an edge here, and its line goes with it.
            const quint32 twin = m_twin.value(m_cut);
            QDomElement edge = m_el.value(m_scissors);
            retarget(edge, m_cut, twin);
            standBefore(twin, edge);
            rotatedObjects.append(m_scissors);
            if (hangingOn(m_cut).isEmpty() && !neededOutside(m_cut))
            {
                // One point is enough: the old one, which has the name the user knows.
                const QPointF place = m_pos.value(twin);
                for (QDomElement &e : hangingOn(twin))
                {
                    retarget(e, twin, m_cut);
                }
                removeObject(twin);
                m_region.insert(m_cut);
                setPosition(m_cut, place);
                m_twin.insert(m_cut, m_cut);
            }
            if (!group(PivotCut::groupScissors()).firstChildElement(tagItem).isNull())
            {
                scissors.clear(); // the first cut marked its line
            }
        }
        else if (m_twin.contains(m_cut))
        {
            const quint32 twin = m_twin.value(m_cut);
            QDomElement edge = sibling(m_el.value(m_scissors));
            const bool fromCut = edge.attribute(aFirstPoint).toUInt() == m_cut;
            edge.setAttribute(aFirstPoint, QString::number(fromCut ? twin : m_request.pivot));
            edge.setAttribute(aSecondPoint, QString::number(fromCut ? m_request.pivot : twin));
            standBefore(twin, edge);
            rotatedObjects.append(edge.attribute(aId).toUInt());
        }

        addToGroup(PivotCut::groupRotated(), sorted(m_region) + rotatedObjects);
        addToGroup(PivotCut::groupScissors(), scissors);
        addToGroup(PivotCut::groupPivot(), {m_request.pivot});
        addToGroup(PivotCut::groupOldPosition(), m_oldCopies, false);
    }
};

quint32 highestIdBelow(const QDomElement &root)
{
    quint32 highest = 0;
    QVector<QDomElement> stack{root};
    while (!stack.isEmpty())
    {
        const QDomElement element = stack.takeLast();
        highest = qMax(highest, element.attribute(aId).toUInt());
        for (QDomElement child = element.firstChildElement(); !child.isNull(); child = child.nextSiblingElement())
        {
            stack.append(child);
        }
    }
    return highest;
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
QString PivotCut::groupRotated()
{
    return QString::fromUtf8("Mappe: Drehfl\xC3\xA4""che");
}

//---------------------------------------------------------------------------------------------------------------------
QString PivotCut::groupScissors()
{
    return QStringLiteral("Mappe: Schere");
}

//---------------------------------------------------------------------------------------------------------------------
QString PivotCut::groupOldPosition()
{
    return QStringLiteral("Mappe: Alte Lage");
}

//---------------------------------------------------------------------------------------------------------------------
QString PivotCut::groupPivot()
{
    return QStringLiteral("Mappe: Drehpunkt");
}

//---------------------------------------------------------------------------------------------------------------------
QString PivotCut::groupArea()
{
    return QString::fromUtf8("Mappe: Fl\xC3\xA4""che");
}

//---------------------------------------------------------------------------------------------------------------------
quint32 PivotCut::highestId(const QDomElement &element)
{
    return highestIdBelow(element);
}

//---------------------------------------------------------------------------------------------------------------------
PivotCutInfo PivotCut::analyse(const QDomElement &calculation, const PivotCutRequest &request)
{
    Cutter cutter(calculation, request);
    cutter.prepare();
    return cutter.info;
}

//---------------------------------------------------------------------------------------------------------------------
bool PivotCut::apply(QDomElement &draftBlock, const PivotCutRequest &request, const std::function<quint32()> &nextId,
                     const std::function<QString()> &newPointName, QString *error)
{
    const auto report = [error](const QString &message)
    {
        if (error != nullptr)
        {
            *error = message;
        }
        return false;
    };
    const QString tagCalculation = QStringLiteral("calculation");
    if (draftBlock.firstChildElement(tagCalculation).isNull())
    {
        return report(tr("There is no draft block to cut."));
    }
    // Work on a copy, so an error leaves the block as it was.
    QDomElement work = draftBlock.cloneNode(true).toElement();
    QDomElement workCalculation = work.firstChildElement(tagCalculation);
    Cutter cutter(workCalculation, request);
    if (!cutter.cut(nextId, newPointName))
    {
        return report(cutter.info.error);
    }
    for (const QString &tag : {tagCalculation, tagGroups})
    {
        const QDomElement fresh = work.firstChildElement(tag);
        const QDomElement old = draftBlock.firstChildElement(tag);
        if (fresh.isNull())
        {
            continue;
        }
        if (old.isNull())
        {
            QDomElement after = draftBlock.firstChildElement(QStringLiteral("pieces"));
            if (after.isNull())
            {
                after = draftBlock.firstChildElement(QStringLiteral("modeling"));
            }
            if (after.isNull())
            {
                after = draftBlock.firstChildElement(tagCalculation);
            }
            draftBlock.insertAfter(fresh, after);
        }
        else
        {
            draftBlock.replaceChild(fresh, old);
        }
    }
    if (error != nullptr)
    {
        error->clear();
    }
    return true;
}

//---------------------------------------------------------------------------------------------------------------------
qreal PivotCut::angleForOpening(const QDomElement &calculation, const PivotCutRequest &request, qreal openingInUnits)
{
    Cutter cutter(calculation, request);
    if (!cutter.prepare())
    {
        return 0;
    }
    const qreal radius = QLineF(cutter.pivotPos, cutter.cutPos).length();
    const qreal half = qBound(-1.0, openingInUnits / (2 * radius), 1.0);
    return cutter.wedge.dir * 2 * qRadiansToDegrees(qAsin(half));
}

//---------------------------------------------------------------------------------------------------------------------
qreal PivotCut::openingForAngle(const QDomElement &calculation, const PivotCutRequest &request, qreal angle)
{
    Cutter cutter(calculation, request);
    if (!cutter.prepare())
    {
        return 0;
    }
    const qreal radius = QLineF(cutter.pivotPos, cutter.cutPos).length();
    const qreal away = qBound(-180.0, cutter.wedge.dir * angle, 180.0);
    return 2 * radius * qSin(qDegreesToRadians(away / 2));
}

//---------------------------------------------------------------------------------------------------------------------
qreal PivotCut::snapped(qreal angle, const QVector<qreal> &snapAngles, qreal tolerance)
{
    qreal best = angle;
    qreal distance = tolerance;
    for (qreal snap : snapAngles)
    {
        const qreal d = qAbs(turn(angle, snap));
        if (d <= distance)
        {
            distance = d;
            best = snap;
        }
    }
    return best;
}

//---------------------------------------------------------------------------------------------------------------------
PivotCutPreview PivotCut::preview(const QDomElement &draftBlock, const PivotCutRequest &request)
{
    PivotCutPreview result;
    QDomElement work = draftBlock.cloneNode(true).toElement();
    QDomElement calculation = work.firstChildElement(QStringLiteral("calculation"));
    PivotCutRequest plain = request;
    plain.keepOldPosition = false;
    quint32 id = highestIdBelow(draftBlock.ownerDocument().documentElement());
    Cutter cutter(calculation, plain);
    if (!cutter.cut([&id]() { return ++id; }, []() { return QStringLiteral("preview"); }))
    {
        return result;
    }
    result.valid = true;
    result.cut = QLineF(cutter.pivotPos, cutter.cutPos);
    result.opened = QLineF(cutter.pivotPos, cutter.position(cutter.twinOfCutPoint()));
    for (quint32 object : qAsConst(cutter.rotatedObjects))
    {
        const QPolygonF outline = cutter.outline(cutter.element(object));
        if (outline.size() > 1)
        {
            result.rotated.append(outline);
        }
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
QPolygonF PivotCut::outline(const QDomElement &calculation, quint32 object)
{
    Cutter reader(calculation, PivotCutRequest());
    reader.read();
    return reader.outline(reader.element(object));
}

//---------------------------------------------------------------------------------------------------------------------
QVector<QPolygonF> PivotCut::chosenOutlines(const QDomElement &calculation, const PivotCutRequest &request)
{
    Cutter reader(calculation, request);
    reader.read();
    const QPointF cut = request.cutPoint != 0 ? reader.position(request.cutPoint) : request.cutPos;
    ChosenPart part(calculation, reader.ignoredObjects());
    const bool closed = part.solve(request.edges, reader.position(request.pivot), cut, nullptr);
    QVector<QPolygonF> list;
    for (int i = 0; i < request.edges.size(); ++i)
    {
        QPolygonF line = reader.outline(reader.element(request.edges.at(i).object));
        if (!closed)
        {
            // The longest of the lines that lie on each other there.
            qreal longest = 0;
            for (const EdgeOutline::Edge &edge : part.sameLine(request.edges.at(i)))
            {
                if (edge.length.constLast() > longest + 1e-6)
                {
                    longest = edge.length.constLast();
                    line = edge.poly;
                }
            }
        }
        for (const ChosenEdge &used : part.edges())
        {
            if (closed && used.number == i + 1)
            {
                line = used.edge.stretch(used.from, used.to);
            }
        }
        list.append(line);
    }
    return list;
}

//---------------------------------------------------------------------------------------------------------------------
bool PivotCut::isSameLine(const QDomElement &calculation, const TraceEdge &clicked, quint32 other)
{
    Cutter reader(calculation, PivotCutRequest());
    reader.read();
    const QVector<EdgeOutline::Edge> lines = ChosenPart(calculation, reader.ignoredObjects()).sameLine(clicked);
    return std::any_of(lines.cbegin(), lines.cend(), [other](const EdgeOutline::Edge &edge) { return edge.id == other; });
}

//---------------------------------------------------------------------------------------------------------------------
PivotCutPick PivotCut::pick(const QDomElement &calculation, const QPointF &pos, qreal radius, Pick what)
{
    PivotCutPick result;
    Cutter reader(calculation, PivotCutRequest());
    reader.read();
    qreal best = radius;
    QVector<QDomElement> objects;
    const bool linesOnly = what == Pick::Lines;
    const QSet<quint32> hidden = linesOnly ? EdgeOutline::hiddenIds(calculation.parentNode().toElement())
                                           : QSet<quint32>();
    for (QDomElement e = calculation.firstChildElement(); !e.isNull(); e = e.nextSiblingElement())
    {
        const quint32 id = e.attribute(aId).toUInt();
        if (reader.ignored(id) || hidden.contains(id)
            || (linesOnly && (e.tagName() == tagPoint || !EdgeOutline::Block::isDrawn(e))))
        {
            continue;
        }
        if (reader.hasPoint(id))
        {
            const qreal d = QLineF(reader.position(id), pos).length();
            if (d <= best)
            {
                best = d;
                result.point = id;
                result.pos = reader.position(id);
            }
        }
        else if (e.tagName() == tagLine || e.tagName() == tagSpline || isPlainArc(e))
        {
            objects.append(e);
        }
    }
    if (result.point != 0)
    {
        return result;
    }
    best = radius;
    for (const QDomElement &e : qAsConst(objects))
    {
        const QPolygonF outline = reader.outline(e);
        for (int i = 1; i < outline.size(); ++i)
        {
            const QPointF a = outline.at(i - 1);
            const QPointF ab = outline.at(i) - a;
            const qreal length2 = QPointF::dotProduct(ab, ab);
            const qreal t = length2 > 0 ? qBound(0.0, QPointF::dotProduct(pos - a, ab) / length2, 1.0) : 0;
            const QPointF foot = a + ab * t;
            const qreal d = QLineF(foot, pos).length();
            if (d <= best)
            {
                best = d;
                result.object = e.attribute(aId).toUInt();
                result.pos = foot;
            }
        }
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
bool PivotCut::clearFolderMarks(QDomElement &draftBlock)
{
    QDomElement calculation = draftBlock.firstChildElement(QStringLiteral("calculation"));
    QDomElement groups = draftBlock.firstChildElement(tagGroups);
    bool changed = false;
    QVector<QDomElement> doomedGroups;
    QSet<QString> copies;
    const QStringList names{groupRotated(), groupScissors(), groupOldPosition(), groupPivot(), groupArea()};
    for (QDomElement g = groups.firstChildElement(tagGroup); !g.isNull(); g = g.nextSiblingElement(tagGroup))
    {
        if (!names.contains(g.attribute(aName)))
        {
            continue;
        }
        doomedGroups.append(g);
        if (g.attribute(aName) == groupOldPosition())
        {
            for (QDomElement item = g.firstChildElement(tagItem); !item.isNull();
                 item = item.nextSiblingElement(tagItem))
            {
                copies.insert(item.attribute(aObject));
            }
        }
    }
    for (QDomElement &g : doomedGroups)
    {
        groups.removeChild(g);
        changed = true;
    }
    // The copies go, unless something else uses them: a piece, another group, a line the user drew to one.
    const QSet<quint32> referenced = FreeBlock::referencedIds(draftBlock.ownerDocument().documentElement());
    const QStringList pointAttributes{aFirstPoint, aSecondPoint, aPoint1, aPoint4, aCenter, aPSpline};
    QVector<QDomElement> doomed;
    QSet<QString> needed;
    for (QDomElement e = calculation.firstChildElement(); !e.isNull(); e = e.nextSiblingElement())
    {
        if (e.tagName() == tagPoint)
        {
            continue;
        }
        if (copies.contains(e.attribute(aId)) && !referenced.contains(e.attribute(aId).toUInt()))
        {
            doomed.append(e);
            continue;
        }
        QVector<QDomElement> holders{e};
        for (QDomElement c = e.firstChildElement(); !c.isNull(); c = c.nextSiblingElement())
        {
            holders.append(c);
        }
        for (const QDomElement &holder : qAsConst(holders))
        {
            for (const QString &attribute : pointAttributes)
            {
                if (holder.hasAttribute(attribute))
                {
                    needed.insert(holder.attribute(attribute));
                }
            }
        }
    }
    for (QDomElement e = calculation.firstChildElement(tagPoint); !e.isNull(); e = e.nextSiblingElement(tagPoint))
    {
        const QString id = e.attribute(aId);
        if (copies.contains(id) && !needed.contains(id) && !referenced.contains(id.toUInt()))
        {
            doomed.append(e);
        }
    }
    for (QDomElement &e : doomed)
    {
        calculation.removeChild(e);
        changed = true;
    }
    return changed;
}
