/***************************************************************************
 **  @file   vtoolsinglepoint.cpp
 **  @author Douglas S Caskey
 **  @date   17 Sep, 2023
 **
 **  @copyright
 **  Copyright (C) 2017 - 2023 Seamly, LLC
 **  https://github.com/fashionfreedom/seamly2d
 **
 **  @brief
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 **
 **  Seamly2D is distributed in the hope that it will be useful,
 **  but WITHOUT ANY WARRANTY; without even the implied warranty of
 **  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 **  GNU General Public License for more details.
 **
 **  You should have received a copy of the GNU General Public License
 **  along with Seamly2D. If not, see <http://www.gnu.org/licenses/>.
 **************************************************************************/

/************************************************************************
 **  @file   vtoolsinglepoint.cpp
 **  @author Roman Telezhynskyi <dismine(at)gmail.com>
 **  @date   November 15, 2013
 **
 **  @brief
 **  @copyright
 **  This source code is part of the Valentina project, a pattern making
 **  program, whose allow create and modeling patterns of clothing.
 **  Copyright (C) 2013-2015 Valentina project
 **  <https://bitbucket.org/dismine/valentina> All Rights Reserved.
 **
 **  Valentina is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 **
 **  Valentina is distributed in the hope that it will be useful,
 **  but WITHOUT ANY WARRANTY; without even the implied warranty of
 **  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 **  GNU General Public License for more details.
 **
 **  You should have received a copy of the GNU General Public License
 **  along with Seamly2D.  If not, see <http://www.gnu.org/licenses/>.
 **
 *************************************************************************/

#include "vtoolsinglepoint.h"

#include <QBrush>
#include <QFlags>
#include <QFont>
#include <QGraphicsLineItem>
#include <QGraphicsScene>
#include <QGraphicsSceneMouseEvent>
#include <QKeyEvent>
#include <QPen>
#include <QPoint>
#include <QRectF>
#include <QSharedPointer>
#include <QUndoStack>
#include <Qt>
#include <new>
#include <QApplication>
#include <QLocale>

#include "../../../../undocommands/label/movelabel.h"
#include "../../../../undocommands/label/showpointname.h"
#include "../ifc/exception/vexception.h"
#include "../ifc/exception/vexceptionbadid.h"
#include "../ifc/ifcdef.h"
#include "../ifc/xml/vabstractpattern.h"
#include "../vmisc/diagnostic.h"
#include "../vmisc/logging.h"
#include "../vgeometry/vgobject.h"
#include "../vgeometry/vpointf.h"
#include "../vmisc/vabstractapplication.h"
#include "../vpatterndb/vcontainer.h"
#include "../vwidgets/vgraphicssimpletextitem.h"
#include "../vwidgets/scalesceneitems.h"
#include "../../../vabstracttool.h"
#include "../../vdrawtool.h"
#include "../vabstractpoint.h"
#include "../point_drag.h"
#include "../point_drag_overlay.h"
#include "../free_point.h"
#include "../../../../undocommands/bake_formulas.h"
#include <QMainWindow>
#include <QStatusBar>
#include <QTimer>
#include "../vwidgets/global.h"
#include "../vmisc/def.h"

QT_WARNING_PUSH
QT_WARNING_DISABLE_CLANG("-Wmissing-prototypes")
QT_WARNING_DISABLE_INTEL(1418)

Q_LOGGING_CATEGORY(vToolSinglePoint, "v.toolSinglePoint")

QT_WARNING_POP

