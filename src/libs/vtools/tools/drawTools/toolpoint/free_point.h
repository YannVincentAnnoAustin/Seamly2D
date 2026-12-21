/**************************************************************************
 **  @file   free_point.h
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

#ifndef FREE_POINT_H
#define FREE_POINT_H

#include <QCoreApplication>
#include <QDomElement>
#include <QPointF>
#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>

#include "../../../undocommands/replace_block_content.h"

class VAbstractPattern;

/** One point to make free, at a position in pattern units. */
struct FreePointRequest
{
    quint32 id{0};
    QPointF positionInUnits;
};

/**
 * @brief The FreePoint class turns a constructed point into a free point (type "single") with the same id, name
 * and label position, so children, pieces and groups keep working. A visible line the old tool drew to the point
 * it hung on stays as a separate line object.
 */
class FreePoint
{
    Q_DECLARE_TR_FUNCTIONS(FreePoint)
public:
    /** True for point types that create exactly one point and no curves. */
    static bool canFree(const QString &toolType);

    /** The attribute holding the point the tool draws its line from, empty if it draws no line. */
    static QStringList lineBaseAttributes(const QString &toolType);

    /**
     * Rewrites point @p pointId inside @p calculation (a cloned calculation element). @p nextId gives the id of a
     * kept line. @return false, changing nothing, if the point is missing or of a kind that can't be freed.
     */
    static bool rewrite(QDomElement &calculation, quint32 pointId, QPointF positionInUnits,
                        const std::function<quint32()> &nextId);

    /** The swap of @p draftBlock with all @p requests applied; empty if nothing was rewritten. */
    static QVector<DraftBlockSwap> swaps(const QDomElement &draftBlock, const QVector<FreePointRequest> &requests,
                                         const std::function<quint32()> &nextId);

    /** Ids of the plain line objects that start or end at point @p pointId. */
    static QVector<quint32> plainLinesOf(const QDomElement &calculation, quint32 pointId);

    /** Removes point @p pointId and its plain lines from @p calculation. @return false if the point is missing. */
    static bool removeWithLines(QDomElement &calculation, quint32 pointId);

    /** Deletes a free point of the active draft block together with its plain lines, in one undo step. */
    static bool deleteWithLines(VAbstractPattern *doc, quint32 pointId);

    /** Frees the points of the active draft block in one undo step. @return false if nothing changed. */
    static bool run(VAbstractPattern *doc, const QVector<FreePointRequest> &requests);
};

#endif // FREE_POINT_H
