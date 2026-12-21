/******************************************************************************
 *   @file   container_geometry.cpp
 **  @brief  Answers FreeBlock's questions from the calculated objects of the pattern.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#include "container_geometry.h"

#include "../../../ifc/xml/vabstractpattern.h"
#include "../../../vgeometry/vabstractcubicbezier.h"
#include "../../../vgeometry/vabstractcubicbezierpath.h"
#include "../../../vgeometry/varc.h"
#include "../../../vgeometry/vellipticalarc.h"
#include "../../../vgeometry/vpointf.h"
#include "../../../vgeometry/vspline.h"
#include "../../../vmisc/vabstractapplication.h"
#include "../../../vgeometry/vabstractcurve.h"
#include "../../../vpatterndb/vcontainer.h"
#include "../../../vpatterndb/vpiece.h"
#include "../../../ifc/exception/vexception.h"
#include "../vdatatool.h"
#include <QLineF>
#include "../../undocommands/bake_formulas.h"
#include "../../undocommands/replace_block_content.h"

namespace
{
QPointF units(const QPointF &pixels)
{
    return QPointF(qApp->fromPixel(pixels.x()), qApp->fromPixel(pixels.y()));
}

QSharedPointer<VGObject> object(const VContainer *data, quint32 id)
{
    if (data == nullptr || !data->DataGObjects()->contains(id))
    {
        return QSharedPointer<VGObject>();
    }
    return data->DataGObjects()->value(id);
}

void collectNames(const QDomElement &element, QSet<QString> &names)
{
    for (const QString &attribute : {QStringLiteral("name"), QStringLiteral("name1"), QStringLiteral("name2")})
    {
        if (element.hasAttribute(attribute))
        {
            names.insert(element.attribute(attribute));
        }
    }
    for (QDomElement child = element.firstChildElement(); !child.isNull(); child = child.nextSiblingElement())
    {
        collectNames(child, names);
    }
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
ContainerGeometry::ContainerGeometry(const VContainer *data, const QDomElement &patternRoot)
    : m_data(data)
{
    collectNames(patternRoot, m_names);
}

//---------------------------------------------------------------------------------------------------------------------
bool ContainerGeometry::point(quint32 id, QPointF &posInUnits, QString &name) const
{
    const QSharedPointer<VGObject> o = object(m_data, id);
    if (o.isNull() || o->getType() != GOType::Point)
    {
        return false;
    }
    const QSharedPointer<VPointF> p = o.staticCast<VPointF>();
    posInUnits = units(p->toQPointF());
    name = p->name();
    return true;
}

//---------------------------------------------------------------------------------------------------------------------
bool ContainerGeometry::curve(quint32 id, FreeCurve &curve) const
{
    const QSharedPointer<VGObject> o = object(m_data, id);
    if (o.isNull())
    {
        return false;
    }
    QVector<VSpline> parts;
    if (o->getType() == GOType::Spline || o->getType() == GOType::CubicBezier)
    {
        const QSharedPointer<VAbstractCubicBezier> c = o.staticCast<VAbstractCubicBezier>();
        parts.append(VSpline(c->GetP1(), static_cast<QPointF>(c->GetP2()), static_cast<QPointF>(c->GetP3()),
                             c->GetP4()));
    }
    else if (o->getType() == GOType::SplinePath || o->getType() == GOType::CubicBezierPath)
    {
        const QSharedPointer<VAbstractCubicBezierPath> path = o.staticCast<VAbstractCubicBezierPath>();
        for (qint32 i = 1; i <= path->CountSubSpl(); ++i)
        {
            parts.append(path->GetSpline(i));
        }
    }
    if (parts.isEmpty())
    {
        return false;
    }
    curve.nodes.clear();
    FreeNode node;
    node.pos = units(static_cast<QPointF>(parts.first().GetP1()));
    node.angle1 = fmod(parts.first().GetStartAngle() + 180.0, 360.0);
    for (const VSpline &part : qAsConst(parts))
    {
        node.angle2 = part.GetStartAngle();
        node.length2 = qApp->fromPixel(part.GetC1Length());
        curve.nodes.append(node);
        node = FreeNode();
        node.pos = units(static_cast<QPointF>(part.GetP4()));
        node.angle1 = part.GetEndAngle();
        node.length1 = qApp->fromPixel(part.GetC2Length());
        node.angle2 = fmod(part.GetEndAngle() + 180.0, 360.0);
    }
    curve.nodes.append(node);
    return true;
}

//---------------------------------------------------------------------------------------------------------------------
bool ContainerGeometry::arc(quint32 id, FreeArc &arc) const
{
    const QSharedPointer<VGObject> o = object(m_data, id);
    if (o.isNull())
    {
        return false;
    }
    if (o->getType() == GOType::Arc)
    {
        const QSharedPointer<VArc> a = o.staticCast<VArc>();
        arc.elliptical = false;
        arc.center = units(static_cast<QPointF>(a->GetCenter()));
        arc.radius1 = qApp->fromPixel(a->GetRadius());
        arc.f1 = a->GetStartAngle();
        arc.f2 = a->GetEndAngle();
        if (a->IsFlipped())
        {
            // A mirrored arc runs clockwise; the file only knows counter-clockwise arcs, so swap the ends.
            qSwap(arc.f1, arc.f2);
        }
        return true;
    }
    if (o->getType() == GOType::EllipticalArc)
    {
        const QSharedPointer<VEllipticalArc> a = o.staticCast<VEllipticalArc>();
        arc.elliptical = true;
        arc.center = units(static_cast<QPointF>(a->GetCenter()));
        arc.radius1 = qApp->fromPixel(a->GetRadius1());
        arc.radius2 = qApp->fromPixel(a->GetRadius2());
        arc.rotation = a->getRotationAngle();
        arc.f1 = a->GetStartAngle();
        arc.f2 = a->GetEndAngle();
        if (a->IsFlipped())
        {
            qSwap(arc.f1, arc.f2);
        }
        return true;
    }
    return false;
}

//---------------------------------------------------------------------------------------------------------------------
bool ContainerGeometry::evaluate(const QDomElement &element, const QString &formula, QString &number) const
{
    return BakeFormulas::bake(m_data, element, formula, number);
}

//---------------------------------------------------------------------------------------------------------------------
QString ContainerGeometry::newPointName() const
{
    QString name;
    do
    {
        name = QStringLiteral("F%1").arg(++m_counter);
    } while (m_names.contains(name) || !VContainer::IsUnique(name));
    m_names.insert(name);
    return name;
}

//---------------------------------------------------------------------------------------------------------------------
bool FreeBlock::run(VAbstractPattern *doc, const VContainer *data, const QString &blockName, QString *error)
{
    if (doc == nullptr || data == nullptr)
    {
        return false;
    }
    const QDomElement block = doc->getDraftBlockElement(blockName);
    if (block.isNull())
    {
        return false;
    }
    const QDomElement root = doc->documentElement();
    const ContainerGeometry geometry(data, root);
    QDomElement after = block.cloneNode(true).toElement();
    QDomElement calculation = after.firstChildElement(VAbstractPattern::TagCalculation);
    const Result result = rewrite(calculation, geometry, referencedIds(root),
                                  []() { return VContainer::getNextId(); });
    if (!result.error.isEmpty() && error != nullptr)
    {
        *error = result.error;
    }
    if (!result.changed)
    {
        return false;
    }
    fixGroups(after);
    const QVector<DraftBlockSwap> list{{block.attribute(QStringLiteral("name")), block.cloneNode(true).toElement(), after}};
    auto *command = new ReplaceBlockContent(doc, list, tr("make block independent"));
    QObject::connect(command, &ReplaceBlockContent::NeedFullParsing, doc, &VAbstractPattern::NeedFullParsing);
    qApp->getUndoStack()->push(command);
    return true;
}

namespace
{
qreal distanceToPolyline(const QPointF &p, const QVector<QPointF> &line)
{
    if (line.isEmpty())
    {
        return 1e9;
    }
    qreal best = QLineF(p, line.first()).length();
    for (int i = 1; i < line.size(); ++i)
    {
        const QPointF a = line.at(i - 1);
        const QPointF ab = line.at(i) - a;
        const qreal length2 = ab.x() * ab.x() + ab.y() * ab.y();
        qreal t = 0;
        if (length2 > 0)
        {
            const QPointF ap = p - a;
            t = qBound(0.0, (ap.x() * ab.x() + ap.y() * ab.y()) / length2, 1.0);
        }
        best = qMin(best, QLineF(p, a + ab * t).length());
    }
    return best;
}

bool covers(const QVector<QPointF> &points, const QVector<QPointF> &line, qreal tolerance)
{
    for (const QPointF &p : points)
    {
        if (distanceToPolyline(p, line) > tolerance)
        {
            return false;
        }
    }
    return true;
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
GeometrySnapshot takeSnapshot(const VContainer *data)
{
    GeometrySnapshot snapshot;
    if (data == nullptr)
    {
        return snapshot;
    }
    const QHash<quint32, QSharedPointer<VGObject>> *objects = data->DataGObjects();
    for (auto it = objects->constBegin(); it != objects->constEnd(); ++it)
    {
        const QSharedPointer<VGObject> o = it.value();
        if (o.isNull() || o->getMode() != Draw::Calculation)
        {
            continue;
        }
        const QString key = QLatin1Char('o') + QString::number(it.key());
        if (o->getType() == GOType::Point)
        {
            snapshot.insert(key, {o.staticCast<VPointF>()->toQPointF()});
        }
        else if (o->getType() != GOType::Unknown)
        {
            snapshot.insert(key, o.staticCast<VAbstractCurve>()->getPoints());
        }
    }
    const QHash<quint32, VPiece> *pieces = data->DataPieces();
    for (auto it = pieces->constBegin(); it != pieces->constEnd(); ++it)
    {
        // A piece is drawn from the data its own tool keeps; the container at hand ends at the active draft block.
        try
        {
            const VDataTool *tool = VAbstractPattern::getTool(it.key());
            const VContainer own = tool->getData();
            snapshot.insert(QLatin1Char('p') + QString::number(it.key()), it.value().mainPathPoints(&own));
        }
        catch (const VException &)
        {
            continue;
        }
    }
    return snapshot;
}

//---------------------------------------------------------------------------------------------------------------------
QStringList movedObjects(const GeometrySnapshot &before, const GeometrySnapshot &after, qreal pointTolerance,
                         qreal curveTolerance)
{
    QStringList moved;
    for (auto it = before.constBegin(); it != before.constEnd(); ++it)
    {
        if (!after.contains(it.key()))
        {
            continue;
        }
        const QVector<QPointF> a = it.value();
        const QVector<QPointF> b = after.value(it.key());
        bool same = false;
        if (a.size() == 1 || b.size() == 1)
        {
            same = a.size() == b.size() && QLineF(a.first(), b.first()).length() <= pointTolerance;
        }
        else
        {
            same = a.isEmpty() == b.isEmpty() && covers(a, b, curveTolerance) && covers(b, a, curveTolerance);
        }
        if (!same)
        {
            moved.append(it.key());
        }
    }
    moved.sort();
    return moved;
}
