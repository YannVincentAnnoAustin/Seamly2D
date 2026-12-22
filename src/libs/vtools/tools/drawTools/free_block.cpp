/******************************************************************************
 *   @file   free_block.cpp
 **  @brief  Turns a whole draft block into free objects (points, lines, curves, arcs).
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#include "free_block.h"

#include <QDomDocument>
#include <QHash>
#include <QStringList>
#include <QtMath>

#include "toolpoint/free_point.h"

namespace
{
const QString tagPoint     = QStringLiteral("point");
const QString tagLine      = QStringLiteral("line");
const QString tagSpline    = QStringLiteral("spline");
const QString tagArc       = QStringLiteral("arc");
const QString tagElArc     = QStringLiteral("elArc");
const QString tagOperation = QStringLiteral("operation");
const QString tagPathPoint = QStringLiteral("pathPoint");
const QString tagItem      = QStringLiteral("item");

const QString aId       = QStringLiteral("id");
const QString aType     = QStringLiteral("type");
const QString aName     = QStringLiteral("name");
const QString aMx       = QStringLiteral("mx");
const QString aMy       = QStringLiteral("my");
const QString aShowName = QStringLiteral("showPointName");
const QString aX        = QStringLiteral("x");
const QString aY        = QStringLiteral("y");
const QString aLineType = QStringLiteral("lineType");
const QString aLineWeight = QStringLiteral("lineWeight");
const QString aLineColor  = QStringLiteral("lineColor");
const QString aColor    = QStringLiteral("color");
const QString aPenStyle = QStringLiteral("penStyle");
const QString aFirstPoint  = QStringLiteral("firstPoint");
const QString aSecondPoint = QStringLiteral("secondPoint");
const QString aIdObject = QStringLiteral("idObject");
const QString aCenter   = QStringLiteral("center");

const QString typeSingle = QStringLiteral("single");
const QString none       = QStringLiteral("none");

/** Coordinates that mean the same place (pattern units). */
const qreal samePlace = 1e-4;

QString number(qreal value)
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

bool isNumber(const QString &text)
{
    bool ok = false;
    text.toDouble(&ok);
    return ok;
}

bool isNear(const QPointF &a, const QPointF &b)
{
    return qAbs(a.x() - b.x()) < samePlace && qAbs(a.y() - b.y()) < samePlace;
}

void copyAttributes(const QDomElement &from, QDomElement &to, const QStringList &names)
{
    for (const QString &attribute : names)
    {
        if (from.hasAttribute(attribute))
        {
            to.setAttribute(attribute, from.attribute(attribute));
        }
    }
}

QDomElement singlePoint(QDomDocument &doc, quint32 id, const QString &name, const QPointF &pos)
{
    QDomElement point = doc.createElement(tagPoint);
    point.setAttribute(aId, QString::number(id));
    point.setAttribute(aType, typeSingle);
    point.setAttribute(aName, name);
    point.setAttribute(aX, number(pos.x()));
    point.setAttribute(aY, number(pos.y()));
    return point;
}

/** Attributes holding a formula, per tag (and for the children of a spline path). */
QStringList formulaAttributes(const QString &tag)
{
    if (tag == tagSpline || tag == tagPathPoint)
    {
        return {QStringLiteral("angle1"), QStringLiteral("angle2"), QStringLiteral("length1"),
                QStringLiteral("length2")};
    }
    if (tag == tagArc)
    {
        return {QStringLiteral("radius"), QStringLiteral("angle1"), QStringLiteral("angle2"),
                QStringLiteral("length")};
    }
    if (tag == tagElArc)
    {
        return {QStringLiteral("radius1"), QStringLiteral("radius2"), QStringLiteral("angle1"),
                QStringLiteral("angle2"), QStringLiteral("rotationAngle")};
    }
    return {};
}

bool hasFormula(const QDomElement &element)
{
    for (const QString &attribute : formulaAttributes(element.tagName()))
    {
        if (element.hasAttribute(attribute) && !isNumber(element.attribute(attribute)))
        {
            return true;
        }
    }
    return false;
}

bool curveHasFormula(const QDomElement &element)
{
    if (hasFormula(element))
    {
        return true;
    }
    for (QDomElement child = element.firstChildElement(tagPathPoint); !child.isNull();
         child = child.nextSiblingElement(tagPathPoint))
    {
        if (hasFormula(child))
        {
            return true;
        }
    }
    return false;
}

QString label(const QDomElement &element)
{
    const QString name = element.attribute(aName);
    return name.isEmpty() ? QStringLiteral("%1 %2").arg(element.tagName(), element.attribute(aId)) : name;
}

