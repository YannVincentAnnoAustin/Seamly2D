/******************************************************************************
 *   @file   block_cleanup.cpp
 **  @brief  Tidies a free draft block: the outlines and darts with their points stay, construction lines go.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#include "block_cleanup.h"

#include <QHash>
#include <QLineF>
#include <QMap>
#include <QSet>
#include <QStringList>

#include <algorithm>
#include <functional>

#include "../../../ifc/xml/draftblock_duplicator.h"
#include "edge_outline.h"
#include "pivot_cut.h"

using namespace EdgeOutline;

namespace
{
const QString tagCalculation = QStringLiteral("calculation");
const QString typeSolid      = QStringLiteral("solidLine");

/** Places nearer than this are one place: ends of lines that meet, a line on top of another one (mm). */
const qreal placeTolerance = 0.3;
/** A solid line that runs no farther than this beside the outline of a piece is the old position of a seam (mm). */
const qreal oldSeamReach = 25;
/** The solid lines have to reach over this share of the drawing, both ways, to be its outlines. */
const qreal solidShare = 0.6;
/** Fewer solid lines than this are no outline. */
const int fewSolid = 3;
/** The legs of a dart are no farther apart than this (degrees). */
const qreal widestDart = 75;

QVector<quint32> pointsOf(const QDomElement &e)
{
    if (isArc(e))
    {
        return {e.attribute(aCenter).toUInt()};
    }
    return endIds(e);
}

/** The ids of objects that @p root and the elements below it define or refer to. */
QSet<quint32> idsIn(const QDomElement &root)
{
    QSet<quint32> ids;
    // Answering with the same id changes nothing.
    DraftBlockDuplicator::remapIds(root, [&ids](const QString &id)
    {
        ids.insert(id.toUInt());
        return id;
    });
    return ids;
}

/** The names of variables that stand in a formula somewhere in the pattern: only those made of point names. */
QStringList namesInFormulas(const QDomElement &root)
{
    QSet<QString> names;
    QVector<QDomElement> stack{root};
    while (!stack.isEmpty())
    {
        const QDomElement e = stack.takeLast();
        for (const QString &attribute : DraftBlockDuplicator::formulaAttributes())
        {
            const QString formula = e.attribute(attribute);
            if (!formula.contains(QLatin1Char('_')))
            {
                continue;
            }
            QString name;
            for (const QChar c : formula + QLatin1Char(' '))
            {
                if (c.isSpace() || QStringLiteral("()+-*/^,;<>=!&|?:").contains(c))
                {
                    if (name.contains(QLatin1Char('_')))
                    {
                        names.insert(name);
                    }
                    name.clear();
                }
                else
                {
                    name += c;
                }
            }
        }
        for (QDomElement c = e.firstChildElement(); !c.isNull(); c = c.nextSiblingElement())
        {
            stack.append(c);
        }
    }
    return names.values();
}

/** True if one of @p names is @p key, alone or with a prefix or suffix ("AngleLine_A_B", "Spl_A_B_Seg_1"). */
bool isNamed(const QStringList &names, const QString &key)
{
    return std::any_of(names.cbegin(), names.cend(), [&key](const QString &name)
    {
        const int at = static_cast<int>(name.indexOf(key));
        const int end = at + static_cast<int>(key.size());
        return at >= 0 && (end == name.size() || name.at(end) == QLatin1Char('_'));
    });
}

/** The outlines and internal paths of the pieces of @p draftBlock, as chains of ids of the calculation. */
struct PiecePath
{
    QVector<quint32> objects;
    bool             closed{false};
};

QVector<PiecePath> piecePaths(const QDomElement &draftBlock)
{
    const QString aIdObject = QStringLiteral("idObject");
    const QString tagNode = QStringLiteral("node");
    const QString tagNodes = QStringLiteral("nodes");
    QHash<quint32, quint32> source;
    QHash<quint32, QDomElement> modeling;
    for (QDomElement e = draftBlock.firstChildElement(QStringLiteral("modeling")).firstChildElement(); !e.isNull();
         e = e.nextSiblingElement())
    {
        modeling.insert(e.attribute(aId).toUInt(), e);
        source.insert(e.attribute(aId).toUInt(), e.attribute(aIdObject).toUInt());
    }
    const auto chain = [&](const QDomElement &nodes, bool closed)
    {
        PiecePath path;
        path.closed = closed;
        for (QDomElement n = nodes.firstChildElement(tagNode); !n.isNull(); n = n.nextSiblingElement(tagNode))
        {
            path.objects.append(source.value(n.attribute(aIdObject).toUInt()));
        }
        return path;
    };
    QVector<PiecePath> paths;
    const QDomElement pieces = draftBlock.firstChildElement(QStringLiteral("pieces"));
    for (QDomElement piece = pieces.firstChildElement(); !piece.isNull(); piece = piece.nextSiblingElement())
    {
        paths.append(chain(piece.firstChildElement(tagNodes), true));
        const QDomElement inner = piece.firstChildElement(QStringLiteral("iPaths"));
        for (QDomElement r = inner.firstChildElement(); !r.isNull(); r = r.nextSiblingElement())
        {
            const QDomElement path = modeling.value(r.attribute(QStringLiteral("path")).toUInt());
            paths.append(chain(path.firstChildElement(tagNodes), false));
        }
    }
    return paths;
}

/**
 * The lines of a block as a net: cut up at every place where they meet or cross, stretches that lie on top of each
 * other being one. It tells which stretches belong to something closed.
 */
