/******************************************************************************
 *   @file   object_removal.cpp
 **  @brief  Takes points, lines, curves and arcs out of a free draft block.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#include "object_removal.h"

#include <QHash>
#include <QPointF>

#include "../../../vgeometry/curve_fit.h"
#include "free_geometry.h"
#include "pivot_cut.h"

using namespace FreeGeo;

namespace
{
const QString tagCalculation = QStringLiteral("calculation");
const QString tagModeling    = QStringLiteral("modeling");
const QString tagPieces      = QStringLiteral("pieces");
const QString tagDraftBlock  = QStringLiteral("draftBlock");
const QString aIdObject      = QStringLiteral("idObject");

using Kind = RemovalObstacle::Kind;

/** The attributes tools name another object with (schema 0.7.6). */
const QSet<QString> &referenceAttributes()
{
    static const QSet<QString> names{
        QStringLiteral("arc"),         QStringLiteral("axisP1"),      QStringLiteral("axisP2"),
        QStringLiteral("baseLineP1"),  QStringLiteral("baseLineP2"),  QStringLiteral("basePoint"),
        QStringLiteral("c1Center"),    QStringLiteral("c2Center"),    QStringLiteral("cCenter"),
        QStringLiteral("center"),      QStringLiteral("crossPoint"),  QStringLiteral("curve"),
        QStringLiteral("curve1"),      QStringLiteral("curve2"),      QStringLiteral("dartP1"),
        QStringLiteral("dartP2"),      QStringLiteral("dartP3"),      QStringLiteral("elArc"),
        QStringLiteral("firstArc"),    QStringLiteral("firstPoint"),  QStringLiteral("idObject"),
        QStringLiteral("idTool"),      QStringLiteral("p1Line"),      QStringLiteral("p1Line1"),
        QStringLiteral("p1Line2"),     QStringLiteral("p2Line"),      QStringLiteral("p2Line1"),
        QStringLiteral("p2Line2"),     QStringLiteral("pShoulder"),   QStringLiteral("pSpline"),
        QStringLiteral("point1"),      QStringLiteral("point2"),      QStringLiteral("point3"),
        QStringLiteral("point4"),      QStringLiteral("secondArc"),   QStringLiteral("secondPoint"),
        QStringLiteral("spline"),      QStringLiteral("splinePath"),  QStringLiteral("tangent"),
        QStringLiteral("thirdPoint")};
    return names;
}

quint32 idOf(const QDomElement &e)
{
    return e.attribute(aId).toUInt();
}

QVector<QDomElement> childrenOf(const QDomElement &parent)
{
    QVector<QDomElement> list;
    for (QDomElement e = parent.firstChildElement(); !e.isNull(); e = e.nextSiblingElement())
    {
        list.append(e);
    }
    return list;
}

/** @p element and everything below it. */
QVector<QDomElement> allBelow(const QDomElement &element)
{
    QVector<QDomElement> list{element};
    for (int i = 0; i < list.size(); ++i)
    {
        list += childrenOf(list.at(i));
    }
    return list;
}

/** The ids @p element and its children refer to in the attributes of referenceAttributes(). */
QSet<quint32> referencesOf(const QDomElement &element)
{
    QSet<quint32> ids;
    const QVector<QDomElement> all = allBelow(element);
    for (const QDomElement &e : all)
    {
        const QDomNamedNodeMap attributes = e.attributes();
        for (int i = 0; i < attributes.count(); ++i)
        {
            if (referenceAttributes().contains(attributes.item(i).nodeName()))
            {
                ids.insert(attributes.item(i).nodeValue().toUInt());
            }
        }
    }
    ids.remove(0);
    return ids;
}

/** A line, curve or arc as a free block has them: what goes with the points it ends at. */
bool isFreeObject(const QDomElement &e)
{
    return e.tagName() == tagLine || isArc(e)
           || (isCurve(e) && e.attribute(aType).endsWith(QLatin1String("Interactive")));
}

bool isFreePoint(const QDomElement &e)
{
    return e.tagName() == tagPoint && e.attribute(aType) == typeSingle;
}

/** The points that take @p e with them: the ends of lines and curves, the centre of arcs. */
QSet<quint32> endsOf(const QDomElement &e)
{
    if (isArc(e))
    {
        return {e.attribute(aCenter).toUInt()};
    }
    const QVector<quint32> ids = endIds(e);
    return ids.isEmpty() ? QSet<quint32>() : QSet<quint32>{ids.first(), ids.last()};
}

