/******************************************************************************
 *   @file   container_geometry.h
 **  @brief  Answers FreeBlock's questions from the calculated objects of the pattern.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#ifndef CONTAINER_GEOMETRY_H
#define CONTAINER_GEOMETRY_H

#include <QHash>
#include <QSet>
#include <QStringList>

#include "free_block.h"

class ContainerGeometry : public BlockGeometry
{
public:
    /** @p patternRoot is only read for the point names in use. */
    ContainerGeometry(const VContainer *data, const QDomElement &patternRoot);

    virtual bool point(quint32 id, QPointF &posInUnits, QString &name) const override;
    virtual bool curve(quint32 id, FreeCurve &curve) const override;
    virtual bool arc(quint32 id, FreeArc &arc) const override;
    virtual bool evaluate(const QDomElement &element, const QString &formula, QString &number) const override;
    virtual QString newPointName() const override;

private:
    const VContainer     *m_data;
    mutable QSet<QString> m_names;
    mutable int           m_counter{0};
};

/** Where every point, curve and piece outline of the pattern is, in pixels. Keys: "o<id>" objects, "p<id>" pieces. */
using GeometrySnapshot = QHash<QString, QVector<QPointF>>;

GeometrySnapshot takeSnapshot(const VContainer *data);

/**
 * The keys present in both snapshots whose geometry differs: points by more than @p pointTolerance, outlines by
 * more than @p curveTolerance (pixels). Used to prove that freeing a block moved nothing.
 */
QStringList movedObjects(const GeometrySnapshot &before, const GeometrySnapshot &after, qreal pointTolerance,
                         qreal curveTolerance);

#endif // CONTAINER_GEOMETRY_H
