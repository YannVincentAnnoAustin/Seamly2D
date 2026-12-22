/******************************************************************************
 *   @file   trace_out.cpp
 **  @brief  Traces a part out of a free draft block: an independent copy of its outline beside the block.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#include "trace_out.h"

#include <QDomDocument>
#include <QHash>
#include <QLineF>
#include <QtMath>

#include <algorithm>

#include "edge_outline.h"
#include "free_block.h"
#include "free_geometry.h"

namespace
{
using namespace FreeGeo;
using namespace EdgeOutline;

const QString tagCalculation = QStringLiteral("calculation");
const QString aDuplicate     = QStringLiteral("duplicate");
const QString typeSimpleInteractive = QStringLiteral("simpleInteractive");
const QString typePathInteractive   = QStringLiteral("pathInteractive");

/** The outline as the chain of edges with the corners between them. */
struct Chain
{
    QVector<Edge>   edges;
    QVector<Corner> corners;   // corners[i] lies between edges[i] and edges[i + 1]
    int             badEdge{-1}; // on failure: the edge that has no stretch on the outline, if that is the reason

    int size() const { return static_cast<int>(edges.size()); }
    qreal from(int i) const { return corners.at((i + size() - 1) % size()).uIn; }
    qreal to(int i) const { return corners.at(i).uOut; }

    QPolygonF polygon() const
    {
        QPolygonF points;
        for (int i = 0; i < size(); ++i)
        {
            QPolygonF part = edges.at(i).stretch(from(i), to(i));
            part.first() = corners.at((i + size() - 1) % size()).pos;
            part.removeLast();
            points += part;
        }
        return points;
    }
};

QString edgeName(const Edge &edge)
{
    switch (edge.kind)
    {
        case Edge::Kind::Line:
            return TraceOut::tr("line");
        case Edge::Kind::Curve:
            return TraceOut::tr("curve");
        case Edge::Kind::Arc:
        default:
            return TraceOut::tr("arc");
    }
}

/** Finds the corners of the outline the edges @p request make. */
bool solve(const Block &block, const QVector<TraceEdge> &request, Chain &chain, QString *error)
{
    const auto fail = [error](const QString &message)
    {
        if (error != nullptr)
        {
            *error = message;
        }
        return false;
    };
    chain = Chain();
    const int n = static_cast<int>(request.size());
    if (n < 2)
    {
        return fail(TraceOut::tr("Click at least two edges that surround the part."));
    }
    QVector<qreal> hint;
    for (const TraceEdge &asked : request)
    {
        Edge edge;
        QString problem;
        if (!block.edge(asked.object, edge, &problem))
        {
            return fail(problem);
        }
        hint.append(edge.lengthAt(edge.nearest(asked.pos)));
        chain.edges.append(edge);
    }
    for (int i = 0; i < n; ++i)
    {
        if (chain.edges.at(i).id == chain.edges.at((i + 1) % n).id)
        {
            return fail(TraceOut::tr("The same edge was clicked twice in a row."));
        }
    }
    const auto doNotMeet = [&chain, n](int i)
    {
        const Edge &a = chain.edges.at(i);
        const Edge &b = chain.edges.at((i + 1) % n);
        return TraceOut::tr("Edge %1 (a %2) and edge %3 (a %4) do not meet: the outline is not closed.")
                   .arg(i + 1).arg(edgeName(a)).arg((i + 1) % n + 1).arg(edgeName(b));
    };

    chain.corners.resize(n);
    if (n == 2)
    {
        // Two edges make a part only if they meet twice: the two places on either side of the click.
        const Edge &a = chain.edges.at(0);
        const Edge &b = chain.edges.at(1);
        QVector<Meeting> all = block.meetings(a, b);
        if (all.size() < 2)
        {
            return fail(all.isEmpty() ? doNotMeet(0)
                                      : TraceOut::tr("The two edges meet only once: they do not surround a part."));
        }
        std::sort(all.begin(), all.end(), [&a](const Meeting &x, const Meeting &y)
                  { return a.lengthAt(x.ua) < a.lengthAt(y.ua); });
        int second = 1;
        while (second < all.size() - 1 && a.lengthAt(all.at(second).ua) < hint.at(0))
        {
            ++second;
        }
        const Meeting &m1 = all.at(second - 1);
        const Meeting &m2 = all.at(second);
        chain.corners[0] = {m2.ua, m2.ub, m2.pos};   // a ends, b starts
        chain.corners[1] = {m1.ub, m1.ua, m1.pos};   // b ends, a starts
    }
    else
    {
        for (int i = 0; i < n; ++i)
        {
            const Edge &a = chain.edges.at(i);
            const Edge &b = chain.edges.at((i + 1) % n);
            if (!nearestCorner(block, a, b, hint.at(i), hint.at((i + 1) % n), chain.corners[i]))
            {
                return fail(doNotMeet(i));
            }
        }
    }
    for (int i = 0; i < n; ++i)
    {
        const Edge &edge = chain.edges.at(i);
        if (qAbs(edge.lengthAt(chain.from(i)) - edge.lengthAt(chain.to(i))) <= 2 * block.tolerance())
        {
            chain.badEdge = i;
            return fail(TraceOut::tr("Edge %1 (a %2) has no stretch between its neighbours: the edges do not "
                                     "surround a part.").arg(i + 1).arg(edgeName(edge)));
        }
    }
    return true;
}

