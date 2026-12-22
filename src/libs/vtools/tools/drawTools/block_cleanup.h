/******************************************************************************
 *   @file   block_cleanup.h
 **  @brief  Tidies a free draft block: the outlines and darts with their points stay, construction lines go.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#ifndef BLOCK_CLEANUP_H
#define BLOCK_CLEANUP_H

#include <QCoreApplication>
#include <QDomElement>
#include <QHash>
#include <QPointF>
#include <QPolygonF>
#include <QSet>
#include <QString>
#include <QVector>

class VAbstractPattern;

/**
 * @brief The CleanupPlan struct says for every object of a free draft block whether it goes or stays. It starts with
 * what BlockCleanup::analyse suggests; toggle() changes it object by object. Points follow the lines: a point goes
 * when nothing that stays hangs on it.
 */
struct CleanupPlan
{
    Q_DECLARE_TR_FUNCTIONS(CleanupPlan)
public:
    /** Why an object can never go. */
    enum class Lock { None, Piece, OtherBlock, Formula, Hidden };
    /** How the block was read. */
    enum class Rule
    {
        Outlines, // the solid lines close to outlines
        Solid,    // the solid lines close nowhere: all of them stay
        AllDrawn  // hardly any solid lines, or they are only a part of the drawing: every drawn line stays
    };

    struct Edge
    {
        QPolygonF        outline;      // pattern units; empty if it can't be measured
        QVector<quint32> points;       // the points it needs
        bool             drawn{true};  // false: line type "none"
        bool             suggested{false}; // goes by default
        bool             goes{false};
    };
    struct Point
    {
        QPointF pos;
        bool    kept{false};           // stays although nothing hangs on it
    };

    Rule                    rule{Rule::Outlines};
    QHash<quint32, Edge>    edges;     // lines, curves, arcs
    QHash<quint32, Point>   points;
    QHash<quint32, Lock>    locks;     // edges and points that can never go
    quint32                 firstPoint{0};

    Lock lock(quint32 id) const { return locks.value(id, Lock::None); }

    QVector<quint32> goingEdges() const;
    QVector<quint32> goingPoints() const;
    /** Both. */
    QSet<quint32> going() const;

    /** Turns @p id round. @return false with @p message if it has to stay as it is. */
    bool toggle(quint32 id, QString *message = nullptr);

    /**
     * What a click at @p pos means: a point within @p radius that hangs on no drawn line there, else the nearest
     * line or curve that can be seen, else a point. Of two lines on top of each other the one that was meant to stay
     * comes first. 0 if there is nothing.
     */
    quint32 pick(const QPointF &pos, qreal radius) const;

    /**
     * The stretches of the line or curve @p id that no line that stays covers. A double that goes has none: it can't
     * be shown without hiding the line that stays.
     */
    QVector<QPolygonF> uncovered(quint32 id, qreal tolerance) const;
};

/**
 * @brief The BlockCleanup class finds and removes the construction lines of a draft block that is independent (free
 * points, lines and curves only). It never changes an object that stays.
 *
 * What stays by default are the solid lines and curves that close to outlines, and the darts. If the block has pattern
 * pieces, their outlines tell which of two solid lines side by side is the seam and which one its old position.
 */
class BlockCleanup
{
    Q_DECLARE_TR_FUNCTIONS(BlockCleanup)
public:
    /** The suggestion for @p draftBlock, which has to stand in its pattern: other blocks and pieces are looked at. */
    static CleanupPlan analyse(const QDomElement &draftBlock);

    /** What can never go, and why. */
    static QHash<quint32, CleanupPlan::Lock> locked(const QDomElement &draftBlock);

    /**
     * Takes the objects @p going out of @p draftBlock and its groups; a group that is empty then goes, too.
     * @return false with @p error if something that stays needs one of them; then nothing changes.
     */
    static bool apply(QDomElement &draftBlock, const QSet<quint32> &going, QString *error = nullptr);

    /** Removes @p going from draft block @p blockName in one undo step. */
    static bool run(VAbstractPattern *doc, const QString &blockName, const QSet<quint32> &going,
                    QString *error = nullptr);
};

#endif // BLOCK_CLEANUP_H