/** The points @p e runs through without ending there. */
QSet<quint32> innerNodesOf(const QDomElement &e)
{
    QSet<quint32> inner;
    if (isPath(e))
    {
        for (quint32 id : endIds(e))
        {
            inner.insert(id);
        }
        inner -= endsOf(e);
    }
    return inner;
}

/** What uses the objects of one draft block. */
class Users
{
public:
    explicit Users(const QDomElement &draftBlock)
    {
        // The block may be a copy: the original in the document does not count.
        const QString name = draftBlock.attribute(aName);
        QVector<QDomElement> blocks{draftBlock};
        const QVector<QDomElement> all = childrenOf(draftBlock.ownerDocument().documentElement());
        for (const QDomElement &block : all)
        {
            if (block.tagName() == tagDraftBlock && block.attribute(aName) != name)
            {
                blocks.append(block);
            }
        }

        readPieces(blocks);
        for (int i = 0; i < blocks.size(); ++i)
        {
            const QVector<QDomElement> elements = childrenOf(blocks.at(i).firstChildElement(tagCalculation));
            for (const QDomElement &e : elements)
            {
                if (i == 0 && isFreeObject(e))
                {
                    continue; // goes with its points
                }
                const QSet<quint32> references = referencesOf(e);
                for (quint32 id : references)
                {
                    if (i == 0)
                    {
                        m_tools.insert(id);
                    }
                    else
                    {
                        m_blocks[id].insert(blocks.at(i).attribute(aName));
                    }
                }
            }
        }
    }

    RemovalObstacle of(quint32 id, const QSet<quint32> &usedInFormulas) const
    {
        RemovalObstacle obstacle;
        if (m_pieces.contains(id))
        {
            obstacle.kind = Kind::Piece;
            obstacle.users = m_pieces.value(id).values();
        }
        else if (m_blocks.contains(id))
        {
            obstacle.kind = Kind::DraftBlock;
            obstacle.users = m_blocks.value(id).values();
        }
        else if (m_tools.contains(id))
        {
            obstacle.kind = Kind::Tool;
        }
        else if (usedInFormulas.contains(id))
        {
            obstacle.kind = Kind::Formula;
        }
        obstacle.users.sort();
        return obstacle;
    }

    /** True if something refers to @p id as the kind of curve it is now. */
    bool keepsKind(quint32 id) const
    {
        return m_pieces.contains(id) || m_blocks.contains(id) || m_tools.contains(id);
    }

private:
    QHash<quint32, QSet<QString>> m_pieces;
    QHash<quint32, QSet<QString>> m_blocks;
    QSet<quint32>                 m_tools;

    /**
     * A piece names the nodes in <modeling>, by itself or through a path there, and those name the objects of the
     * calculation. Nodes no piece names are left over from a deleted piece.
     */
    void readPieces(const QVector<QDomElement> &blocks)
    {
        QHash<quint32, QSet<QString>> names; // of the pieces that use a node or path
        for (const QDomElement &block : blocks)
        {
            const QVector<QDomElement> pieces = childrenOf(block.firstChildElement(tagPieces));
            for (const QDomElement &piece : pieces)
            {
                const QVector<QDomElement> all = allBelow(piece);
                for (const QDomElement &e : all)
                {
                    const QDomNamedNodeMap attributes = e.attributes();
                    for (int i = 0; i < attributes.count(); ++i)
                    {
                        const QString attribute = attributes.item(i).nodeName();
                        if (attribute == aIdObject || attribute == QLatin1String("path")
                            || attribute == QLatin1String("start") || attribute == QLatin1String("end")
                            || attribute.endsWith(QLatin1String("Anchor")) || attribute.endsWith(QLatin1String("Pin")))
                        {
                            names[attributes.item(i).nodeValue().toUInt()].insert(piece.attribute(aName));
                        }
                    }
                    if (e.tagName() == QLatin1String("record") && !e.text().isEmpty())
                    {
                        names[e.text().toUInt()].insert(piece.attribute(aName));
                    }
                }
            }
        }
        names.remove(0);

        QVector<QDomElement> nodes;
        for (const QDomElement &block : blocks)
        {
            nodes += childrenOf(block.firstChildElement(tagModeling));
        }
        // Internal paths and united pieces hold nodes of their own.
        for (const QDomElement &holder : qAsConst(nodes))
        {
            const QVector<QDomElement> below = allBelow(holder).mid(1);
            if (below.isEmpty())
            {
                continue;
            }
            QSet<QString> users = names.value(idOf(holder));
            if (users.isEmpty())
            {
                if (holder.attribute(QStringLiteral("inUse")) == QLatin1String("false"))
                {
                    continue;
                }
                users.insert(holder.attribute(aName));
            }
            for (const QDomElement &e : below)
            {
                if (e.hasAttribute(aIdObject))
                {
                    names[e.attribute(aIdObject).toUInt()].unite(users);
                }
            }
        }
        for (const QDomElement &node : qAsConst(nodes))
        {
            if (!names.contains(idOf(node)))
            {
                continue;
            }
            for (const QString &attribute : {aIdObject, QStringLiteral("idTool")})
            {
                if (node.hasAttribute(attribute))
                {
                    m_pieces[node.attribute(attribute).toUInt()].unite(names.value(idOf(node)));
                }
            }
        }
        m_pieces.remove(0);
    }
};

