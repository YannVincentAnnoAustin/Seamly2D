/**************************************************************************
 **  @file   selection_rules.cpp
 **  @brief  Illustrator-like selection rules for the draft scene.
 **
 **  This source code is part of the Seamly2D project, a pattern making
 **  program to create and model patterns of clothing.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 **************************************************************************/

#include "selection_rules.h"

namespace
{
const int maxEntries = 50;
}

//---------------------------------------------------------------------------------------------------------------------
Qt::ItemSelectionMode SelectionRules::rubberBandMode(QPoint start, QPoint current)
{
    return current.x() >= start.x() ? Qt::ContainsItemShape : Qt::IntersectsItemShape;
}

//---------------------------------------------------------------------------------------------------------------------
QSet<quint32> SelectionRules::groupMates(const QDomElement &groups, quint32 objectId)
{
    QSet<quint32> mates{objectId};
    for (QDomElement group = groups.firstChildElement(QStringLiteral("group")); !group.isNull();
         group = group.nextSiblingElement(QStringLiteral("group")))
    {
        bool member = false;
        QList<quint32> objects;
        for (QDomElement item = group.firstChildElement(QStringLiteral("item")); !item.isNull();
             item = item.nextSiblingElement(QStringLiteral("item")))
        {
            const quint32 object = item.attribute(QStringLiteral("object")).toUInt();
            const quint32 tool = item.attribute(QStringLiteral("tool")).toUInt();
            objects.append(object != 0 ? object : tool);
            member = member || object == objectId || tool == objectId;
        }
        if (member)
        {
            for (quint32 id : objects)
            {
                if (id != 0)
                {
                    mates.insert(id);
                }
            }
        }
    }
    return mates;
}

//---------------------------------------------------------------------------------------------------------------------
void SelectionHistory::record(const QList<quint32> &ids, int undoIndex)
{
    if (m_paused)
    {
        return;
    }
    if (!m_entries.isEmpty() && m_entries.last().ids == ids)
    {
        m_entries.last().undoIndex = undoIndex;
        return;
    }
    if (!m_entries.isEmpty() && m_entries.last().undoIndex != undoIndex)
    {
        // The pattern changed: earlier selections can't be stepped back to any more.
        m_entries.clear();
    }
    m_entries.append({ids, undoIndex});
    while (m_entries.size() > maxEntries)
    {
        m_entries.removeFirst();
    }
}

//---------------------------------------------------------------------------------------------------------------------
bool SelectionHistory::canStepBack(int undoIndex) const
{
    return m_entries.size() >= 2 && m_entries.last().undoIndex == undoIndex;
}

//---------------------------------------------------------------------------------------------------------------------
QList<quint32> SelectionHistory::stepBack()
{
    if (m_entries.size() < 2)
    {
        return {};
    }
    m_entries.removeLast();
    return m_entries.last().ids;
}

//---------------------------------------------------------------------------------------------------------------------
QList<quint32> SelectionHistory::current() const
{
    return m_entries.isEmpty() ? QList<quint32>() : m_entries.last().ids;
}

//---------------------------------------------------------------------------------------------------------------------
void SelectionHistory::clear()
{
    m_entries.clear();
}
