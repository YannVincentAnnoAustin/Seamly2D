/**************************************************************************
 **  @file   free_point.cpp
 **  @brief  Turn a constructed point into a free point that keeps its id.
 **
 **  This source code is part of the Seamly2D project, a pattern making
 **  program to create and model patterns of clothing.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 **************************************************************************/

#include "free_point.h"

#include <QDomDocument>
#include <QStringList>

#include "../../../../ifc/ifcdef.h"
#include "../../../../ifc/xml/vabstractpattern.h"
#include "../../../../vmisc/vabstractapplication.h"
#include "../../../../vpatterndb/vcontainer.h"
#include "../../../undocommands/bake_formulas.h"

namespace
{
const QString tagPoint       = QStringLiteral("point");
const QString tagLine        = QStringLiteral("line");
const QString attrId         = QStringLiteral("id");
const QString attrType       = QStringLiteral("type");
const QString lineTypeNone   = QStringLiteral("none");

QDomElement findPoint(const QDomElement &calculation, quint32 id)
{
    for (QDomElement element = calculation.firstChildElement(tagPoint); !element.isNull();
         element = element.nextSiblingElement(tagPoint))
    {
        if (element.attribute(attrId).toUInt() == id)
        {
            return element;
        }
    }
    return QDomElement();
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
bool FreePoint::canFree(const QString &toolType)
{
    static const QStringList types{
        QStringLiteral("endLine"), QStringLiteral("alongLine"), QStringLiteral("normal"),
        QStringLiteral("bisector"), QStringLiteral("shoulder"), QStringLiteral("height"),
        QStringLiteral("lineIntersectAxis"), QStringLiteral("lineIntersect"), QStringLiteral("triangle"),
        QStringLiteral("pointOfContact"), QStringLiteral("pointOfIntersectionArcs"),
        QStringLiteral("pointOfIntersectionCircles"), QStringLiteral("pointFromCircleAndTangent"),
        QStringLiteral("pointFromArcAndTangent"), QStringLiteral("pointOfIntersectionCurves"),
        QStringLiteral("intersectXY")};
    return types.contains(toolType);
}

//---------------------------------------------------------------------------------------------------------------------
QStringList FreePoint::lineBaseAttributes(const QString &toolType)
{
    if (toolType == QLatin1String("endLine") || toolType == QLatin1String("height")
        || toolType == QLatin1String("lineIntersectAxis"))
    {
        return {AttrBasePoint};
    }
    if (toolType == QLatin1String("alongLine") || toolType == QLatin1String("normal"))
    {
        return {AttrFirstPoint};
    }
    if (toolType == QLatin1String("bisector"))
    {
        return {AttrSecondPoint};
    }
    if (toolType == QLatin1String("shoulder"))
    {
        return {AttrP1Line};
    }
    if (toolType == QLatin1String("intersectXY"))
    {
        return {AttrFirstPoint, AttrSecondPoint};
    }
    return {};
}

//---------------------------------------------------------------------------------------------------------------------
bool FreePoint::rewrite(QDomElement &calculation, quint32 pointId, QPointF positionInUnits,
                        const std::function<quint32()> &nextId)
{
    QDomElement old = findPoint(calculation, pointId);
    if (old.isNull())
    {
        return false;
    }
    const QString type = old.attribute(attrType);
    if (!canFree(type))
    {
        return false;
    }

    QDomDocument doc = calculation.ownerDocument();
    QDomElement point = doc.createElement(tagPoint);
    point.setAttribute(attrId, old.attribute(attrId));
    point.setAttribute(attrType, QStringLiteral("single"));
    for (const QString &attribute : {AttrName, AttrMx, AttrMy, AttrShowPointName})
    {
        if (old.hasAttribute(attribute))
        {
            point.setAttribute(attribute, old.attribute(attribute));
        }
    }
    point.setAttribute(AttrX, BakeFormulas::number(positionInUnits.x()));
    point.setAttribute(AttrY, BakeFormulas::number(positionInUnits.y()));

    const QString lineType = old.attribute(AttrLineType, lineTypeNone);
    QVector<QDomElement> lines;
    if (lineType != lineTypeNone)
    {
        for (const QString &baseAttribute : lineBaseAttributes(type))
        {
            if (!old.hasAttribute(baseAttribute))
            {
                continue;
            }
            QDomElement line = doc.createElement(tagLine);
            line.setAttribute(attrId, QString::number(nextId()));
            line.setAttribute(AttrFirstPoint, old.attribute(baseAttribute));
            line.setAttribute(AttrSecondPoint, old.attribute(attrId));
            line.setAttribute(AttrLineType, lineType);
            for (const QString &attribute : {AttrLineWeight, AttrLineColor})
            {
                if (old.hasAttribute(attribute))
                {
                    line.setAttribute(attribute, old.attribute(attribute));
                }
            }
            lines.append(line);
        }
    }

    calculation.replaceChild(point, old);
    QDomElement after = point;
    for (const QDomElement &line : lines)
    {
        calculation.insertAfter(line, after);
        after = line;
    }
    return true;
}

//---------------------------------------------------------------------------------------------------------------------
QVector<DraftBlockSwap> FreePoint::swaps(const QDomElement &draftBlock, const QVector<FreePointRequest> &requests,
                                         const std::function<quint32()> &nextId)
{
    if (draftBlock.isNull())
    {
        return {};
    }
    QDomElement after = draftBlock.cloneNode(true).toElement();
    QDomElement calculation = after.firstChildElement(VAbstractPattern::TagCalculation);
    bool changed = false;
    for (const FreePointRequest &request : requests)
    {
        changed |= rewrite(calculation, request.id, request.positionInUnits, nextId);
    }
    if (!changed)
    {
        return {};
    }
    return {{draftBlock.attribute(AttrName), draftBlock.cloneNode(true).toElement(), after}};
}

//---------------------------------------------------------------------------------------------------------------------
bool FreePoint::run(VAbstractPattern *doc, const QVector<FreePointRequest> &requests)
{
    if (doc == nullptr)
    {
        return false;
    }
    const QDomElement block = doc->getDraftBlockElement(doc->getActiveDraftBlockName());
    const QVector<DraftBlockSwap> list = swaps(block, requests, []() { return VContainer::getNextId(); });
    if (list.isEmpty())
    {
        return false;
    }
    auto *command = new ReplaceBlockContent(doc, list, tr("make point independent"));
    QObject::connect(command, &ReplaceBlockContent::NeedFullParsing, doc, &VAbstractPattern::NeedFullParsing);
    qApp->getUndoStack()->push(command);
    return true;
}

//---------------------------------------------------------------------------------------------------------------------
QVector<quint32> FreePoint::plainLinesOf(const QDomElement &calculation, quint32 pointId)
{
    QVector<quint32> ids;
    const QString id = QString::number(pointId);
    for (QDomElement line = calculation.firstChildElement(tagLine); !line.isNull();
         line = line.nextSiblingElement(tagLine))
    {
        if (line.attribute(AttrFirstPoint) == id || line.attribute(AttrSecondPoint) == id)
        {
            ids.append(line.attribute(attrId).toUInt());
        }
    }
    return ids;
}

//---------------------------------------------------------------------------------------------------------------------
bool FreePoint::removeWithLines(QDomElement &calculation, quint32 pointId)
{
    QDomElement point = findPoint(calculation, pointId);
    if (point.isNull())
    {
        return false;
    }
    const QVector<quint32> lines = plainLinesOf(calculation, pointId);
    QList<QDomElement> doomed{point};
    for (QDomElement line = calculation.firstChildElement(tagLine); !line.isNull();
         line = line.nextSiblingElement(tagLine))
    {
        if (lines.contains(line.attribute(attrId).toUInt()))
        {
            doomed.append(line);
        }
    }
    for (QDomElement &element : doomed)
    {
        calculation.removeChild(element);
    }
    return true;
}

//---------------------------------------------------------------------------------------------------------------------
bool FreePoint::deleteWithLines(VAbstractPattern *doc, quint32 pointId)
{
    if (doc == nullptr)
    {
        return false;
    }
    const QDomElement block = doc->getDraftBlockElement(doc->getActiveDraftBlockName());
    if (block.isNull())
    {
        return false;
    }
    QDomElement after = block.cloneNode(true).toElement();
    QDomElement calculation = after.firstChildElement(VAbstractPattern::TagCalculation);
    if (!removeWithLines(calculation, pointId))
    {
        return false;
    }
    const QVector<DraftBlockSwap> list{{block.attribute(AttrName), block.cloneNode(true).toElement(), after}};
    auto *command = new ReplaceBlockContent(doc, list, tr("delete point"));
    QObject::connect(command, &ReplaceBlockContent::NeedFullParsing, doc, &VAbstractPattern::NeedFullParsing);
    qApp->getUndoStack()->push(command);
    return true;
}
