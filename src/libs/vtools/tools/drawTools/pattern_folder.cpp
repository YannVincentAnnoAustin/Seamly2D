/******************************************************************************
 *   @file   pattern_folder.cpp
 **  @brief  The pattern folder ("Schnitt-Mappe"): every draft block as one sheet, and the Illustrator script for it.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#include "pattern_folder.h"

#include <QColor>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineF>
#include <QRectF>
#include <QSet>
#include <QTransform>
#include <QtMath>

#include <algorithm>

#include "pivot_cut.h"
#include "toolpoint/free_point.h"

namespace
{
const QString tagPoint       = QStringLiteral("point");
const QString tagLine        = QStringLiteral("line");
const QString tagSpline      = QStringLiteral("spline");
const QString tagArc         = QStringLiteral("arc");
const QString tagElArc       = QStringLiteral("elArc");
const QString tagPathPoint   = QStringLiteral("pathPoint");
const QString tagGroups      = QStringLiteral("groups");
const QString tagGroup       = QStringLiteral("group");
const QString tagItem        = QStringLiteral("item");
const QString tagCalculation = QStringLiteral("calculation");
const QString tagDraftBlock  = QStringLiteral("draftBlock");

const QString aId          = QStringLiteral("id");
const QString aType        = QStringLiteral("type");
const QString aName        = QStringLiteral("name");
const QString aX           = QStringLiteral("x");
const QString aY           = QStringLiteral("y");
const QString aMx          = QStringLiteral("mx");
const QString aMy          = QStringLiteral("my");
const QString aFirstPoint  = QStringLiteral("firstPoint");
const QString aSecondPoint = QStringLiteral("secondPoint");
const QString aPoint1      = QStringLiteral("point1");
const QString aPoint4      = QStringLiteral("point4");
const QString aPSpline     = QStringLiteral("pSpline");
const QString aAngle1      = QStringLiteral("angle1");
const QString aAngle2      = QStringLiteral("angle2");
const QString aLength1     = QStringLiteral("length1");
const QString aLength2     = QStringLiteral("length2");
const QString aCenter      = QStringLiteral("center");
const QString aLineType    = QStringLiteral("lineType");
const QString aPenStyle    = QStringLiteral("penStyle");
const QString aLineWeight  = QStringLiteral("lineWeight");
const QString aObject      = QStringLiteral("object");
const QString aTool        = QStringLiteral("tool");
const QString aVisible     = QStringLiteral("visible");

const QString typeSingle = QStringLiteral("single");
const QString none       = QStringLiteral("none");
const QString black      = QStringLiteral("#000000");
const QString white      = QStringLiteral("#FFFFFF");

// Sizes on the sheet, in points.
const qreal titleSize     = 24;
const qreal nameSize      = 14;
const qreal labelSize     = 11;
const qreal pointNameSize = 9;
const qreal ringRadius    = 5;
const qreal dotRadius     = 1.8;
const qreal scissorsScale = 2.2;
const qreal arrowHead     = 9;
const qreal markWidth     = 1.4;

qreal norm360(qreal angle)
{
    angle = fmod(angle, 360.0);
    return angle < 0 ? angle + 360.0 : angle;
}

/** Between -180 (not included) and 180. */
qreal norm180(qreal angle)
{
    angle = norm360(angle);
    return angle > 180.0 ? angle - 360.0 : angle;
}

/** Like QLineF: 0 = +x, counter-clockwise on screen, y grows downwards. */
QPointF polar(const QPointF &from, qreal length, qreal angle)
{
    const qreal a = qDegreesToRadians(angle);
    return QPointF(from.x() + length * qCos(a), from.y() - length * qSin(a));
}

bool isNumber(const QString &text, qreal *value)
{
    bool ok = false;
    const qreal v = text.toDouble(&ok);
    if (ok && value != nullptr)
    {
        *value = v;
    }
    return ok;
}

/** Points per unit of the pattern. */
qreal pointsPerUnit(const QDomElement &element)
{
    const QString unit = element.ownerDocument().documentElement().firstChildElement(QStringLiteral("unit")).text();
    const qreal mm = 72.0 / 25.4;
    if (unit == QLatin1String("mm"))
    {
        return mm;
    }
    if (unit == QLatin1String("inch"))
    {
        return 72.0;
    }
    return mm * 10.0;
}

QPointF startOf(const QPainterPath &path)
{
    return path.elementCount() > 0 ? QPointF(path.elementAt(0).x, path.elementAt(0).y) : QPointF();
}

/** Adds @p edge (one open figure) to @p path, which already stands at its start. */
void appendEdge(QPainterPath &path, const QPainterPath &edge)
{
    for (int i = 1; i < edge.elementCount(); ++i)
    {
        const QPainterPath::Element e = edge.elementAt(i);
        if (e.isLineTo())
        {
            path.lineTo(e.x, e.y);
        }
        else if (e.isCurveTo() && i + 2 < edge.elementCount())
        {
            const QPainterPath::Element c2 = edge.elementAt(i + 1);
            const QPainterPath::Element end = edge.elementAt(i + 2);
            path.cubicTo(e.x, e.y, c2.x, c2.y, end.x, end.y);
            i += 2;
        }
    }
}

/**
 * An arc of a circle or of an ellipse with its axes along x and y, as Bezier curves: from @p start, @p sweep degrees
 * wide (positive: counter-clockwise on screen). QPainterPath::arcTo is too coarse for a drawing at full size.
 */
QPainterPath arcPath(const QPointF &center, qreal radiusX, qreal radiusY, qreal start, qreal sweep)
{
    const auto at = [&](qreal angle)
    {
        const qreal a = qDegreesToRadians(angle);
        return QPointF(center.x() + radiusX * qCos(a), center.y() - radiusY * qSin(a));
    };
    // The direction of travel at an angle, for a counter-clockwise turn, per radian.
    const auto tangent = [&](qreal angle)
    {
        const qreal a = qDegreesToRadians(angle);
        return QPointF(-radiusX * qSin(a), -radiusY * qCos(a));
    };
    QPainterPath path(at(start));
    const int parts = qMax(1, qCeil(qAbs(sweep) / 45.0));
    const qreal part = sweep / parts;
    const qreal handle = 4.0 / 3.0 * qTan(qDegreesToRadians(part) / 4.0);
    for (int i = 0; i < parts; ++i)
    {
        const qreal a0 = start + part * i;
        const qreal a1 = a0 + part;
        path.cubicTo(at(a0) + tangent(a0) * handle, at(a1) - tangent(a1) * handle, at(a1));
    }
    return path;
}

QPainterPath circle(const QPointF &center, qreal radius)
{
    QPainterPath path = arcPath(center, radius, radius, 0, 360);
    path.closeSubpath();
    return path;
}

QVector<qreal> dashOf(const QString &style)
{
    if (style == QLatin1String("dashLine"))
    {
        return {6, 3};
    }
    if (style == QLatin1String("dotLine"))
    {
        return {1, 3};
    }
    if (style == QLatin1String("dashDotLine"))
    {
        return {6, 3, 1, 3};
    }
    if (style == QLatin1String("dashDotDotLine"))
    {
        return {6, 3, 1, 3, 1, 3};
    }
    return {};
}

/** The pen of a line, curve or arc of the pattern file. False: it is not drawn. */
bool penOf(const QDomElement &e, FolderItem &item)
{
    const QString style = e.tagName() == tagLine || e.tagName() == tagPoint ? e.attribute(aLineType, QString())
                                                                             : e.attribute(aPenStyle, QString());
    if (style == none)
    {
        return false;
    }
    item.dash = dashOf(style);
    qreal mm = 0;
    item.strokeWidth = isNumber(e.attribute(aLineWeight), &mm) && mm > 0 ? qMax(0.25, mm * 72.0 / 25.4) : 1.0;
    return true;
}

/** What one draft block holds, read once. */
class Block
{
public:
    Block(const QDomElement &draftBlock, const BlockGeometry &geometry)
        : m_block(draftBlock),
          m_calc(draftBlock.firstChildElement(tagCalculation)),
          m_geometry(geometry),
          m_scale(pointsPerUnit(draftBlock))
    {
        for (QDomElement e = m_calc.firstChildElement(); !e.isNull(); e = e.nextSiblingElement())
        {
            m_elements.insert(e.attribute(aId).toUInt(), e);
        }
        const QDomElement groups = m_block.firstChildElement(tagGroups);
        for (QDomElement g = groups.firstChildElement(tagGroup); !g.isNull(); g = g.nextSiblingElement(tagGroup))
        {
            const bool visible = g.attribute(aVisible, QStringLiteral("true")) != QLatin1String("false");
            for (QDomElement item = g.firstChildElement(tagItem); !item.isNull();
                 item = item.nextSiblingElement(tagItem))
            {
                const quint32 id = item.attribute(aObject).toUInt();
                (visible ? m_shown : m_hidden).insert(id);
            }
        }
    }