class Net
{
public:
    struct Object
    {
        quint32      id{0};
        Edge         edge;
        bool         alive{true};
        bool         locked{false};
        bool         evidence{false};  // a piece has its outline here
        QVector<int> places;           // along the object
        QVector<int> stretches;        // between them
    };
    struct Stretch
    {
        int          a{0};
        int          b{0};
        QPointF      middle;
        qreal        length{0};
        QVector<int> objects;
    };

    Net(const Block &block, const QVector<quint32> &ids, const QVector<QPointF> &marks, qreal tolerance)
        : m_tolerance(tolerance)
    {
        for (quint32 id : ids)
        {
            Object object;
            object.id = id;
            if (block.edge(id, object.edge))
            {
                m_objects.append(object);
            }
        }
        const int count = static_cast<int>(m_objects.size());
        QVector<QVector<qreal>> cuts(count);
        for (int i = 0; i < count; ++i)
        {
            const Edge &a = m_objects.at(i).edge;
            cuts[i] << 0 << a.maxParam;
            const auto cutAt = [&](const QPointF &p)
            {
                qreal away = 0;
                const qreal u = a.nearest(p, &away);
                if (away <= m_tolerance)
                {
                    cuts[i].append(u);
                }
            };
            for (const QPointF &mark : marks)
            {
                cutAt(mark);
            }
            for (int j = 0; j < count; ++j)
            {
                if (j == i)
                {
                    continue;
                }
                const Edge &b = m_objects.at(j).edge;
                cutAt(b.at(0));
                cutAt(b.at(b.maxParam));
                if (j > i)
                {
                    for (const Meeting &meeting : block.meetings(a, b))
                    {
                        cuts[i].append(meeting.ua);
                        cuts[j].append(meeting.ub);
                    }
                }
            }
        }
        for (int i = 0; i < count; ++i)
        {
            cutUp(i, cuts[i]);
        }
        solve();
    }

    QVector<Object>        &objects() { return m_objects; }
    const QVector<Stretch> &stretches() const { return m_stretches; }
    const QVector<bool>    &closed() const { return m_closed; }
    qreal                   tolerance() const { return m_tolerance; }

    /** Looks for closed shapes anew, after lines were taken out or put in. */
    void solve()
    {
        const int places = static_cast<int>(m_places.size());
        QVector<QVector<int>> at(places);
        for (int s = 0; s < m_stretches.size(); ++s)
        {
            if (isAlive(s))
            {
                at[m_stretches.at(s).a].append(s);
                at[m_stretches.at(s).b].append(s);
            }
        }
        // A stretch is part of something closed unless it is the only way between its ends (a bridge).
        m_closed.fill(false, m_stretches.size());
        QVector<int> order(places, -1);
        QVector<int> low(places, 0);
        int counter = 0;
        struct Step
        {
            int place;
            int cameBy;
            int next;
        };
        for (int root = 0; root < places; ++root)
        {
            if (order.at(root) >= 0)
            {
                continue;
            }
            QVector<Step> walk{{root, -1, 0}};
            order[root] = low[root] = counter++;
            while (!walk.isEmpty())
            {
                Step &step = walk.last();
                if (step.next < at.at(step.place).size())
                {
                    const int s = at.at(step.place).at(step.next++);
                    if (s == step.cameBy)
                    {
                        continue;
                    }
                    const Stretch &stretch = m_stretches.at(s);
                    const int other = stretch.a == step.place ? stretch.b : stretch.a;
                    if (order.at(other) < 0)
                    {
                        order[other] = low[other] = counter++;
                        walk.append({other, s, 0});
                    }
                    else
                    {
                        m_closed[s] = true;
                        low[step.place] = qMin(low.at(step.place), order.at(other));
                    }
                    continue;
                }
                const Step done = walk.takeLast();
                if (!walk.isEmpty())
                {
                    const int before = walk.last().place;
                    low[before] = qMin(low.at(before), low.at(done.place));
                    if (low.at(done.place) <= order.at(before))
                    {
                        m_closed[done.cameBy] = true;
                    }
                }
            }
        }
    }

    bool isAlive(int stretch) const
    {
        const QVector<int> &all = m_stretches.at(stretch).objects;
        return std::any_of(all.cbegin(), all.cend(), [this](int o) { return m_objects.at(o).alive; });
    }

    /** True if some part of @p object belongs to something closed. */
    bool isClosed(const Object &object) const
    {
        return std::any_of(object.stretches.cbegin(), object.stretches.cend(),
                           [this](int s) { return m_closed.at(s); });
    }

    /** True if nothing else is at the place @p place. */
    bool isFreeEnd(int place) const
    {
        int count = 0;
        for (int s = 0; s < m_stretches.size(); ++s)
        {
            if ((m_stretches.at(s).a == place || m_stretches.at(s).b == place) && isAlive(s))
            {
                ++count;
            }
        }
        return count <= 1;
    }

    /** The stretches that belonged to something closed according to @p before and do not any more. */
    QVector<int> lost(const QVector<bool> &before) const
    {
        QVector<int> list;
        for (int s = 0; s < m_stretches.size(); ++s)
        {
            if (before.at(s) && !m_closed.at(s) && isAlive(s))
            {
                list.append(s);
            }
        }
        return list;
    }

private:
    qreal            m_tolerance;
    QVector<Object>  m_objects;
    QVector<QPointF> m_places;
    QVector<Stretch> m_stretches;
    QVector<bool>    m_closed;

    int place(const QPointF &p)
    {
        for (int i = 0; i < m_places.size(); ++i)
        {
            if (distance(m_places.at(i), p) <= m_tolerance)
            {
                return i;
            }
        }
        m_places.append(p);
        return static_cast<int>(m_places.size()) - 1;
    }