Bezier bezier(const Node &from, const Node &to, const QHash<quint32, QPointF> &positions)
{
    const QPointF p1 = positions.value(from.id);
    const QPointF p4 = positions.value(to.id);
    return {p1, polar(p1, from.l2, from.a2), polar(p4, to.l1, to.a1), p4};
}

/**
 * The handles of the one curve the pieces @p first..@p last of @p nodes were split from, if they were: a split
 * divides the curve in the ratio of the two handles at the new node. False if a node there has no handle.
 */
bool unsplit(const QVector<Node> &nodes, int first, int last, qreal &length1, qreal &length2)
{
    length1 = nodes.at(first).l2;
    qreal joined = nodes.at(first + 1).l1;
    for (int i = first + 1; i < last; ++i)
    {
        const qreal sum = joined + nodes.at(i).l2;
        if (joined <= 0 || nodes.at(i).l2 <= 0)
        {
            return false;
        }
        const qreal before = joined / sum; // the part of the curve so far
        length1 /= before;
        // The handle at the end of the longer curve so far.
        joined = nodes.at(i + 1).l1 / (1 - before);
    }
    length2 = joined;
    return true;
}

/** The largest distance of @p points from @p curve. */
qreal deviation(const QVector<QPointF> &points, const Bezier &curve)
{
    qreal worst = 0;
    for (const QPointF &p : points)
    {
        qreal t = 0;
        worst = qMax(worst, nearestOn(curve, p, t));
    }
    return worst;
}

/** The nodes of a curve without @p gone. Where nodes went, one cubic takes the place of the pieces around them. */
QVector<Node> withoutNodes(const QVector<Node> &nodes, const QSet<quint32> &gone,
                           const QHash<quint32, QPointF> &positions)
{
    const qreal scale = 100;   // the fit is tuned for pixels
    const qreal noLength = 1e-6;
    const int   steps = 40;    // points on each piece

    QVector<Node> left{nodes.first()};
    int from = 0;
    for (int i = 1; i < nodes.size(); ++i)
    {
        const bool last = i + 1 == nodes.size();
        if (!last && gone.contains(nodes.at(i).id))
        {
            continue;
        }
        Node to = nodes.at(i);
        if (i - from > 1)
        {
            QVector<QPointF> points;
            for (int k = from; k < i; ++k)
            {
                const Bezier piece = bezier(nodes.at(k), nodes.at(k + 1), positions);
                for (int s = k == from ? 0 : 1; s <= steps; ++s)
                {
                    points.append(piece.at(static_cast<qreal>(s) / steps) * scale);
                }
            }
            Node &start = left.last();
            // The end of a curve without a handle has no direction in the file: take the one it is drawn with.
            if (from == 0 && start.l2 < noLength)
            {
                start.a2 = norm360(QLineF(points.at(0), points.at(1)).angle());
                start.a1 = norm360(start.a2 + 180);
            }
            if (last && to.l1 < noLength)
            {
                to.a1 = norm360(QLineF(points.last(), points.at(points.size() - 2)).angle());
                to.a2 = norm360(to.a1 + 180);
            }
            const CubicFit fit = fitCubicWithTangents(points, start.a2, to.a1);
            const auto distance = [&points, &start, &to, scale](qreal length1, qreal length2)
            {
                const QPointF p1 = points.first();
                const QPointF p4 = points.last();
                return deviation(points, {p1, polar(p1, length1 * scale, start.a2), polar(p4, length2 * scale, to.a1), p4});
            };
            qreal length1 = 0;
            qreal length2 = 0;
            if (!unsplit(nodes, from, i, length1, length2)
                || distance(length1, length2) > distance(fit.length1 / scale, fit.length2 / scale))
            {
                length1 = fit.length1 / scale;
                length2 = fit.length2 / scale;
            }
            start.l2 = length1;
            to.l1 = length2;
        }
        left.append(to);
        from = i;
    }
    return left;
}