    qreal scale() const { return m_scale; }
    QDomElement calculation() const { return m_calc; }
    QDomElement element(quint32 id) const { return m_elements.value(id); }

    /** Hidden in Seamly: in a hidden group and in no group that shows. */
    bool isHidden(quint32 id) const { return m_hidden.contains(id) && !m_shown.contains(id); }

    QVector<quint32> members(const QString &group) const { return PatternFolder::members(m_block, group); }

    /** Where point @p id is, in points (not yet moved onto the sheet). */
    bool point(quint32 id, QPointF &pos) const
    {
        QString name;
        QPointF units;
        if (!m_geometry.point(id, units, name))
        {
            return false;
        }
        pos = units * m_scale;
        return true;
    }

    /** The line, curve or arc @p e as an open path in points. Empty if it is none or its place is not known. */
    QPainterPath edge(const QDomElement &e) const
    {
        const quint32 id = e.attribute(aId).toUInt();
        QPainterPath path;
        if (e.tagName() == tagLine)
        {
            QPointF a;
            QPointF b;
            if (point(e.attribute(aFirstPoint).toUInt(), a) && point(e.attribute(aSecondPoint).toUInt(), b))
            {
                path.moveTo(a);
                path.lineTo(b);
            }
        }
        else if (e.tagName() == tagSpline)
        {
            FreeCurve curve;
            if (m_geometry.curve(id, curve) && curve.nodes.size() >= 2)
            {
                path.moveTo(curve.nodes.first().pos * m_scale);
                for (int i = 0; i + 1 < curve.nodes.size(); ++i)
                {
                    const FreeNode &from = curve.nodes.at(i);
                    const FreeNode &to = curve.nodes.at(i + 1);
                    path.cubicTo(polar(from.pos, from.length2, from.angle2) * m_scale,
                                 polar(to.pos, to.length1, to.angle1) * m_scale, to.pos * m_scale);
                }
            }
        }
        else if (e.tagName() == tagArc || e.tagName() == tagElArc)
        {
            FreeArc arc;
            if (m_geometry.arc(id, arc) && arc.radius1 > 0)
            {
                const qreal r1 = arc.radius1 * m_scale;
                const qreal r2 = (arc.elliptical ? arc.radius2 : arc.radius1) * m_scale;
                const QPointF c = arc.center * m_scale;
                qreal sweep = norm360(arc.f2 - arc.f1);
                sweep = sweep <= 0 ? 360.0 : sweep;
                path = arcPath(c, r1, r2, arc.f1, sweep);
                if (arc.elliptical && !qFuzzyIsNull(arc.rotation))
                {
                    QTransform t;
                    t.translate(c.x(), c.y());
                    t.rotate(-arc.rotation);
                    t.translate(-c.x(), -c.y());
                    path = t.map(path);
                }
            }
        }
        return path;
    }

    /** The lines a point tool draws to its point (a block that is not independent). */
    QVector<QPainterPath> toolLines(const QDomElement &e) const
    {
        QVector<QPainterPath> lines;
        if (e.tagName() != tagPoint || e.attribute(aType) == typeSingle || e.attribute(aLineType, none) == none)
        {
            return lines;
        }
        QPointF tip;
        if (!point(e.attribute(aId).toUInt(), tip))
        {
            return lines;
        }
        QStringList bases = FreePoint::lineBaseAttributes(e.attribute(aType));
        if (e.attribute(aType) == QLatin1String("curveIntersectAxis"))
        {
            bases = QStringList{QStringLiteral("basePoint")};
        }
        for (const QString &base : qAsConst(bases))
        {
            QPointF from;
            if (e.hasAttribute(base) && point(e.attribute(base).toUInt(), from))
            {
                QPainterPath path(from);
                path.lineTo(tip);
                lines.append(path);
            }
        }
        return lines;
    }

    /** The lines, curves and arcs among @p ids, and the places of the points among them. */
    void split(const QVector<quint32> &ids, QVector<QDomElement> &edges, QVector<QPointF> &points) const
    {
        for (quint32 id : ids)
        {
            const QDomElement e = element(id);
            if (e.isNull())
            {
                continue;
            }
            if (e.tagName() == tagPoint)
            {
                QPointF pos;
                if (point(id, pos))
                {
                    points.append(pos);
                }
            }
            else
            {
                edges.append(e);
            }
        }
    }

private:
    QDomElement                 m_block;
    QDomElement                 m_calc;
    const BlockGeometry        &m_geometry;
    qreal                       m_scale;
    QHash<quint32, QDomElement> m_elements;
    QSet<quint32>               m_shown;
    QSet<quint32>               m_hidden;
};

FolderItem strokeItem(const QPainterPath &path, const QString &color, qreal width, const QVector<qreal> &dash = {})
{
    FolderItem item;
    item.path = path;
    item.stroke = color;
    item.strokeWidth = width;
    item.dash = dash;
    return item;
}

FolderItem fillItem(const QPainterPath &path, const QString &color, qreal opacity = 100)
{
    FolderItem item;
    item.path = path;
    item.fill = color;
    item.opacity = opacity;
    return item;
}

FolderItem textItem(const QPointF &pos, const QString &text, qreal size, bool bold = false)
{
    FolderItem item;
    item.isText = true;
    item.pos = pos;
    item.text = text;
    item.size = size;
    item.bold = bold;
    item.fill = black;
    return item;
}

/** The scissors: two finger rings and two blades, crossing at @p at, the tips towards @p angle (QLineF degrees). */
QVector<FolderItem> scissors(const QPointF &at, qreal angle)
{
    // Drawn for tips towards +x with the crossing at the origin, y downwards.
    QTransform t;
    t.translate(at.x(), at.y());
    t.rotate(-angle);
    t.scale(scissorsScale, scissorsScale);

    QVector<FolderItem> items;
    for (qreal side : {-1.0, 1.0})
    {
        items.append(strokeItem(t.map(circle(QPointF(-8.6, 5.0 * side), 3.6)), PatternFolder::colorScissors,
                                markWidth));
    }
    for (qreal side : {-1.0, 1.0})
    {
        QPainterPath blade(t.map(QPointF(-5.5714, 3.0 * side)));
        blade.lineTo(t.map(QPointF(7.4286, -4.0 * side)));
        items.append(strokeItem(blade, PatternFolder::colorScissors, markWidth));
    }
    return items;
}

/** Estimated width of a text, for the size of the sheet. */
qreal textWidth(const QString &text, qreal size)
{
    return text.size() * size * 0.62;
}

QRectF boundsOf(const FolderItem &item)
{
    if (item.isText)
    {
        return QRectF(item.pos.x(), item.pos.y() - item.size, textWidth(item.text, item.size), item.size * 1.3);
    }
    return item.path.boundingRect();
}

// ---- lines and curves cut where they meet ----

/** A straight piece or one Bezier curve of a path. */
struct Piece
{
    bool    curve{false};
    QPointF p[4]; // a line uses p[0] and p[3]

    QPointF at(qreal t) const
    {
        if (!curve)
        {
            return p[0] + (p[3] - p[0]) * t;
        }
        const qreal u = 1 - t;
        return u * u * u * p[0] + 3 * u * u * t * p[1] + 3 * u * t * t * p[2] + t * t * t * p[3];
    }

    /** The part between @p from and @p to (0..1). */
    Piece part(qreal from, qreal to) const
    {
        Piece out;
        out.curve = curve;
        if (!curve)
        {
            out.p[0] = at(from);
            out.p[3] = at(to);
            return out;
        }
        // De Casteljau twice: cut off the end, then the start of what is left.
        const auto split = [](const QPointF *q, qreal t, QPointF *first, QPointF *second)
        {
            const QPointF a = q[0] + (q[1] - q[0]) * t;
            const QPointF b = q[1] + (q[2] - q[1]) * t;
            const QPointF c = q[2] + (q[3] - q[2]) * t;
            const QPointF ab = a + (b - a) * t;
            const QPointF bc = b + (c - b) * t;
            const QPointF mid = ab + (bc - ab) * t;
            const QPointF f[4] = {q[0], a, ab, mid};
            const QPointF g[4] = {mid, bc, c, q[3]};
            for (int i = 0; i < 4; ++i)
            {
                first[i] = f[i];
                second[i] = g[i];
            }
        };
        QPointF head[4];
        QPointF rest[4];
        split(p, to, head, rest);
        QPointF dropped[4];
        if (from > 0 && to > 0)
        {
            split(head, from / to, dropped, out.p);
        }
        else
        {
            for (int i = 0; i < 4; ++i)
            {
                out.p[i] = head[i];
            }
        }
        return out;
    }