    void cutUp(int index, QVector<qreal> cuts)
    {
        Object &object = m_objects[index];
        const Edge &edge = object.edge;
        std::sort(cuts.begin(), cuts.end());
        qreal from = cuts.constFirst();
        object.places.append(place(edge.at(from)));
        for (qreal to : qAsConst(cuts))
        {
            const qreal length = edge.lengthAt(to) - edge.lengthAt(from);
            const int here = place(edge.at(to));
            if (here == object.places.constLast() && length <= 3 * m_tolerance)
            {
                continue;
            }
            Stretch stretch;
            stretch.a = object.places.constLast();
            stretch.b = here;
            stretch.middle = edge.at((from + to) / 2);
            stretch.length = length;
            object.stretches.append(add(stretch, index));
            object.places.append(here);
            from = to;
        }
    }

    int add(Stretch &stretch, int object)
    {
        for (int s = 0; s < m_stretches.size(); ++s)
        {
            Stretch &known = m_stretches[s];
            const bool sameEnds = (known.a == stretch.a && known.b == stretch.b)
                                  || (known.a == stretch.b && known.b == stretch.a);
            if (sameEnds
                && m_objects.at(known.objects.constFirst()).edge.roughDistance(stretch.middle) <= m_tolerance
                && m_objects.at(object).edge.roughDistance(known.middle) <= m_tolerance)
            {
                if (!known.objects.contains(object))
                {
                    known.objects.append(object);
                }
                return s;
            }
        }
        stretch.objects = {object};
        m_stretches.append(stretch);
        return static_cast<int>(m_stretches.size()) - 1;
    }
};

/** Decides which lines of a block go by default. */
class Judge
{
public:
    Judge(const QDomElement &draftBlock, const CleanupPlan &plan)
        : m_calculation(draftBlock.firstChildElement(tagCalculation))
        , m_block(m_calculation)
        , m_plan(plan)
        , m_tolerance(placeTolerance * m_block.mm())
    {
        for (QDomElement e = m_calculation.firstChildElement(); !e.isNull(); e = e.nextSiblingElement())
        {
            const quint32 id = e.attribute(aId).toUInt();
            if (!Block::isEdge(e) || plan.lock(id) == CleanupPlan::Lock::Hidden)
            {
                continue;
            }
            const bool visible = Block::isDrawn(e);
            const bool isSolid = e.attribute(e.tagName() == tagLine ? aLineType : aPenStyle, typeSolid) == typeSolid;
            if (visible)
            {
                m_drawn.append(id);
            }
            if (visible && isSolid)
            {
                m_solid.append(id);
            }
        }
        readPieces(draftBlock);
    }

    /** The lines that stay; @p rule gets how the block was read. */
    QSet<quint32> stays(CleanupPlan::Rule &rule)
    {
        QSet<quint32> result;
        for (auto i = m_plan.locks.cbegin(); i != m_plan.locks.cend(); ++i)
        {
            if (m_plan.edges.contains(i.key()))
            {
                result.insert(i.key());
            }
        }
        const auto withLocked = [this](QVector<quint32> ids)
        {
            for (quint32 id : qAsConst(m_drawn))
            {
                if (m_plan.locks.contains(id) && !ids.contains(id))
                {
                    ids.append(id);
                }
            }
            return ids;
        };

        if (!isOutlineOfTheDrawing())
        {
            rule = CleanupPlan::Rule::AllDrawn;
            Net net(m_block, m_drawn, {}, m_tolerance);
            prepare(net);
            dropDoubles(net, true);
            return result + remaining(net, m_drawn);
        }

        QVector<quint32> lines = withLocked(m_solid);
        lines += foldLines(lines);
        Net net(m_block, lines, m_marks, m_tolerance);
        prepare(net);
        const bool closes = std::any_of(net.closed().cbegin(), net.closed().cend(), [](bool on) { return on; });
        const bool complete = net.objects().size() == lines.size(); // an arc of a kind that can't be measured stays
        rule = closes ? CleanupPlan::Rule::Outlines : CleanupPlan::Rule::Solid;
        if (closes && complete)
        {
            dropStray(net);
            dropAcrossDarts(net);
            dropOldSeams(net);
        }
        dropDoubles(net, !closes);
        return result + remaining(net, lines);
    }

private:
    QDomElement        m_calculation;
    Block              m_block;
    const CleanupPlan &m_plan;
    qreal              m_tolerance;
    QVector<quint32>   m_drawn;
    QVector<quint32>   m_solid;
    QVector<QPointF>   m_marks;       // the points of the pieces
    QVector<QPolygonF> m_pieceLines;  // the outlines of the pieces, stretch by stretch
    QVector<QLineF>    m_pieceEdges;  // the straight ones between two points
    QSet<quint32>      m_pieceCurves;

    void readPieces(const QDomElement &draftBlock)
    {
        const QHash<quint32, QPointF> &positions = m_block.positions();
        for (const PiecePath &path : piecePaths(draftBlock))
        {
            const int count = static_cast<int>(path.objects.size());
            for (int i = 0; i < count; ++i)
            {
                const quint32 id = path.objects.at(i);
                if (!positions.contains(id))
                {
                    Edge edge;
                    if (m_block.edge(id, edge))
                    {
                        m_pieceCurves.insert(id);
                        if (path.closed)
                        {
                            m_pieceLines.append(edge.poly);
                        }
                    }
                    continue;
                }
                m_marks.append(positions.value(id));
                const quint32 next = path.objects.at((i + 1) % count);
                if ((i + 1 < count || path.closed) && positions.contains(next) && next != id)
                {
                    const QLineF line(positions.value(id), positions.value(next));
                    m_pieceEdges.append(line);
                    if (path.closed)
                    {
                        m_pieceLines.append(QPolygonF({line.p1(), line.p2()}));
                    }
                }
            }
        }
    }

