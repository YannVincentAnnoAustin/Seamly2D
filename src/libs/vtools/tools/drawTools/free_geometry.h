/******************************************************************************
 *   @file   free_geometry.h
 **  @brief  Reading and writing the objects of a free draft block on the DOM: shared by the tools that model on it.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#ifndef FREE_GEOMETRY_H
#define FREE_GEOMETRY_H

#include <QDomDocument>
#include <QDomElement>
#include <QLineF>
#include <QPointF>
#include <QString>
#include <QVector>
#include <QtMath>

#include <cmath>

/**
 * Names of the file format and small helpers for free points, lines, splines and arcs. Positions are pattern units,
 * angles are those of the pattern file and of QLineF: 0 = +x, counter-clockwise on screen, y grows downwards.
 */
namespace FreeGeo
{
inline const QString tagPoint     = QStringLiteral("point");
inline const QString tagLine      = QStringLiteral("line");
inline const QString tagSpline    = QStringLiteral("spline");
inline const QString tagArc       = QStringLiteral("arc");
inline const QString tagElArc     = QStringLiteral("elArc");
inline const QString tagPathPoint = QStringLiteral("pathPoint");
inline const QString tagGroups    = QStringLiteral("groups");
inline const QString tagGroup     = QStringLiteral("group");
inline const QString tagItem      = QStringLiteral("item");

inline const QString aId          = QStringLiteral("id");
inline const QString aType        = QStringLiteral("type");
inline const QString aName        = QStringLiteral("name");
inline const QString aMx          = QStringLiteral("mx");
inline const QString aMy          = QStringLiteral("my");
inline const QString aShowName    = QStringLiteral("showPointName");
inline const QString aX           = QStringLiteral("x");
inline const QString aY           = QStringLiteral("y");
inline const QString aFirstPoint  = QStringLiteral("firstPoint");
inline const QString aSecondPoint = QStringLiteral("secondPoint");
inline const QString aPoint1      = QStringLiteral("point1");
inline const QString aPoint4      = QStringLiteral("point4");
inline const QString aPSpline     = QStringLiteral("pSpline");
inline const QString aAngle1      = QStringLiteral("angle1");
inline const QString aAngle2      = QStringLiteral("angle2");
inline const QString aLength1     = QStringLiteral("length1");
inline const QString aLength2     = QStringLiteral("length2");
inline const QString aCenter      = QStringLiteral("center");
inline const QString aRadius      = QStringLiteral("radius");
inline const QString aRotation    = QStringLiteral("rotationAngle");
inline const QString aLineType    = QStringLiteral("lineType");
inline const QString aLineWeight  = QStringLiteral("lineWeight");
inline const QString aLineColor   = QStringLiteral("lineColor");
inline const QString aObject      = QStringLiteral("object");
inline const QString aTool        = QStringLiteral("tool");
inline const QString aVisible     = QStringLiteral("visible");

inline const QString typeSingle = QStringLiteral("single");
inline const QString typeSimple = QStringLiteral("simple");

inline QString number(qreal value)
{
    QString text = QString::number(value, 'f', 6);
    if (text.contains(QLatin1Char('.')))
    {
        while (text.endsWith(QLatin1Char('0')))
        {
            text.chop(1);
        }
        if (text.endsWith(QLatin1Char('.')))
        {
            text.chop(1);
        }
    }
    return text == QLatin1String("-0") ? QStringLiteral("0") : text;
}

inline qreal norm360(qreal angle)
{
    angle = std::fmod(angle, 360.0);
    return angle < 0 ? angle + 360.0 : angle;
}

/** The turn from @p from to @p to, in (-180, 180]. */
inline qreal turn(qreal from, qreal to)
{
    const qreal d = norm360(to - from);
    return d > 180.0 ? d - 360.0 : d;
}

inline QPointF polar(const QPointF &from, qreal length, qreal angle)
{
    return from + QLineF::fromPolar(length, angle).p2();
}

inline QPointF rotatedAround(const QPointF &pivot, const QPointF &p, qreal angle)
{
    QLineF line(pivot, p);
    if (line.length() <= 0)
    {
        return p;
    }
    line.setAngle(line.angle() + angle);
    return line.p2();
}

/** Millimetres of the pattern's unit: the tolerances are meant in millimetres. */
inline qreal unitsPerMm(const QDomElement &element)
{
    const QString unit = element.ownerDocument().documentElement().firstChildElement(QStringLiteral("unit")).text();
    if (unit == QLatin1String("mm"))
    {
        return 1.0;
    }
    if (unit == QLatin1String("inch"))
    {
        return 1.0 / 25.4;
    }
    return 0.1;
}

struct Bezier
{
    QPointF p1, p2, p3, p4;