    /** Where on the piece @p point lies (0..1), or -1 if it is further away than @p tolerance. */
    qreal parameterOf(const QPointF &point, qreal tolerance) const
    {
        qreal best = 0;
        if (!curve)
        {
            const QPointF d = p[3] - p[0];
            const qreal length2 = d.x() * d.x() + d.y() * d.y();
            if (length2 <= 0)
            {
                return -1;
            }
            best = qBound(0.0, ((point.x() - p[0].x()) * d.x() + (point.y() - p[0].y()) * d.y()) / length2, 1.0);
        }
        else
        {
            const int samples = 64;
            qreal bestDistance = -1;
            for (int i = 0; i <= samples; ++i)
            {
                const qreal distance = QLineF(at(qreal(i) / samples), point).length();
                if (bestDistance < 0 || distance < bestDistance)
                {
                    bestDistance = distance;
                    best = qreal(i) / samples;
                }
            }
            qreal low = qMax(0.0, best - 1.0 / samples);
            qreal high = qMin(1.0, best + 1.0 / samples);
            for (int i = 0; i < 40; ++i)
            {
                const qreal a = low + (high - low) / 3;
                const qreal b = high - (high - low) / 3;
                if (QLineF(at(a), point).length() < QLineF(at(b), point).length())
                {
                    high = b;
                }
                else
                {
                    low = a;
                }
            }
            best = (low + high) / 2;
        }
        return QLineF(at(best), point).length() <= tolerance ? best : -1;
    }

    QPainterPath path() const
    {
        QPainterPath out(p[0]);
        if (curve)
        {
            out.cubicTo(p[1], p[2], p[3]);
        }
        else
        {
            out.lineTo(p[3]);
        }
        return out;
    }
};

/**
 * The lines and curves of @p edges as single pieces, each cut where the end of another one lies on it and where two
 * straight lines cross. A draft is full of such places: a point on a line, a line that runs on past a corner.
 */
QVector<QPainterPath> cutAtJunctions(const QVector<QPainterPath> &edges, qreal tolerance)
{
    QVector<Piece> pieces;
    for (const QPainterPath &edge : edges)
    {
        QPointF last;
        for (int i = 0; i < edge.elementCount(); ++i)
        {
            const QPainterPath::Element e = edge.elementAt(i);
            const QPointF point(e.x, e.y);
            if (e.isLineTo() && QLineF(last, point).length() > tolerance)
            {
                Piece piece;
                piece.p[0] = last;
                piece.p[3] = point;
                pieces.append(piece);
            }
            else if (e.isCurveTo() && i + 2 < edge.elementCount())
            {
                Piece piece;
                piece.curve = true;
                piece.p[0] = last;
                piece.p[1] = point;
                piece.p[2] = QPointF(edge.elementAt(i + 1).x, edge.elementAt(i + 1).y);
                piece.p[3] = QPointF(edge.elementAt(i + 2).x, edge.elementAt(i + 2).y);
                pieces.append(piece);
                i += 2;
                last = piece.p[3];
                continue;
            }
            last = point;
        }
    }

    QVector<QPainterPath> out;
    for (int i = 0; i < pieces.size(); ++i)
    {
        const Piece &piece = pieces.at(i);
        QVector<qreal> cuts;
        const auto addCut = [&cuts, &piece, tolerance](qreal t)
        {
            if (t > 0 && t < 1 && QLineF(piece.at(t), piece.p[0]).length() > tolerance
                && QLineF(piece.at(t), piece.p[3]).length() > tolerance)
            {
                cuts.append(t);
            }
        };
        for (int j = 0; j < pieces.size(); ++j)
        {
            if (j == i)
            {
                continue;
            }
            const Piece &other = pieces.at(j);
            addCut(piece.parameterOf(other.p[0], tolerance));
            addCut(piece.parameterOf(other.p[3], tolerance));
            if (!piece.curve && !other.curve)
            {
                QPointF crossing;
                if (QLineF(piece.p[0], piece.p[3]).intersects(QLineF(other.p[0], other.p[3]), &crossing)
                    == QLineF::BoundedIntersection)
                {
                    addCut(piece.parameterOf(crossing, tolerance));
                }
            }
        }
        std::sort(cuts.begin(), cuts.end());
        qreal from = 0;
        for (qreal t : qAsConst(cuts))
        {
            if (QLineF(piece.at(from), piece.at(t)).length() > tolerance)
            {
                out.append(piece.part(from, t).path());
                from = t;
            }
        }
        out.append(piece.part(from, 1).path());
    }
    return out;
}

// ---- the script ----

QString number(qreal value)
{
    if (!qIsFinite(value))
    {
        return QStringLiteral("0");
    }
    QString text = QString::number(value, 'f', 3);
    while (text.endsWith(QLatin1Char('0')))
    {
        text.chop(1);
    }
    if (text.endsWith(QLatin1Char('.')))
    {
        text.chop(1);
    }
    return text == QLatin1String("-0") ? QStringLiteral("0") : text;
}

/** A string literal that ExtendScript reads the same in every encoding. */
QString quoted(const QString &text)
{
    QString out(QLatin1Char('"'));
    for (const QChar c : text)
    {
        const ushort u = c.unicode();
        if (c == QLatin1Char('"') || c == QLatin1Char('\\'))
        {
            out += QLatin1Char('\\');
            out += c;
        }
        else if (u < 0x20 || u > 0x7e)
        {
            out += QStringLiteral("\\u%1").arg(u, 4, 16, QLatin1Char('0'));
        }
        else
        {
            out += c;
        }
    }
    return out + QLatin1Char('"');
}

QString colorLiteral(const QString &color)
{
    if (color.isEmpty())
    {
        return QStringLiteral("null");
    }
    const QColor c(color);
    return QStringLiteral("[%1,%2,%3]").arg(c.red()).arg(c.green()).arg(c.blue());
}

/**
 * A path as Illustrator wants it: per figure its anchors with the handle before ("left") and after ("right") each,
 * six numbers per anchor.
 */
QString pathLiteral(const QPainterPath &path)
{
    struct Anchor
    {
        QPointF p, left, right;
    };
    QVector<QVector<Anchor>> figures;
    for (int i = 0; i < path.elementCount(); ++i)
    {
        const QPainterPath::Element e = path.elementAt(i);
        const QPointF p(e.x, e.y);
        if (e.isMoveTo() || figures.isEmpty())
        {
            figures.append(QVector<Anchor>{{p, p, p}});
        }
        else if (e.isLineTo())
        {
            figures.last().append({p, p, p});
        }
        else if (e.isCurveTo() && i + 2 < path.elementCount())
        {
            const QPainterPath::Element c2 = path.elementAt(i + 1);
            const QPainterPath::Element end = path.elementAt(i + 2);
            figures.last().last().right = p;
            const QPointF q(end.x, end.y);
            figures.last().append({q, QPointF(c2.x, c2.y), q});
            i += 2;
        }
    }

    QStringList parts;
    for (QVector<Anchor> &figure : figures)
    {
        if (figure.size() < 2)
        {
            continue;
        }
        bool closed = false;
        if (figure.size() > 2 && QLineF(figure.first().p, figure.last().p).length() < 0.001)
        {
            closed = true;
            figure.first().left = figure.last().left;
            figure.removeLast();
        }
        QStringList numbers;
        for (const Anchor &a : qAsConst(figure))
        {
            for (const QPointF &p : {a.p, a.left, a.right})
            {
                numbers << number(p.x()) << number(p.y());
            }
        }
        parts << QStringLiteral("{\"closed\":%1,\"points\":[%2]}")
                     .arg(closed ? QStringLiteral("true") : QStringLiteral("false"), numbers.join(QLatin1Char(',')));
    }
    return QLatin1Char('[') + parts.join(QLatin1Char(',')) + QLatin1Char(']');
}

QString itemLiteral(const FolderItem &item)
{
    if (item.isText)
    {
        return QStringLiteral("{\"text\":%1,\"x\":%2,\"y\":%3,\"size\":%4,\"bold\":%5,\"fill\":%6}")
            .arg(quoted(item.text), number(item.pos.x()), number(item.pos.y()), number(item.size),
                 item.bold ? QStringLiteral("true") : QStringLiteral("false"), colorLiteral(item.fill));
    }
    QStringList dash;
    for (qreal d : item.dash)
    {
        dash << number(d);
    }
    return QStringLiteral("{\"path\":%1,\"stroke\":%2,\"width\":%3,\"dash\":[%4],\"fill\":%5,\"opacity\":%6}")
        .arg(pathLiteral(item.path), colorLiteral(item.stroke), number(item.strokeWidth), dash.join(QLatin1Char(',')),
             colorLiteral(item.fill), number(item.opacity));
}