    /** False if there are hardly any solid lines, or if they are only a part of the drawing (a dart). */
    bool isOutlineOfTheDrawing() const
    {
        if (m_solid.size() < fewSolid)
        {
            return false;
        }
        const auto box = [this](const QVector<quint32> &ids)
        {
            QRectF all;
            for (quint32 id : ids)
            {
                Edge edge;
                if (m_block.edge(id, edge))
                {
                    // Not QRectF::united: it ignores a line that runs straight along an axis.
                    const QRectF b = edge.box;
                    all = all.isNull() ? b.adjusted(-1e-6, -1e-6, 1e-6, 1e-6)
                                       : QRectF(QPointF(qMin(all.left(), b.left()), qMin(all.top(), b.top())),
                                                QPointF(qMax(all.right(), b.right()), qMax(all.bottom(), b.bottom())));
                }
            }
            return all;
        };
        const QRectF drawing = box(m_drawn);
        const QRectF lines = box(m_solid);
        return lines.width() >= solidShare * drawing.width() && lines.height() >= solidShare * drawing.height();
    }

    void prepare(Net &net) const
    {
        for (Net::Object &object : net.objects())
        {
            object.locked = m_plan.locks.contains(object.id);
            object.evidence = m_pieceCurves.contains(object.id);
            for (int s : qAsConst(object.stretches))
            {
                const Net::Stretch &stretch = net.stretches().at(s);
                object.evidence = object.evidence
                                  || std::any_of(m_pieceEdges.cbegin(), m_pieceEdges.cend(), [&](const QLineF &line)
                                     {
                                         const qreal f = footOn(line.p1(), line.p2(), stretch.middle);
                                         return object.edge.kind == Edge::Kind::Line
                                                && distance(line.pointAt(f), stretch.middle) <= net.tolerance()
                                                && isAlong(object.edge, line, net.tolerance());
                                     });
            }
        }
    }

    /** True if the straight @p edge runs in the direction of @p line where they are side by side. */
    static bool isAlong(const Edge &edge, const QLineF &line, qreal tolerance)
    {
        const QPointF p = line.p1();
        const QPointF q = line.p2();
        const QPointF a = edge.nodePos.at(0);
        const QPointF b = edge.nodePos.at(1);
        const qreal span = distance(p, q);
        // How far the ends of the line would be off the edge if that went on.
        const QPointF d = (b - a) / distance(a, b);
        return span > 0 && qAbs(cross(d, p - a)) <= 2 * tolerance && qAbs(cross(d, q - a)) <= 2 * tolerance;
    }

    static QSet<quint32> remaining(Net &net, const QVector<quint32> &asked)
    {
        QSet<quint32> ids(asked.cbegin(), asked.cend());
        for (const Net::Object &object : net.objects())
        {
            if (!object.alive)
            {
                ids.remove(object.id);
            }
        }
        return ids; // what could not be measured stays
    }

    /**
     * Outlines that are not solid all round: a dashed line (the fold at the centre) that joins two free ends of the
     * solid lines @p lines and closes something that was open.
     */
    QVector<quint32> foldLines(const QVector<quint32> &lines) const
    {
        QVector<quint32> found;
        for (quint32 id : m_drawn)
        {
            if (lines.contains(id))
            {
                continue;
            }
            // Most lines are ruled out by this alone; the net is only built for the others.
            Edge edge;
            if (!m_block.edge(id, edge))
            {
                continue;
            }
            int ends = 0;
            for (quint32 other : lines)
            {
                Edge o;
                if (m_block.edge(other, o))
                {
                    ends += edge.roughDistance(o.at(0)) <= m_tolerance;
                    ends += edge.roughDistance(o.at(o.maxParam)) <= m_tolerance;
                }
            }
            if (ends < 2)
            {
                continue;
            }
            Net net(m_block, lines + QVector<quint32>{id}, {}, m_tolerance);
            Net::Object &added = net.objects().last();
            if (added.id != id)
            {
                continue;
            }
            const QVector<int> places = added.places;
            added.alive = false;
            net.solve();
            int freeEnds = 0;
            for (int place : places)
            {
                const bool isEnd = std::any_of(net.objects().cbegin(), net.objects().cend(), [&](const Net::Object &o)
                {
                    return o.id != id && !o.stretches.isEmpty() && !net.isClosed(o)
                           && (o.places.constFirst() == place || o.places.constLast() == place);
                });
                freeEnds += isEnd && net.isFreeEnd(place);
            }
            if (freeEnds >= 2)
            {
                found.append(id);
            }
        }
        return found;
    }

    /** Takes @p object out if @p allowed says so after a look at what is not closed any more then. */
    static bool tryDrop(Net &net, Net::Object &object, const std::function<bool(const QVector<int> &lost)> &allowed)
    {
        const QVector<bool> before = net.closed();
        object.alive = false;
        net.solve();
        if (allowed(net.lost(before)))
        {
            return true;
        }
        object.alive = true;
        net.solve();
        return false;
    }

    static bool nothingLost(const QVector<int> &lost) { return lost.isEmpty(); }

    /** Solid straight lines with both ends free that no outline needs: loose ones inside, ones that run across. */
    static void dropStray(Net &net)
    {
        for (Net::Object &object : net.objects())
        {
            if (object.locked || object.evidence || object.edge.kind != Edge::Kind::Line || object.places.size() < 2
                || !net.isFreeEnd(object.places.constFirst()) || !net.isFreeEnd(object.places.constLast()))
            {
                continue;
            }
            if (!net.isClosed(object) && !isInside(net, object))
            {
                continue;
            }
            tryDrop(net, object, nothingLost);
        }
    }

