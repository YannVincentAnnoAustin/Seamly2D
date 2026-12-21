/******************************************************************************
 *   @file   chosen_part.cpp
 **  @brief  The part "Cut and Pivot" rotates, given by the lines and curves the user clicked one after the other.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#include "chosen_part.h"

#include <QDomDocument>
#include <QRegularExpression>
#include <QStringList>

#include <algorithm>

#include "pivot_cut.h"

using namespace EdgeOutline;

namespace
{
/** The attributes with which objects and pattern pieces refer to an object. */
const QStringList &referenceAttributes()
{
    static const QStringList list{
        QStringLiteral("idObject"), QStringLiteral("object"), QStringLiteral("basePoint"), QStringLiteral("basepoint"),
        QStringLiteral("firstPoint"), QStringLiteral("secondPoint"), QStringLiteral("thirdPoint"),
        QStringLiteral("point1"), QStringLiteral("point2"), QStringLiteral("point3"), QStringLiteral("point4"),
        QStringLiteral("center"), QStringLiteral("c1Center"), QStringLiteral("c2Center"), QStringLiteral("cCenter"),
        QStringLiteral("pSpline"), QStringLiteral("pShoulder"), QStringLiteral("axisP1"), QStringLiteral("axisP2"),
        QStringLiteral("baseLineP1"), QStringLiteral("baseLineP2"), QStringLiteral("dartP1"), QStringLiteral("dartP2"),
        QStringLiteral("dartP3"), QStringLiteral("p1Line"), QStringLiteral("p2Line"), QStringLiteral("p1Line1"),
        QStringLiteral("p2Line1"), QStringLiteral("p1Line2"), QStringLiteral("p2Line2"), QStringLiteral("curve"),
        QStringLiteral("curve1"), QStringLiteral("curve2"), QStringLiteral("spline"), QStringLiteral("splinePath"),
        QStringLiteral("arc"), QStringLiteral("firstArc"), QStringLiteral("secondArc")};
    return list;
}

