/******************************************************************************
 *   @file   selection_move.cpp
 **  @brief  Moves a selected part of the draft as a whole when it is dragged with the mouse.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#include "selection_move.h"

#include <QApplication>
#include <QGraphicsItem>
#include <QGraphicsSceneMouseEvent>
#include <QGraphicsView>
#include <QUndoStack>

#include "../ifc/xml/vabstractpattern.h"
#include "../vmisc/vabstractapplication.h"
#include "../vwidgets/vabstractsimple.h"
#include "../vwidgets/vgraphicssimpletextitem.h"
#include "../vwidgets/vmaingraphicsscene.h"
#include "../vabstracttool.h"
#include "toolpoint/toolsinglepoint/vtoolsinglepoint.h"

namespace
{
const QString attrX = QStringLiteral("x");
const QString attrY = QStringLiteral("y");

bool isFreePoint(const QDomElement &element)
{
    return element.tagName() == QLatin1String("point")
           && element.attribute(QStringLiteral("type")) == QLatin1String("single");
}

quint32 idOf(const QDomElement &element)
{
    return element.attribute(QStringLiteral("id")).toUInt();
}

/** The points a line, curve or arc hangs on. */
void addPointsOf(const QDomElement &element, QSet<quint32> &points)
{
    const QString tag = element.tagName();
    if (tag != QLatin1String("line") && tag != QLatin1String("spline") && tag != QLatin1String("arc")
        && tag != QLatin1String("elArc"))
    {
        return;
    }
    for (const char *attribute : {"firstPoint", "secondPoint", "point1", "point2", "point3", "point4", "center"})
    {
        points.insert(element.attribute(QLatin1String(attribute)).toUInt());
    }
    for (QDomElement node = element.firstChildElement(QStringLiteral("pathPoint")); !node.isNull();
         node = node.nextSiblingElement(QStringLiteral("pathPoint")))
    {
        points.insert(node.attribute(QStringLiteral("pSpline")).toUInt());
    }
}

/** A coordinate as text. Six decimals, like FreeBlock writes them, unless the file has more. */
QString coordinate(qreal value)
{
    return QString::number(value, 'g', 12);
}

/** The object an item belongs to: the name of a point stands for its point. */
QGraphicsItem *objectOf(QGraphicsItem *item)
{
    return dynamic_cast<VGraphicsSimpleTextItem *>(item) != nullptr ? item->parentItem() : item;
}
/** True for points, lines, curves and arcs, also those an operation made. */
bool isDraftObject(QGraphicsItem *item)
{
    return dynamic_cast<VAbstractTool *>(item) != nullptr || dynamic_cast<VAbstractSimple *>(item) != nullptr;
}

