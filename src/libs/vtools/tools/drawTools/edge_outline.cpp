/******************************************************************************
 *   @file   edge_outline.cpp
 **  @brief  Measuring along the lines, curves and arcs of a free draft block and finding where they meet.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#include "edge_outline.h"

#include "trace_out.h"

namespace EdgeOutline
{
//---------------------------------------------------------------------------------------------------------------------
bool Block::edge(quint32 id, Edge &edge, QString *error) const
{
    const auto fail = [error](const QString &message)
    {
        if (error != nullptr)
        {
            *error = message;
        }
        return false;
    };
    const QDomElement e = m_el.value(id);
    if (e.isNull() || !isEdge(e))
    {
        return fail(TraceOut::tr("The object %1 is not a line or curve of this draft block.").arg(id));
    }
    edge = Edge();
    edge.id = id;
    edge.element = e;
    if (e.tagName() == tagLine)
    {
        const quint32 first = e.attribute(aFirstPoint).toUInt();
        const quint32 second = e.attribute(aSecondPoint).toUInt();
        if (!m_pos.contains(first) || !m_pos.contains(second))
        {
            return fail(TraceOut::tr("The object %1 is not a line or curve of this draft block.").arg(id));
        }
        edge.kind = Edge::Kind::Line;
        edge.nodePos = {m_pos.value(first), m_pos.value(second)};
        edge.maxParam = 1;
    }
    else if (isCurve(e))
    {
        edge.kind = Edge::Kind::Curve;
        edge.nodes = readNodes(e);
        if (edge.nodes.size() < 2)
        {
            return fail(TraceOut::tr("The object %1 is not a line or curve of this draft block.").arg(id));
        }
        for (const Node &node : qAsConst(edge.nodes))
        {
            if (!m_pos.contains(node.id))
            {
                return fail(TraceOut::tr("The object %1 is not a line or curve of this draft block.").arg(id));
            }
            edge.nodePos.append(m_pos.value(node.id));
        }
        edge.maxParam = edge.nodes.size() - 1;
    }
    else if (isPlainArc(e) && m_pos.contains(e.attribute(aCenter).toUInt()))
    {
        edge.kind = Edge::Kind::Arc;
        edge.centre = m_pos.value(e.attribute(aCenter).toUInt());
        edge.radius = e.attribute(aRadius).toDouble();
        edge.angle1 = e.attribute(aAngle1).toDouble();
        edge.maxParam = arcSweep(e);
    }
    else
    {
        return fail(TraceOut::tr("Elliptical arcs and arcs given by their length can't be traced."));
    }
    edge.sample();
    if (edge.length.constLast() <= m_tolerance)
    {
        return fail(TraceOut::tr("The object %1 has no length.").arg(id));
    }
    return true;
}

//---------------------------------------------------------------------------------------------------------------------
QVector<Meeting> Block::meetings(const Edge &a, const Edge &b) const
{
    struct Guess
    {
        qreal ua;
        qreal ub;
        qreal gap;
    };
    QVector<Guess> guesses;
    const qreal reach = 5 * m_tolerance;
    if (!a.box.adjusted(-reach, -reach, reach, reach).intersects(b.box.adjusted(-reach, -reach, reach, reach)))
    {
        return {};
    }
    for (int i = 1; i < a.poly.size(); ++i)
    {
        const QRectF segmentBox = QRectF(a.poly.at(i - 1), a.poly.at(i)).normalized()
                                      .adjusted(-reach, -reach, reach, reach);
        for (int j = 1; j < b.poly.size(); ++j)
        {
            const QPointF q1 = b.poly.at(j - 1);
            const QPointF q2 = b.poly.at(j);
            if (qMax(q1.x(), q2.x()) < segmentBox.left() || qMin(q1.x(), q2.x()) > segmentBox.right()
                || qMax(q1.y(), q2.y()) < segmentBox.top() || qMin(q1.y(), q2.y()) > segmentBox.bottom())
            {
                continue;
            }
            qreal s = 0;
            qreal t = 0;
            const qreal gap = segmentDistance(a.poly.at(i - 1), a.poly.at(i), q1, q2, s, t);
            if (gap <= reach)
            {
                guesses.append({a.param.at(i - 1) + (a.param.at(i) - a.param.at(i - 1)) * s,
                                b.param.at(j - 1) + (b.param.at(j) - b.param.at(j - 1)) * t, gap});
            }
        }
    }
    std::stable_sort(guesses.begin(), guesses.end(), [](const Guess &x, const Guess &y) { return x.gap < y.gap; });

    // Many pairs of samples see the same crossing: one guess per place.
    const qreal apart = 20 * m_tolerance;
    QVector<Guess> places;
    for (const Guess &guess : qAsConst(guesses))
    {
        const bool known = std::any_of(places.cbegin(), places.cend(), [&](const Guess &place)
        {
            return distance(a.at(place.ua), a.at(guess.ua)) < apart
                   && distance(b.at(place.ub), b.at(guess.ub)) < apart;
        });
        if (!known)
        {
            places.append(guess);
        }
    }

    QVector<Meeting> result;
    for (const Guess &place : qAsConst(places))
    {
        Meeting meeting;
        if (!refine(a, b, place.ua, place.ub, meeting))
        {
            continue;
        }
        const bool known = std::any_of(result.cbegin(), result.cend(), [&](const Meeting &other)
        {
            return distance(other.pos, meeting.pos) < 2 * m_tolerance;
        });
        if (!known)
        {
            result.append(meeting);
        }
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
bool Block::refine(const Edge &a, const Edge &b, qreal ua, qreal ub, Meeting &meeting) const
{
    // Newton on a(ua) = b(ub): exact where the two really cross.
    qreal na = ua;
    qreal nb = ub;
    bool crossing = false;
    for (int i = 0; i < 30; ++i)
    {
        const QPointF f = a.at(na) - b.at(nb);
        if (distance(a.at(na), b.at(nb)) < 1e-10)
        {
            crossing = true;
            break;
        }
        const QPointF da = a.derivative(na);
        const QPointF db = b.derivative(nb);
        const qreal det = cross(db, da);
        if (qAbs(det) < 1e-14)
        {
            break;
        }
        na = qBound(0.0, na + cross(f, db) / det, a.maxParam);
        nb = qBound(0.0, nb + cross(f, da) / det, b.maxParam);
    }
    crossing = crossing || distance(a.at(na), b.at(nb)) < 1e-7;
    if (crossing)
    {
        ua = na;
        ub = nb;
    }
    else
    {
        // They only come near each other: the nearest places.
        for (int i = 0; i < 4; ++i)
        {
            ua = a.nearest(b.at(ub));
            ub = b.nearest(a.at(ua));
        }
        if (distance(a.at(ua), b.at(ub)) > m_tolerance)
        {
            return false;
        }
    }
    // At an end of an edge the corner is that end.
    const auto snap = [this](const Edge &e, qreal &u)
    {
        if (distance(e.at(u), e.at(0)) <= m_tolerance && e.lengthAt(u) <= 2 * m_tolerance)
        {
            u = 0;
            return true;
        }
        if (distance(e.at(u), e.at(e.maxParam)) <= m_tolerance
            && e.length.constLast() - e.lengthAt(u) <= 2 * m_tolerance)
        {
            u = e.maxParam;
            return true;
        }
        return false;
    };
    const bool endOfA = snap(a, ua);
    const bool endOfB = snap(b, ub);
    meeting.ua = ua;
    meeting.ub = ub;
    if (endOfA)
    {
        meeting.pos = a.at(ua);
    }
    else if (endOfB)
    {
        meeting.pos = b.at(ub);
    }
    else
    {
        meeting.pos = (a.at(ua) + b.at(ub)) / 2;
    }
    return true;
}

//---------------------------------------------------------------------------------------------------------------------
bool nearestCorner(const Block &block, const Edge &a, const Edge &b, qreal hintA, qreal hintB, Corner &corner)
{
    const QVector<Meeting> all = block.meetings(a, b);
    qreal best = -1;
    for (const Meeting &meeting : all)
    {
        const qreal away = qAbs(a.lengthAt(meeting.ua) - hintA) + qAbs(b.lengthAt(meeting.ub) - hintB);
        if (best < 0 || away < best)
        {
            best = away;
            corner = {meeting.ua, meeting.ub, meeting.pos};
        }
    }
    return best >= 0;
}

//---------------------------------------------------------------------------------------------------------------------
QVector<GeoNode> subCurve(const Edge &edge, qreal lo, qreal hi)
{
    QVector<GeoNode> list;
    for (int i = 0; i < edge.nodes.size(); ++i)
    {
        list.append({edge.nodePos.at(i), edge.nodes.at(i), static_cast<qreal>(i)});
    }
    const auto splitAt = [&list](qreal u)
    {
        int k = 0;
        while (k + 2 < list.size() && list.at(k + 1).param <= u)
        {
            ++k;
        }
        const qreal span = list.at(k + 1).param - list.at(k).param;
        const qreal t = span > 0 ? (u - list.at(k).param) / span : 0;
        if (t <= 1e-9)
        {
            return k;
        }
        if (t >= 1 - 1e-9)
        {
            return k + 1;
        }
        const QPointF p1 = list.at(k).pos;
        const QPointF p4 = list.at(k + 1).pos;
        const Bezier whole{p1, polar(p1, list.at(k).node.l2, list.at(k).node.a2),
                           polar(p4, list.at(k + 1).node.l1, list.at(k + 1).node.a1), p4};
        GeoNode middle;
        middle.pos = whole.at(t);
        middle.param = u;
        splitSegment(whole, t, list[k].node, middle.node, list[k + 1].node);
        list.insert(k + 1, middle);
        return k + 1;
    };
    const int last = splitAt(hi);
    list.resize(last + 1);
    const int first = splitAt(lo);
    return list.mid(first);
}

//---------------------------------------------------------------------------------------------------------------------
QSet<quint32> hiddenIds(const QDomElement &draftBlock)
{
    QSet<quint32> shown;
    QSet<quint32> hidden;
    const QDomElement groups = draftBlock.firstChildElement(tagGroups);
    for (QDomElement g = groups.firstChildElement(tagGroup); !g.isNull(); g = g.nextSiblingElement(tagGroup))
    {
        const bool visible = g.attribute(aVisible, QStringLiteral("true")) != QLatin1String("false");
        for (QDomElement item = g.firstChildElement(tagItem); !item.isNull(); item = item.nextSiblingElement(tagItem))
        {
            (visible ? shown : hidden).insert(item.attribute(aObject).toUInt());
        }
    }
    return hidden - shown;
}
} // namespace EdgeOutline
