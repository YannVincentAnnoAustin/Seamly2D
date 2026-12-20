/**************************************************************************
 **  @file   selection_rules.h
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

#ifndef SELECTION_RULES_H
#define SELECTION_RULES_H

#include <QDomElement>
#include <QList>
#include <QPoint>
#include <QSet>
#include <Qt>

class SelectionRules
{
public:
    /** Dragging to the right selects what is fully inside, dragging to the left what is touched. */
    static Qt::ItemSelectionMode rubberBandMode(QPoint start, QPoint current);

    /** Object ids of every group that holds @p objectId (as object or tool), @p objectId included. */
    static QSet<quint32> groupMates(const QDomElement &groups, quint32 objectId);
};

/**
 * @brief The SelectionHistory class remembers earlier selections so Undo can step back through them without
 * putting selection changes on the undo stack (which would mark the file as modified).
 */
class SelectionHistory
{
public:
    /** Remember @p ids, recorded while the undo stack is at @p undoIndex. */
    void record(const QList<quint32> &ids, int undoIndex);

    /** True if an earlier selection exists and the pattern has not changed since it was recorded. */
    bool canStepBack(int undoIndex) const;

    /** The selection before the current one; the current one is dropped. */
    QList<quint32> stepBack();

    /** The order in which the objects of the current selection were selected. */
    QList<quint32> current() const;

    void clear();

    /** Stop recording while a selection is being restored. */
    void setPaused(bool paused) { m_paused = paused; }
    bool isPaused() const { return m_paused; }

private:
    struct Entry
    {
        QList<quint32> ids;
        int            undoIndex{0};
    };
    QList<Entry> m_entries;
    bool         m_paused{false};
};

#endif // SELECTION_RULES_H
