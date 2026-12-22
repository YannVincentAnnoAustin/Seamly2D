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

#include <algorithm>

#include "block_use.h"
#include "pivot_cut.h"

using namespace EdgeOutline;

namespace
{
/** The parameter at the length @p length along @p edge. */
qreal paramAt(const Edge &edge, qreal length)
{
    const int k = qBound(1, static_cast<int>(std::upper_bound(edge.length.cbegin(), edge.length.cend(), length)
                                             - edge.length.cbegin()), static_cast<int>(edge.length.size()) - 1);
    const qreal span = edge.length.at(k) - edge.length.at(k - 1);
    const qreal share = span > 0 ? (length - edge.length.at(k - 1)) / span : 0;
    return edge.param.at(k - 1) + (edge.param.at(k) - edge.param.at(k - 1)) * share;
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
    , m_unseen(hiddenIds(calculation.parentNode().toElement()))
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
/** True if @p chosen comes to the place @p p, or as near as @p gap; @p u gets where. */
bool ChosenPart::reaches(const ChosenEdge &chosen, const QPointF &p, qreal gap, qreal *u) const
{
    qreal away = 0;
    const qreal at = chosen.edge.nearest(p, &away);
    if (u != nullptr)
    {
        *u = at;
    }
    return away <= gap;
}

//---------------------------------------------------------------------------------------------------------------------
/** True if @p other lies on @p edge around the length @p hint of it. Crossing or touching there is not enough. */
bool ChosenPart::runsAlong(const Edge &edge, qreal hint, const Edge &other) const
{
    const qreal whole = edge.length.constLast();
    const auto on = [&](qreal length)
    {
        const qreal u = paramAt(edge, length);
        qreal away = 0;
        other.nearest(edge.at(u), &away);
        return away <= m_block.tolerance();
    };
    if (!on(hint))
    {
        return false;
    }
    const qreal step = qMin(5 * m_block.mm(), 0.2 * qMin(whole, other.length.constLast()));
    return (hint - step >= 0 && on(hint - step)) || (hint + step <= whole && on(hint + step));
}

//---------------------------------------------------------------------------------------------------------------------
QVector<Edge> ChosenPart::sameLine(const TraceEdge &clicked) const
{
    QVector<Edge> list;
    Edge edge;
    if (!m_block.edge(clicked.object, edge))
    {
        return list;
    }
    list.append(edge);
    const qreal hint = edge.lengthAt(edge.nearest(clicked.pos));
    const qreal reach = 2 * m_block.tolerance();
    for (QDomElement e = m_calc.firstChildElement(); !e.isNull(); e = e.nextSiblingElement())
    {
        const quint32 id = e.attribute(aId).toUInt();
        Edge other;
        if (id == edge.id || m_ignored.contains(id) || m_unseen.contains(id) || !Block::isEdge(e) || !Block::isDrawn(e)
            || !m_block.edge(id, other)
            || !other.box.adjusted(-reach, -reach, reach, reach).intersects(edge.box.adjusted(-reach, -reach, reach, reach)))
        {
            continue;
        }
        bool whole = true;
        for (int k = 0; k <= 8 && whole; ++k)
        {
            whole = edge.roughDistance(other.at(other.maxParam * k / 8)) <= m_block.tolerance();
        }
        if (whole || runsAlong(edge, hint, other))
        {
            list.append(other);
        }
    }
    return list;
}

//---------------------------------------------------------------------------------------------------------------------
/** True if @p chosen is a line along the cut: from the pivot to its place, or over it where it was clicked. */
bool ChosenPart::isCut(const ChosenEdge &chosen, const QPointF &pivot, const QPointF &cut) const
{
    const qreal gap = gapInMm() * m_block.mm();
    if (chosen.edge.kind != Edge::Kind::Line || distance(pivot, cut) <= 2 * gap)
    {
        return false;
    }
    const QPointF a = chosen.edge.nodePos.at(0);
    const QPointF b = chosen.edge.nodePos.at(1);
    if ((distance(a, pivot) <= m_block.tolerance() && distance(b, cut) <= gap)
        || (distance(b, pivot) <= m_block.tolerance() && distance(a, cut) <= gap))
    {
        return true;
    }
    Edge line;
    line.nodePos = {pivot, cut};
    line.sample();
    return runsAlong(chosen.edge, chosen.hint, line);
}

//---------------------------------------------------------------------------------------------------------------------
/**
 * The place where neighbours @p a and @p b meet. If they only come near each other, a curve or arc is not bent: the end
 * of a line comes to it. Between two of a kind the end of the one comes to the other.
 */
QPointF ChosenPart::meetingPlace(const Edge &a, qreal ua, const Edge &b, qreal ub) const
{
    const QPointF pa = a.at(ua);
    const QPointF pb = b.at(ub);
    if (distance(pa, pb) <= exactInMm() * m_block.mm())
    {
        return nodeAt(b, ub) >= 0 && nodeAt(a, ua) < 0 ? pb : pa;
    }
    const auto stiffness = [](const Edge &edge)
    { return edge.kind == Edge::Kind::Arc ? 2 : (edge.kind == Edge::Kind::Curve ? 1 : 0); };
    if (stiffness(a) != stiffness(b))
    {
        return stiffness(a) > stiffness(b) ? pa : pb;
    }
    // What runs on stays straight; the one that ends here gives way.
    return nodeAt(a, ua) >= 0 && nodeAt(b, ub) < 0 ? pb : pa;
}

//---------------------------------------------------------------------------------------------------------------------
/** Every place where @p a and @p b meet, and where they come as near as the gap that is closed. */
QVector<Meeting> ChosenPart::places(const Edge &a, const Edge &b) const
{
    const quint64 key = (static_cast<quint64>(a.id) << 32) | b.id;
    const auto known = m_meetings.constFind(key);
    if (known != m_meetings.constEnd())
    {
        return known.value();
    }
    QVector<Meeting> all = m_block.meetings(a, b);
    const qreal gap = gapInMm() * m_block.mm();
    if (a.box.adjusted(-gap, -gap, gap, gap).intersects(b.box.adjusted(-gap, -gap, gap, gap)))
    {
        QVector<Meeting> beside;
        const auto take = [&](qreal ua, qreal ub)
        {
            // Two ends: these are the corner, not a place shortly before one of them.
            for (qreal endA : {0.0, a.maxParam})
            {
                for (qreal endB : {0.0, b.maxParam})
                {
                    if (distance(a.at(ua), a.at(endA)) <= gap && distance(b.at(ub), b.at(endB)) <= gap
                        && distance(a.at(endA), b.at(endB)) <= gap && a.kind != Edge::Kind::Arc
                        && b.kind != Edge::Kind::Arc)
                    {
                        ua = endA;
                        ub = endB;
                    }
                }
            }
            if (distance(a.at(ua), b.at(ub)) <= gap)
            {
                beside.append({ua, ub, a.at(ua)});
            }
        };
        for (qreal end : {0.0, a.maxParam})
        {
            take(end, b.nearest(a.at(end)));
        }
        for (qreal end : {0.0, b.maxParam})
        {
            take(a.nearest(b.at(end)), end);
        }
        // Two curves can also pass close by each other between their ends.
        const auto passing = [&](const Edge &one, const Edge &other, bool swapped)
        {
            QVector<qreal> away;
            for (const QPointF &p : one.poly)
            {
                away.append(other.roughDistance(p));
            }
            for (int k = 1; k + 1 < away.size(); ++k)
            {
                if (away.at(k) <= gap && away.at(k) <= away.at(k - 1) && away.at(k) <= away.at(k + 1))
                {
                    const qreal u = one.param.at(k);
                    const qreal v = other.nearest(one.at(u));
                    swapped ? take(v, u) : take(u, v);
                }
            }
        };
        a.kind == Edge::Kind::Line ? passing(b, a, true) : passing(a, b, false);
        const QVector<Meeting> exact = all;
        for (const Meeting &meeting : qAsConst(beside))
        {
            const bool atExact = std::any_of(exact.cbegin(), exact.cend(), [&](const Meeting &other)
                                             { return distance(other.pos, meeting.pos) <= 5 * gap; });
            if (!atExact)
            {
                all.append(meeting);
            }
        }
    }
    m_meetings.insert(key, all);
    return all;
}

//---------------------------------------------------------------------------------------------------------------------
/** The corner between @p a and its neighbour @p b: of all places where they meet, the one nearest to the clicks. */
bool ChosenPart::corner(const ChosenEdge &a, const ChosenEdge &b, Corner &result) const
{
    qreal best = -1;
    const QVector<Meeting> all = places(a.edge, b.edge);
    for (const Meeting &meeting : all)
    {
        const qreal away = qAbs(a.edge.lengthAt(meeting.ua) - a.hint) + qAbs(b.edge.lengthAt(meeting.ub) - b.hint);
        if (best < 0 || away < best)
        {
            best = away;
            result = {meeting.ua, meeting.ub, meeting.pos};
        }
    }
    return best >= 0;
}

//---------------------------------------------------------------------------------------------------------------------
/** On a node of the edge, or right beside it: exactly there, so nothing is split beside it. */
void ChosenPart::onNode(const Edge &edge, qreal &u) const
{
    if (edge.lengthAt(u) <= 2 * m_block.tolerance())
    {
        u = 0;
    }
    else if (edge.length.constLast() - edge.lengthAt(u) <= 2 * m_block.tolerance())
    {
        u = edge.maxParam;
    }
    else if (edge.kind == Edge::Kind::Curve
             && distance(edge.at(u), edge.nodePos.at(qRound(u))) <= m_block.tolerance() / 10)
    {
        u = qRound(u);
    }
}

//---------------------------------------------------------------------------------------------------------------------
/** Tries the chain @p order from the cut to the pivot. Changes nothing if it does not close. */
bool ChosenPart::arrange(const QVector<ChosenEdge> &order, const QPointF &pivot, const QPointF &cut, qreal gap)
{
    QVector<ChosenEdge> chain = order;
    const int n = static_cast<int>(chain.size());
    const qreal exact = exactInMm() * m_block.mm();
    if (!reaches(chain.at(0), cut, gap, &chain[0].from) || !reaches(chain.at(n - 1), pivot, gap, &chain[n - 1].to))
    {
        return false;
    }
    for (int i = 0; i + 1 < n; ++i)
    {
        Corner found;
        if (!corner(chain.at(i), chain.at(i + 1), found))
        {
            return false;
        }
        chain[i].to = found.uOut;
        chain[i + 1].from = found.uIn;
    }
    for (ChosenEdge &chosen : chain)
    {
        onNode(chosen.edge, chosen.from);
        onNode(chosen.edge, chosen.to);
        if (qAbs(chosen.edge.lengthAt(chosen.from) - chosen.edge.lengthAt(chosen.to)) <= 2 * m_block.tolerance())
        {
            return false;
        }
    }
    for (int i = 0; i + 1 < n; ++i)
    {
        chain[i].toPos = meetingPlace(chain.at(i).edge, chain.at(i).to, chain.at(i + 1).edge, chain.at(i + 1).from);
        chain[i + 1].fromPos = chain.at(i).toPos;
    }
    // The cut comes to the edge. The pivot holds other lines too: only a curve or arc makes it move.
    const QPointF first = chain.at(0).edge.at(chain.at(0).from);
    chain[0].fromPos = distance(first, cut) <= exact ? cut : first;
    const Edge &last = chain.at(n - 1).edge;
    const QPointF end = last.at(chain.at(n - 1).to);
    chain[n - 1].toPos = last.kind == Edge::Kind::Line || distance(end, pivot) <= exact ? pivot : end;

    QPolygonF outline;
    for (const ChosenEdge &chosen : qAsConst(chain))
    {
        QPolygonF part = chosen.edge.stretch(chosen.from, chosen.to);
        part.first() = chosen.fromPos;
        part.last() = chosen.toPos;
        outline += part;
    }
    const QPointF hinge = chain.at(n - 1).toPos;
    qreal area = 0;
    for (int k = 0; k < outline.size(); ++k)
    {
        area += cross(outline.at(k) - hinge, outline.at((k + 1) % outline.size()) - hinge);
    }
    if (qAbs(area) / 2 <= m_block.mm() * m_block.mm())
    {
        return false; // nothing between them
    }
    m_edges = chain;
    m_outline = outline;
    m_pivotPos = hinge;
    m_cutPos = chain.at(0).fromPos;
    // The outline goes on from the pivot along the cut; y grows downwards, so a positive area is clockwise.
    m_direction = area > 0 ? -1 : 1;
    m_cutLine = Edge();
    m_cutLine.nodePos = {m_pivotPos, m_cutPos};
    m_cutLine.sample();
    return true;
}

//---------------------------------------------------------------------------------------------------------------------
/** Goes through what the clicks of @p order can stand for, one after the other, until a chain closes. */
bool ChosenPart::search(const QVector<Choice> &order, QVector<ChosenEdge> &chain, const QPointF &pivot,
                        const QPointF &cut, qreal gap, int &budget)
{
    const int at = static_cast<int>(chain.size());
    if (at == order.size())
    {
        --budget;
        return arrange(chain, pivot, cut, gap);
    }
    for (const ChosenEdge &option : order.at(at).options)
    {
        Corner found;
        if (budget <= 0 || (at == 0 && !reaches(option, cut, gap))
            || (at == order.size() - 1 && !reaches(option, pivot, gap))
            || (at > 0 && !corner(chain.constLast(), option, found)))
        {
            continue;
        }
        chain.append(option);
        if (search(order, chain, pivot, cut, gap, budget))
        {
            return true;
        }
        chain.removeLast();
    }
    return false;
}

//---------------------------------------------------------------------------------------------------------------------
/** The outline begins at the cut. The clicks may run the other way round, or begin somewhere on the way. */
bool ChosenPart::close(const QVector<Choice> &choices, const QPointF &pivot, const QPointF &cut)
{
    const int n = static_cast<int>(choices.size());
    for (qreal gap : {m_block.tolerance(), gapInMm() * m_block.mm()})
    {
        for (int start = 0; start < n; ++start)
        {
            QVector<Choice> order = choices.mid(start) + choices.mid(0, start);
            for (int turn = 0; turn < 2; ++turn)
            {
                QVector<ChosenEdge> chain;
                int budget = 200;
                if (search(order, chain, pivot, cut, gap, budget))
                {
                    return true;
                }
                std::reverse(order.begin(), order.end());
            }
        }
    }
    return false;
}

//---------------------------------------------------------------------------------------------------------------------
/** Of lines that lie on each other the one that shares a point with its neighbours comes first, else the clicked one. */
void ChosenPart::preferNeighbours(QVector<Choice> &choices) const
{
    const auto pointsOf = [](const Choice &choice)
    {
        QSet<quint32> ids;
        for (const ChosenEdge &option : choice.options)
        {
            for (int k = 0; option.edge.kind != Edge::Kind::Arc && k < option.edge.nodePos.size(); ++k)
            {
                ids.insert(nodeId(option.edge, k));
            }
        }
        return ids;
    };
    const int n = static_cast<int>(choices.size());
    QVector<QSet<quint32>> points;
    for (const Choice &choice : qAsConst(choices))
    {
        points.append(pointsOf(choice));
    }
    for (int i = 0; i < n && n > 1; ++i)
    {
        QVector<int> neighbours{(i + 1) % n};
        if (n > 2)
        {
            neighbours.append((i + n - 1) % n);
        }
        const auto shared = [&](const ChosenEdge &option)
        {
            const QSet<quint32> own = pointsOf({{option}});
            int count = 0;
            for (int other : qAsConst(neighbours))
            {
                count += own.intersects(points.at(other)) ? 1 : 0;
            }
            return count;
        };
        std::stable_sort(choices[i].options.begin(), choices[i].options.end(),
                         [&shared](const ChosenEdge &a, const ChosenEdge &b) { return shared(a) > shared(b); });
    }
}

//---------------------------------------------------------------------------------------------------------------------
/** Why the edges, in the order they were clicked, do not surround a part with the cut. */
QString ChosenPart::reason(const QVector<Choice> &choices, const QPointF &pivot, const QPointF &cut) const
{
    const int n = static_cast<int>(choices.size());
    // The clicked line is the one the user knows; it is not always the first option.
    const auto clicked = [this](const Choice &choice)
    {
        for (const ChosenEdge &option : choice.options)
        {
            if (option.clicked)
            {
                return describe(option);
            }
        }
        return QString();
    };
    for (int i = 0; i + 1 < n; ++i)
    {
        bool meet = false;
        for (const ChosenEdge &a : choices.at(i).options)
        {
            for (const ChosenEdge &b : choices.at(i + 1).options)
            {
                Corner found;
                meet = meet || corner(a, b, found);
            }
        }
        if (!meet)
        {
            return PivotCut::tr("%1 and %2 do not meet: the part is not closed. Lines that end short are not "
                                "extended.").arg(clicked(choices.at(i)), clicked(choices.at(i + 1)));
        }
    }
    const qreal gap = gapInMm() * m_block.mm();
    const auto comesTo = [this, gap](const Choice &choice, const QPointF &p)
    {
        return std::any_of(choice.options.cbegin(), choice.options.cend(),
                           [&](const ChosenEdge &option) { return reaches(option, p, gap); });
    };
    const Choice &first = choices.first();
    const Choice &last = choices.last();
    const auto noPivot = [&clicked](const Choice &choice)
    {
        return PivotCut::tr("%1 does not reach the pivot: the part is not closed. Choose the lines up to the pivot, "
                            "for a dart its leg too.").arg(clicked(choice));
    };
    const auto noCut = [&clicked](const Choice &choice)
    {
        return PivotCut::tr("%1 does not reach the place of the cut: the part is not closed.").arg(clicked(choice));
    };
    const bool firstAtCut = comesTo(first, cut);
    const bool lastAtCut = comesTo(last, cut);
    const bool firstAtPivot = comesTo(first, pivot);
    const bool lastAtPivot = comesTo(last, pivot);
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
               .arg(clicked(first), clicked(last));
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
    QVector<Choice> choices;
    QSet<quint32> seen;
    int number = 0;
    int afterCut = 0;
    for (const TraceEdge &asked : chosen)
    {
        ++number;
        const QVector<Edge> lines = sameLine(asked);
        if (m_ignored.contains(asked.object) || seen.contains(asked.object) || lines.isEmpty())
        {
            return fail(PivotCut::tr("One of the chosen lines can't be used. Choose the lines again."));
        }
        seen.insert(asked.object);
        Choice choice;
        for (const Edge &line : lines)
        {
            ChosenEdge one;
            one.edge = line;
            one.number = number;
            one.clicked = line.id == asked.object;
            one.hint = line.lengthAt(line.nearest(asked.pos));
            choice.options.append(one);
        }
        if (isCut(choice.options.constFirst(), pivot, cut))
        {
            afterCut = static_cast<int>(choices.size()); // the outline is open there, not between its neighbours
            continue;
        }
        choices.append(choice);
    }
    if (choices.isEmpty())
    {
        return fail(PivotCut::tr("Choose the lines and curves of the part that rotates."));
    }
    choices = choices.mid(afterCut) + choices.mid(0, afterCut);
    // Two clicks on lines that lie on each other are one: an outline does not take the same way twice.
    QVector<Choice> once;
    QSet<quint32> covered;
    for (const Choice &choice : qAsConst(choices))
    {
        const bool twice = std::any_of(choice.options.cbegin(), choice.options.cend(), [&covered](const ChosenEdge &option)
                                       { return option.clicked && covered.contains(option.edge.id); });
        if (!twice)
        {
            once.append(choice);
            for (const ChosenEdge &option : choice.options)
            {
                covered.insert(option.edge.id);
            }
        }
    }
    preferNeighbours(once);
    if (close(once, pivot, cut))
    {
        return true;
    }
    return fail(reason(once, pivot, cut));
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
    using Side = PartCrossing::Side;
    const qreal slack = 2 * m_block.tolerance();
    const qreal whole = edge.length.constLast();
    QVector<qreal> ends{0, edge.maxParam};
    const auto addEnd = [&](qreal u)
    {
        if (edge.kind == Edge::Kind::Curve && distance(edge.at(u), edge.nodePos.at(qRound(u))) <= m_block.tolerance() / 10)
        {
            u = qRound(u);
        }
        const bool taken = std::any_of(ends.cbegin(), ends.cend(), [&](qreal other)
                                       { return qAbs(edge.lengthAt(other) - edge.lengthAt(u)) <= slack; });
        if (!taken)
        {
            ends.append(u);
        }
    };
    // The corners of the outline first: a line drawn on one of its edges leaves it exactly there.
    QVector<qreal> corners{0, edge.maxParam};
    for (const ChosenEdge &chosen : m_edges)
    {
        for (qreal v : {chosen.from, chosen.to})
        {
            qreal away = 0;
            const qreal u = edge.nearest(chosen.edge.at(v), &away);
            if (away <= m_block.tolerance())
            {
                addEnd(u);
                corners.append(u);
            }
        }
    }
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
                addEnd(meeting.ua);
            }
        }
    };
    for (const ChosenEdge &chosen : m_edges)
    {
        collect(chosen.edge, chosen.lo(), chosen.hi());
    }
    collect(m_cutLine, 0, 1);
    std::sort(ends.begin(), ends.end());

    // Between two of these places the edge is on one side of the outline, or runs along it.
    struct Piece
    {
        qreal from;
        Side  side;
        bool  known;
    };
    QVector<Piece> pieces;
    const qreal same = 0.02 * m_block.mm();
    int onEdges = 0;
    int onCut = 0;
    for (int i = 0; i + 1 < ends.size(); ++i)
    {
        int in = 0;
        int out = 0;
        bool drawnTwice = true; // exactly on the chosen stretches, not just near them
        const int samples = 12;
        for (int k = 1; k < samples; ++k)
        {
            const QPointF p = edge.at(ends.at(i) + (ends.at(i + 1) - ends.at(i)) * k / samples);
            const Place where = place(p);
            in += where == Place::Inside ? 1 : 0;
            out += where == Place::Outside ? 1 : 0;
            const bool chosen = onChosenEdge(p);
            onEdges += where == Place::Border && chosen ? 1 : 0;
            onCut += where == Place::Border && !chosen ? 1 : 0;
            drawnTwice = drawnTwice && std::any_of(m_edges.cbegin(), m_edges.cend(), [&](const ChosenEdge &one)
            {
                const qreal u = one.edge.nearest(p);
                return distance(one.edge.at(qBound(one.lo(), u, one.hi())), p) <= same;
            });
        }
        if (in > 0 || out > 0)
        {
            pieces.append({ends.at(i), in > out ? Side::Inside : Side::Outside, true});
        }
        else
        {
            pieces.append({ends.at(i), Side::Edge, drawnTwice});
        }
    }

    PartCrossing result;
    result.border = std::none_of(pieces.cbegin(), pieces.cend(), [](const Piece &piece)
                                 { return piece.side != Side::Edge; });
    result.onEdges = onEdges > onCut;
    if (result.border)
    {
        return result;
    }
    // A stretch on the outline is a piece of its own only between corners. Else it goes with the piece before.
    const auto isCorner = [&](qreal u)
    {
        return std::any_of(corners.cbegin(), corners.cend(), [&](qreal other)
                           { return qAbs(edge.lengthAt(other) - edge.lengthAt(u)) <= slack; });
    };
    for (int i = 0; i < pieces.size();)
    {
        int next = i + 1;
        while (next < pieces.size() && pieces.at(next).side == pieces.at(i).side)
        {
            ++next;
        }
        if (pieces.at(i).side == Side::Edge)
        {
            const qreal from = pieces.at(i).from;
            const qreal to = next < pieces.size() ? pieces.at(next).from : edge.maxParam;
            bool own = isCorner(from) && isCorner(to);
            for (int k = i; k < next; ++k)
            {
                own = own && pieces.at(k).known;
            }
            for (int k = i; k < next; ++k)
            {
                pieces[k].known = own;
            }
        }
        i = next;
    }
    bool known = false;
    for (const Piece &piece : qAsConst(pieces))
    {
        if (!piece.known)
        {
            if (result.side.isEmpty())
            {
                result.side.append(Side::Outside);
            }
            continue;
        }
        if (result.side.isEmpty())
        {
            result.side.append(piece.side);
        }
        else if (!known)
        {
            result.side.last() = piece.side;
        }
        else if (result.side.constLast() != piece.side)
        {
            result.at.append(piece.from);
            result.side.append(piece.side);
        }
        known = true;
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
/** True if a pattern piece, another draft block or a formula uses the object @p edge or one of @p points. */
bool ChosenPart::usedElsewhere(quint32 edge, const QVector<quint32> &points) const
{
    const BlockUse use(m_calc);
    return use.refers(edge) || std::any_of(points.cbegin(), points.cend(), [this, &use](quint32 id)
                                           { return use.needsPoint(id, nameOf(m_block.element(id))); });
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
