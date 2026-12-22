/******************************************************************************
 *   @file   object_removal.h
 **  @brief  Takes points, lines, curves and arcs out of a free draft block.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#ifndef OBJECT_REMOVAL_H
#define OBJECT_REMOVAL_H

#include <QCoreApplication>
#include <QDomElement>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>

/** What holds an object in the pattern. */
struct RemovalObstacle
{
    enum class Kind { None, Piece, DraftBlock, Tool, Formula };

    Kind        kind{Kind::None};
    QStringList users; ///< the names of the pattern pieces or draft blocks, sorted
};

/** A selected object that was not removed. */
struct RemovalKept
{
    quint32         id{0};
    quint32         because{0}; ///< the object the obstacle holds: @c id itself or a line, curve or arc at that point
    RemovalObstacle obstacle;
};

/** What ObjectRemoval needs to know of the open pattern; tests give their own. */
struct RemovalContext
{
    std::function<quint32()> nextId;       ///< a new id
    std::function<QString()> newPointName; ///< a point name nobody uses
    QSet<quint32>            usedInFormulas; ///< objects whose variables (length, angle) a formula uses
};

struct RemovalResult
{
    bool                 changed{false};
    bool                 wouldBeEmpty{false}; ///< no point would be left. Then nothing was changed.
    QSet<quint32>        removed;             ///< everything that went, not only what was selected
    QVector<RemovalKept> kept;                ///< in the order of the file
};

/**
 * @brief The ObjectRemoval class removes objects of a free draft block (see FreeBlock) on the DOM. Every point stands
 * alone there: it can always go, and the lines, curves and arcs that end at it or have it as their centre go with it.
 * A curve that only runs through it stays and keeps its shape as well as one curve can. The other ends of the lines
 * stay. What a pattern piece, another draft block, a tool or a formula uses stays, and so does a point such a line,
 * curve or arc ends at.
 */
class ObjectRemoval
{
    Q_DECLARE_TR_FUNCTIONS(ObjectRemoval)
public:
    /**
     * Removes the objects @p ids from @p draftBlock (calculation and groups), which may be a copy that is not part
     * of the document. Ids that are not in its calculation are ignored.
     */
    static RemovalResult remove(QDomElement &draftBlock, const QSet<quint32> &ids, const RemovalContext &context);

    /**
     * Removes exactly the elements @p ids and their entries in groups, without looking at what uses them. For
     * blocks that are not free, where the tools themselves know what can go.
     */
    static bool removeUnused(QDomElement &draftBlock, const QSet<quint32> &ids);

    /** What uses object @p id of @p draftBlock, apart from lines, curves and arcs at a point. */
    static RemovalObstacle obstacle(const QDomElement &draftBlock, quint32 id, const QSet<quint32> &usedInFormulas);

    /** The objects of @p calculation removing @p ids may touch: these, and the lines, curves and arcs at the points. */
    static QSet<quint32> touched(const QDomElement &calculation, const QSet<quint32> &ids);

    /** What to call object @p id in a message: the name of the point, "line A–B", "curve A–B", "arc around M". */
    static QString label(const QDomElement &calculation, quint32 id);

    /** The message for @p kept, one line for each user. @p nothingRemoved: nothing else went either. */
    static QString keptText(const QDomElement &calculation, const QVector<RemovalKept> &kept, bool nothingRemoved);
};

#endif // OBJECT_REMOVAL_H