    /** True if @p object lies within the box of the closed lines: not a part of its own beside them. */
    static bool isInside(Net &net, const Net::Object &object)
    {
        QPolygonF all;
        for (const Net::Object &other : net.objects())
        {
            if (other.alive && other.id != object.id && net.isClosed(other))
            {
                all << other.edge.box.topLeft() << other.edge.box.bottomRight();
            }
        }
        const QRectF box = all.boundingRect();
        return box.contains(object.edge.at(0)) && box.contains(object.edge.at(1));
    }

    /** Solid straight lines that run through an open dart: the old edge the dart was set into. */
    static void dropAcrossDarts(Net &net)
    {
        struct Leg
        {
            int   object;
            int   tip;
            int   end;
            qreal angle;
        };
        QVector<Leg> legs;
        QVector<Net::Object> &objects = net.objects();
        for (int i = 0; i < objects.size(); ++i)
        {
            const Net::Object &object = objects.at(i);
            if (object.alive && object.edge.kind == Edge::Kind::Line && object.places.size() >= 2)
            {
                const qreal angle = QLineF(object.edge.at(0), object.edge.at(1)).angle();
                legs.append({i, object.places.constFirst(), object.places.constLast(), angle});
                legs.append({i, object.places.constLast(), object.places.constFirst(), norm360(angle + 180)});
            }
        }
        const auto runsThrough = [&objects](const Net::Object &line, int leg)
        {
            const QVector<int> &places = objects.at(leg).places;
            return std::any_of(line.places.cbegin() + 1, line.places.cend() - 1, [&places](int place)
            {
                return place != places.constFirst() && place != places.constLast() && places.contains(place);
            });
        };
        for (int i = 0; i < objects.size(); ++i)
        {
            Net::Object &line = objects[i];
            if (line.locked || line.evidence || line.edge.kind != Edge::Kind::Line || line.places.size() < 4)
            {
                continue;
            }
            bool across = false;
            for (int a = 0; a < legs.size() && !across; ++a)
            {
                for (int b = a + 1; b < legs.size() && !across; ++b)
                {
                    const Leg &one = legs.at(a);
                    const Leg &two = legs.at(b);
                    across = one.object != i && two.object != i && one.object != two.object && one.tip == two.tip
                             && one.end != two.end && qAbs(turn(one.angle, two.angle)) <= widestDart
                             && objects.at(one.object).alive && objects.at(two.object).alive
                             && runsThrough(line, one.object) && runsThrough(line, two.object);
                }
            }
            if (across)
            {
                tryDrop(net, line, nothingLost);
            }
        }
    }

    /**
     * Where pieces show the seam, a solid line that runs beside it is its old position (a moved shoulder seam). It
     * goes if nothing but the short stretches that joined the two is left open.
     */
    void dropOldSeams(Net &net) const
    {
        if (m_pieceLines.isEmpty())
        {
            return;
        }
        const qreal reach = oldSeamReach * m_block.mm();
        const auto away = [this](const QPointF &p)
        {
            qreal best = -1;
            for (const QPolygonF &line : m_pieceLines)
            {
                for (int k = 1; k < line.size(); ++k)
                {
                    const qreal f = footOn(line.at(k - 1), line.at(k), p);
                    const qreal d = distance(p, line.at(k - 1) + (line.at(k) - line.at(k - 1)) * f);
                    best = best < 0 ? d : qMin(best, d);
                }
            }
            return best;
        };
        for (Net::Object &object : net.objects())
        {
            if (!object.alive || object.locked || object.evidence)
            {
                continue;
            }
            bool beside = true;
            const int steps = 24;
            for (int k = 0; k <= steps && beside; ++k)
            {
                beside = away(object.edge.at(object.edge.maxParam * k / steps)) <= reach;
            }
            if (!beside)
            {
                continue;
            }
            tryDrop(net, object, [&net, reach](const QVector<int> &lost)
            {
                return std::all_of(lost.cbegin(), lost.cend(), [&net, reach](int s)
                {
                    const Net::Stretch &stretch = net.stretches().at(s);
                    if (stretch.length > reach)
                    {
                        return false;
                    }
                    return std::all_of(stretch.objects.cbegin(), stretch.objects.cend(), [&net](int o)
                    {
                        const Net::Object &other = net.objects().at(o);
                        return !other.alive || net.isClosed(other);
                    });
                });
            });
        }
    }