// The part of the script that does not change. Plain ExtendScript (ES3), ASCII only.
const char *scriptBody = R"JSX(
(function (cfg) {
    if (!cfg) {
        return "ERR:no configuration";
    }

    var oldCoordinates = app.coordinateSystem;
    var oldInteraction = app.userInteractionLevel;

    function findOpenDocument(path) {
        var wanted = new File(path);
        for (var i = 0; i < app.documents.length; i++) {
            try {
                if (app.documents[i].fullName.fsName === wanted.fsName) {
                    return app.documents[i];
                }
            } catch (e) {
                // Unsaved documents have no file name.
            }
        }
        return null;
    }

    // An existing layer of this name, else a new one on top of all others.
    function layerNamed(doc, name) {
        for (var i = 0; i < doc.layers.length; i++) {
            if (doc.layers[i].name === name) {
                return doc.layers[i];
            }
        }
        var layer = doc.layers.add();
        layer.name = name;
        return layer;
    }

    // Every kind of mark has its layer, the same for all sheets. They are made before anything is drawn, from the
    // bottom one to the top one, so that their order does not depend on which sheet needs which layer first.
    function prepareLayers(doc) {
        for (var k = 0; k < cfg.layers.length; k++) {
            var used = false;
            for (var s = 0; s < cfg.steps.length && !used; s++) {
                for (var l = 0; l < cfg.steps[s].layers.length && !used; l++) {
                    used = cfg.steps[s].layers[l].name === cfg.layers[k];
                }
            }
            if (used) {
                var layer = layerNamed(doc, cfg.layers[k]);
                layer.visible = true;
                layer.locked = false;
            }
        }
    }

    function rgb(c) {
        var color = new RGBColor();
        color.red = c[0];
        color.green = c[1];
        color.blue = c[2];
        return color;
    }

    // Illustrator's canvas is 16383 pt wide. A row of artboards wraps before that, and an artboard that
    // Illustrator still refuses also starts a new row.
    var MAX_ROW_WIDTH = 16000;
    var CANVAS_HALF = 16383 / 2;
    var CANVAS_MARGIN = 100;

    // Lays artboards out in rows, left to right and top to bottom, in the order they come.
    function Layout(doc, gap, fresh) {
        this.doc = doc;
        this.gap = gap;
        this.fresh = fresh;
        this.rowHeight = 0;
        if (fresh) {
            // A new document's artboard sits in the middle of the canvas: start in the canvas' top left corner.
            var r0 = doc.artboards[0].artboardRect;
            var cx = (r0[0] + r0[2]) / 2;
            var cy = (r0[1] + r0[3]) / 2;
            this.x0 = cx - CANVAS_HALF + CANVAS_MARGIN;
            this.top = cy + CANVAS_HALF - CANVAS_MARGIN;
        } else {
            // Below everything that is already there.
            var left = null;
            var bottom = null;
            for (var i = 0; i < doc.artboards.length; i++) {
                var r = doc.artboards[i].artboardRect;
                left = (left === null || r[0] < left) ? r[0] : left;
                bottom = (bottom === null || r[3] < bottom) ? r[3] : bottom;
            }
            this.x0 = left;
            this.top = bottom - gap;
        }
        this.x = this.x0;
    }

    Layout.prototype.newRow = function () {
        this.top = this.top - this.rowHeight - this.gap;
        this.x = this.x0;
        this.rowHeight = 0;
    };

    Layout.prototype.tryAdd = function (name, rect) {
        if (this.fresh) {
            // The new document's own first artboard takes the first sheet.
            var first = this.doc.artboards[0];
            first.artboardRect = rect;
            first.name = name;
            this.fresh = false;
            return true;
        }
        try {
            var board = this.doc.artboards.add(rect);
            board.name = name;
            return true;
        } catch (e) {
            return false;
        }
    };

    // The rectangle of the new artboard, or null when the canvas is full.
    Layout.prototype.place = function (name, width, height) {
        if (this.x > this.x0 && this.x - this.x0 + width > MAX_ROW_WIDTH) {
            this.newRow();
        }
        var rect = [this.x, this.top, this.x + width, this.top - height];
        if (!this.tryAdd(name, rect)) {
            if (this.x === this.x0) {
                return null;
            }
            this.newRow();
            rect = [this.x, this.top, this.x + width, this.top - height];
            if (!this.tryAdd(name, rect)) {
                return null;
            }
        }
        this.x += width + this.gap;
        this.rowHeight = Math.max(this.rowHeight, height);
        return rect;
    };

    // Sheet coordinates (from the top left corner, y downwards) to document coordinates.
    function at(rect, x, y) {
        return [rect[0] + x, rect[1] - y];
    }

    function drawPath(group, item, rect) {
        for (var f = 0; f < item.path.length; f++) {
            var figure = item.path[f];
            var n = figure.points;
            var path = group.pathItems.add();
            for (var i = 0; i + 5 < n.length; i += 6) {
                var point = path.pathPoints.add();
                point.anchor = at(rect, n[i], n[i + 1]);
                point.leftDirection = at(rect, n[i + 2], n[i + 3]);
                point.rightDirection = at(rect, n[i + 4], n[i + 5]);
                point.pointType = PointType.CORNER;
            }
            path.closed = figure.closed;
            path.filled = item.fill !== null;
            if (item.fill !== null) {
                path.fillColor = rgb(item.fill);
            }
            path.stroked = item.stroke !== null;
            if (item.stroke !== null) {
                path.strokeColor = rgb(item.stroke);
                path.strokeWidth = item.width;
                path.strokeDashes = item.dash;
            }
            if (item.opacity < 100) {
                path.opacity = item.opacity;
            }
        }
    }

    function drawText(group, item, rect) {
        var frame = group.textFrames.pointText(at(rect, item.x, item.y));
        frame.contents = item.text;
        var attributes = frame.textRange.characterAttributes;
        attributes.size = item.size;
        attributes.fillColor = rgb(item.fill);
        if (item.bold) {
            // A bold cut of the font in use, if the machine has one; else the text stays regular.
            var names = ["Helvetica-Bold", "HelveticaNeue-Bold", "Arial-BoldMT", "MyriadPro-Bold"];
            for (var i = 0; i < names.length; i++) {
                try {
                    attributes.textFont = app.textFonts.getByName(names[i]);
                    break;
                } catch (e) {
                    // not installed
                }
            }
        }
    }

    var result;
    try {
        app.userInteractionLevel = UserInteractionLevel.DONTDISPLAYALERTS;

        var doc = null;
        var fresh = false;
        if (cfg.newDocument) {
            doc = app.documents.add(DocumentColorSpace.RGB);
            fresh = true;
        } else {
            doc = findOpenDocument(cfg.file);
            if (doc === null) {
                var aiFile = new File(cfg.file);
                if (!aiFile.exists) {
                    throw new Error("file not found: " + cfg.file);
                }
                doc = app.open(aiFile);
            }
        }
        doc.activate();
        app.coordinateSystem = CoordinateSystem.DOCUMENTCOORDINATESYSTEM;

        var done = 0;
        var documents = 1;
        var layout = new Layout(doc, cfg.gap, fresh);
        prepareLayers(doc);
        for (var s = 0; s < cfg.steps.length; s++) {
            var step = cfg.steps[s];
            var boardName = step.name === "" ? step.title : step.title + " " + step.name;
            var rect = layout.place(boardName, step.width, step.height);
            if (rect === null) {
                // The canvas is full: go on in a new document.
                doc = app.documents.add(DocumentColorSpace.RGB);
                doc.activate();
                documents++;
                layout = new Layout(doc, cfg.gap, true);
                prepareLayers(doc);
                rect = layout.place(boardName, step.width, step.height);
                if (rect === null) {
                    throw new Error("the sheet \"" + boardName + "\" is larger than the Illustrator canvas");
                }
            }

            // Inside every layer one group per sheet.
            for (var l = 0; l < step.layers.length; l++) {
                var group = layerNamed(doc, step.layers[l].name).groupItems.add();
                group.name = boardName;
                var items = step.layers[l].items;
                for (var i = 0; i < items.length; i++) {
                    if (items[i].text !== undefined) {
                        drawText(group, items[i], rect);
                    } else {
                        drawPath(group, items[i], rect);
                    }
                }
            }
            done++;
        }
        result = "OK:" + done + ":" + documents;
    } catch (e) {
        result = "ERR:" + e.message;
    } finally {
        app.coordinateSystem = oldCoordinates;
        app.userInteractionLevel = oldInteraction;
    }
    return result;
})(SEAMLY_FOLDER);
)JSX";

