/**************************************************************************
 **  @file   dependency_overlay.h
 **  @brief  Highlights the parents and children of the selected objects on the draft scene.
 **
 **  This source code is part of the Seamly2D project, a pattern making
 **  program to create and model patterns of clothing.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 **************************************************************************/

#ifndef DEPENDENCY_OVERLAY_H
#define DEPENDENCY_OVERLAY_H

#include <QColor>
#include <QList>
#include <QPointer>

class QGraphicsItem;
class QGraphicsScene;

/** Rings around points and halos along lines and curves; parents blue, children orange. Not selectable. */
class DependencyOverlay
{
public:
    DependencyOverlay() = default;
    ~DependencyOverlay();

    void show(QGraphicsScene *scene, const QList<QGraphicsItem *> &parents, const QList<QGraphicsItem *> &children);
    void clear();

    static QColor parentColor() { return QColor(30, 120, 255, 150); }
    static QColor childColor()  { return QColor(255, 140, 0, 150); }

private:
    Q_DISABLE_COPY(DependencyOverlay)
    QList<QGraphicsItem *> m_items;
    QGraphicsScene        *m_scene{nullptr};

    void addFor(QGraphicsScene *scene, QGraphicsItem *item, const QColor &color, int depth);
};

#endif // DEPENDENCY_OVERLAY_H