    /**
     * Of lines on top of each other one stays. First those go that stick out with a free end; then the shorter ones,
     * unless another line ends where they end.
     * @p everything: the free ends count, too (nothing is closed anyway).
     */
    static void dropDoubles(Net &net, bool everything)
    {
        QVector<Net::Object> &objects = net.objects();
        const auto counts = [&net, everything](const Net::Object &object, int s)
        {
            return everything || net.closed().at(s) || !net.isClosed(object);
        };
        const auto othersAt = [&net, &objects](int s, int self)
        {
            QVector<int> list;
            for (int o : net.stretches().at(s).objects)
            {
                if (o != self && objects.at(o).alive)
                {
                    list.append(o);
                }
            }
            return list;
        };
        QVector<int> order;
        QHash<int, bool> sticksOut;
        for (int i = 0; i < objects.size(); ++i)
        {
            const Net::Object &object = objects.at(i);
            if (!object.alive || object.locked || object.stretches.isEmpty())
            {
                continue;
            }
            order.append(i);
            sticksOut.insert(i, std::any_of(object.stretches.cbegin(), object.stretches.cend(),
                                            [&](int s) { return !counts(object, s); }));
        }
        std::stable_sort(order.begin(), order.end(), [&](int a, int b)
        {
            if (sticksOut.value(a) != sticksOut.value(b))
            {
                return sticksOut.value(a);
            }
            const qreal la = objects.at(a).edge.length.constLast();
            const qreal lb = objects.at(b).edge.length.constLast();
            // Of two that are the same the older one stays.
            return qAbs(la - lb) > net.tolerance() ? la < lb : a > b;
        });
        for (int i : qAsConst(order))
        {
            Net::Object &object = objects[i];
            QSet<int> covering;
            bool covered = true;
            for (int s : qAsConst(object.stretches))
            {
                if (!counts(object, s))
                {
                    continue;
                }
                const QVector<int> others = othersAt(s, i);
                covered = covered && !others.isEmpty();
                covering.unite(QSet<int>(others.cbegin(), others.cend()));
            }
            if (!covered)
            {
                continue;
            }
            bool needed = false;
            for (int place : {object.places.constFirst(), object.places.constLast()})
            {
                if (sticksOut.value(i))
                {
                    break;
                }
                const auto endsAt = [place](const Net::Object &o)
                {
                    return !o.places.isEmpty() && (o.places.constFirst() == place || o.places.constLast() == place);
                };
                // Where the line underneath ends as well, nothing changes for a third one that ends there.
                const bool coverEnds = std::any_of(covering.cbegin(), covering.cend(),
                                                   [&](int o) { return endsAt(objects.at(o)); });
                for (int o = 0; o < objects.size() && !coverEnds; ++o)
                {
                    needed = needed || (o != i && objects.at(o).alive && endsAt(objects.at(o)));
                }
            }
            if (!needed)
            {
                object.alive = false;
                net.solve();
            }
        }
    }
};
} // namespace

//---------------------------------------------------------------------------------------------------------------------
QVector<quint32> CleanupPlan::goingEdges() const
{
    QVector<quint32> ids;
    for (auto i = edges.cbegin(); i != edges.cend(); ++i)
    {
        if (i.value().goes)
        {
            ids.append(i.key());
        }
    }
    return ids;
}

//---------------------------------------------------------------------------------------------------------------------
QVector<quint32> CleanupPlan::goingPoints() const
{
    QSet<quint32> needed;
    for (const Edge &edge : edges)
    {
        if (!edge.goes)
        {
            needed.unite(QSet<quint32>(edge.points.cbegin(), edge.points.cend()));
        }
    }
    QVector<quint32> ids;
    for (auto i = points.cbegin(); i != points.cend(); ++i)
    {
        if (!i.value().kept && !needed.contains(i.key()) && !locks.contains(i.key()))
        {
            ids.append(i.key());
        }
    }
    if (ids.size() == points.size())
    {
        ids.removeOne(firstPoint); // a draft block has at least one point
    }
    return ids;
}

//---------------------------------------------------------------------------------------------------------------------
QSet<quint32> CleanupPlan::going() const
{
    const QVector<quint32> lines = goingEdges();
    const QVector<quint32> loose = goingPoints();
    QSet<quint32> ids(lines.cbegin(), lines.cend());
    ids.unite(QSet<quint32>(loose.cbegin(), loose.cend()));
    return ids;
}

//---------------------------------------------------------------------------------------------------------------------
bool CleanupPlan::toggle(quint32 id, QString *message)
{
    const auto stays = [message](const QString &text)
    {
        if (message != nullptr)
        {
            *message = text;
        }
        return false;
    };
    switch (lock(id))
    {
        case Lock::Piece:
            return stays(tr("This stays: a pattern piece uses it."));
        case Lock::OtherBlock:
            return stays(tr("This stays: another draft block uses it."));
        case Lock::Formula:
            return stays(tr("This stays: a formula uses it."));
        case Lock::Hidden:
            return stays(tr("This stays: it is in a hidden group."));
        case Lock::None:
        default:
            break;
    }
    if (edges.contains(id))
    {
        Edge &edge = edges[id];
        edge.goes = !edge.goes;
        return true;
    }
    if (points.contains(id))
    {
        Point &point = points[id];
        if (point.kept || goingPoints().contains(id))
        {
            point.kept = !point.kept;
            return true;
        }
        return stays(tr("This point stays as long as a line or curve that stays hangs on it."));
    }
    return false;
}

//---------------------------------------------------------------------------------------------------------------------
quint32 CleanupPlan::pick(const QPointF &pos, qreal radius) const
{
    const auto lineDistance = [](const QPolygonF &line, const QPointF &p)
    {
        qreal best = -1;
        for (int k = 1; k < line.size(); ++k)
        {
            const qreal f = footOn(line.at(k - 1), line.at(k), p);
            const qreal d = distance(p, line.at(k - 1) + (line.at(k) - line.at(k - 1)) * f);
            best = best < 0 ? d : qMin(best, d);
        }
        return best;
    };

    quint32 nearestPoint = 0;
    qreal pointAway = radius;
    for (auto i = points.cbegin(); i != points.cend(); ++i)
    {
        const qreal d = distance(i.value().pos, pos);
        if (lock(i.key()) != Lock::Hidden && d <= pointAway)
        {
            pointAway = d;
            nearestPoint = i.key();
        }
    }
    bool hasLine = false; // a drawn line ends at the point: the click means the line
    quint32 nearestEdge = 0;
    qreal edgeAway = radius;
    const qreal same = radius / 50; // lines on top of each other
    for (auto i = edges.cbegin(); i != edges.cend(); ++i)
    {
        const Edge &edge = i.value();
        if (!edge.drawn || lock(i.key()) == Lock::Hidden || edge.outline.isEmpty())
        {
            continue;
        }
        hasLine = hasLine || edge.points.contains(nearestPoint);
        const qreal d = lineDistance(edge.outline, pos);
        if (d > radius)
        {
            continue;
        }
        const bool closer = nearestEdge == 0 || d < edgeAway - same;
        const bool tie = !closer && d <= edgeAway + same;
        const bool better = tie && ((edges.value(nearestEdge).suggested && !edge.suggested)
                                    || (edges.value(nearestEdge).suggested == edge.suggested && i.key() < nearestEdge));
        if (closer || better)
        {
            nearestEdge = i.key();
            edgeAway = d;
        }
    }
    // A mark of its own on a line is meant when the click is really on it.
    if (nearestPoint != 0 && !hasLine && (nearestEdge == 0 || pointAway <= radius / 2))
    {
        return nearestPoint;
    }
    return nearestEdge != 0 ? nearestEdge : nearestPoint;
}