struct LayerName
{
    const char *key;
    QString     name;
};

/** All layers from the bottom one to the top one. */
QVector<LayerName> layerNames()
{
    return {{"area", PatternFolder::tr("Coloured area")},
            {"rotated", PatternFolder::tr("Rotated area")},
            {"oldPosition", PatternFolder::tr("Old position")},
            {"pattern", PatternFolder::tr("Pattern")},
            {"scissors", PatternFolder::tr("Scissors line")},
            {"arrow", PatternFolder::tr("Rotation arrow")},
            {"pivot", PatternFolder::tr("Pivot point")},
            {"names", PatternFolder::tr("Point names")},
            {"title", PatternFolder::tr("Title")}};
}
} // namespace

const QString PatternFolder::colorRotated   = QStringLiteral("#F6C445");
const qreal   PatternFolder::opacityRotated = 55;
const QString PatternFolder::colorArea      = QStringLiteral("#9FD3C7");
const QString PatternFolder::colorScissors  = QStringLiteral("#E94F37");
const QString PatternFolder::colorOld       = QStringLiteral("#999999");
const qreal   PatternFolder::scissorsAt     = 0.45;

//---------------------------------------------------------------------------------------------------------------------
FolderLayer FolderStep::layer(const QString &key) const
{
    for (const FolderLayer &layer : layers)
    {
        if (layer.key == key)
        {
            return layer;
        }
    }
    return FolderLayer();
}

//---------------------------------------------------------------------------------------------------------------------
DomBlockGeometry::DomBlockGeometry(const QDomElement &patternRoot)
{
    // Ids are unique in the whole file, and a block may use points of the blocks before it.
    const QDomNodeList calculations = patternRoot.elementsByTagName(tagCalculation);
    for (int i = 0; i < calculations.size(); ++i)
    {
        for (QDomElement e = calculations.at(i).firstChildElement(); !e.isNull(); e = e.nextSiblingElement())
        {
            m_elements.insert(e.attribute(aId).toUInt(), e);
        }
    }
}

//---------------------------------------------------------------------------------------------------------------------
bool DomBlockGeometry::point(quint32 id, QPointF &posInUnits, QString &name) const
{
    const QDomElement e = m_elements.value(id);
    qreal x = 0;
    qreal y = 0;
    if (e.tagName() != tagPoint || e.attribute(aType) != typeSingle || !isNumber(e.attribute(aX), &x)
        || !isNumber(e.attribute(aY), &y))
    {
        return false;
    }
    posInUnits = QPointF(x, y);
    name = e.attribute(aName);
    return true;
}

//---------------------------------------------------------------------------------------------------------------------
bool DomBlockGeometry::curve(quint32 id, FreeCurve &curve) const
{
    const QDomElement e = m_elements.value(id);
    if (e.tagName() != tagSpline)
    {
        return false;
    }
    QVector<FreeNode> nodes;
    QString name;
    if (e.hasAttribute(aPoint1))
    {
        FreeNode first;
        FreeNode last;
        if (!point(e.attribute(aPoint1).toUInt(), first.pos, name) || !point(e.attribute(aPoint4).toUInt(), last.pos, name)
            || !isNumber(e.attribute(aAngle1), &first.angle2) || !isNumber(e.attribute(aLength1), &first.length2)
            || !isNumber(e.attribute(aAngle2), &last.angle1) || !isNumber(e.attribute(aLength2), &last.length1))
        {
            return false;
        }
        first.angle1 = norm360(first.angle2 + 180);
        last.angle2 = norm360(last.angle1 + 180);
        nodes = {first, last};
    }
    else
    {
        for (QDomElement c = e.firstChildElement(tagPathPoint); !c.isNull(); c = c.nextSiblingElement(tagPathPoint))
        {
            FreeNode node;
            if (!point(c.attribute(aPSpline).toUInt(), node.pos, name) || !isNumber(c.attribute(aAngle1), &node.angle1)
                || !isNumber(c.attribute(aAngle2), &node.angle2) || !isNumber(c.attribute(aLength1), &node.length1)
                || !isNumber(c.attribute(aLength2), &node.length2))
            {
                return false;
            }
            nodes.append(node);
        }
    }
    if (nodes.size() < 2)
    {
        return false;
    }
    curve.nodes = nodes;
    return true;
}

//---------------------------------------------------------------------------------------------------------------------
bool DomBlockGeometry::arc(quint32 id, FreeArc &arc) const
{
    const QDomElement e = m_elements.value(id);
    QString name;
    FreeArc a;
    if (!point(e.attribute(aCenter).toUInt(), a.center, name) || !isNumber(e.attribute(aAngle1), &a.f1))
    {
        return false;
    }
    if (e.tagName() == tagArc)
    {
        if (!isNumber(e.attribute(QStringLiteral("radius")), &a.radius1) || a.radius1 <= 0)
        {
            return false;
        }
        qreal length = 0;
        if (isNumber(e.attribute(aAngle2), &a.f2))
        {
            // given by its two angles
        }
        else if (isNumber(e.attribute(QStringLiteral("length")), &length))
        {
            a.f2 = a.f1 + qRadiansToDegrees(length / a.radius1);
        }
        else
        {
            return false;
        }
    }
    else if (e.tagName() == tagElArc)
    {
        a.elliptical = true;
        if (!isNumber(e.attribute(QStringLiteral("radius1")), &a.radius1)
            || !isNumber(e.attribute(QStringLiteral("radius2")), &a.radius2) || !isNumber(e.attribute(aAngle2), &a.f2)
            || !isNumber(e.attribute(QStringLiteral("rotationAngle"), QStringLiteral("0")), &a.rotation))
        {
            return false;
        }
    }
    else
    {
        return false;
    }
    arc = a;
    return true;
}

//---------------------------------------------------------------------------------------------------------------------
bool DomBlockGeometry::evaluate(const QDomElement &element, const QString &formula, QString &number) const
{
    Q_UNUSED(element)
    if (!isNumber(formula, nullptr))
    {
        return false;
    }
    number = formula;
    return true;
}

//---------------------------------------------------------------------------------------------------------------------
QString DomBlockGeometry::newPointName() const
{
    return QString();
}

//---------------------------------------------------------------------------------------------------------------------
QString PatternFolder::stepWord()
{
    return QStringLiteral("Schritt");
}

//---------------------------------------------------------------------------------------------------------------------
QString PatternFolder::pivotWord()
{
    return QStringLiteral("Drehpunkt");
}

//---------------------------------------------------------------------------------------------------------------------
QString PatternFolder::markScissorsText()
{
    return tr("Mark as scissors line");
}

//---------------------------------------------------------------------------------------------------------------------
QString PatternFolder::colourAreaText()
{
    return tr("Colour for the pattern folder");
}

//---------------------------------------------------------------------------------------------------------------------
QVector<QDomElement> PatternFolder::blocks(const QDomElement &patternRoot)
{
    QVector<QDomElement> list;
    for (QDomElement b = patternRoot.firstChildElement(tagDraftBlock); !b.isNull();
         b = b.nextSiblingElement(tagDraftBlock))
    {
        list.append(b);
    }
    return list;
}

//---------------------------------------------------------------------------------------------------------------------
QVector<quint32> PatternFolder::members(const QDomElement &draftBlock, const QString &groupName)
{
    QVector<quint32> ids;
    const QDomElement groups = draftBlock.firstChildElement(tagGroups);
    for (QDomElement g = groups.firstChildElement(tagGroup); !g.isNull(); g = g.nextSiblingElement(tagGroup))
    {
        if (g.attribute(aName) != groupName)
        {
            continue;
        }
        for (QDomElement item = g.firstChildElement(tagItem); !item.isNull(); item = item.nextSiblingElement(tagItem))
        {
            const quint32 id = item.attribute(aObject).toUInt();
            if (id != 0 && !ids.contains(id))
            {
                ids.append(id);
            }
        }
    }
    return ids;
}