/** Where a point tool draws its line from. */
QStringList lineBases(const QString &type)
{
    if (type == QLatin1String("curveIntersectAxis"))
    {
        return {QStringLiteral("basePoint")};
    }
    return FreePoint::lineBaseAttributes(type);
}

class Rewriter
{
public:
    Rewriter(QDomElement &calculation, const BlockGeometry &geometry, const QSet<quint32> &used,
             const std::function<quint32()> &nextId)
        : m_calculation(calculation),
          m_doc(calculation.ownerDocument()),
          m_geometry(geometry),
          m_used(used),
          m_nextId(nextId)
    {}

    bool run()
    {
        QVector<QDomElement> elements;
        for (QDomElement e = m_calculation.firstChildElement(); !e.isNull(); e = e.nextSiblingElement())
        {
            elements.append(e);
        }
        for (QDomElement &element : elements)
        {
            const QString tag = element.tagName();
            bool ok = true;
            if (tag == tagPoint)
            {
                ok = point(element);
            }
            else if (tag == tagSpline && !interactiveTypes().contains(element.attribute(aType))
                     && !element.attribute(aType).startsWith(QLatin1String("modeling")))
            {
                ok = plainSpline(element);
            }
            else if (tag == tagSpline || tag == tagArc || tag == tagElArc)
            {
                ok = formulas(element);
            }
            else if (tag == tagOperation)
            {
                ok = operation(element);
            }
            if (!ok)
            {
                return false;
            }
        }
        return true;
    }

    bool    changed{false};
    QString error;

private:
    QDomElement          &m_calculation;
    QDomDocument          m_doc;
    const BlockGeometry  &m_geometry;
    const QSet<quint32>  &m_used;
    std::function<quint32()> m_nextId;

    bool fail(const QString &message)
    {
        error = message;
        return false;
    }

    QDomElement find(quint32 id) const
    {
        const QString text = QString::number(id);
        for (QDomElement e = m_calculation.firstChildElement(); !e.isNull(); e = e.nextSiblingElement())
        {
            if (e.attribute(aId) == text)
            {
                return e;
            }
        }
        return QDomElement();
    }

    /** Puts @p list where @p old was, in order. */
    void replace(QDomElement &old, const QVector<QDomElement> &list)
    {
        QDomNode after = old;
        for (const QDomElement &element : list)
        {
            after = m_calculation.insertAfter(element, after);
        }
        m_calculation.removeChild(old);
        changed = true;
    }

    bool point(QDomElement &old)
    {
        const QString type = old.attribute(aType);
        if (type == typeSingle)
        {
            return true;
        }
        QVector<QDomElement> list;
        if (type == QLatin1String("trueDarts"))
        {
            for (const QString &n : {QStringLiteral("1"), QStringLiteral("2")})
            {
                const quint32 id = old.attribute(QStringLiteral("point") + n).toUInt();
                QPointF pos;
                QString name;
                if (!m_geometry.point(id, pos, name))
                {
                    return fail(FreeBlock::tr("Point %1 has no position.").arg(old.attribute(aName + n)));
                }
                QDomElement p = singlePoint(m_doc, id, old.attribute(aName + n, name), pos);
                for (const QString &attribute : {aMx, aMy, aShowName})
                {
                    if (old.hasAttribute(attribute + n))
                    {
                        p.setAttribute(attribute, old.attribute(attribute + n));
                    }
                }
                list.append(p);
            }
            replace(old, list);
            return true;
        }

        const quint32 id = old.attribute(aId).toUInt();
        QPointF pos;
        QString name;
        if (!m_geometry.point(id, pos, name))
        {
            return fail(FreeBlock::tr("Point %1 has no position.").arg(label(old)));
        }
        QDomElement p = singlePoint(m_doc, id, old.attribute(aName, name), pos);
        copyAttributes(old, p, {aMx, aMy, aShowName});
        list.append(p);

        const QString lineType = old.attribute(aLineType, none);
        if (lineType != none)
        {
            for (const QString &base : lineBases(type))
            {
                if (!old.hasAttribute(base))
                {
                    continue;
                }
                QDomElement line = m_doc.createElement(tagLine);
                line.setAttribute(aId, QString::number(m_nextId()));
                line.setAttribute(aFirstPoint, old.attribute(base));
                line.setAttribute(aSecondPoint, old.attribute(aId));
                line.setAttribute(aLineType, lineType);
                copyAttributes(old, line, {aLineWeight, aLineColor});
                list.append(line);
            }
        }

        if (type == QLatin1String("cutArc"))
        {
            // The two halves of a cut arc are objects of their own (id + 1, id + 2) that pieces can use.
            for (quint32 half : {id + 1, id + 2})
            {
                FreeArc arc;
                if (m_used.contains(half) && m_geometry.arc(half, arc))
                {
                    const QDomElement source = find(old.attribute(QStringLiteral("arc")).toUInt());
                    const quint32 center = source.attribute(aCenter).toUInt();
                    list.append(arcElement(half, center, arc, source));
                }
            }
        }
        replace(old, list);
        return true;
    }