QDomElement groupsOf(QDomElement &draftBlock)
{
    QDomElement groups = draftBlock.firstChildElement(tagGroups);
    if (groups.isNull())
    {
        // The schema wants the groups before the images.
        groups = draftBlock.ownerDocument().createElement(tagGroups);
        const QDomElement images = draftBlock.firstChildElement(QStringLiteral("images"));
        if (images.isNull())
        {
            draftBlock.appendChild(groups);
        }
        else
        {
            draftBlock.insertBefore(groups, images);
        }
    }
    return groups;
}

/** The box around everything the calculation draws. */
QRectF boxOf(const Block &block, const QDomElement &calculation)
{
    QPolygonF all;
    for (const QPointF &p : block.positions())
    {
        all << p;
    }
    for (QDomElement e = calculation.firstChildElement(); !e.isNull(); e = e.nextSiblingElement())
    {
        Edge edge;
        if (Block::isEdge(e) && e.tagName() != tagLine && block.edge(e.attribute(aId).toUInt(), edge))
        {
            all += edge.poly;
        }
    }
    return all.boundingRect();
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
qreal TraceOut::gap(const QDomElement &element)
{
    return 50.0 * unitsPerMm(element);
}

//---------------------------------------------------------------------------------------------------------------------
bool TraceOut::outline(const QDomElement &calculation, const QVector<TraceEdge> &edges, QPolygonF *polygon,
                       QString *error)
{
    if (calculation.isNull() || !FreeBlock::isFree(calculation))
    {
        if (error != nullptr)
        {
            *error = tr("This draft block is not independent yet. Bake the measurements with "
                        "'Make everything independent' first.");
        }
        return false;
    }
    const Block block(calculation);
    Chain chain;
    if (!solve(block, edges, chain, error))
    {
        return false;
    }
    if (polygon != nullptr)
    {
        *polygon = chain.polygon();
    }
    return true;
}

//---------------------------------------------------------------------------------------------------------------------
QString TraceOut::freeGroupName(const QDomElement &patternRoot, const QDomElement &alsoIn)
{
    QSet<QString> names;
    for (const QDomElement &root : {patternRoot, alsoIn})
    {
        const QDomNodeList groups = root.elementsByTagName(tagGroup);
        for (int i = 0; i < groups.size(); ++i)
        {
            names.insert(groups.at(i).toElement().attribute(aName));
        }
    }
    int number = 0;
    QString name;
    do
    {
        name = tr("Trace %1").arg(++number);
    } while (names.contains(name));
    return name;
}

//---------------------------------------------------------------------------------------------------------------------
bool TraceOut::apply(QDomElement &draftBlock, const TraceRequest &request, const std::function<quint32()> &nextId,
                     const std::function<QString()> &newPointName, TraceResult *result, QString *error)
{
    QDomElement calculation = draftBlock.firstChildElement(tagCalculation);
    const auto fail = [error](const QString &message)
    {
        if (error != nullptr)
        {
            *error = message;
        }
        return false;
    };
    if (calculation.isNull())
    {
        return fail(tr("There is no draft block to trace from."));
    }
    if (!FreeBlock::isFree(calculation))
    {
        return fail(tr("This draft block is not independent yet. Bake the measurements with "
                       "'Make everything independent' first."));
    }

    // Everything is worked out before the first change, so an error leaves the block as it was.
    const Block block(calculation);
    Chain chain;
    if (!solve(block, request.edges, chain, error))
    {
        return false;
    }
    const int n = chain.size();
    const QPolygonF outlineHere = chain.polygon();
    const QRectF partBox = outlineHere.boundingRect();
    const qreal space = gap(calculation);
    if (partBox.width() <= block.tolerance() && partBox.height() <= block.tolerance())
    {
        return fail(tr("The edges do not surround a part."));
    }

    // To the right of the block, at the same height; further right if another block lies there.
    const QRectF blockBox = boxOf(block, calculation);
    qreal dx = blockBox.right() + space - partBox.left();
    for (int round = 0; round <= request.occupied.size(); ++round)
    {
        bool moved = false;
        const QRectF place = partBox.translated(dx, 0).adjusted(-space / 2, 0, space / 2, 0);
        for (const QRectF &taken : request.occupied)
        {
            if (taken.isValid() && taken.intersects(place))
            {
                dx = taken.right() + space - partBox.left();
                moved = true;
                break;
            }
        }
        if (!moved)
        {
            break;
        }
    }
    const QPointF offset(dx, 0);

    QDomDocument doc = draftBlock.ownerDocument();
    TraceResult made;
    made.offset = offset;
    QVector<QDomElement> newPoints;
    QVector<QDomElement> newObjects;
    const auto newPoint = [&](const QPointF &pos)
    {
        const quint32 id = nextId();
        QDomElement p = doc.createElement(tagPoint);
        p.setAttribute(aId, QString::number(id));
        p.setAttribute(aType, typeSingle);
        p.setAttribute(aName, newPointName());
        p.setAttribute(aX, number(pos.x() + offset.x()));
        p.setAttribute(aY, number(pos.y() + offset.y()));
        p.setAttribute(aMx, QStringLiteral("0.132292"));
        p.setAttribute(aMy, QStringLiteral("0.264583"));
        // A traced part is modelled by eye; the names of its points would only clutter the drawing.
        p.setAttribute(aShowName, QStringLiteral("false"));
        newPoints.append(p);
        made.points.append(id);
        return id;
    };
    const auto newObject = [&](const QDomElement &original)
    {
        QDomElement copy = original.cloneNode(false).toElement();
        const quint32 id = nextId();
        copy.setAttribute(aId, QString::number(id));
        newObjects.append(copy);
        made.objects.append(id);
        return copy;
    };

    for (int i = 0; i < n; ++i)
    {
        made.corners.append(newPoint(chain.corners.at(i).pos));
    }
    for (int i = 0; i < n; ++i)
    {
        const Edge &edge = chain.edges.at(i);
        const quint32 start = made.corners.at((i + n - 1) % n);
        const quint32 end = made.corners.at(i);
        const qreal from = chain.from(i);
        const qreal to = chain.to(i);
        const qreal lo = qMin(from, to);
        const qreal hi = qMax(from, to);
        QDomElement copy = newObject(edge.element);
        switch (edge.kind)
        {
            case Edge::Kind::Line:
                copy.setAttribute(aFirstPoint, QString::number(start));
                copy.setAttribute(aSecondPoint, QString::number(end));
                break;
            case Edge::Kind::Curve:
            {
                // The copy runs the way the original does, whichever way round the outline was clicked.
                const QVector<GeoNode> part = subCurve(edge, lo, hi);
                QVector<Node> nodes;
                for (int k = 0; k < part.size(); ++k)
                {
                    Node node = part.at(k).node;
                    if (k == 0)
                    {
                        node.id = from <= to ? start : end;
                    }
                    else if (k == part.size() - 1)
                    {
                        node.id = from <= to ? end : start;
                    }
                    else
                    {
                        node.id = newPoint(part.at(k).pos);
                    }
                    nodes.append(node);
                }
                for (const QString &attribute : {aPoint1, aPoint4, aAngle1, aAngle2, aLength1, aLength2, aDuplicate})
                {
                    copy.removeAttribute(attribute);
                }
                if (nodes.size() == 2)
                {
                    copy.setAttribute(aType, typeSimpleInteractive);
                    copy.setAttribute(aPoint1, QString::number(nodes.first().id));
                }
                else
                {
                    copy.setAttribute(aType, typePathInteractive);
                }
                writeNodes(copy, nodes);
                break;
            }
            case Edge::Kind::Arc:
            default:
                copy.setAttribute(aCenter, QString::number(newPoint(edge.centre)));
                if (lo > 1e-9)
                {
                    copy.setAttribute(aAngle1, number(norm360(edge.angle1 + lo)));
                }
                if (hi < edge.maxParam - 1e-9)
                {
                    copy.setAttribute(aAngle2, number(norm360(edge.angle1 + hi)));
                }
                break;
        }
    }

    // From here on the block changes. Points first: what uses a point comes after it in the file.
    for (const QDomElement &p : qAsConst(newPoints))
    {
        calculation.appendChild(p);
    }
    for (const QDomElement &object : qAsConst(newObjects))
    {
        calculation.appendChild(object);
    }

    made.groupName = request.groupName.isEmpty() ? freeGroupName(doc.documentElement(), draftBlock)
                                                 : request.groupName;
    made.group = nextId();
    QDomElement group = doc.createElement(tagGroup);
    group.setAttribute(aId, QString::number(made.group));
    group.setAttribute(aName, made.groupName);
    group.setAttribute(aVisible, QStringLiteral("true"));
    group.setAttribute(QStringLiteral("locked"), QStringLiteral("false"));
    group.setAttribute(QStringLiteral("groupColor"), QStringLiteral("black"));
    group.setAttribute(aLineType, QStringLiteral("solidLine"));
    group.setAttribute(aLineWeight, QStringLiteral("0.35"));
    for (quint32 id : made.points + made.objects)
    {
        QDomElement item = doc.createElement(tagItem);
        item.setAttribute(aObject, QString::number(id));
        item.setAttribute(aTool, QString::number(id));
        group.appendChild(item);
    }
    groupsOf(draftBlock).appendChild(group);

    if (result != nullptr)
    {
        *result = made;
    }
    return true;
}

//---------------------------------------------------------------------------------------------------------------------
QVector<TraceEdge> TraceOut::edgesAlongContour(const QDomElement &calculation, const QPolygonF &contour,
                                               const QSet<quint32> &allowed, qreal tolerance)
{
    const int n = static_cast<int>(contour.size());
    if (n < 8 || calculation.isNull())
    {
        return {};
    }
    const Block block(calculation);
    const QSet<quint32> hidden = hiddenIds(calculation.parentNode().toElement());
    const QRectF area = contour.boundingRect().adjusted(-tolerance, -tolerance, tolerance, tolerance);

    // A stretch of the contour that runs beside an edge.
    struct Run
    {
        int edge;
        int begin;
        int length;
    };
    QVector<Edge> edges;
    QVector<Run>  runs;
    const int bridge = 2; // contour points an edge may be out of reach for without the run ending
    for (QDomElement e = calculation.firstChildElement(); !e.isNull(); e = e.nextSiblingElement())
    {
        const quint32 id = e.attribute(aId).toUInt();
        Edge edge;
        if (!Block::isEdge(e) || !Block::isDrawn(e) || hidden.contains(id)
            || (!allowed.isEmpty() && !allowed.contains(id)) || !block.edge(id, edge))
        {
            continue;
        }
        // The box of a line along an axis has no height or width, and such a box intersects nothing: widen it first.
        const QRectF reach = edge.box.adjusted(-tolerance, -tolerance, tolerance, tolerance);
        if (!reach.intersects(area))
        {
            continue;
        }
        QVector<bool> beside(n, false);
        int count = 0;
        for (int k = 0; k < n; ++k)
        {
            if (reach.contains(contour.at(k)) && edge.roughDistance(contour.at(k)) <= tolerance)
            {
                beside[k] = true;
                ++count;
            }
        }
        if (count == 0)
        {
            continue;
        }
        const int index = static_cast<int>(edges.size());
        edges.append(edge);
        if (count == n)
        {
            runs.append({index, 0, n});
            continue;
        }
        // Start behind a gap, so no run is cut in two by the start of the contour.
        int start = 0;
        while (beside.at(start))
        {
            ++start;
        }
        int k = 0;
        while (k < n)
        {
            const int at = (start + k) % n;
            if (!beside.at(at))
            {
                ++k;
                continue;
            }
            int length = 1;
            int missing = 0;
            int j = k + 1;
            while (j < n && missing <= bridge)
            {
                if (beside.at((start + j) % n))
                {
                    length = j - k + 1;
                    missing = 0;
                }
                else
                {
                    ++missing;
                }
                ++j;
            }
            runs.append({index, at, length});
            k += length;
        }
    }
    if (runs.isEmpty())
    {
        return {};
    }

    // Around the contour, always with the edge that goes on furthest. An edge that only crosses the border is
    // beside it for a few points, so it is never the one that goes on furthest.
    struct Pick
    {
        int edge;
        int begin;
        int length;
    };
    const auto longest = std::max_element(runs.cbegin(), runs.cend(),
                                          [](const Run &a, const Run &b) { return a.length < b.length; });
    const int origin = longest->begin;
    const int slack = 4 * (bridge + 1);
    QVector<Pick> picks;
    int done = 0;
    while (done < n)
    {
        int best = -1;
        int bestEnd = 0;
        int bestStart = 0;
        for (int skip = 0; skip <= slack && best < 0; ++skip)
        {
            const int here = done + skip;
            for (int r = 0; r < runs.size(); ++r)
            {
                const int into = ((origin + here - runs.at(r).begin) % n + n) % n;
                if (into < runs.at(r).length && runs.at(r).length - into > bestEnd)
                {
                    best = r;
                    bestEnd = runs.at(r).length - into;
                    bestStart = here;
                }
            }
        }
        if (best < 0)
        {
            return {}; // a stretch of the border has no edge beside it
        }
        picks.append({runs.at(best).edge, bestStart, bestEnd});
        done = bestStart + bestEnd;
    }
    if (picks.size() > 1 && picks.constFirst().edge == picks.constLast().edge)
    {
        picks.removeLast();
    }

    const auto toRequest = [&]()
    {
        QVector<TraceEdge> request;
        for (const Pick &pick : qAsConst(picks))
        {
            const QPointF middle = contour.at((origin + pick.begin + pick.length / 2) % n);
            const Edge &edge = edges.at(pick.edge);
            request.append({edge.id, edge.at(edge.nearest(middle))});
        }
        return request;
    };
    // A line that ends on the border from inside is walked along on both sides: it has no stretch on the outline.
    for (int round = 0; round < n && picks.size() >= 2; ++round)
    {
        Chain chain;
        if (solve(block, toRequest(), chain, nullptr))
        {
            break;
        }
        bool changed = false;
        if (chain.badEdge >= 0)
        {
            picks.remove(chain.badEdge);
            changed = true;
        }
        for (int i = 0; i < picks.size() && picks.size() > 1; ++i)
        {
            const int next = (i + 1) % static_cast<int>(picks.size());
            if (picks.at(i).edge == picks.at(next).edge)
            {
                // The two stretches on either side of the line that was dropped are one stretch.
                picks[i].length = ((picks.at(next).begin + picks.at(next).length - picks.at(i).begin) % n + n) % n;
                picks.remove(next);
                changed = true;
                break;
            }
        }
        if (!changed)
        {
            break; // the chain is given as it is: the caller gets the reason from outline() or apply()
        }
    }
    return toRequest();
}

//---------------------------------------------------------------------------------------------------------------------
QVector<AreaNode> TraceOut::groupOutline(const QDomElement &draftBlock, quint32 objectId, QString *groupName)
{
    const QDomElement calculation = draftBlock.firstChildElement(tagCalculation);
    if (calculation.isNull() || objectId == 0)
    {
        return {};
    }
    const Block block(calculation);
    const QString wanted = QString::number(objectId);
    const QDomElement groups = draftBlock.firstChildElement(tagGroups);
    for (QDomElement g = groups.firstChildElement(tagGroup); !g.isNull(); g = g.nextSiblingElement(tagGroup))
    {
        bool member = false;
        QVector<Edge> edges;
        QSet<quint32> points;
        bool usable = true;
        for (QDomElement item = g.firstChildElement(tagItem); !item.isNull(); item = item.nextSiblingElement(tagItem))
        {
            const quint32 id = item.attribute(aObject).toUInt();
            member = member || item.attribute(aObject) == wanted;
            const QDomElement e = block.element(id);
            if (e.isNull())
            {
                continue;
            }
            if (e.tagName() == tagPoint)
            {
                points.insert(id);
                continue;
            }
            Edge edge;
            if (!block.edge(id, edge))
            {
                usable = false;
                break;
            }
            edges.append(edge);
        }
        const int n = static_cast<int>(edges.size());
        if (!member || !usable || n < 2)
        {
            continue;
        }

        // One closed chain: every edge goes on from the end of the one before, and the last ends where the first
        // began.
        const qreal tolerance = block.tolerance();
        QVector<int>  order{0};
        QVector<bool> reversed{false};
        QVector<bool> used(n, false);
        used[0] = true;
        QPointF end = edges.at(0).at(edges.at(0).maxParam);
        bool closed = true;
        while (order.size() < n && closed)
        {
            int next = -1;
            bool backwards = false;
            int found = 0;
            for (int i = 0; i < n; ++i)
            {
                if (used.at(i))
                {
                    continue;
                }
                if (distance(edges.at(i).at(0), end) <= tolerance)
                {
                    next = i;
                    backwards = false;
                    ++found;
                }
                else if (distance(edges.at(i).at(edges.at(i).maxParam), end) <= tolerance)
                {
                    next = i;
                    backwards = true;
                    ++found;
                }
            }
            if (found != 1)
            {
                closed = false; // the chain ends or forks here
                break;
            }
            used[next] = true;
            order.append(next);
            reversed.append(backwards);
            end = backwards ? edges.at(next).at(0) : edges.at(next).at(edges.at(next).maxParam);
        }
        if (!closed || distance(end, edges.at(0).at(0)) > tolerance)
        {
            continue;
        }

        // Clockwise on screen (y grows downwards), as a pattern piece wants its main path.
        QPolygonF polygon;
        for (int k = 0; k < n; ++k)
        {
            const Edge &edge = edges.at(order.at(k));
            polygon += reversed.at(k) ? edge.stretch(edge.maxParam, 0) : edge.stretch(0, edge.maxParam);
        }
        qreal area = 0;
        for (int k = 0; k < polygon.size(); ++k)
        {
            area += cross(polygon.at(k), polygon.at((k + 1) % polygon.size()));
        }
        if (area < 0)
        {
            std::reverse(order.begin(), order.end());
            std::reverse(reversed.begin(), reversed.end());
            for (bool &flag : reversed)
            {
                flag = !flag;
            }
        }

        // The point at the start of every edge, then the edge itself if it is a curve.
        const auto pointAt = [&](const QPointF &pos, const Edge &edge, bool atEnd) -> quint32
        {
            if (edge.kind == Edge::Kind::Line)
            {
                return edge.element.attribute(atEnd ? aSecondPoint : aFirstPoint).toUInt();
            }
            if (edge.kind == Edge::Kind::Curve)
            {
                return atEnd ? edge.nodes.constLast().id : edge.nodes.constFirst().id;
            }
            for (quint32 id : qAsConst(points))
            {
                if (distance(block.positions().value(id), pos) <= tolerance)
                {
                    return id;
                }
            }
            return 0;
        };
        QVector<AreaNode> nodes;
        for (int k = 0; k < n; ++k)
        {
            const Edge &edge = edges.at(order.at(k));
            const bool back = reversed.at(k);
            const quint32 point = pointAt(back ? edge.at(edge.maxParam) : edge.at(0), edge, back);
            if (point != 0 && (nodes.isEmpty() || nodes.constLast().id != point))
            {
                nodes.append({point, false, false});
            }
            if (edge.kind != Edge::Kind::Line)
            {
                nodes.append({edge.id, true, back});
            }
        }
        if (groupName != nullptr)
        {
            *groupName = g.attribute(aName);
        }
        return nodes;
    }
    return {};
}
