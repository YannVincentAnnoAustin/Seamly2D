/**************************************************************************
 **  @file   dependency_graph.cpp
 **  @brief  Parents and children of the objects of a draft block, read from the pattern file.
 **
 **  This source code is part of the Seamly2D project, a pattern making
 **  program to create and model patterns of clothing.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 **************************************************************************/

#include "dependency_graph.h"

#include <QStringList>

namespace
{
// Attributes that hold the id of another object.
const QStringList &referenceAttributes()
{
    static const QStringList attributes{
        QStringLiteral("basePoint"), QStringLiteral("firstPoint"), QStringLiteral("secondPoint"),
        QStringLiteral("thirdPoint"), QStringLiteral("center"), QStringLiteral("p1Line"), QStringLiteral("p2Line"),
        QStringLiteral("p1Line1"), QStringLiteral("p2Line1"), QStringLiteral("p1Line2"), QStringLiteral("p2Line2"),
        QStringLiteral("pShoulder"), QStringLiteral("point1"), QStringLiteral("point2"), QStringLiteral("point3"),
        QStringLiteral("point4"), QStringLiteral("pSpline"), QStringLiteral("axisP1"), QStringLiteral("axisP2"),
        QStringLiteral("curve"), QStringLiteral("curve1"), QStringLiteral("curve2"), QStringLiteral("firstArc"),
        QStringLiteral("secondArc"), QStringLiteral("c1Center"), QStringLiteral("c2Center"),
        QStringLiteral("cCenter"), QStringLiteral("tangent"), QStringLiteral("arc"), QStringLiteral("spline"),
        QStringLiteral("splinePath"), QStringLiteral("baseLineP1"), QStringLiteral("baseLineP2"),
        QStringLiteral("dartP1"), QStringLiteral("dartP2"), QStringLiteral("dartP3")};
    return attributes;
}

void collectReferences(const QDomElement &element, bool inSource, QSet<quint32> &references)
{
    for (const QString &attribute : referenceAttributes())
    {
        const quint32 id = element.attribute(attribute).toUInt();
        if (id != 0)
        {
            references.insert(id);
        }
    }
    if (inSource)
    {
        const quint32 id = element.attribute(QStringLiteral("idObject")).toUInt();
        if (id != 0)
        {
            references.insert(id);
        }
    }
    for (QDomElement child = element.firstChildElement(); !child.isNull(); child = child.nextSiblingElement())
    {
        if (child.tagName() == QLatin1String("destination"))
        {
            continue;
        }
        collectReferences(child, inSource || child.tagName() == QLatin1String("source"), references);
    }
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
DependencyGraph DependencyGraph::build(const QDomElement &calculation)
{
    DependencyGraph graph;
    QHash<quint32, QSet<quint32>> references;
    QSet<quint32> cutTools;
    for (QDomElement element = calculation.firstChildElement(); !element.isNull();
         element = element.nextSiblingElement())
    {
        const quint32 id = element.attribute(QStringLiteral("id")).toUInt();
        if (id == 0)
        {
            continue;
        }
        graph.m_owner.insert(id, id);
        const QDomElement destination = element.firstChildElement(QStringLiteral("destination"));
        for (QDomElement item = destination.firstChildElement(QStringLiteral("item")); !item.isNull();
             item = item.nextSiblingElement(QStringLiteral("item")))
        {
            const quint32 result = item.attribute(QStringLiteral("idObject")).toUInt();
            if (result != 0)
            {
                graph.m_owner.insert(result, id);
            }
        }
        if (element.attribute(QStringLiteral("type")).startsWith(QLatin1String("cut")))
        {
            cutTools.insert(id);
        }
        QSet<quint32> refs;
        collectReferences(element, false, refs);
        references.insert(id, refs);
    }
    // The two curve pieces of a cut tool have the ids right after the cut point.
    for (quint32 id : qAsConst(cutTools))
    {
        for (quint32 piece : {id + 1, id + 2})
        {
            if (!graph.m_owner.contains(piece))
            {
                graph.m_owner.insert(piece, id);
            }
        }
    }
    for (auto i = references.constBegin(); i != references.constEnd(); ++i)
    {
        for (quint32 reference : i.value())
        {
            const quint32 owner = graph.ownerOf(reference);
            if (owner == 0 || owner == i.key())
            {
                continue;
            }
            graph.m_parents[i.key()].insert(owner);
            graph.m_children[owner].insert(i.key());
        }
    }
    return graph;
}

//---------------------------------------------------------------------------------------------------------------------
QSet<quint32> DependencyGraph::parentsOf(quint32 id) const
{
    return m_parents.value(ownerOf(id));
}

//---------------------------------------------------------------------------------------------------------------------
QSet<quint32> DependencyGraph::childrenOf(quint32 id) const
{
    return m_children.value(ownerOf(id));
}

//---------------------------------------------------------------------------------------------------------------------
quint32 DependencyGraph::ownerOf(quint32 id) const
{
    return m_owner.value(id, 0);
}

//---------------------------------------------------------------------------------------------------------------------
QSet<quint32> DependencyGraph::objectsOf(quint32 ownerId) const
{
    QSet<quint32> objects;
    for (auto i = m_owner.constBegin(); i != m_owner.constEnd(); ++i)
    {
        if (i.value() == ownerId)
        {
            objects.insert(i.key());
        }
    }
    return objects;
}