    static QStringList interactiveTypes()
    {
        return {QStringLiteral("simpleInteractive"), QStringLiteral("pathInteractive")};
    }

    QDomElement splineElement(quint32 id, const FreeCurve &curve, const QVector<quint32> &ids)
    {
        QDomElement spline = m_doc.createElement(tagSpline);
        spline.setAttribute(aId, QString::number(id));
        if (curve.nodes.size() == 2)
        {
            spline.setAttribute(aType, QStringLiteral("simpleInteractive"));
            spline.setAttribute(QStringLiteral("point1"), QString::number(ids.at(0)));
            spline.setAttribute(QStringLiteral("point4"), QString::number(ids.at(1)));
            spline.setAttribute(QStringLiteral("angle1"), number(curve.nodes.at(0).angle2));
            spline.setAttribute(QStringLiteral("angle2"), number(curve.nodes.at(1).angle1));
            spline.setAttribute(QStringLiteral("length1"), number(curve.nodes.at(0).length2));
            spline.setAttribute(QStringLiteral("length2"), number(curve.nodes.at(1).length1));
        }
        else
        {
            spline.setAttribute(aType, QStringLiteral("pathInteractive"));
            for (int i = 0; i < curve.nodes.size(); ++i)
            {
                const FreeNode &node = curve.nodes.at(i);
                QDomElement child = m_doc.createElement(tagPathPoint);
                child.setAttribute(QStringLiteral("pSpline"), QString::number(ids.at(i)));
                child.setAttribute(QStringLiteral("angle1"), number(node.angle1));
                child.setAttribute(QStringLiteral("angle2"), number(node.angle2));
                child.setAttribute(QStringLiteral("length1"), number(node.length1));
                child.setAttribute(QStringLiteral("length2"), number(node.length2));
                spline.appendChild(child);
            }
        }
        return spline;
    }

    /**
     * Curves of the older kinds (through control points, or with curvature factors) become curves with handles,
     * so everything that edits a free block only meets two kinds of curve. The shape stays.
     */
    bool plainSpline(QDomElement &old)
    {
        const QString type = old.attribute(aType);
        const quint32 id = old.attribute(aId).toUInt();
        QVector<quint32> ids;
        if (old.hasAttribute(QStringLiteral("point1")))
        {
            ids = {old.attribute(QStringLiteral("point1")).toUInt(), old.attribute(QStringLiteral("point4")).toUInt()};
        }
        else
        {
            const bool throughControls = type == QLatin1String("cubicBezierPath");
            int index = 0;
            for (QDomElement child = old.firstChildElement(tagPathPoint); !child.isNull();
                 child = child.nextSiblingElement(tagPathPoint), ++index)
            {
                if (!throughControls || index % 3 == 0)
                {
                    ids.append(child.attribute(QStringLiteral("pSpline")).toUInt());
                }
            }
        }
        FreeCurve curve;
        if (!m_geometry.curve(id, curve) || curve.nodes.size() != ids.size() || ids.size() < 2)
        {
            return fail(FreeBlock::tr("The curve %1 can't be read.").arg(id));
        }
        QDomElement spline = splineElement(id, curve, ids);
        copyStyle(old, spline);
        replace(old, {spline});
        return true;
    }

    bool formulas(QDomElement &element)
    {
        if (!curveHasFormula(element))
        {
            return true;
        }
        QDomElement copy = element.cloneNode(true).toElement();
        QVector<QDomElement> targets{copy};
        for (QDomElement child = copy.firstChildElement(tagPathPoint); !child.isNull();
             child = child.nextSiblingElement(tagPathPoint))
        {
            targets.append(child);
        }
        for (QDomElement &target : targets)
        {
            for (const QString &attribute : formulaAttributes(target.tagName()))
            {
                if (!target.hasAttribute(attribute) || isNumber(target.attribute(attribute)))
                {
                    continue;
                }
                QString value;
                if (!m_geometry.evaluate(element, target.attribute(attribute), value))
                {
                    return fail(FreeBlock::tr("The formula \"%1\" of %2 can't be calculated.")
                                    .arg(target.attribute(attribute), label(element)));
                }
                target.setAttribute(attribute, value);
            }
        }
        m_calculation.replaceChild(copy, element);
        changed = true;
        return true;
    }