//---------------------------------------------------------------------------------------------------------------------
QVector<QPolygonF> CleanupPlan::uncovered(quint32 id, qreal tolerance) const
{
    const QPolygonF line = edges.value(id).outline;
    if (line.size() < 2)
    {
        return {};
    }
    const QRectF box = line.boundingRect().adjusted(-tolerance, -tolerance, tolerance, tolerance);
    QVector<QPolygonF> cover;
    for (auto i = edges.cbegin(); i != edges.cend(); ++i)
    {
        const Edge &other = i.value();
        if (i.key() == id || other.goes || !other.drawn || lock(i.key()) == Lock::Hidden || other.outline.size() < 2)
        {
            continue;
        }
        const QRectF b = other.outline.boundingRect().adjusted(-tolerance, -tolerance, tolerance, tolerance);
        if (b.intersects(box))
        {
            cover.append(other.outline);
        }
    }
    const auto isCovered = [&cover, tolerance](const QPointF &a, const QPointF &b)
    {
        // Both ends of the short stretch: a line that only crosses here does not cover it.
        for (const QPolygonF &other : cover)
        {
            for (int k = 1; k < other.size(); ++k)
            {
                const QPointF p = other.at(k - 1);
                const QPointF q = other.at(k);
                if (distance(a, p + (q - p) * footOn(p, q, a)) <= tolerance
                    && distance((a + b) / 2, p + (q - p) * footOn(p, q, (a + b) / 2)) <= tolerance
                    && qAbs(cross((q - p) / qMax(1e-12, distance(p, q)), b - a)) <= tolerance)
                {
                    return true;
                }
            }
        }
        return false;
    };
    qreal length = 0;
    for (int k = 1; k < line.size(); ++k)
    {
        length += distance(line.at(k - 1), line.at(k));
    }
    const qreal step = qMax(length / 400, 10 * tolerance);
    QVector<QPolygonF> parts;
    QPolygonF part;
    for (int k = 1; k < line.size(); ++k)
    {
        const QPointF from = line.at(k - 1);
        const QPointF to = line.at(k);
        const int pieces = qMax(1, qCeil(distance(from, to) / step));
        for (int n = 0; n < pieces; ++n)
        {
            const QPointF a = from + (to - from) * n / pieces;
            const QPointF b = from + (to - from) * (n + 1) / pieces;
            if (isCovered(a, b))
            {
                if (!part.isEmpty())
                {
                    parts.append(part);
                    part.clear();
                }
                continue;
            }
            if (part.isEmpty())
            {
                part << a;
            }
            part << b;
        }
    }
    if (!part.isEmpty())
    {
        parts.append(part);
    }
    return parts;
}

//---------------------------------------------------------------------------------------------------------------------
QHash<quint32, CleanupPlan::Lock> BlockCleanup::locked(const QDomElement &draftBlock)
{
    using Lock = CleanupPlan::Lock;
    const QDomElement root = draftBlock.ownerDocument().documentElement();
    const QDomElement calculation = draftBlock.firstChildElement(tagCalculation);

    QSet<quint32> own;
    QHash<quint32, QString> names;
    for (QDomElement e = calculation.firstChildElement(); !e.isNull(); e = e.nextSiblingElement())
    {
        own.insert(e.attribute(aId).toUInt());
        names.insert(e.attribute(aId).toUInt(), e.attribute(aName));
    }

    QHash<quint32, Lock> locks;
    const auto add = [&locks, &own](const QSet<quint32> &ids, Lock why)
    {
        for (quint32 id : ids)
        {
            if (own.contains(id) && !locks.contains(id))
            {
                locks.insert(id, why);
            }
        }
    };
    for (QDomElement part = draftBlock.firstChildElement(); !part.isNull(); part = part.nextSiblingElement())
    {
        if (part.tagName() != tagCalculation && part.tagName() != tagGroups)
        {
            add(idsIn(part), Lock::Piece);
        }
    }
    for (QDomElement other = root.firstChildElement(); !other.isNull(); other = other.nextSiblingElement())
    {
        if (other != draftBlock)
        {
            add(idsIn(other), Lock::OtherBlock);
        }
    }

    const QStringList inFormulas = namesInFormulas(root);
    for (QDomElement e = calculation.firstChildElement(); !e.isNull() && !inFormulas.isEmpty();
         e = e.nextSiblingElement())
    {
        if (!Block::isEdge(e))
        {
            continue;
        }
        const QVector<quint32> hangsOn = pointsOf(e);
        if (hangsOn.isEmpty())
        {
            continue;
        }
        const QString first = names.value(hangsOn.constFirst());
        const QString ends = first + QLatin1Char('_') + names.value(hangsOn.constLast());
        const QString key = isArc(e) ? QStringLiteral("Arc_") + first
                                     : (e.tagName() == tagLine ? QStringLiteral("Line_") : QStringLiteral("Spl_")) + ends;
        // A path carries the names of all its points or only of its ends, by the version that wrote the formula.
        QString all = QStringLiteral("Spl");
        for (quint32 id : hangsOn)
        {
            all += QLatin1Char('_') + names.value(id);
        }
        if (isNamed(inFormulas, key) || (isCurve(e) && (isNamed(inFormulas, all)
                                                        || isNamed(inFormulas, QStringLiteral("SplPath_") + ends))))
        {
            add({e.attribute(aId).toUInt()}, Lock::Formula);
        }
    }
    add(hiddenIds(draftBlock), Lock::Hidden);
    return locks;
}

