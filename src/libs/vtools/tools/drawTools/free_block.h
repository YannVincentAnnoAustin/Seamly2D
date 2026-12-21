/******************************************************************************
 *   @file   free_block.h
 **  @brief  Turns a whole draft block into free objects (points, lines, curves, arcs).
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#ifndef FREE_BLOCK_H
#define FREE_BLOCK_H

#include <QCoreApplication>
#include <QDomElement>
#include <QPointF>
#include <QSet>
#include <QString>
#include <QVector>

#include <functional>

class VAbstractPattern;
class VContainer;

/** One node of a curve: its point and the two handles, in pattern units and degrees. */
struct FreeNode
{
    QPointF pos;
    qreal   angle1{0};
    qreal   angle2{0};
    qreal   length1{0};
    qreal   length2{0};
};

/** A curve as a chain of nodes: two nodes are a simple spline, more are a spline path. */
struct FreeCurve
{
    QVector<FreeNode> nodes;
};

/** A circular or elliptical arc, counter-clockwise from f1 to f2. */
struct FreeArc
{
    QPointF center;
    qreal   radius1{0};
    qreal   radius2{0};
    qreal   f1{0};
    qreal   f2{0};
    qreal   rotation{0};
    bool    elliptical{false};
};

/** Where FreeBlock reads the calculated geometry from. The app answers from VContainer, tests from a fake. */
class BlockGeometry
{
public:
    virtual ~BlockGeometry() = default;
    /** Position and name of point @p id. */
    virtual bool point(quint32 id, QPointF &posInUnits, QString &name) const = 0;
    virtual bool curve(quint32 id, FreeCurve &curve) const = 0;
    virtual bool arc(quint32 id, FreeArc &arc) const = 0;
    /** The value of @p formula of @p element as a plain number. */
    virtual bool evaluate(const QDomElement &element, const QString &formula, QString &number) const = 0;
    /** A point name nobody uses; a new one on every call. */
    virtual QString newPointName() const = 0;
};

/**
 * @brief The FreeBlock class rewrites the calculation of a draft block so nothing depends on anything else but
 * free points: every constructed point becomes a "single" point, formulas of curves and arcs become numbers, and the
 * results of rotate / move / mirror become objects of their own. Ids, names and styles stay, the geometry does not
 * move. The file format does not change.
 */
class FreeBlock
{
    Q_DECLARE_TR_FUNCTIONS(FreeBlock)
public:
    struct Result
    {
        bool    changed{false};
        QString error;
    };

    /**
     * Rewrites @p calculation in place. @p used holds the ids something refers to (see referencedIds); the two
     * halves of a cut arc are only kept when they are in it. On an error nothing is changed.
     */
    static Result rewrite(QDomElement &calculation, const BlockGeometry &geometry, const QSet<quint32> &used,
                          const std::function<quint32()> &nextId);

    /** After rewrite: group items whose tool vanished (operations, true darts) point at their object instead. */
    static void fixGroups(QDomElement &draftBlock);

    /** True if rewrite would have nothing to do. */
    static bool isFree(const QDomElement &calculation);

    /** Ids that pieces, groups, operations and curve tools of the whole pattern refer to. */
    static QSet<quint32> referencedIds(const QDomElement &patternRoot);

    /** Frees draft block @p blockName in one undo step. @return false if nothing changed; @p error says why. */
    static bool run(VAbstractPattern *doc, const VContainer *data, const QString &blockName,
                    QString *error = nullptr);
};

#endif // FREE_BLOCK_H