QString nameOf(const QDomElement &point)
{
    return point.attribute(aName);
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
ChosenPart::ChosenPart(const QDomElement &calculation, const QSet<quint32> &ignored)
    : m_calc(calculation)
    , m_ignored(ignored)
    , m_block(calculation)
{}

//---------------------------------------------------------------------------------------------------------------------
int ChosenPart::nodeAt(const Edge &edge, qreal u)
{
    if (edge.kind == Edge::Kind::Arc)
    {
        return -1;
    }
    const int node = qRound(u);
    return qAbs(u - node) < 1e-9 ? node : -1;
}

//---------------------------------------------------------------------------------------------------------------------
quint32 ChosenPart::nodeId(const Edge &edge, int node)
{
    if (edge.kind == Edge::Kind::Line)
    {
        return edge.element.attribute(node == 0 ? aFirstPoint : aSecondPoint).toUInt();
    }
    return edge.nodes.at(node).id;
}

//---------------------------------------------------------------------------------------------------------------------
QString ChosenPart::describe(const ChosenEdge &chosen) const
{
    const Edge &edge = chosen.edge;
    QString what;
    if (edge.kind == Edge::Kind::Arc)
    {
        what = PivotCut::tr("arc around %1").arg(nameOf(m_block.element(edge.element.attribute(aCenter).toUInt())));
    }
    else
    {
        const int last = static_cast<int>(edge.nodePos.size()) - 1;
        const QString text = edge.kind == Edge::Kind::Line ? PivotCut::tr("line %1–%2") : PivotCut::tr("curve %1–%2");
        what = text.arg(nameOf(m_block.element(nodeId(edge, 0))), nameOf(m_block.element(nodeId(edge, last))));
    }
    return PivotCut::tr("No. %1 (%2)").arg(QString::number(chosen.number), what);
}

//---------------------------------------------------------------------------------------------------------------------
/** True if @p chosen comes to the place @p p; @p u gets where. */
bool ChosenPart::reaches(const ChosenEdge &chosen, const QPointF &p, qreal *u) const
{
    qreal away = 0;
    const qreal at = chosen.edge.nearest(p, &away);
    if (u != nullptr)
    {
        *u = at;
    }
    return away <= m_block.tolerance();
}

//---------------------------------------------------------------------------------------------------------------------
/** Tries the chain @p order from the cut to the pivot. Changes nothing if it does not close. */
bool ChosenPart::arrange(const QVector<ChosenEdge> &order, const QPointF &pivot, const QPointF &cut)
{
    QVector<ChosenEdge> chain = order;
    const int n = static_cast<int>(chain.size());
    if (!reaches(chain.at(0), cut, &chain[0].from) || !reaches(chain.at(n - 1), pivot, &chain[n - 1].to))
    {
        return false;
    }
    chain[0].fromPos = cut;
    chain[n - 1].toPos = pivot;
    for (int i = 0; i + 1 < n; ++i)
    {
        Corner corner;
        if (!nearestCorner(m_block, chain.at(i).edge, chain.at(i + 1).edge, chain.at(i).hint, chain.at(i + 1).hint,
                           corner))
        {
            return false;
        }
        chain[i].to = corner.uOut;
        chain[i].toPos = corner.pos;
        chain[i + 1].from = corner.uIn;
        chain[i + 1].fromPos = corner.pos;
    }

    QPolygonF outline;
    for (ChosenEdge &chosen : chain)
    {
        const Edge &edge = chosen.edge;
        for (qreal *u : {&chosen.from, &chosen.to})
        {
            // On a node of the edge: exactly there, so nothing is split beside it.
            if (edge.lengthAt(*u) <= 2 * m_block.tolerance())
            {
                *u = 0;
            }
            else if (edge.length.constLast() - edge.lengthAt(*u) <= 2 * m_block.tolerance())
            {
                *u = edge.maxParam;
            }
            else if (edge.kind == Edge::Kind::Curve
                     && distance(edge.at(*u), edge.nodePos.at(qRound(*u))) <= m_block.tolerance() / 10)
            {
                *u = qRound(*u);
            }
        }
        if (qAbs(edge.lengthAt(chosen.from) - edge.lengthAt(chosen.to)) <= 2 * m_block.tolerance())
        {
            return false;
        }
        QPolygonF part = edge.stretch(chosen.from, chosen.to);
        part.first() = chosen.fromPos;
        part.last() = chosen.toPos;
        outline += part;
    }
    qreal area = 0;
    for (int k = 0; k < outline.size(); ++k)
    {
        area += cross(outline.at(k) - pivot, outline.at((k + 1) % outline.size()) - pivot);
    }
    if (qAbs(area) / 2 <= m_block.mm() * m_block.mm())
    {
        return false; // nothing between them
    }
    m_edges = chain;
    m_outline = outline;
    // The outline goes on from the pivot along the cut; y grows downwards, so a positive area is clockwise.
    m_direction = area > 0 ? -1 : 1;
    m_cutLine = Edge();
    m_cutLine.nodePos = {pivot, cut};
    m_cutLine.sample();
    return true;
}

//---------------------------------------------------------------------------------------------------------------------
/** Why the edges, in the order they were clicked, do not surround a part with the cut. */
QString ChosenPart::reason(const QVector<ChosenEdge> &clicked, const QPointF &pivot, const QPointF &cut) const
{
    const int n = static_cast<int>(clicked.size());
    for (int i = 0; i + 1 < n; ++i)
    {
        Corner corner;
        if (!nearestCorner(m_block, clicked.at(i).edge, clicked.at(i + 1).edge, clicked.at(i).hint,
                           clicked.at(i + 1).hint, corner))
        {
            return PivotCut::tr("%1 and %2 do not meet: the part is not closed. Lines that end short are not "
                                "extended.").arg(describe(clicked.at(i)), describe(clicked.at(i + 1)));
        }
    }
    const ChosenEdge &first = clicked.first();
    const ChosenEdge &last = clicked.last();
    const auto noPivot = [this](const ChosenEdge &chosen)
    {
        return PivotCut::tr("%1 does not reach the pivot: the part is not closed. Choose the lines up to the pivot, "
                            "for a dart its leg too.").arg(describe(chosen));
    };
    const auto noCut = [this](const ChosenEdge &chosen)
    {
        return PivotCut::tr("%1 does not reach the place of the cut: the part is not closed.").arg(describe(chosen));
    };
    const bool firstAtCut = reaches(first, cut);
    const bool lastAtCut = reaches(last, cut);
    const bool firstAtPivot = reaches(first, pivot);
    const bool lastAtPivot = reaches(last, pivot);
    if ((firstAtCut && lastAtPivot) || (lastAtCut && firstAtPivot))
    {
        return PivotCut::tr("The chosen lines and the cut do not surround a part.");
    }
    if (firstAtCut || lastAtCut)
    {
        return noPivot(firstAtCut ? last : first);
    }
    if (firstAtPivot || lastAtPivot)
    {
        return noCut(firstAtPivot ? last : first);
    }
    return PivotCut::tr("%1 and %2 reach neither the cut nor the pivot: the part is not closed.")
               .arg(describe(first), describe(last));
}

//---------------------------------------------------------------------------------------------------------------------
bool ChosenPart::solve(const QVector<TraceEdge> &chosen, const QPointF &pivot, const QPointF &cut, QString *error)
{
    const auto fail = [error](const QString &message)
    {
        if (error != nullptr)
        {
            *error = message;
        }
        return false;
    };
    QVector<ChosenEdge> clicked;
    QSet<quint32> seen;
    for (const TraceEdge &asked : chosen)
    {
        ChosenEdge one;
        if (m_ignored.contains(asked.object) || seen.contains(asked.object)
            || !m_block.edge(asked.object, one.edge))
        {
            return fail(PivotCut::tr("One of the chosen lines can't be used. Choose the lines again."));
        }
        seen.insert(asked.object);
        one.number = static_cast<int>(clicked.size()) + 1;
        one.hint = one.edge.lengthAt(one.edge.nearest(asked.pos));
        clicked.append(one);
    }
    if (clicked.isEmpty())
    {
        return fail(PivotCut::tr("Choose the lines and curves of the part that rotates."));
    }
    // The outline begins at the cut. The clicks may run the other way round, or begin somewhere on the way.
    const int n = static_cast<int>(clicked.size());
    for (int start = 0; start < n; ++start)
    {
        QVector<ChosenEdge> order = clicked.mid(start) + clicked.mid(0, start);
        if (arrange(order, pivot, cut))
        {
            return true;
        }
        std::reverse(order.begin(), order.end());
        if (arrange(order, pivot, cut))
        {
            return true;
        }
    }
    return fail(reason(clicked, pivot, cut));
}

//---------------------------------------------------------------------------------------------------------------------
ChosenPart::Place ChosenPart::place(const QPointF &p) const
{
    for (int k = 0; k < m_outline.size(); ++k)
    {
        const QPointF a = m_outline.at(k);
        const QPointF b = m_outline.at((k + 1) % m_outline.size());
        if (distance(p, a + (b - a) * footOn(a, b, p)) <= m_block.tolerance())
        {
            return Place::Border;
        }
    }
    return m_outline.containsPoint(p, Qt::OddEvenFill) ? Place::Inside : Place::Outside;
}

//---------------------------------------------------------------------------------------------------------------------
bool ChosenPart::contains(const QPointF &p) const
{
    return place(p) == Place::Inside;
}

//---------------------------------------------------------------------------------------------------------------------
bool ChosenPart::onChosenEdge(const QPointF &p) const
{
    return std::any_of(m_edges.cbegin(), m_edges.cend(), [this, &p](const ChosenEdge &chosen)
    {
        const qreal u = chosen.edge.nearest(p);
        return distance(chosen.edge.at(qBound(chosen.lo(), u, chosen.hi())), p) <= m_block.tolerance();
    });
}

//---------------------------------------------------------------------------------------------------------------------
PartCrossing ChosenPart::crossing(const Edge &edge) const
{
    const qreal slack = 2 * m_block.tolerance();
    const qreal whole = edge.length.constLast();
    QVector<qreal> hits;
    const auto collect = [&](const Edge &border, qreal lo, qreal hi)
    {
        const QVector<Meeting> all = m_block.meetings(edge, border);
        for (const Meeting &meeting : all)
        {
            const qreal along = border.lengthAt(meeting.ub);
            const qreal here = edge.lengthAt(meeting.ua);
            if (along >= border.lengthAt(lo) - slack && along <= border.lengthAt(hi) + slack && here > slack
                && here < whole - slack)
            {
                hits.append(meeting.ua);
            }
        }
    };
    for (const ChosenEdge &chosen : m_edges)
    {
        collect(chosen.edge, chosen.lo(), chosen.hi());
    }
    collect(m_cutLine, 0, 1);
    for (qreal &u : hits)
    {
        if (edge.kind == Edge::Kind::Curve && distance(edge.at(u), edge.nodePos.at(qRound(u))) <= m_block.tolerance() / 10)
        {
            u = qRound(u);
        }
    }
    std::sort(hits.begin(), hits.end());

    PartCrossing result;
    QVector<qreal> ends{0};
    for (qreal u : qAsConst(hits))
    {
        if (edge.lengthAt(u) - edge.lengthAt(ends.constLast()) > slack)
        {
            ends.append(u);
        }
    }
    ends.append(edge.maxParam);
    // Between two of these places the edge is on one side of the outline, or runs along it. What runs along it goes
    // with the piece before.
    bool known = false;
    for (int i = 0; i + 1 < ends.size(); ++i)
    {
        int in = 0;
        int out = 0;
        const int samples = 12;
        for (int k = 1; k < samples; ++k)
        {
            const Place p = place(edge.at(ends.at(i) + (ends.at(i + 1) - ends.at(i)) * k / samples));
            in += p == Place::Inside ? 1 : 0;
            out += p == Place::Outside ? 1 : 0;
        }
        if (in == 0 && out == 0)
        {
            if (result.inside.isEmpty())
            {
                result.inside.append(false);
            }
            continue;
        }
        const bool inside = in > out;
        if (result.inside.isEmpty())
        {
            result.inside.append(inside);
        }
        else if (!known)
        {
            result.inside.last() = inside;
        }
        else if (result.inside.constLast() != inside)
        {
            result.at.append(ends.at(i));
            result.inside.append(inside);
        }
        known = true;
    }
    result.border = !known;
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
/**
 * True if a pattern piece, another draft block or a formula uses the object @p edge or one of @p points. The groups do
 * not count: they only list what there is.
 */
bool ChosenPart::usedElsewhere(quint32 edge, const QVector<quint32> &points) const
{
    QSet<QString> ids{QString::number(edge)};
    QStringList names;
    for (quint32 id : points)
    {
        ids.insert(QString::number(id));
        names.append(QRegularExpression::escape(nameOf(m_block.element(id))));
    }
    // Formulas name lengths and angles by their points: Line_A_B, AngleLine_A_B, Spl_A_B.
    const QRegularExpression inFormula(QStringLiteral("_(%1)(?!\\w)").arg(names.join(QLatin1Char('|'))),
                                       QRegularExpression::UseUnicodePropertiesOption);
    const QDomElement own = m_calc.parentNode().toElement();
    const QString tagDraftBlock = QStringLiteral("draftBlock");
    QVector<QDomElement> stack;
    for (const QDomElement &root : {own, m_calc.ownerDocument().documentElement()})
    {
        for (QDomElement e = root.firstChildElement(); !e.isNull(); e = e.nextSiblingElement())
        {
            stack.append(e);
        }
    }
    while (!stack.isEmpty())
    {
        const QDomElement e = stack.takeLast();
        // The block itself may be a copy that is worked on, with the original still in the pattern.
        if (e == m_calc || e.tagName() == tagGroups
            || (e.tagName() == tagDraftBlock && e.attribute(aName) == own.attribute(aName)))
        {
            continue;
        }
        for (const QString &attribute : referenceAttributes())
        {
            if (e.hasAttribute(attribute) && ids.contains(e.attribute(attribute)))
            {
                return true;
            }
        }
        const QDomNamedNodeMap attributes = e.attributes();
        for (int i = 0; i < attributes.count() && !names.isEmpty(); ++i)
        {
            const QString value = attributes.item(i).nodeValue();
            if (value.contains(QLatin1Char('_')) && inFormula.match(value).hasMatch())
            {
                return true;
            }
        }
        for (QDomElement child = e.firstChildElement(); !child.isNull(); child = child.nextSiblingElement())
        {
            stack.append(child);
        }
    }
    return false;
}

//---------------------------------------------------------------------------------------------------------------------
bool ChosenPart::isLooseRest(int index, bool atFrom) const
{
    if ((index == 0 && atFrom) || (index == m_edges.size() - 1 && !atFrom))
    {
        return false;
    }
    const ChosenEdge &chosen = m_edges.at(index);
    const Edge &edge = chosen.edge;
    const qreal corner = atFrom ? chosen.from : chosen.to;
    const bool before = corner < (atFrom ? chosen.to : chosen.from); // the rest lies at the beginning of the edge
    const qreal end = before ? 0 : edge.maxParam;
    const qreal cornerLength = edge.lengthAt(corner);
    const qreal slack = 2 * m_block.tolerance();
    const auto onRest = [&](qreal u)
    { return before ? edge.lengthAt(u) < cornerLength - slack : edge.lengthAt(u) > cornerLength + slack; };

    QVector<quint32> nodes;
    for (int k = 0; edge.kind != Edge::Kind::Arc && k < edge.nodePos.size(); ++k)
    {
        if (before ? k < corner - 1e-9 : k > corner + 1e-9)
        {
            nodes.append(nodeId(edge, k));
        }
    }

    for (QDomElement e = m_calc.firstChildElement(); !e.isNull(); e = e.nextSiblingElement())
    {
        const quint32 id = e.attribute(aId).toUInt();
        if (!Block::isEdge(e) || id == edge.id || m_ignored.contains(id))
        {
            continue;
        }
        if (isArc(e) && nodes.contains(e.attribute(aCenter).toUInt()))
        {
            return false;
        }
        Edge other;
        if (!m_block.edge(id, other))
        {
            // An elliptical arc, or one given by its length: where it runs is not worked out here.
            const QPointF centre = m_block.positions().value(e.attribute(aCenter).toUInt());
            const qreal reach = qMax(e.attribute(aRadius).toDouble(),
                                     qMax(e.attribute(QStringLiteral("radius1")).toDouble(),
                                          e.attribute(QStringLiteral("radius2")).toDouble()));
            if (isArc(e) && (distance(centre, edge.at(end)) <= reach + slack
                             || distance(centre, edge.at((corner + end) / 2)) <= reach + slack))
            {
                return false;
            }
            continue;
        }
        const QVector<Meeting> all = m_block.meetings(edge, other);
        if (std::any_of(all.cbegin(), all.cend(), [&onRest](const Meeting &meeting) { return onRest(meeting.ua); }))
        {
            return false;
        }
        // Lines that lie on each other do not cross anywhere: look at places on the rest and at the other's ends.
        for (int k = 1; k <= 4; ++k)
        {
            const qreal u = corner + (end - corner) * k / 4;
            if (onRest(u) && other.roughDistance(edge.at(u)) <= m_block.tolerance())
            {
                return false;
            }
        }
        for (qreal u : {0.0, other.maxParam})
        {
            qreal away = 0;
            const qreal here = edge.nearest(other.at(u), &away);
            if (away <= m_block.tolerance() && onRest(here))
            {
                return false;
            }
        }
    }
    return !usedElsewhere(edge.id, nodes);
}