//---------------------------------------------------------------------------------------------------------------------
CleanupPlan BlockCleanup::analyse(const QDomElement &draftBlock)
{
    CleanupPlan plan;
    const QDomElement calculation = draftBlock.firstChildElement(tagCalculation);
    if (calculation.isNull())
    {
        return plan;
    }
    plan.locks = locked(draftBlock);
    const Block block(calculation);
    for (QDomElement e = calculation.firstChildElement(); !e.isNull(); e = e.nextSiblingElement())
    {
        const quint32 id = e.attribute(aId).toUInt();
        if (e.tagName() == tagPoint)
        {
            CleanupPlan::Point point;
            point.pos = block.positions().value(id);
            plan.points.insert(id, point);
            plan.firstPoint = plan.firstPoint == 0 ? id : plan.firstPoint;
        }
        else if (Block::isEdge(e))
        {
            CleanupPlan::Edge edge;
            Edge measured;
            if (block.edge(id, measured))
            {
                edge.outline = measured.poly;
            }
            edge.points = pointsOf(e);
            edge.drawn = Block::isDrawn(e);
            plan.edges.insert(id, edge);
        }
    }

    QSet<quint32> stays = Judge(draftBlock, plan).stays(plan.rule);
    // What a step left for the pattern folder is no construction line.
    const QStringList folder{PivotCut::groupRotated(), PivotCut::groupScissors(), PivotCut::groupOldPosition(),
                             PivotCut::groupPivot(), PivotCut::groupArea()};
    const QDomElement groups = draftBlock.firstChildElement(tagGroups);
    for (QDomElement g = groups.firstChildElement(tagGroup); !g.isNull(); g = g.nextSiblingElement(tagGroup))
    {
        // The rotated part is the outline itself: it is judged like the rest of the block.
        if (!folder.contains(g.attribute(aName)) || g.attribute(aName) == PivotCut::groupRotated())
        {
            continue;
        }
        for (QDomElement item = g.firstChildElement(tagItem); !item.isNull(); item = item.nextSiblingElement(tagItem))
        {
            const quint32 id = item.attribute(aObject).toUInt();
            stays.insert(id);
            if (plan.points.contains(id))
            {
                plan.points[id].kept = true;
            }
        }
    }
    for (auto i = plan.edges.begin(); i != plan.edges.end(); ++i)
    {
        i.value().suggested = !stays.contains(i.key());
        i.value().goes = i.value().suggested;
    }
    return plan;
}

//---------------------------------------------------------------------------------------------------------------------
bool BlockCleanup::apply(QDomElement &draftBlock, const QSet<quint32> &going, QString *error)
{
    QDomElement calculation = draftBlock.firstChildElement(tagCalculation);
    QVector<QDomElement> doomed;
    QSet<quint32> needed;
    int remains = 0;
    for (QDomElement part = draftBlock.firstChildElement(); !part.isNull(); part = part.nextSiblingElement())
    {
        if (part.tagName() == tagCalculation)
        {
            for (QDomElement e = part.firstChildElement(); !e.isNull(); e = e.nextSiblingElement())
            {
                if (going.contains(e.attribute(aId).toUInt()))
                {
                    doomed.append(e);
                    continue;
                }
                ++remains;
                needed.unite(idsIn(e));
            }
        }
        else if (part.tagName() != tagGroups)
        {
            needed.unite(idsIn(part));
        }
    }
    for (quint32 id : going)
    {
        if (needed.contains(id) || remains == 0)
        {
            if (error != nullptr)
            {
                *error = tr("The object %1 is still used and can't be removed.").arg(id);
            }
            return false;
        }
    }

    const auto remove = [](const QDomElement &e)
    {
        // The line break before it goes too, so no empty lines are left.
        QDomNode parent = e.parentNode();
        const QDomNode before = e.previousSibling();
        if (before.isText() && before.nodeValue().trimmed().isEmpty())
        {
            parent.removeChild(before);
        }
        parent.removeChild(e);
    };
    for (const QDomElement &e : qAsConst(doomed))
    {
        remove(e);
    }
    const QDomElement groups = draftBlock.firstChildElement(tagGroups);
    QDomElement next;
    for (QDomElement g = groups.firstChildElement(tagGroup); !g.isNull(); g = next)
    {
        next = g.nextSiblingElement(tagGroup);
        bool changed = false;
        QDomElement nextItem;
        for (QDomElement item = g.firstChildElement(tagItem); !item.isNull(); item = nextItem)
        {
            nextItem = item.nextSiblingElement(tagItem);
            if (going.contains(item.attribute(aObject).toUInt()) || going.contains(item.attribute(aTool).toUInt()))
            {
                remove(item);
                changed = true;
            }
        }
        if (changed && g.firstChildElement(tagItem).isNull())
        {
            remove(g);
        }
    }
    return true;
}