    QDomElement arcElement(quint32 id, quint32 center, const FreeArc &arc, const QDomElement &style)
    {
        QDomElement element = m_doc.createElement(arc.elliptical ? tagElArc : tagArc);
        element.setAttribute(aId, QString::number(id));
        element.setAttribute(aCenter, QString::number(center));
        if (arc.elliptical)
        {
            element.setAttribute(QStringLiteral("radius1"), number(arc.radius1));
            element.setAttribute(QStringLiteral("radius2"), number(arc.radius2));
            element.setAttribute(QStringLiteral("rotationAngle"), number(arc.rotation));
        }
        else
        {
            element.setAttribute(aType, QStringLiteral("simple"));
            element.setAttribute(QStringLiteral("radius"), number(arc.radius1));
        }
        element.setAttribute(QStringLiteral("angle1"), number(arc.f1));
        element.setAttribute(QStringLiteral("angle2"), number(arc.f2));
        copyStyle(style, element);
        return element;
    }

    static void copyStyle(const QDomElement &from, QDomElement &to)
    {
        to.setAttribute(aColor, from.attribute(aColor, QStringLiteral("black")));
        copyAttributes(from, to, {aPenStyle, aLineWeight});
    }

    /** The id of a point at @p pos among @p candidates, or a new free point added to @p list. */
    quint32 pointAt(const QPointF &pos, const QHash<quint32, QPointF> &candidates, QVector<QDomElement> &list,
                    QHash<quint32, QPointF> &created)
    {
        for (auto it = candidates.constBegin(); it != candidates.constEnd(); ++it)
        {
            if (isNear(it.value(), pos))
            {
                return it.key();
            }
        }
        for (auto it = created.constBegin(); it != created.constEnd(); ++it)
        {
            if (isNear(it.value(), pos))
            {
                return it.key();
            }
        }
        const quint32 id = m_nextId();
        QDomElement p = singlePoint(m_doc, id, m_geometry.newPointName(), pos);
        p.setAttribute(aMx, QStringLiteral("0.132292"));
        p.setAttribute(aMy, QStringLiteral("0.264583"));
        p.setAttribute(aShowName, QStringLiteral("false"));
        list.append(p);
        created.insert(id, pos);
        return id;
    }

    bool operation(QDomElement &old)
    {
        struct Pair
        {
            QDomElement source;
            QDomElement destination;
        };
        QVector<Pair> pairs;
        QDomElement s = old.firstChildElement(QStringLiteral("source")).firstChildElement(tagItem);
        QDomElement d = old.firstChildElement(QStringLiteral("destination")).firstChildElement(tagItem);
        for (; !s.isNull() && !d.isNull(); s = s.nextSiblingElement(tagItem), d = d.nextSiblingElement(tagItem))
        {
            pairs.append({s, d});
        }

        // Points first: the copies of curves hang on them.
        QVector<QDomElement> points;
        QVector<QDomElement> others;
        QHash<quint32, QPointF> copies;
        QHash<quint32, QPointF> created;
        for (const Pair &pair : qAsConst(pairs))
        {
            const quint32 id = pair.destination.attribute(aIdObject).toUInt();
            QPointF pos;
            QString name;
            if (!m_geometry.point(id, pos, name))
            {
                continue;
            }
            QDomElement p = singlePoint(m_doc, id, name, pos);
            copyAttributes(pair.destination, p, {aMx, aMy, aShowName});
            const QDomElement source = find(pair.source.attribute(aIdObject).toUInt());
            if (!p.hasAttribute(aShowName) && source.hasAttribute(aShowName))
            {
                p.setAttribute(aShowName, source.attribute(aShowName));
            }
            points.append(p);
            copies.insert(id, pos);
        }

        for (const Pair &pair : qAsConst(pairs))
        {
            const quint32 id = pair.destination.attribute(aIdObject).toUInt();
            if (copies.contains(id))
            {
                continue;
            }
            const QDomElement source = find(pair.source.attribute(aIdObject).toUInt());
            QDomElement style = m_doc.createElement(QStringLiteral("style"));
            copyStyle(source, style);
            // An item of the operation can carry its own look.
            if (pair.source.hasAttribute(aColor))
            {
                style.setAttribute(aColor, pair.source.attribute(aColor));
            }
            if (pair.source.hasAttribute(aLineType))
            {
                style.setAttribute(aPenStyle, pair.source.attribute(aLineType));
            }
            copyAttributes(pair.source, style, {aLineWeight});

            FreeCurve curve;
            FreeArc arc;
            if (m_geometry.curve(id, curve) && curve.nodes.size() >= 2)
            {
                QVector<quint32> ids;
                for (const FreeNode &node : qAsConst(curve.nodes))
                {
                    ids.append(pointAt(node.pos, copies, points, created));
                }
                QDomElement spline = splineElement(id, curve, ids);
                copyStyle(style, spline);
                others.append(spline);
            }
            else if (m_geometry.arc(id, arc))
            {
                const quint32 center = pointAt(arc.center, copies, points, created);
                others.append(arcElement(id, center, arc, style));
            }
            else
            {
                return fail(FreeBlock::tr("The copy %1 of an operation can't be read.").arg(id));
            }
        }
        replace(old, points + others);
        return true;
    }
};
} // namespace