//---------------------------------------------------------------------------------------------------------------------
QVector<QPainterPath> PatternFolder::closedOutlines(const QVector<QPainterPath> &edges, qreal tolerance)
{
    struct Edge
    {
        QPainterPath path;
        int          a{-1};
        int          b{-1};
        bool         alive{true};
    };
    QVector<QPointF> nodes;
    const auto nodeAt = [&nodes, tolerance](const QPointF &p)
    {
        for (int i = 0; i < nodes.size(); ++i)
        {
            if (QLineF(nodes.at(i), p).length() <= tolerance)
            {
                return i;
            }
        }
        nodes.append(p);
        return static_cast<int>(nodes.size()) - 1;
    };

    QVector<QPainterPath> outlines;
    QVector<Edge> list;
    for (const QPainterPath &path : cutAtJunctions(edges, tolerance))
    {
        if (path.elementCount() < 2 || path.length() <= tolerance)
        {
            continue;
        }
        Edge e;
        e.path = path;
        e.a = nodeAt(startOf(path));
        e.b = nodeAt(path.currentPosition());
        if (e.a == e.b)
        {
            // Closed by itself (a full circle).
            QPainterPath closed = path;
            closed.closeSubpath();
            outlines.append(closed);
            continue;
        }
        list.append(e);
    }

    // Take away what leads nowhere, until every end meets another one.
    bool pruned = true;
    while (pruned)
    {
        pruned = false;
        QVector<int> degree(nodes.size(), 0);
        for (const Edge &e : qAsConst(list))
        {
            if (e.alive)
            {
                ++degree[e.a];
                ++degree[e.b];
            }
        }
        for (Edge &e : list)
        {
            if (e.alive && (degree.at(e.a) < 2 || degree.at(e.b) < 2))
            {
                e.alive = false;
                pruned = true;
            }
        }
    }

    // A half edge: edge @c index walked from a to b (forward) or back.
    struct Half
    {
        int  index{-1};
        bool forward{true};
    };
    const auto from = [&list](const Half &h) { return h.forward ? list.at(h.index).a : list.at(h.index).b; };
    const auto to = [&list](const Half &h) { return h.forward ? list.at(h.index).b : list.at(h.index).a; };
    // The direction in which a half edge leaves its first node.
    const auto heading = [&list](const Half &h)
    {
        const QPainterPath &path = list.at(h.index).path;
        const qreal step = qMin(0.02, 0.5);
        const QPointF p0 = h.forward ? startOf(path) : path.currentPosition();
        const QPointF p1 = path.pointAtPercent(h.forward ? step : 1.0 - step);
        return QLineF(p0, p1).angle();
    };
    const auto arrival = [&list](const Half &h)
    {
        const QPainterPath &path = list.at(h.index).path;
        const QPointF p1 = h.forward ? path.currentPosition() : startOf(path);
        const QPointF p0 = path.pointAtPercent(h.forward ? 0.98 : 0.02);
        return QLineF(p0, p1).angle();
    };

    QVector<bool> seen(list.size(), false);
    for (int first = 0; first < list.size(); ++first)
    {
        if (!list.at(first).alive || seen.at(first))
        {
            continue;
        }
        // The figure this edge belongs to.
        QVector<int> component{first};
        seen[first] = true;
        for (int k = 0; k < component.size(); ++k)
        {
            const Edge &e = list.at(component.at(k));
            for (int j = 0; j < list.size(); ++j)
            {
                const Edge &o = list.at(j);
                if (o.alive && !seen.at(j) && (o.a == e.a || o.a == e.b || o.b == e.a || o.b == e.b))
                {
                    seen[j] = true;
                    component.append(j);
                }
            }
        }

        // Its leftmost node lies on the outer border. Walk the border from there with the outside on the left:
        // at every node take the first edge found turning clockwise from the way back.
        int startNode = -1;
        for (int index : qAsConst(component))
        {
            for (int n : {list.at(index).a, list.at(index).b})
            {
                if (startNode < 0 || nodes.at(n).x() < nodes.at(startNode).x()
                    || (qFuzzyCompare(nodes.at(n).x(), nodes.at(startNode).x()) && nodes.at(n).y() < nodes.at(startNode).y()))
                {
                    startNode = n;
                }
            }
        }
        const auto next = [&](int node, qreal back, int cameBy)
        {
            Half best;
            qreal bestTurn = 1000;
            for (int index : qAsConst(component))
            {
                for (bool forward : {true, false})
                {
                    const Half h{index, forward};
                    if (from(h) != node)
                    {
                        continue;
                    }
                    qreal turn = norm360(back - heading(h));
                    if (index == cameBy || turn < 1e-7)
                    {
                        turn = 360; // straight back only if there is no other way
                    }
                    if (turn < bestTurn)
                    {
                        bestTurn = turn;
                        best = h;
                    }
                }
            }
            return best;
        };

        const Half begin = next(startNode, 180.0, -1); // as if arriving from the left, heading right
        if (begin.index < 0)
        {
            continue;
        }
        QPainterPath outline;
        outline.moveTo(nodes.at(startNode));
        Half h = begin;
        bool closed = false;
        for (int guard = 0; guard <= 2 * component.size() + 2; ++guard)
        {
            const QPainterPath &path = list.at(h.index).path;
            appendEdge(outline, h.forward ? path : path.toReversed());
            const int node = to(h);
            const Half following = next(node, norm360(arrival(h) + 180.0), h.index);
            if (following.index < 0)
            {
                break;
            }
            if (node == startNode && following.index == begin.index && following.forward == begin.forward)
            {
                closed = true;
                break;
            }
            h = following;
        }
        if (closed)
        {
            outline.closeSubpath();
            outlines.append(outline);
        }
    }
    return outlines;
}

//---------------------------------------------------------------------------------------------------------------------
bool PatternFolder::rotation(const QPointF &pivot, const QVector<QPointF> &before, const QVector<QPointF> &after,
                             qreal tolerance, qreal *angle, QPointF *from)
{
    struct Pair
    {
        qreal   angle;
        QPointF from;
        qreal   radius;
    };
    QVector<Pair> pairs;
    for (const QPointF &b : before)
    {
        const QLineF old(pivot, b);
        if (old.length() <= tolerance * 10)
        {
            continue;
        }
        for (const QPointF &a : after)
        {
            const QLineF now(pivot, a);
            if (qAbs(now.length() - old.length()) <= tolerance)
            {
                pairs.append({norm180(old.angleTo(now)), b, old.length()});
            }
        }
    }

    // The angle most pairs agree on; every point of the old position counts once.
    int bestVotes = 0;
    qreal bestAngle = 0;
    QPointF bestFrom;
    for (const Pair &candidate : qAsConst(pairs))
    {
        QVector<QPointF> voters;
        qreal sum = 0;
        qreal radius = 0;
        QPointF farthest;
        for (const Pair &p : qAsConst(pairs))
        {
            // The same angle: the two images of the point are no further apart than the tolerance.
            const qreal difference = qAbs(norm180(p.angle - candidate.angle));
            if (qDegreesToRadians(difference) * p.radius > tolerance * 2 || voters.contains(p.from))
            {
                continue;
            }
            voters.append(p.from);
            sum += norm180(p.angle - candidate.angle);
            if (p.radius > radius)
            {
                radius = p.radius;
                farthest = p.from;
            }
        }
        if (voters.size() > bestVotes)
        {
            bestVotes = static_cast<int>(voters.size());
            bestAngle = norm180(candidate.angle + sum / voters.size());
            bestFrom = farthest;
        }
    }
    if (bestVotes < 2)
    {
        return false;
    }
    if (angle != nullptr)
    {
        *angle = bestAngle;
    }
    if (from != nullptr)
    {
        *from = bestFrom;
    }
    return true;
}

