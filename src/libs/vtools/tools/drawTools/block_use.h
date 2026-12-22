/******************************************************************************
 *   @file   block_use.h
 **  @brief  What pattern pieces, formulas and other draft blocks use of a free draft block.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#ifndef BLOCK_USE_H
#define BLOCK_USE_H

#include <QDomElement>
#include <QSet>
#include <QString>
#include <QStringList>

/**
 * @brief The BlockUse class reads once what lies outside the calculation of a draft block and refers to something in
 * it: the pieces and modeling objects of the block, the other draft blocks, the formulas. The groups do not count: they
 * only list what there is. The block may be a copy that is worked on, with the original still in the pattern.
 */
class BlockUse
{
public:
    explicit BlockUse(const QDomElement &calculation);

    /** True if something refers to the object @p id. */
    bool refers(quint32 id) const { return m_ids.contains(QString::number(id)); }
    /** True if a formula names the point @p name: Line_A_B, AngleLine_A_B, Spl_A_B. */
    bool names(const QString &name) const;
    /** True if a formula measures the line between the points @p a and @p b. */
    bool measures(const QString &a, const QString &b) const;
    /** True if the point @p id with the name @p name is needed. */
    bool needsPoint(quint32 id, const QString &name) const { return refers(id) || names(name); }

private:
    QSet<QString> m_ids;
    QStringList   m_formulas; // every text that may name an object
};

#endif // BLOCK_USE_H