//---------------------------------------------------------------------------------------------------------------------
FreeBlock::Result FreeBlock::rewrite(QDomElement &calculation, const BlockGeometry &geometry,
                                     const QSet<quint32> &used, const std::function<quint32()> &nextId)
{
    Result result;
    if (calculation.isNull())
    {
        return result;
    }
    // Work on a copy, so an error leaves the block as it was.
    QDomElement work = calculation.cloneNode(true).toElement();
    Rewriter rewriter(work, geometry, used, nextId);
    if (!rewriter.run())
    {
        result.error = rewriter.error;
        return result;
    }
    if (rewriter.changed)
    {
        calculation.parentNode().replaceChild(work, calculation);
        calculation = work;
        result.changed = true;
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
void FreeBlock::fixGroups(QDomElement &draftBlock)
{
    QSet<QString> ids;
    const QDomElement calculation = draftBlock.firstChildElement(QStringLiteral("calculation"));
    for (QDomElement e = calculation.firstChildElement(); !e.isNull(); e = e.nextSiblingElement())
    {
        ids.insert(e.attribute(aId));
    }
    const QDomElement groups = draftBlock.firstChildElement(QStringLiteral("groups"));
    for (QDomElement group = groups.firstChildElement(); !group.isNull(); group = group.nextSiblingElement())
    {
        for (QDomElement item = group.firstChildElement(tagItem); !item.isNull();
             item = item.nextSiblingElement(tagItem))
        {
            const QString tool = item.attribute(QStringLiteral("tool"));
            const QString object = item.attribute(QStringLiteral("object"));
            if (!ids.contains(tool) && ids.contains(object))
            {
                item.setAttribute(QStringLiteral("tool"), object);
            }
        }
    }
}

//---------------------------------------------------------------------------------------------------------------------
bool FreeBlock::isFree(const QDomElement &calculation)
{
    for (QDomElement e = calculation.firstChildElement(); !e.isNull(); e = e.nextSiblingElement())
    {
        const QString tag = e.tagName();
        if (tag == tagOperation || (tag == tagPoint && e.attribute(aType) != typeSingle))
        {
            return false;
        }
        if (tag == tagSpline && e.attribute(aType) != QLatin1String("simpleInteractive")
            && e.attribute(aType) != QLatin1String("pathInteractive"))
        {
            return false;
        }
        if ((tag == tagSpline || tag == tagArc || tag == tagElArc) && curveHasFormula(e))
        {
            return false;
        }
    }
    return true;
}

//---------------------------------------------------------------------------------------------------------------------
QSet<quint32> FreeBlock::referencedIds(const QDomElement &patternRoot)
{
    static const QStringList attributes{aIdObject,
                                        QStringLiteral("object"),
                                        QStringLiteral("arc"),
                                        QStringLiteral("firstArc"),
                                        QStringLiteral("secondArc"),
                                        QStringLiteral("curve"),
                                        QStringLiteral("curve1"),
                                        QStringLiteral("curve2")};
    QSet<quint32> ids;
    QVector<QDomElement> stack{patternRoot};
    while (!stack.isEmpty())
    {
        const QDomElement element = stack.takeLast();
        for (const QString &attribute : attributes)
        {
            if (element.hasAttribute(attribute))
            {
                ids.insert(element.attribute(attribute).toUInt());
            }
        }
        for (QDomElement child = element.firstChildElement(); !child.isNull(); child = child.nextSiblingElement())
        {
            stack.append(child);
        }
    }
    return ids;
}