/** Adds the id of the tool @p item is. The results of operations have none in the calculation, they follow. */
void addId(QGraphicsItem *item, QSet<quint32> &ids)
{
    if (const auto *tool = dynamic_cast<VAbstractTool *>(item))
    {
        ids.insert(tool->getId());
    }
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
SelectionMove::SelectionMove(VMainGraphicsScene *scene, VAbstractPattern *doc, QObject *parent)
    : QObject(parent)
    , m_scene(scene)
    , m_doc(doc)
    , m_start()
{
    connect(scene, &VMainGraphicsScene::EnableToolMove, this, [this](bool move) { m_enabled = move; });
    scene->installEventFilter(this);
}

//---------------------------------------------------------------------------------------------------------------------
QVector<quint32> SelectionMove::freePoints(const QDomElement &calculation, const QSet<quint32> &selected)
{
    QSet<quint32> wanted = selected;
    for (QDomElement e = calculation.firstChildElement(); !e.isNull(); e = e.nextSiblingElement())
    {
        if (selected.contains(idOf(e)))
        {
            addPointsOf(e, wanted);
        }
    }
    QVector<quint32> points;
    for (QDomElement e = calculation.firstChildElement(); !e.isNull(); e = e.nextSiblingElement())
    {
        if (isFreePoint(e) && wanted.contains(idOf(e)))
        {
            points.append(idOf(e));
        }
    }
    return points;
}

//---------------------------------------------------------------------------------------------------------------------
QVector<PointAttributeChange> SelectionMove::positions(const QDomElement &calculation, const QVector<quint32> &points)
{
    QVector<PointAttributeChange> result;
    for (QDomElement e = calculation.firstChildElement(); !e.isNull(); e = e.nextSiblingElement())
    {
        if (isFreePoint(e) && points.contains(idOf(e)))
        {
            for (const QString &attribute : {attrX, attrY})
            {
                result.append({idOf(e), attribute, e.attribute(attribute), e.attribute(attribute)});
            }
        }
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
QVector<PointAttributeChange> SelectionMove::shifted(const QVector<PointAttributeChange> &start, const QPointF &delta)
{
    // A distance of six decimals: added to every point it needs no rounding that differs from point to point.
    const qreal steps = 1e6;
    const QPointF by(qRound64(delta.x() * steps) / steps, qRound64(delta.y() * steps) / steps);
    QVector<PointAttributeChange> result = start;
    for (PointAttributeChange &change : result)
    {
        const qreal distance = change.attribute == attrX ? by.x() : by.y();
        change.newValue = qFuzzyIsNull(distance) ? change.oldValue
                                                 : coordinate(change.oldValue.toDouble() + distance);
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
bool SelectionMove::eventFilter(QObject *watched, QEvent *event)
{
    if (watched != m_scene)
    {
        return QObject::eventFilter(watched, event);
    }
    switch (event->type())
    {
        case QEvent::GraphicsSceneMousePress:
        case QEvent::GraphicsSceneMouseDoubleClick:
            if (static_cast<QGraphicsSceneMouseEvent *>(event)->button() == Qt::LeftButton)
            {
                m_state = State::Pressed; // the object under the mouse gets the click first
            }
            break;
        case QEvent::GraphicsSceneMouseRelease:
            if (static_cast<QGraphicsSceneMouseEvent *>(event)->button() == Qt::LeftButton)
            {
                m_state = State::Idle;
                m_start.clear();
            }
            break;
        case QEvent::GraphicsSceneMouseMove:
        {
            auto *mouse = static_cast<QGraphicsSceneMouseEvent *>(event);
            if (!mouse->buttons().testFlag(Qt::LeftButton))
            {
                m_state = State::Idle;
            }
            if (m_state == State::Pressed)
            {
                m_state = takesDrag() ? State::Waiting : State::Idle;
            }
            if (m_state == State::Idle)
            {
                break;
            }
            if (!m_scrolling)
            {
                drag(mouse);
            }
            event->accept();
            return true; // no object gets the move, so none starts a drag of its own
        }
        default:
            break;
    }
    return QObject::eventFilter(watched, event);
}

//---------------------------------------------------------------------------------------------------------------------
/// @brief takesDrag true if the object that took the click goes with other selected ones. Fills m_start.
bool SelectionMove::takesDrag()
{
    QGraphicsItem *pressed = objectOf(m_scene->mouseGrabberItem());
    if (!m_enabled || !isDraftObject(pressed))
    {
        return false; // an image, a curve handle, the paper
    }

    // A plain click on an object that was not selected has cleared the selection by now. With Ctrl it has not: then
    // the object goes with the selection.
    QSet<quint32> selected;
    int others = 0;
    const QList<QGraphicsItem *> items = m_scene->selectedItems();
    for (QGraphicsItem *item : items)
    {
        if (isDraftObject(item)) // not the name of a point, which is selected together with its point
        {
            others += item != pressed ? 1 : 0;
            addId(item, selected);
        }
    }
    addId(pressed, selected);
    if (others == 0)
    {
        return false;
    }

    const QDomElement block = m_doc->getDraftBlockElement(m_doc->getActiveDraftBlockName());
    const QDomElement calculation = block.firstChildElement(VAbstractPattern::TagCalculation);
    const QVector<quint32> points = freePoints(calculation, selected);
    const auto *point = dynamic_cast<VToolSinglePoint *>(pressed);
    if (point != nullptr && m_scene->mouseGrabberItem() == pressed && !points.contains(point->getId()))
    {
        return false; // a constructed point has a drag of its own
    }
    m_start = positions(calculation, points);
    ++m_gesture;
    return true;
}

//---------------------------------------------------------------------------------------------------------------------
void SelectionMove::drag(const QGraphicsSceneMouseEvent *event)
{
    emit m_scene->mouseMove(event->scenePos());
    if (m_state == State::Waiting)
    {
        const QPoint moved = event->screenPos() - event->buttonDownScreenPos(Qt::LeftButton);
        if (moved.manhattanLength() < QApplication::startDragDistance())
        {
            return;
        }
        m_state = State::Moving;
    }
    if (m_start.isEmpty())
    {
        return; // nothing of the selection is free to move
    }

    const QPointF delta = event->scenePos() - event->buttonDownScenePos(Qt::LeftButton);
    auto *command = new MovePoints(m_doc, shifted(m_start, QPointF(qApp->fromPixel(delta.x()),
                                                                   qApp->fromPixel(delta.y()))), true);
    command->setGesture(m_gesture);
    connect(command, &MovePoints::NeedLiteParsing, m_doc, &VAbstractPattern::LiteParseTree);
    qApp->getUndoStack()->push(command);

    const QList<QGraphicsView *> views = m_scene->views();
    if (!views.isEmpty())
    {
        // Scrolling makes the view send the last mouse move again, which would move and scroll on and on.
        m_scrolling = true;
        views.constFirst()->ensureVisible(QRectF(event->scenePos() - QPointF(5, 5), QSizeF(10, 10)), 0, 0);
        m_scrolling = false;
    }
}