/** Writes @p nodes into @p curve. Two nodes make it a simple curve with the same id and look, unless @p keepKind. */
void writeCurve(QDomElement &curve, const QVector<Node> &nodes, bool keepKind)
{
    if (nodes.size() > 2 || keepKind || nodes.first().id == nodes.last().id)
    {
        writeNodes(curve, nodes);
        return;
    }
    QDomElement simple = curve.cloneNode(false).toElement();
    simple.setAttribute(aType, QStringLiteral("simpleInteractive"));
    simple.setAttribute(aPoint1, QString::number(nodes.first().id));
    writeNodes(simple, nodes);
    curve.parentNode().replaceChild(simple, curve);
}

/** Takes the entries of @p ids out of the groups, and the groups that get empty through it. */
void cleanGroups(QDomElement &draftBlock, const QSet<quint32> &ids)
{
    QDomElement groups = draftBlock.firstChildElement(tagGroups);
    const QVector<QDomElement> list = childrenOf(groups);
    for (QDomElement group : list)
    {
        bool lost = false;
        const QVector<QDomElement> items = childrenOf(group);
        for (const QDomElement &item : items)
        {
            if (ids.contains(item.attribute(aObject).toUInt()) || ids.contains(item.attribute(aTool).toUInt()))
            {
                group.removeChild(item);
                lost = true;
            }
        }
        if (lost && group.firstChildElement(tagItem).isNull())
        {
            groups.removeChild(group);
        }
    }
}

QSet<quint32> membersOf(const QDomElement &group)
{
    QSet<quint32> ids;
    const QVector<QDomElement> items = childrenOf(group);
    for (const QDomElement &item : items)
    {
        ids.insert(item.attribute(aObject).toUInt());
    }
    return ids;
}

QDomElement oldPositionGroup(const QDomElement &draftBlock)
{
    const QVector<QDomElement> groups = childrenOf(draftBlock.firstChildElement(tagGroups));
    for (const QDomElement &group : groups)
    {
        if (group.attribute(aName) == PivotCut::groupOldPosition())
        {
            return group;
        }
    }
    return QDomElement();
}

