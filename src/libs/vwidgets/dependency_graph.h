/**************************************************************************
 **  @file   dependency_graph.h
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

#ifndef DEPENDENCY_GRAPH_H
#define DEPENDENCY_GRAPH_H

#include <QDomElement>
#include <QHash>
#include <QSet>

/**
 * @brief The DependencyGraph class knows which objects an object of a draft block is built on (parents) and which
 * objects are built on it (children). Only direct links. Objects made by an operation or the curve pieces of a cut
 * tool belong to the element that made them.
 */
class DependencyGraph
{
public:
    static DependencyGraph build(const QDomElement &calculation);

    QSet<quint32> parentsOf(quint32 id) const;
    QSet<quint32> childrenOf(quint32 id) const;

    /** The element id that made object @p id (itself for most objects). */
    quint32 ownerOf(quint32 id) const;

    /** All object ids @p ownerId made (itself, operation results, cut pieces). */
    QSet<quint32> objectsOf(quint32 ownerId) const;

private:
    QHash<quint32, QSet<quint32>> m_parents;  // element -> elements it uses
    QHash<quint32, QSet<quint32>> m_children; // element -> elements that use it
    QHash<quint32, quint32>       m_owner;    // object -> element
};

#endif // DEPENDENCY_GRAPH_H
