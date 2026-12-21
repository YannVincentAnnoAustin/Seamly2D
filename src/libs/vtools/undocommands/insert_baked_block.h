/******************************************************************************
 *   @file   insert_baked_block.h
 **  @brief  Takes the baked, independent draft blocks of another pattern file into the open pattern.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#ifndef INSERT_BAKED_BLOCK_H
#define INSERT_BAKED_BLOCK_H

#include <QCoreApplication>
#include <QDomDocument>
#include <QDomElement>
#include <QPointF>
#include <QPointer>
#include <QRectF>
#include <QString>
#include <QStringList>
#include <QVector>

#include "vundocommand.h"

class QComboBox;

/**
 * @brief The InsertBakedBlock class merges the draft blocks of a baked, independent pattern (the result of
 * "seamly2d --bakeFree") into another pattern document: with new ids, unique block and point names, pieces and
 * groups included. The open pattern's measurements, variables and other draft blocks are not touched, and the file
 * format does not change.
 *
 * prepare() and the static helpers work on the DOM only (tests need no application); the object itself is the undo
 * command that puts the prepared blocks into the document.
 */
class InsertBakedBlock : public VUndoCommand
{
    Q_OBJECT
public:
    struct Options
    {
        /** The first id nobody uses, e.g. VContainer::getId() + 1. Ids found in the target count as used, too. */
        quint32 minFreeId{1};
        /** Target units per source unit (1 when both patterns use the same unit). */
        qreal   scale{1};
        /**
         * Where the top left corner of the inserted points goes, in target units; blocks of one file keep their
         * arrangement. Used if @c place is set.
         */
        QPointF topLeft;
        bool    place{false};
    };

    struct Prepared
    {
        QVector<QDomElement> blocks;        // new <draftBlock> elements, owned by the target document, not inserted
        QString              error;         // empty on success
        QStringList          names;         // the names the new blocks got
        QStringList          renamedPoints; // "old -> new" for every point name that had to change
        quint32              firstId{0};
        quint32              lastId{0};
    };

    /**
     * Builds copies of all draft blocks of @p source that fit into @p target. Neither document is changed (the
     * copies are created in @p target, but not inserted). On an error @c blocks is empty.
     */
    static Prepared prepare(const QDomDocument &source, QDomDocument &target, const Options &options);

    /** The area the "single" points below @p element cover, in the unit of the file. Null without points. */
    static QRectF pointsRect(const QDomElement &element);

    /**
     * Object references below @p root that do not resolve to an object defined below @p scope, as
     * "tag/attribute=id". An empty list means every reference has a target.
     */
    static QStringList danglingReferences(const QDomElement &root, const QDomElement &scope);

    /** Appends @p blocks (or clones of them) behind the last draft block of @p root. */
    static void insertBlocks(QDomElement root, const QVector<QDomElement> &blocks);
    /** Takes the draft blocks called @p names out of @p root again. */
    static void removeBlocks(QDomElement root, const QStringList &names);

    /**
     * The undo command: one step puts all @p blocks into the pattern and shows the first of them.
     * @param previousBlock the block to show again after an undo
     */
    InsertBakedBlock(VAbstractPattern *doc, const QVector<QDomElement> &blocks, const QString &previousBlock,
                     QComboBox *combo, QUndoCommand *parent = nullptr);
    virtual ~InsertBakedBlock() override = default;

    virtual void undo() override;
    virtual void redo() override;

private:
    Q_DISABLE_COPY(InsertBakedBlock)
    QVector<QDomElement> m_blocks;
    QStringList          m_names;
    QString              m_previousBlock;
    QPointer<QComboBox>  m_combo;

    void selectBlock(const QString &name);
};

#endif // INSERT_BAKED_BLOCK_H