//---------------------------------------------------------------------------------------------------------------------
FolderStep PatternFolder::step(const QDomElement &draftBlock, int number, const BlockGeometry &geometry,
                               const FolderOptions &options)
{
    const Block block(draftBlock, geometry);
    const qreal scale = block.scale();
    const qreal joined = 0.02 * 72.0 / 25.4; // ends closer than 0.02 mm are one place

    QHash<QString, QVector<FolderItem>> content;

    const QVector<quint32> oldIds = block.members(PivotCut::groupOldPosition());
    const QVector<quint32> scissorsIds = block.members(PivotCut::groupScissors());

    // The marks of the step.
    QVector<QDomElement> rotatedEdges;
    QVector<QDomElement> oldEdges;
    QVector<QDomElement> cutEdges;
    QVector<QDomElement> areaEdges;
    QVector<QDomElement> unused;
    QVector<QPointF> rotatedPoints;
    QVector<QPointF> oldPoints;
    QVector<QPointF> pivots;
    QVector<QPointF> ignored;
    block.split(block.members(PivotCut::groupRotated()), rotatedEdges, rotatedPoints);
    block.split(oldIds, oldEdges, oldPoints);
    block.split(scissorsIds, cutEdges, ignored);
    block.split(block.members(PivotCut::groupArea()), areaEdges, ignored);
    block.split(block.members(PivotCut::groupPivot()), unused, pivots);

    const auto paths = [&block](const QVector<QDomElement> &elements)
    {
        QVector<QPainterPath> list;
        for (const QDomElement &e : elements)
        {
            const QPainterPath path = block.edge(e);
            if (!path.isEmpty())
            {
                list.append(path);
            }
        }
        return list;
    };

    // Areas: the closed figures the marked lines and curves make. What does not close is marked along its lines.
    const auto fillAreas = [&](const QString &key, const QVector<QDomElement> &elements, const QString &color,
                               qreal opacity, bool closeThroughPivot)
    {
        const QVector<QPainterPath> edges = paths(elements);
        if (edges.isEmpty())
        {
            return;
        }
        QVector<QPainterPath> outlines = closedOutlines(edges, joined);
        if (outlines.isEmpty() && closeThroughPivot && !pivots.isEmpty())
        {
            // An open chain that turned (fullness without a dart leg): the wedge it sweeps with the pivot.
            QVector<QPainterPath> withPivot = edges;
            QVector<QPointF> ends;
            for (const QPainterPath &edge : edges)
            {
                for (const QPointF &p : {startOf(edge), edge.currentPosition()})
                {
                    int count = 0;
                    for (const QPainterPath &other : edges)
                    {
                        count += QLineF(startOf(other), p).length() <= joined ? 1 : 0;
                        count += QLineF(other.currentPosition(), p).length() <= joined ? 1 : 0;
                    }
                    if (count == 1 && QLineF(p, pivots.first()).length() > joined)
                    {
                        ends.append(p);
                    }
                }
            }
            for (const QPointF &p : qAsConst(ends))
            {
                QPainterPath spoke(pivots.first());
                spoke.lineTo(p);
                withPivot.append(spoke);
            }
            outlines = closedOutlines(withPivot, joined);
        }
        if (outlines.isEmpty())
        {
            for (const QPainterPath &edge : edges)
            {
                FolderItem item = strokeItem(edge, color, 6);
                item.opacity = opacity;
                content[key].append(item);
            }
            return;
        }
        for (const QPainterPath &outline : qAsConst(outlines))
        {
            content[key].append(fillItem(outline, color, opacity));
        }
    };
    fillAreas(QStringLiteral("area"), areaEdges, colorArea, opacityRotated, false);
    fillAreas(QStringLiteral("rotated"), rotatedEdges, colorRotated, opacityRotated, true);

    for (const QPainterPath &path : paths(oldEdges))
    {
        content[QStringLiteral("oldPosition")].append(strokeItem(path, colorOld, 1, {4, 3}));
    }

    // The pattern as it is after the step: everything Seamly shows, but not what has a layer of its own.
    for (QDomElement e = block.calculation().firstChildElement(); !e.isNull(); e = e.nextSiblingElement())
    {
        const quint32 id = e.attribute(aId).toUInt();
        if (oldIds.contains(id) || scissorsIds.contains(id) || block.isHidden(id))
        {
            continue;
        }
        FolderItem item;
        item.stroke = black;
        if (!penOf(e, item))
        {
            continue;
        }
        QVector<QPainterPath> list;
        if (e.tagName() == tagPoint)
        {
            list = block.toolLines(e);
        }
        else
        {
            const QPainterPath path = block.edge(e);
            if (!path.isEmpty())
            {
                list.append(path);
            }
        }
        for (const QPainterPath &path : qAsConst(list))
        {
            item.path = path;
            content[QStringLiteral("pattern")].append(item);
        }
    }

    // The cut: red and dashed, with the scissors at 45 % of the way from the edge. A cut of "Cut and Pivot" runs
    // from the pivot to the edge; a line marked by hand is taken from its first point.
    for (const QPainterPath &path : paths(cutEdges))
    {
        content[QStringLiteral("scissors")].append(strokeItem(path, colorScissors, markWidth, {6, 3}));
        bool fromPivot = false;
        for (const QPointF &pivot : qAsConst(pivots))
        {
            fromPivot = fromPivot || QLineF(startOf(path), pivot).length() <= joined;
        }
        const QPainterPath way = fromPivot ? path.toReversed() : path;
        const qreal percent = way.percentAtLength(way.length() * scissorsAt);
        content[QStringLiteral("scissors")] += scissors(way.pointAtPercent(percent), way.angleAtPercent(percent));
    }

    // The arrow: around the pivot, from a leg of the old position to where it is now.
    for (const QPointF &pivot : qAsConst(pivots))
    {
        qreal angle = 0;
        QPointF from;
        if (!rotation(pivot, oldPoints, rotatedPoints, joined * 5, &angle, &from) || qAbs(angle) < 0.05)
        {
            continue;
        }
        const QLineF leg(pivot, from);
        const qreal radius = leg.length() * 0.8;
        const QPainterPath arc = arcPath(pivot, radius, radius, leg.angle(), angle);
        content[QStringLiteral("arrow")].append(strokeItem(arc, black, 1.1));

        // The head: its tip is the end of the arc, its back lies on the arc.
        const qreal size = qMin(arrowHead, qAbs(qDegreesToRadians(angle)) * radius * 0.6);
        const qreal end = leg.angle() + angle;
        const qreal backAngle = end - (angle > 0 ? 1 : -1) * qRadiansToDegrees(size / radius);
        const QPointF tip = polar(pivot, radius, end);
        QPainterPath head(tip);
        head.lineTo(polar(pivot, radius + size * 0.4, backAngle));
        head.lineTo(polar(pivot, radius - size * 0.4, backAngle));
        head.closeSubpath();
        content[QStringLiteral("arrow")].append(fillItem(head, black));
    }

    for (const QPointF &pivot : qAsConst(pivots))
    {
        FolderItem ring = strokeItem(circle(pivot, ringRadius), black, markWidth);
        ring.fill = white;
        content[QStringLiteral("pivot")].append(ring);
        content[QStringLiteral("pivot")].append(fillItem(circle(pivot, dotRadius), black));
        content[QStringLiteral("pivot")].append(
            textItem(pivot + QPointF(ringRadius + 3, ringRadius + labelSize), pivotWord(), labelSize));
    }

    if (options.pointNames)
    {
        for (QDomElement e = block.calculation().firstChildElement(tagPoint); !e.isNull();
             e = e.nextSiblingElement(tagPoint))
        {
            const quint32 id = e.attribute(aId).toUInt();
            QPointF pos;
            if (oldIds.contains(id) || block.isHidden(id) || e.attribute(aName).isEmpty()
                || e.attribute(QStringLiteral("showPointName")) == QLatin1String("false") || !block.point(id, pos))
            {
                continue;
            }
            // The label hangs below and right of its point, as far as mx / my say (pattern units).
            qreal mx = 0;
            qreal my = 0;
            isNumber(e.attribute(aMx), &mx);
            isNumber(e.attribute(aMy), &my);
            content[QStringLiteral("names")].append(
                textItem(pos + QPointF(mx * scale, my * scale + pointNameSize), e.attribute(aName), pointNameSize));
        }
    }

    // The sheet: the drawing with its margin, below the title.
    QRectF drawing;
    for (auto it = content.constBegin(); it != content.constEnd(); ++it)
    {
        for (const FolderItem &item : it.value())
        {
            drawing = drawing.united(boundsOf(item));
        }
    }
    const qreal margin = (options.margin < 0 ? 20.0 * 72.0 / 25.4 : options.margin * scale);
    const qreal top = qMax(margin, 20.0);
    const qreal left = qMax(margin, 20.0);

    FolderStep sheet;
    sheet.title = QStringLiteral("%1 %2").arg(stepWord()).arg(number);
    sheet.name = draftBlock.attribute(aName);
    const FolderItem title = textItem(QPointF(left, top + titleSize * 0.8), sheet.title, titleSize, true);
    const FolderItem name = textItem(QPointF(left, title.pos.y() + nameSize * 1.5), sheet.name, nameSize);
    const qreal band = name.pos.y() + nameSize * 0.4; // the lower edge of the title

    const QPointF shift(left - drawing.left(), band + margin - drawing.top());
    sheet.width = qMax(drawing.width(), qMax(textWidth(title.text, titleSize), textWidth(name.text, nameSize)))
                  + 2 * left;
    sheet.height = band + margin + drawing.height() + qMax(margin, 20.0);

    for (const LayerName &layer : layerNames())
    {
        const QString key = QString::fromLatin1(layer.key);
        FolderLayer out;
        out.key = key;
        out.name = layer.name;
        if (key == QLatin1String("title"))
        {
            out.items = {title, name};
        }
        else
        {
            out.items = content.value(key);
            for (FolderItem &item : out.items)
            {
                if (item.isText)
                {
                    item.pos += shift;
                }
                else
                {
                    item.path.translate(shift);
                }
            }
        }
        if (!out.items.isEmpty())
        {
            sheet.layers.append(out);
        }
    }
    return sheet;
}

