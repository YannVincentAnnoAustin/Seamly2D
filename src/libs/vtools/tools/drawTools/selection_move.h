/******************************************************************************
 *   @file   selection_move.h
 **  @brief  Moves a selected part of the draft as a whole when it is dragged with the mouse.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#ifndef SELECTION_MOVE_H
#define SELECTION_MOVE_H

#include <QDomElement>
#include <QObject>
#include <QPointF>
#include <QSet>
#include <QVector>

#include "../../undocommands/move_points.h"

class QGraphicsSceneMouseEvent;
class VAbstractPattern;
class VMainGraphicsScene;

/**
 * @brief The SelectionMove class drags everything that is selected in the draft view together. Pressing any point,
 * line, curve or arc of a selection of several objects and dragging moves all free points that are selected or that
 * the selected lines, curves and arcs hang on, by the same distance and in one undo step. Everything else follows
 * its points. It watches the mouse events of the scene, so the objects themselves need not know about it; an object
 * that is dragged alone, and a constructed point, keep their own way of dragging.
 */
class SelectionMove : public QObject
{
    Q_OBJECT
public:
    SelectionMove(VMainGraphicsScene *scene, VAbstractPattern *doc, QObject *parent = nullptr);
    virtual ~SelectionMove() override = default;

    /** The free points among @p selected and those its lines, curves and arcs hang on, in the order of the file. */
    static QVector<quint32> freePoints(const QDomElement &calculation, const QSet<quint32> &selected);

    /** The x and y of @p points as they are now (old and new value the same). */
    static QVector<PointAttributeChange> positions(const QDomElement &calculation, const QVector<quint32> &points);

    /** @p start (from positions()) moved by @p delta, in pattern units. */
    static QVector<PointAttributeChange> shifted(const QVector<PointAttributeChange> &start, const QPointF &delta);

protected:
    virtual bool eventFilter(QObject *watched, QEvent *event) override;

private:
    Q_DISABLE_COPY(SelectionMove)

    enum class State { Idle, Pressed, Waiting, Moving };

    VMainGraphicsScene           *m_scene;
    VAbstractPattern             *m_doc;
    bool                          m_enabled{true}; ///< false while a tool is active
    bool                          m_scrolling{false};
    State                         m_state{State::Idle};
    quint32                       m_gesture{0};    ///< counts the drags, so each is an undo step of its own
    QVector<PointAttributeChange> m_start;

    bool takesDrag();
    void drag(const QGraphicsSceneMouseEvent *event);
};

#endif // SELECTION_MOVE_H