namespace
{
QPointF snapTo45(const QPointF &from, const QPointF &to)
{
    QLineF line(from, to);
    line.setAngle(qRound(line.angle() / 45.0) * 45.0);
    return line.p2();
}

void showStatus(const QString &message)
{
    if (auto *window = qobject_cast<QMainWindow *>(qApp->getMainWindow()))
    {
        window->statusBar()->showMessage(message, 6000);
    }
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
/**
 * @brief VToolSinglePoint constructor.
 * @param doc dom document container.
 * @param data container with variables.
 * @param id object id in container.
 * @param parent parent object.
 */
VToolSinglePoint::VToolSinglePoint(VAbstractPattern *doc, VContainer *data, quint32 id,
                                   const QColor &lineColor, QGraphicsItem *parent)
    : VAbstractPoint(doc, data, id)
    , VScenePoint(lineColor, parent)
{
    connect(m_pointName, &VGraphicsSimpleTextItem::showContextMenu,     this, &VToolSinglePoint::contextMenuEvent);
    connect(m_pointName, &VGraphicsSimpleTextItem::deleteTool,          this, &VToolSinglePoint::deletePoint);
    connect(m_pointName, &VGraphicsSimpleTextItem::pointChosen,         this, &VToolSinglePoint::pointChosen);
    connect(m_pointName, &VGraphicsSimpleTextItem::pointSelected,       this, &VToolSinglePoint::pointSelected);
    connect(m_pointName, &VGraphicsSimpleTextItem::nameChangedPosition, this, &VToolSinglePoint::pointnameChangedPosition);
    refreshPointGeometry(*VAbstractTool::data.GeometricObject<VPointF>(id));
}

//---------------------------------------------------------------------------------------------------------------------
VToolSinglePoint::~VToolSinglePoint()
{
    delete m_overlay;
}

//---------------------------------------------------------------------------------------------------------------------
QString VToolSinglePoint::name() const
{
    return ObjectName<VPointF>(m_id);
}

//---------------------------------------------------------------------------------------------------------------------
void VToolSinglePoint::setName(const QString &name)
{
    SetPointName(m_id, name);
}

//---------------------------------------------------------------------------------------------------------------------
void VToolSinglePoint::SetEnabled(bool enabled)
{
    setEnabled(enabled);
    m_pointLeader->setEnabled(enabled);
}

//---------------------------------------------------------------------------------------------------------------------
void VToolSinglePoint::GroupVisibility(quint32 object, bool visible)
{
    Q_UNUSED(object)
    setVisible(visible);
}

//---------------------------------------------------------------------------------------------------------------------
bool VToolSinglePoint::isPointNameVisible(quint32 id) const
{
    if (m_id == id)
    {
        const QSharedPointer<VPointF> point = VAbstractTool::data.GeometricObject<VPointF>(id);
        return point->isShowPointName();
    }
    else
    {
        return false;
    }
}

//---------------------------------------------------------------------------------------------------------------------
void VToolSinglePoint::setPointNameVisiblity(quint32 id, bool visible)
{
    if (m_id == id)
    {
        const QSharedPointer<VPointF> point = VAbstractTool::data.GeometricObject<VPointF>(id);
        point->setShowPointName(visible);
        refreshPointGeometry(*point);
    }
}

//---------------------------------------------------------------------------------------------------------------------
void VToolSinglePoint::updatePointNameVisibility(quint32 id, bool visible)
{
    if (id == m_id)
    {
        qApp->getUndoStack()->push(new ShowPointName(doc, id, visible));
    }
}

//---------------------------------------------------------------------------------------------------------------------
void VToolSinglePoint::setPointNamePosition(quint32 id, const QPointF &pos)
{
    if (id == m_id)
    {
        QSharedPointer<VPointF> point = VAbstractTool::data.GeometricObject<VPointF>(id);
        point->setMx(pos.x());
        point->setMy(pos.y());
        m_pointName->blockSignals(true);
        m_pointName->setPosition(pos);
        m_pointName->blockSignals(false);
        refreshLeader();

        if (QGraphicsScene *sc = scene())
        {
            VMainGraphicsView::NewSceneRect(sc, qApp->getSceneView(), this);
        }
    }
}

//---------------------------------------------------------------------------------------------------------------------
/**
 * @brief pointnameChangedPosition handle change position point text.
 * @param pos new position.
 */
void VToolSinglePoint::pointnameChangedPosition(const QPointF &pos)
{
    updatePointNamePosition(m_id, pos - this->pos());
}

//---------------------------------------------------------------------------------------------------------------------
/**
 * @brief updatePointNamePosition save new position text to the pattern file.
 */
void VToolSinglePoint::updatePointNamePosition(quint32 id, const QPointF &pos)
{
    if (id == m_id)
    {
        qApp->getUndoStack()->push(new MoveLabel(doc, pos, id));
    }
}

//---------------------------------------------------------------------------------------------------------------------
void VToolSinglePoint::mousePressEvent(QGraphicsSceneMouseEvent *event)
{
    m_pressed = event->button() == Qt::LeftButton && m_dragEnabled;
    if (m_pressed)
    {
        setFocus(); // arrow keys nudge the clicked point
    }
    m_dragging = false;
    m_dragForbidden = false;

    // Special for not selectable item first need to call standard mousePressEvent then accept event
    VScenePoint::mousePressEvent(event);

    // Somehow clicking on notselectable object do not clean previous selections.
    if (not (flags() & ItemIsSelectable) && scene())
    {
        scene()->clearSelection();
    }

    if (selectionType == SelectionType::ByMouseRelease)
    {
        event->accept();// Special for not selectable item first need to call standard mousePressEvent then accept event
    }
    else
    {
        if (event->button() == Qt::LeftButton)
        {
            pointChosen();
        }
    }
}

//---------------------------------------------------------------------------------------------------------------------
void VToolSinglePoint::Disable(bool disable, const QString &draftBlockName)
{
    const bool enabled = !CorrectDisable(disable, draftBlockName);
    SetEnabled(enabled);
    m_pointName->setEnabled(enabled);
}

//---------------------------------------------------------------------------------------------------------------------
void VToolSinglePoint::EnableToolMove(bool move)
{
    m_pointName->setFlag(QGraphicsItem::ItemIsMovable, move);
    m_dragEnabled = move;
}

//---------------------------------------------------------------------------------------------------------------------
void VToolSinglePoint::pointChosen()
{
    emit chosenTool(m_id, SceneObject::Point);
}

//---------------------------------------------------------------------------------------------------------------------
void VToolSinglePoint::pointSelected(bool selected)
{
    setSelected(selected);
}

//---------------------------------------------------------------------------------------------------------------------
/**
 * @brief FullUpdateFromFile update tool data form file.
 */
void VToolSinglePoint::FullUpdateFromFile()
{
    ReadAttributes();
    refreshPointGeometry(*VAbstractTool::data.GeometricObject<VPointF>(m_id));
    SetVisualization();
}

//---------------------------------------------------------------------------------------------------------------------
/**
 * @brief mouseReleaseEvent  handle mouse release events.
 * @param event mouse release event.
 */
void VToolSinglePoint::mouseReleaseEvent(QGraphicsSceneMouseEvent *event)
{
    if (m_dragging && event->button() == Qt::LeftButton)
    {
        finishDrag(event->modifiers());
        event->accept();
        return;
    }
    m_pressed = false;
    if (m_dragForbidden)
    {
        m_dragForbidden = false;
        unsetCursor();
    }

    if (selectionType == SelectionType::ByMouseRelease)
    {
        if (event->button() == Qt::LeftButton)
        {
            pointChosen();
        }
    }
    VScenePoint::mouseReleaseEvent(event);
}

//---------------------------------------------------------------------------------------------------------------------
void VToolSinglePoint::hoverEnterEvent(QGraphicsSceneHoverEvent *event)
{
    setToolTip(makeToolTip());
    VScenePoint::hoverEnterEvent(event);
}

//---------------------------------------------------------------------------------------------------------------------
/**
 * @brief itemChange hadle item change.
 * @param change change.
 * @param value value.
 * @return value.
 */
QVariant VToolSinglePoint::itemChange(QGraphicsItem::GraphicsItemChange change, const QVariant &value)
{
    if (change == QGraphicsItem::ItemSelectedChange)
    {
        m_pointName->blockSignals(true);
        m_pointName->setSelected(value.toBool());
        m_pointName->blockSignals(false);
        emit ChangedToolSelection(value.toBool(), m_id, m_id);
    }

    return VScenePoint::itemChange(change, value);
}

//---------------------------------------------------------------------------------------------------------------------
/**
 * @brief keyReleaseEvent handle key release events.
 * @param event key release event.
 */
void VToolSinglePoint::keyReleaseEvent(QKeyEvent *event)
{
    switch (event->key())
    {
        case Qt::Key_Delete:
        case Qt::Key_Backspace:
            try
            {
                deleteTool();
            }
            catch(const VExceptionToolWasDeleted &error)
            {
                Q_UNUSED(error)
                return;//Leave this method immediately!!!
            }
            break;
        default:
            break;
    }
    VScenePoint::keyReleaseEvent ( event );
}

//---------------------------------------------------------------------------------------------------------------------
void VToolSinglePoint::contextMenuEvent(QGraphicsSceneContextMenuEvent *event)
{
    showContextMenu(event, m_id);
}

//---------------------------------------------------------------------------------------------------------------------
void VToolSinglePoint::SaveOptions(QDomElement &tag, QSharedPointer<VGObject> &obj)
{
    VDrawTool::SaveOptions(tag, obj);

    QSharedPointer<VPointF> point = qSharedPointerDynamicCast<VPointF>(obj);
    SCASSERT(point.isNull() == false)

    doc->SetAttribute(tag, AttrName, point->name());
    doc->SetAttribute(tag, AttrMx, qApp->fromPixel(point->mx()));
    doc->SetAttribute(tag, AttrMy, qApp->fromPixel(point->my()));
    doc->SetAttribute<bool>(tag, AttrShowPointName, point->isShowPointName());

}

//---------------------------------------------------------------------------------------------------------------------
void VToolSinglePoint::AllowHover(bool enabled)
{
    setAcceptHoverEvents(enabled);
}

//---------------------------------------------------------------------------------------------------------------------
void VToolSinglePoint::AllowSelecting(bool enabled)
{
    setFlag(QGraphicsItem::ItemIsSelectable, enabled);
}

//---------------------------------------------------------------------------------------------------------------------
void VToolSinglePoint::allowTextHover(bool enabled)
{
    m_pointName->setAcceptHoverEvents(enabled);
}

//---------------------------------------------------------------------------------------------------------------------
void VToolSinglePoint::allowTextSelectable(bool enabled)
{
    m_pointName->setFlag(QGraphicsItem::ItemIsSelectable, enabled);
}

//---------------------------------------------------------------------------------------------------------------------
void VToolSinglePoint::ToolSelectionType(const SelectionType &type)
{
    VAbstractTool::ToolSelectionType(type);
    m_pointName->textSelectionType(type);
}

//---------------------------------------------------------------------------------------------------------------------
void VToolSinglePoint::mouseMoveEvent(QGraphicsSceneMouseEvent *event)
{
    if (m_pressed && !m_dragging && !m_dragForbidden)
    {
        const QPoint moved = event->screenPos() - event->buttonDownScreenPos(Qt::LeftButton);
        if (moved.manhattanLength() >= QApplication::startDragDistance())
        {
            if (!startDrag())
            {
                m_dragForbidden = true;
                setCursor(Qt::ForbiddenCursor);
            }
        }
    }
    if (m_dragging)
    {
        updateDrag(event->scenePos(), event->modifiers());
        event->accept();
        return;
    }
    if (m_dragForbidden)
    {
        event->accept();
        return;
    }
    VScenePoint::mouseMoveEvent(event);
}

//---------------------------------------------------------------------------------------------------------------------
void VToolSinglePoint::keyPressEvent(QKeyEvent *event)
{
    if (m_dragging && event->key() == Qt::Key_Escape)
    {
        cancelDrag();
        event->accept();
        return;
    }
    if (m_dragEnabled && (isSelected() || hasFocus()))
    {
        const qreal step = ToPixel(event->modifiers() & Qt::ShiftModifier ? 10.0 : 1.0, Unit::Mm);
        QPointF delta;
        switch (event->key())
        {
            case Qt::Key_Left:  delta = QPointF(-step, 0); break;
            case Qt::Key_Right: delta = QPointF(step, 0);  break;
            case Qt::Key_Up:    delta = QPointF(0, -step); break;
            case Qt::Key_Down:  delta = QPointF(0, step);  break;
            default: break;
        }
        if (!delta.isNull())
        {
            nudge(delta);
            event->accept();
            return;
        }
    }
    VScenePoint::keyPressEvent(event);
}

//---------------------------------------------------------------------------------------------------------------------
/**
 * @brief startDrag begins dragging if this kind of point can be dragged. The base point has its own dragging.
 */
bool VToolSinglePoint::startDrag()
{
    const QDomElement tool = doc->elementById(m_id, VAbstractPattern::TagPoint);
    const QString type = tool.attribute(AttrType);
    if (type == QLatin1String("single"))
    {
        m_pressed = false;
        return true; // handled by BasePointTool
    }
    if (scene() == nullptr || (!PointDrag::canDrag(type) && !FreePoint::canFree(type)))
    {
        return false;
    }
    if (!BakeFormulas::blockIsBaked(doc, doc->getActiveDraftBlockName()))
    {
        showStatus(PointDrag::bakeFirstMessage());
        return false;
    }
    m_dragFreeOnly = !PointDrag::canDrag(type);
    m_dragging = true;
    m_dragStart = pos();
    m_dragTarget = pos();
    m_overlay = new PointDragOverlay(scene());
    m_guidePoints.clear();
    const QList<QGraphicsItem *> all = scene()->items();
    for (QGraphicsItem *item : all)
    {
        auto *point = dynamic_cast<VScenePoint *>(item);
        if (point != nullptr && point != this && point->isVisible())
        {
            m_guidePoints.append(point->scenePos());
        }
    }
    setFocus(); // Escape cancels the drag
    return true;
}

//---------------------------------------------------------------------------------------------------------------------
bool VToolSinglePoint::snapTarget(const QPointF &scenePos, QPointF &target) const
{
    const qreal radius = hitAreaWidth() / qMax(0.01, sceneScale(scene()));
    const QList<QGraphicsItem *> nearbyItems = scene()->items(QRectF(scenePos - QPointF(radius, radius),
                                                              QSizeF(2 * radius, 2 * radius)));
    qreal best = radius;
    bool found = false;
    for (QGraphicsItem *item : nearbyItems)
    {
        auto *point = dynamic_cast<VScenePoint *>(item);
        if (point == nullptr || point == this || !point->isVisible() || !point->isEnabled())
        {
            continue;
        }
        const qreal distance = QLineF(point->scenePos(), scenePos).length();
        if (distance <= best)
        {
            best = distance;
            target = point->scenePos();
            found = true;
        }
    }
    return found;
}

//---------------------------------------------------------------------------------------------------------------------
void VToolSinglePoint::updateDrag(const QPointF &scenePos, Qt::KeyboardModifiers modifiers)
{
    const DragMode mode = PointDrag::dragMode(modifiers);
    QPointF target = scenePos;
    bool snapped = false;
    if (mode.snap)
    {
        snapped = snapTarget(scenePos, target);
    }
    m_dragSnap45 = mode.snap45 && !snapped;
    m_dragFree = mode.makeFree || m_dragFreeOnly;

    const Unit unit = *VAbstractTool::data.GetPatternUnit();
    const QLocale locale;
    if (m_dragFree)
    {
        if (m_dragSnap45)
        {
            target = snapTo45(m_dragStart, target);
        }
        else if (!snapped)
        {
            target = alignToGuides(target);
        }
        m_dragTarget = target;
        const QString text = tr("Free point\nΔx %1 · Δy %2")
                                 .arg(locale.toString(FromPixel(target.x() - m_dragStart.x(), unit), 'f', 2))
                                 .arg(locale.toString(FromPixel(target.y() - m_dragStart.y(), unit), 'f', 2));
        m_overlay->update(m_dragStart, target, text, snapped);
        updateGuideLines(target);
        return;
    }

    if (!snapped && !m_dragSnap45)
    {
        target = alignToGuides(target);
    }
    m_dragTarget = target;

    const QDomElement tool = doc->elementById(m_id, VAbstractPattern::TagPoint);
    const QPointF anchor = PointDrag::anchor(tool, &(VAbstractTool::data));
    const QPointF landed = PointDrag::previewPosition(tool, &(VAbstractTool::data), target, m_dragSnap45);
    const QLineF line(anchor, landed);
    const QString text = tr("Length %1 %5 · Angle %2°\nΔx %3 · Δy %4")
                             .arg(locale.toString(FromPixel(line.length(), unit), 'f', 2))
                             .arg(locale.toString(line.angle(), 'f', 1))
                             .arg(locale.toString(FromPixel(landed.x() - m_dragStart.x(), unit), 'f', 2))
                             .arg(locale.toString(FromPixel(landed.y() - m_dragStart.y(), unit), 'f', 2))
                             .arg(UnitsToStr(unit, true));
    m_overlay->update(anchor, landed, text, snapped);
    updateGuideLines(landed);
}

//---------------------------------------------------------------------------------------------------------------------
void VToolSinglePoint::cancelDrag()
{
    delete m_overlay;
    m_overlay = nullptr;
    clearGuideLines();
    m_dragFree = false;
    m_dragFreeOnly = false;
    m_dragging = false;
    m_pressed = false;
}

//---------------------------------------------------------------------------------------------------------------------
void VToolSinglePoint::finishDrag(Qt::KeyboardModifiers modifiers)
{
    const QPointF target = m_dragTarget;
    const bool snap45 = m_dragSnap45;
    const bool makeFree = m_dragFree;
    cancelDrag();

    if (makeFree)
    {
        // Freeing reparses the pattern, which deletes this tool: run it once this event is over.
        VAbstractPattern *pattern = doc;
        const QVector<FreePointRequest> requests{{m_id, QPointF(qApp->fromPixel(target.x()),
                                                                qApp->fromPixel(target.y()))}};
        QTimer::singleShot(0, qApp, [pattern, requests]() { FreePoint::run(pattern, requests); });
        return;
    }

    QDomElement tool = doc->elementById(m_id, VAbstractPattern::TagPoint);
    const QMap<QString, QString> values = PointDrag::attributesFor(tool, &(VAbstractTool::data), target, snap45);
    if (values.isEmpty())
    {
        return;
    }

    QVector<PointAttributeChange> changes;
    for (auto i = values.constBegin(); i != values.constEnd(); ++i)
    {
        if (tool.attribute(i.key()) != i.value())
        {
            changes.append({m_id, i.key(), tool.attribute(i.key()), i.value()});
        }
    }
    if (PointDrag::dragMode(modifiers).keepChildren)
    {
        const QPointF landed = PointDrag::previewPosition(tool, &(VAbstractTool::data), target, snap45);
        changes += PointDrag::keepChildren(doc->documentElement(), m_id, landed, &(VAbstractTool::data),
                                           [](quint32 id)
                                           {
                                               const VContainer childData = VAbstractPattern::getTool(id)->getData();
                                               return static_cast<QPointF>(*childData.GeometricObject<VPointF>(id));
                                           });
    }
    if (changes.isEmpty())
    {
        return;
    }
    auto *command = new MovePoints(doc, changes, false);
    connect(command, &MovePoints::NeedLiteParsing, doc, &VAbstractPattern::LiteParseTree);
    qApp->getUndoStack()->push(command);
}

//---------------------------------------------------------------------------------------------------------------------
/**
 * @brief nudge moves all selected draggable points by @p delta (pixels). Quick presses merge into one undo step.
 */
void VToolSinglePoint::nudge(const QPointF &delta)
{
    if (scene() == nullptr)
    {
        return;
    }
    // The clicked point (it has the keyboard focus) and all selected points move together.
    QList<VToolSinglePoint *> points{this};
    const QList<QGraphicsItem *> selected = scene()->selectedItems();
    for (QGraphicsItem *item : selected)
    {
        auto *point = dynamic_cast<VToolSinglePoint *>(item);
        if (point != nullptr && !points.contains(point))
        {
            points.append(point);
        }
    }

    const bool baked = BakeFormulas::blockIsBaked(doc, doc->getActiveDraftBlockName());
    bool skipped = false;
    QVector<PointAttributeChange> changes;
    for (VToolSinglePoint *point : qAsConst(points))
    {
        const QDomElement tool = doc->elementById(point->getId(), VAbstractPattern::TagPoint);
        if (!PointDrag::mayDrag(tool.attribute(AttrType), baked))
        {
            skipped = skipped || PointDrag::canDrag(tool.attribute(AttrType));
            continue;
        }
        // Each tool's own container: this tool's container does not hold points created after it.
        const VContainer *pointData = point->getData();
        const QMap<QString, QString> values = PointDrag::attributesFor(tool, pointData, point->pos() + delta, false);
        for (auto i = values.constBegin(); i != values.constEnd(); ++i)
        {
            changes.append({point->getId(), i.key(), tool.attribute(i.key()), i.value()});
        }
    }
    if (changes.isEmpty())
    {
        if (skipped)
        {
            showStatus(PointDrag::bakeFirstMessage());
        }
        return;
    }
    auto *command = new MovePoints(doc, changes, true);
    connect(command, &MovePoints::NeedLiteParsing, doc, &VAbstractPattern::LiteParseTree);
    qApp->getUndoStack()->push(command);
}

//---------------------------------------------------------------------------------------------------------------------
/**
 * @brief alignToGuides lines @p target up with other points horizontally or vertically (smart guides).
 */
QPointF VToolSinglePoint::alignToGuides(const QPointF &target)
{
    const qreal tolerance = hitAreaWidth() / qMax(0.01, sceneScale(scene()));
    m_guideHit = SmartGuides::align(target, m_guidePoints, tolerance);
    return m_guideHit.apply(target);
}

//---------------------------------------------------------------------------------------------------------------------
void VToolSinglePoint::updateGuideLines(const QPointF &landed)
{
    if (scene() == nullptr)
    {
        return;
    }
    auto showLine = [this](QGraphicsLineItem *&item, bool visible, const QLineF &line)
    {
        if (!visible)
        {
            if (item != nullptr)
            {
                item->hide();
            }
            return;
        }
        if (item == nullptr)
        {
            item = new QGraphicsLineItem();
            QPen pen(QColor(255, 0, 170));
            pen.setCosmetic(true);
            pen.setWidthF(1.0);
            pen.setStyle(Qt::DashLine);
            item->setPen(pen);
            item->setZValue(10000);
            scene()->addItem(item);
        }
        item->setLine(line);
        item->show();
    };
    const bool onX = m_guideHit.hasX && qFuzzyCompare(landed.x() + 1, m_guideHit.x + 1);
    const bool onY = m_guideHit.hasY && qFuzzyCompare(landed.y() + 1, m_guideHit.y + 1);
    showLine(m_guideX, onX, QLineF(m_guideHit.fromX, landed));
    showLine(m_guideY, onY, QLineF(m_guideHit.fromY, landed));
}

//---------------------------------------------------------------------------------------------------------------------
void VToolSinglePoint::clearGuideLines()
{
    delete m_guideX;
    m_guideX = nullptr;
    delete m_guideY;
    m_guideY = nullptr;
    m_guideHit = GuideHit();
    m_guidePoints.clear();
}