//---------------------------------------------------------------------------------------------------------------------
QVector<FolderStep> PatternFolder::steps(const QDomElement &patternRoot, const FolderOptions &options)
{
    const DomBlockGeometry geometry(patternRoot);
    QVector<FolderStep> list;
    int number = 0;
    for (const QDomElement &block : blocks(patternRoot))
    {
        list.append(step(block, ++number, geometry, options));
    }
    return list;
}

//---------------------------------------------------------------------------------------------------------------------
QString PatternFolder::jsx(const QVector<FolderStep> &steps, const FolderTarget &target)
{
    QStringList layers;
    for (const LayerName &layer : layerNames())
    {
        layers << quoted(layer.name);
    }

    QStringList sheets;
    for (const FolderStep &step : steps)
    {
        QStringList stepLayers;
        for (const FolderLayer &layer : step.layers)
        {
            QStringList items;
            for (const FolderItem &item : layer.items)
            {
                items << itemLiteral(item);
            }
            stepLayers << QStringLiteral("{\"name\":%1,\"items\":[\n%2]}").arg(quoted(layer.name),
                                                                               items.join(QStringLiteral(",\n")));
        }
        sheets << QStringLiteral("{\"title\":%1,\"name\":%2,\"width\":%3,\"height\":%4,\"layers\":[\n%5]}")
                      .arg(quoted(step.title), quoted(step.name), number(step.width), number(step.height),
                           stepLayers.join(QStringLiteral(",\n")));
    }

    QString script = QStringLiteral(
        "// Seamly2D: the pattern folder. One artboard per step, every kind of mark on a layer of its own.\n"
        "// Seamly2D wrote the sheets into the line below. The document is left open and is NOT saved.\n");
    script += QStringLiteral("var SEAMLY_FOLDER = {\"newDocument\":%1,\"file\":%2,\"gap\":%3,\"layers\":[%4],\"steps\":[\n%5]};\n")
                  .arg(target.newDocument ? QStringLiteral("true") : QStringLiteral("false"), quoted(target.file),
                       number(target.gap), layers.join(QLatin1Char(',')), sheets.join(QStringLiteral(",\n")));
    script += QString::fromLatin1(scriptBody);
    return script;
}

//---------------------------------------------------------------------------------------------------------------------
QString PatternFolder::blocksJsx(const QString &scriptTemplate, bool newDocument, const QString &file, qreal gap,
                                 const QVector<IllustratorBlock> &blocks)
{
    QJsonArray jsonBlocks;
    for (const IllustratorBlock &block : blocks)
    {
        QJsonObject jsonBlock;
        jsonBlock.insert(QStringLiteral("name"), block.name);
        jsonBlock.insert(QStringLiteral("svg"), block.svg);
        jsonBlock.insert(QStringLiteral("width"), block.width);
        jsonBlock.insert(QStringLiteral("height"), block.height);
        jsonBlocks.append(jsonBlock);
    }

    QJsonObject config;
    config.insert(QStringLiteral("newDocument"), newDocument);
    config.insert(QStringLiteral("file"), file);
    config.insert(QStringLiteral("gap"), gap);
    config.insert(QStringLiteral("blocks"), jsonBlocks);

    QString script = scriptTemplate;
    script.replace(QStringLiteral("/*@CONFIG@*/null"),
                   QString::fromUtf8(QJsonDocument(config).toJson(QJsonDocument::Compact)));
    return script;
}

//---------------------------------------------------------------------------------------------------------------------
bool PatternFolder::addToGroup(QDomElement &draftBlock, const QString &groupName, const QVector<quint32> &ids,
                               const std::function<quint32()> &nextId)
{
    if (draftBlock.isNull() || ids.isEmpty())
    {
        return false;
    }
    const QVector<quint32> present = members(draftBlock, groupName);
    QVector<quint32> missing;
    for (quint32 id : ids)
    {
        if (id != 0 && !present.contains(id) && !missing.contains(id))
        {
            missing.append(id);
        }
    }
    if (missing.isEmpty())
    {
        return false;
    }

    QDomDocument doc = draftBlock.ownerDocument();
    QDomElement groups = draftBlock.firstChildElement(tagGroups);
    if (groups.isNull())
    {
        groups = doc.createElement(tagGroups);
        QDomElement after = draftBlock.firstChildElement(QStringLiteral("pieces"));
        if (after.isNull())
        {
            after = draftBlock.firstChildElement(QStringLiteral("modeling"));
        }
        if (after.isNull())
        {
            after = draftBlock.firstChildElement(tagCalculation);
        }
        draftBlock.insertAfter(groups, after);
    }
    QDomElement group;
    for (QDomElement g = groups.firstChildElement(tagGroup); !g.isNull(); g = g.nextSiblingElement(tagGroup))
    {
        if (g.attribute(aName) == groupName)
        {
            group = g;
            break;
        }
    }
    if (group.isNull())
    {
        // Like the groups "Cut and Pivot" writes.
        group = doc.createElement(tagGroup);
        group.setAttribute(aId, QString::number(nextId()));
        group.setAttribute(aName, groupName);
        group.setAttribute(aVisible, QStringLiteral("true"));
        group.setAttribute(QStringLiteral("locked"), QStringLiteral("false"));
        group.setAttribute(QStringLiteral("groupColor"), QStringLiteral("black"));
        group.setAttribute(aLineType, QStringLiteral("solidLine"));
        group.setAttribute(aLineWeight, QStringLiteral("0.35"));
        groups.appendChild(group);
    }
    for (quint32 id : qAsConst(missing))
    {
        QDomElement item = doc.createElement(tagItem);
        item.setAttribute(aObject, QString::number(id));
        item.setAttribute(aTool, QString::number(id));
        group.appendChild(item);
    }
    return true;
}

//---------------------------------------------------------------------------------------------------------------------
QVector<quint32> PatternFolder::borderObjects(const QDomElement &calculation, const QVector<quint32> &outline,
                                              const BlockGeometry &geometry)
{
    QHash<quint32, QDomElement> elements;
    for (QDomElement e = calculation.firstChildElement(); !e.isNull(); e = e.nextSiblingElement())
    {
        elements.insert(e.attribute(aId).toUInt(), e);
    }

    // The outline as it came, and the places it runs through: its points and the ends of its curves.
    QVector<quint32> ids;
    QVector<QPointF> places;
    for (quint32 id : outline)
    {
        if (id == 0 || ids.contains(id))
        {
            continue;
        }
        ids.append(id);
        QPointF pos;
        QString name;
        FreeCurve curve;
        if (geometry.point(id, pos, name))
        {
            places.append(pos);
        }
        else if (geometry.curve(id, curve) && curve.nodes.size() >= 2)
        {
            places.append(curve.nodes.first().pos);
            places.append(curve.nodes.last().pos);
        }
    }

    // A line is part of the border if the outline runs through two places on it. That is so for a line between
    // two of its points, and also for one that only passes them (a point set on a line).
    const qreal unit = pointsPerUnit(calculation);
    const qreal tolerance = 0.02 * 72.0 / 25.4 / unit; // 0.02 mm in pattern units
    QVector<quint32> lines;
    for (QDomElement e = calculation.firstChildElement(tagLine); !e.isNull(); e = e.nextSiblingElement(tagLine))
    {
        const quint32 id = e.attribute(aId).toUInt();
        QPointF a;
        QPointF b;
        QString name;
        if (ids.contains(id) || e.attribute(aLineType) == none || !geometry.point(e.attribute(aFirstPoint).toUInt(), a, name)
            || !geometry.point(e.attribute(aSecondPoint).toUInt(), b, name))
        {
            continue;
        }
        Piece piece;
        piece.p[0] = a;
        piece.p[3] = b;
        QVector<QPointF> on;
        for (const QPointF &place : qAsConst(places))
        {
            if (piece.parameterOf(place, tolerance) < 0)
            {
                continue;
            }
            bool known = false;
            for (const QPointF &other : qAsConst(on))
            {
                known = known || QLineF(other, place).length() <= tolerance;
            }
            if (!known)
            {
                on.append(place);
            }
        }
        if (on.size() >= 2)
        {
            lines.append(id);
        }
    }
    std::sort(lines.begin(), lines.end());
    return ids + lines;
}