    QPointF at(qreal t) const
    {
        const qreal u = 1 - t;
        return u * u * u * p1 + 3 * u * u * t * p2 + 3 * u * t * t * p3 + t * t * t * p4;
    }

    /** De Casteljau. */
    void split(qreal t, Bezier &first, Bezier &second) const
    {
        const QPointF p12 = p1 + (p2 - p1) * t;
        const QPointF p23 = p2 + (p3 - p2) * t;
        const QPointF p34 = p3 + (p4 - p3) * t;
        const QPointF p123 = p12 + (p23 - p12) * t;
        const QPointF p234 = p23 + (p34 - p23) * t;
        const QPointF mid = p123 + (p234 - p123) * t;
        first = {p1, p12, p123, mid};
        second = {mid, p234, p34, p4};
    }
};

/** A node of a curve: the point and its two handles (1 towards the previous node, 2 towards the next one). */
struct Node
{
    quint32 id{0};
    qreal   a1{0};
    qreal   a2{0};
    qreal   l1{0};
    qreal   l2{0};
};

inline bool isCurve(const QDomElement &e)
{
    return e.tagName() == tagSpline;
}

inline bool isPath(const QDomElement &e)
{
    return e.tagName() == tagSpline && !e.hasAttribute(aPoint1);
}

inline bool isArc(const QDomElement &e)
{
    return e.tagName() == tagArc || e.tagName() == tagElArc;
}

/** An arc given by its two angles: the kind that can be split and whose place is known. */
inline bool isPlainArc(const QDomElement &e)
{
    return e.tagName() == tagArc && e.hasAttribute(aAngle2) && e.hasAttribute(aRadius);
}

inline QVector<Node> readNodes(const QDomElement &e)
{
    QVector<Node> nodes;
    if (!isPath(e))
    {
        Node first;
        first.id = e.attribute(aPoint1).toUInt();
        first.a2 = e.attribute(aAngle1).toDouble();
        first.l2 = e.attribute(aLength1).toDouble();
        first.a1 = norm360(first.a2 + 180);
        Node last;
        last.id = e.attribute(aPoint4).toUInt();
        last.a1 = e.attribute(aAngle2).toDouble();
        last.l1 = e.attribute(aLength2).toDouble();
        last.a2 = norm360(last.a1 + 180);
        nodes = {first, last};
        return nodes;
    }
    for (QDomElement c = e.firstChildElement(tagPathPoint); !c.isNull(); c = c.nextSiblingElement(tagPathPoint))
    {
        Node node;
        node.id = c.attribute(aPSpline).toUInt();
        node.a1 = c.attribute(aAngle1).toDouble();
        node.a2 = c.attribute(aAngle2).toDouble();
        node.l1 = c.attribute(aLength1).toDouble();
        node.l2 = c.attribute(aLength2).toDouble();
        nodes.append(node);
    }
    return nodes;
}

/** Writes @p nodes into @p e, which keeps its kind (a simple spline takes exactly two nodes). */
inline void writeNodes(QDomElement &e, const QVector<Node> &nodes)
{
    if (!isPath(e))
    {
        e.setAttribute(aPoint1, QString::number(nodes.first().id));
        e.setAttribute(aPoint4, QString::number(nodes.last().id));
        e.setAttribute(aAngle1, number(nodes.first().a2));
        e.setAttribute(aLength1, number(nodes.first().l2));
        e.setAttribute(aAngle2, number(nodes.last().a1));
        e.setAttribute(aLength2, number(nodes.last().l1));
        return;
    }
    QDomDocument doc = e.ownerDocument();
    while (!e.firstChild().isNull())
    {
        e.removeChild(e.firstChild());
    }
    for (const Node &node : nodes)
    {
        QDomElement child = doc.createElement(tagPathPoint);
        child.setAttribute(aPSpline, QString::number(node.id));
        child.setAttribute(aAngle1, number(node.a1));
        child.setAttribute(aAngle2, number(node.a2));
        child.setAttribute(aLength1, number(node.l1));
        child.setAttribute(aLength2, number(node.l2));
        e.appendChild(child);
    }
}

/** The ids of the points @p e hangs on (not the centre of an arc). */
inline QVector<quint32> endIds(const QDomElement &e)
{
    QVector<quint32> ids;
    if (e.tagName() == tagLine)
    {
        ids = {e.attribute(aFirstPoint).toUInt(), e.attribute(aSecondPoint).toUInt()};
    }
    else if (isCurve(e))
    {
        for (const Node &node : readNodes(e))
        {
            ids.append(node.id);
        }
    }
    return ids;
}
/** The parameter of the place on @p b nearest to @p p; returns the distance. */
inline qreal nearestOn(const Bezier &b, const QPointF &p, qreal &t)
{
    const int steps = 64;
    qreal best = -1;
    int bestStep = 0;
    for (int k = 0; k <= steps; ++k)
    {
        const qreal d = QLineF(b.at(static_cast<qreal>(k) / steps), p).length();
        if (best < 0 || d < best)
        {
            best = d;
            bestStep = k;
        }
    }
    qreal lo = qMax(0.0, (bestStep - 1.0) / steps);
    qreal hi = qMin(1.0, (bestStep + 1.0) / steps);
    for (int i = 0; i < 60; ++i)
    {
        const qreal m1 = lo + (hi - lo) / 3;
        const qreal m2 = hi - (hi - lo) / 3;
        if (QLineF(b.at(m1), p).length() < QLineF(b.at(m2), p).length())
        {
            hi = m2;
        }
        else
        {
            lo = m1;
        }
    }
    t = (lo + hi) / 2;
    return QLineF(b.at(t), p).length();
}

/**
 * Splits the curve @p whole between the nodes @p before and @p after at @p t (de Casteljau): shortens the handles of
 * the two nodes and gives the node in between its handles. The ids are left alone.
 */
inline void splitSegment(const Bezier &whole, qreal t, Node &before, Node &middle, Node &after)
{
    Bezier a;
    Bezier b;
    whole.split(t, a, b);
    before.l2 = QLineF(a.p1, a.p2).length();
    after.l1 = QLineF(b.p4, b.p3).length();
    middle.l1 = QLineF(a.p4, a.p3).length();
    middle.l2 = QLineF(b.p1, b.p2).length();
    // A handle of no length has no direction of its own: it takes the one of the curve there.
    const QLineF tangent(a.p3, b.p2);
    middle.a1 = middle.l1 > 1e-9 ? QLineF(a.p4, a.p3).angle() : norm360(tangent.angle() + 180);
    middle.a2 = middle.l2 > 1e-9 ? QLineF(b.p1, b.p2).angle() : tangent.angle();
}

/** The sweep of a plain arc in degrees, counter-clockwise from angle1 to angle2; a full circle is 360. */
inline qreal arcSweep(const QDomElement &e)
{
    const qreal sweep = norm360(e.attribute(aAngle2).toDouble() - e.attribute(aAngle1).toDouble());
    return sweep <= 0 ? 360.0 : sweep;
}
} // namespace FreeGeo

#endif // FREE_GEOMETRY_H