/** Puts @p to for @p from wherever @p object hangs on that point. */
void replacePoint(QDomElement &object, const QString &from, const QString &to)
{
    QVector<QDomElement> holders{object};
    holders += childrenOf(object);
    for (QDomElement &holder : holders)
    {
        for (const QString &attribute : {aFirstPoint, aSecondPoint, aPoint1, aPoint4, aCenter, aPSpline})
        {
            if (holder.attribute(attribute) == from)
            {
                holder.setAttribute(attribute, to);
            }
        }
    }
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
RemovalResult ObjectRemoval::remove(QDomElement &draftBlock, const QSet<quint32> &ids, const RemovalContext &context)
{
    RemovalResult result;
    QDomElement calculation = draftBlock.firstChildElement(tagCalculation);
    const QVector<QDomElement> elements = childrenOf(calculation);
    QHash<quint32, QPointF> positions;
    QVector<QDomElement> objects; // lines, curves and arcs
    for (const QDomElement &e : elements)
    {
        if (isFreePoint(e))
        {
            positions.insert(idOf(e), QPointF(e.attribute(aX).toDouble(), e.attribute(aY).toDouble()));
        }
        else if (isFreeObject(e))
        {
            objects.append(e);
        }
    }

    // The hidden copies of the old position are no reason to keep a point and do not go with it either.
    QDomElement oldPosition = oldPositionGroup(draftBlock);
    const QSet<quint32> oldCopies = membersOf(oldPosition) - ids;

    const Users users(draftBlock);
    QSet<quint32> gone;
    for (const QDomElement &e : elements)
    {
        const quint32 id = idOf(e);
        if (!ids.contains(id))
        {
            continue;
        }
        RemovalKept kept{id, id, users.of(id, context.usedInFormulas)};
        if (kept.obstacle.kind == Kind::None && !isFreePoint(e) && !isFreeObject(e))
        {
            kept.obstacle.kind = Kind::Tool;
        }
        if (isFreePoint(e))
        {
            for (int i = 0; i < objects.size() && kept.obstacle.kind == Kind::None; ++i)
            {
                const quint32 object = idOf(objects.at(i));
                if (oldCopies.contains(object))
                {
                    continue;
                }
                if (endsOf(objects.at(i)).contains(id))
                {
                    kept.obstacle = users.of(object, context.usedInFormulas);
                }
                else if (innerNodesOf(objects.at(i)).contains(id) && context.usedInFormulas.contains(object))
                {
                    kept.obstacle.kind = Kind::Formula; // the curve would stay, but not its length
                }
                kept.because = kept.obstacle.kind == Kind::None ? id : object;
            }
        }
        if (kept.obstacle.kind != Kind::None)
        {
            result.kept.append(kept);
        }
        else
        {
            gone.insert(id);
        }
    }

    // What ends at a point that goes.
    for (const QDomElement &e : qAsConst(objects))
    {
        if (!oldCopies.contains(idOf(e)) && endsOf(e).intersects(gone))
        {
            gone.insert(idOf(e));
        }
    }

    // A traced part with an arc: the centre lies far outside, where a selection easily misses it. When nothing else
    // of the group is left, it goes too.
    QHash<quint32, int> hangingOn; // how many of the objects that stay hang on a point
    QSet<quint32> centresOfGone;
    for (const QDomElement &e : qAsConst(objects))
    {
        if (!gone.contains(idOf(e)))
        {
            for (quint32 id : endsOf(e) + innerNodesOf(e))
            {
                ++hangingOn[id];
            }
        }
        else if (isArc(e))
        {
            centresOfGone.insert(e.attribute(aCenter).toUInt());
        }
    }
    const QVector<QDomElement> groups = childrenOf(draftBlock.firstChildElement(tagGroups));
    for (const QDomElement &group : groups)
    {
        const QSet<quint32> members = membersOf(group);
        const QSet<quint32> left = members - gone;
        bool hadPoint = false;
        for (quint32 id : members & gone)
        {
            hadPoint = hadPoint || positions.contains(id);
        }
        bool onlyCentres = hadPoint && !left.isEmpty();
        for (quint32 id : left)
        {
            onlyCentres = onlyCentres && centresOfGone.contains(id) && hangingOn.value(id) == 0
                          && users.of(id, context.usedInFormulas).kind == Kind::None;
        }
        if (onlyCentres)
        {
            gone.unite(left);
        }
    }

    if (gone.isEmpty())
    {
        return result;
    }
    int pointsLeft = 0;
    for (auto i = positions.constBegin(); i != positions.constEnd(); ++i)
    {
        pointsLeft += gone.contains(i.key()) ? 0 : 1;
    }
    if (pointsLeft == 0)
    {
        result.wouldBeEmpty = true;
        return result;
    }

    for (QDomElement e : elements)
    {
        const quint32 id = idOf(e);
        if (!gone.contains(id))
        {
            const QSet<quint32> nodes = innerNodesOf(e);
            if (nodes.intersects(gone) && !oldCopies.contains(id))
            {
                writeCurve(e, withoutNodes(readNodes(e), nodes & gone, positions), users.keepsKind(id));
            }
            continue;
        }
        if (isFreePoint(e))
        {
            QDomElement own; // the point the hidden copies get instead
            for (QDomElement object : qAsConst(objects))
            {
                if (!oldCopies.contains(idOf(object)) || !(endsOf(object) + innerNodesOf(object)).contains(id))
                {
                    continue;
                }
                if (own.isNull())
                {
                    own = e.cloneNode(true).toElement();
                    own.setAttribute(aId, QString::number(context.nextId()));
                    own.setAttribute(aName, context.newPointName());
                    own.setAttribute(aShowName, QStringLiteral("false"));
                    // Behind the elements that were there, but before all that use it.
                    calculation.insertBefore(own, e);
                    QDomElement item = draftBlock.ownerDocument().createElement(tagItem);
                    item.setAttribute(aObject, own.attribute(aId));
                    item.setAttribute(aTool, own.attribute(aId));
                    oldPosition.appendChild(item);
                }
                replacePoint(object, e.attribute(aId), own.attribute(aId));
            }
        }
        calculation.removeChild(e);
    }

    // A draft block starts with a free point. Such a point hangs on nothing, so it can stand anywhere.
    if (!isFreePoint(calculation.firstChildElement()))
    {
        const QVector<QDomElement> left = childrenOf(calculation);
        for (const QDomElement &e : left)
        {
            if (isFreePoint(e))
            {
                calculation.insertBefore(e, calculation.firstChildElement());
                break;
            }
        }
    }

    cleanGroups(draftBlock, gone);
    result.removed = gone;
    result.changed = true;
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
bool ObjectRemoval::removeUnused(QDomElement &draftBlock, const QSet<quint32> &ids)
{
    QDomElement calculation = draftBlock.firstChildElement(tagCalculation);
    const QVector<QDomElement> elements = childrenOf(calculation);
    bool changed = false;
    for (const QDomElement &e : elements)
    {
        if (ids.contains(idOf(e)))
        {
            calculation.removeChild(e);
            changed = true;
        }
    }
    if (changed)
    {
        cleanGroups(draftBlock, ids);
    }
    return changed;
}

//---------------------------------------------------------------------------------------------------------------------
RemovalObstacle ObjectRemoval::obstacle(const QDomElement &draftBlock, quint32 id, const QSet<quint32> &usedInFormulas)
{
    return Users(draftBlock).of(id, usedInFormulas);
}

//---------------------------------------------------------------------------------------------------------------------
QSet<quint32> ObjectRemoval::touched(const QDomElement &calculation, const QSet<quint32> &ids)
{
    QSet<quint32> result;
    const QVector<QDomElement> elements = childrenOf(calculation);
    for (const QDomElement &e : elements)
    {
        if (ids.contains(idOf(e))
            || (isFreeObject(e) && (endsOf(e) + innerNodesOf(e)).intersects(ids)))
        {
            result.insert(idOf(e));
        }
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
QString ObjectRemoval::label(const QDomElement &calculation, quint32 id)
{
    QHash<quint32, QDomElement> elements;
    const QVector<QDomElement> all = childrenOf(calculation);
    for (const QDomElement &e : all)
    {
        elements.insert(idOf(e), e);
    }
    const QDomElement e = elements.value(id);
    const auto pointName = [&elements](quint32 point) { return elements.value(point).attribute(aName); };
    const QVector<quint32> ends = endIds(e);
    if (isArc(e))
    {
        return tr("arc around %1").arg(pointName(e.attribute(aCenter).toUInt()));
    }
    if (ends.size() >= 2)
    {
        return (isCurve(e) ? tr("curve %1–%2") : tr("line %1–%2")).arg(pointName(ends.first()), pointName(ends.last()));
    }
    return e.hasAttribute(aName) ? e.attribute(aName) : QStringLiteral("%1 %2").arg(e.tagName()).arg(id);
}

//---------------------------------------------------------------------------------------------------------------------
QString ObjectRemoval::keptText(const QDomElement &calculation, const QVector<RemovalKept> &kept, bool nothingRemoved)
{
    struct Line
    {
        RemovalObstacle obstacle;
        QStringList     objects;
    };
    QVector<Line> lines;
    for (const RemovalKept &object : kept)
    {
        int index = 0;
        while (index < lines.size() && (lines.at(index).obstacle.kind != object.obstacle.kind
                                        || lines.at(index).obstacle.users != object.obstacle.users))
        {
            ++index;
        }
        if (index == lines.size())
        {
            lines.append({object.obstacle, {}});
        }
        lines[index].objects.append(label(calculation, object.id));
    }

    QString text = nothingRemoved ? tr("Nothing was deleted. What you selected is still in use:")
                                  : tr("These objects were not deleted because they are still in use:");
    text += QLatin1Char('\n');
    const int most = 12;
    for (Line &line : lines)
    {
        if (line.objects.size() > most)
        {
            line.objects = line.objects.mid(0, most);
            line.objects.append(QStringLiteral("…"));
        }
        const QString objects = line.objects.join(QStringLiteral(", "));
        const QString users = line.obstacle.users.join(QStringLiteral(", "));
        text += QLatin1Char('\n');
        switch (line.obstacle.kind)
        {
            case Kind::Piece:
                text += tr("Used by the pattern piece %1: %2").arg(users, objects);
                break;
            case Kind::DraftBlock:
                text += tr("Used by the draft block %1: %2").arg(users, objects);
                break;
            case Kind::Formula:
                text += tr("Used in a formula: %1").arg(objects);
                break;
            case Kind::Tool:
            case Kind::None:
                text += tr("Used by other objects of this draft block: %1").arg(objects);
                break;
        }
    }
    return text;
}
