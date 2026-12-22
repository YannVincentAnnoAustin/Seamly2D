/******************************************************************************
 *   @file   reorder_draft_blocks.h
 **  @brief  Changes the order of the draft blocks (steps) in the pattern file.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#ifndef REORDER_DRAFT_BLOCKS_H
#define REORDER_DRAFT_BLOCKS_H

#include <QDomElement>
#include <QMap>
#include <QString>
#include <QStringList>

#include "vundocommand.h"

/**
 * Puts the <draftBlock> elements of the pattern into a new order. One undo step, followed by a full parse.
 *
 * The file is parsed from top to bottom, so a draft block can only use objects of blocks above it. The static
 * functions work on the DOM alone (no VContainer) and decide whether an order is allowed.
 */
class ReorderDraftBlocks : public VUndoCommand
{
    Q_OBJECT
public:
    /** Use create(): it checks the order. @p newOrder must hold the name of every draft block exactly once. */
    ReorderDraftBlocks(VAbstractPattern *doc, const QStringList &newOrder, QUndoCommand *parent = nullptr);
    virtual ~ReorderDraftBlocks() = default;

    virtual void undo() override;
    virtual void redo() override;

    /**
     * The command for @p newOrder, to be pushed on the undo stack. Returns nullptr if the order is the present one
     * (@p error stays empty) or if it is not allowed (@p error says why); the pattern is not touched then.
     */
    static ReorderDraftBlocks *create(VAbstractPattern *doc, const QStringList &newOrder, QString *error);

    /** Names of the draft blocks of @p pattern (the root element) in file order. */
    static QStringList blockNames(const QDomElement &pattern);

    /** @p order after the entry at row @p from was moved to row @p to. Unchanged if a row does not exist. */
    static QStringList moved(const QStringList &order, int from, int to);

    /**
     * For every draft block the blocks it needs: one of its objects refers to an id of the other block, or one of
     * its formulas uses a line, angle or curve variable built from a point name of the other block.
     */
    static QMap<QString, QStringList> dependencies(const QDomElement &pattern);

    /**
     * Empty if @p newOrder is allowed. Otherwise the message for the user: @p newOrder is not a reordering of the
     * blocks, or it would put a block above a block it needs. Pairs that are in that state already do not count.
     */
    static QString check(const QDomElement &pattern, const QStringList &newOrder);

    /** Reorders the <draftBlock> children of @p pattern. Everything else keeps its place. No checks. */
    static bool apply(QDomElement pattern, const QStringList &order);

private:
    Q_DISABLE_COPY(ReorderDraftBlocks)
    QStringList m_oldOrder;
    QStringList m_newOrder;

    void reorder(const QStringList &order);
};

#endif // REORDER_DRAFT_BLOCKS_H
