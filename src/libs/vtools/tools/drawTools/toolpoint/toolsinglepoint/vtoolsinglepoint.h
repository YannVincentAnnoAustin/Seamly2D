/***************************************************************************
 *                                                                         *
 *   Copyright (C) 2017  Seamly, LLC                                       *
 *                                                                         *
 *   https://github.com/fashionfreedom/seamly2d                            *
 *                                                                         *
 ***************************************************************************
 **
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
 **  along with Seamly2D.  If not, see <http://www.gnu.org/licenses/>.
 **
 **************************************************************************

 ************************************************************************
 **
 **  @file   vtoolsinglepoint.h
 **  @author Roman Telezhynskyi <dismine(at)gmail.com>
 **  @date   November 15, 2013
 **
 **  @brief
 **  @copyright
 **  This source code is part of the Valentine project, a pattern making
 **  program, whose allow create and modeling patterns of clothing.
 **  Copyright (C) 2013-2015 Seamly2D project
 **  <https://github.com/fashionfreedom/seamly2d> All Rights Reserved.
 **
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
 **  along with Seamly2D.  If not, see <http://www.gnu.org/licenses/>.
 **
 *************************************************************************/

#ifndef VTOOLSINGLEPOINT_H
#define VTOOLSINGLEPOINT_H

#include <qcompilerdetection.h>
#include <QGraphicsItem>
#include <QMetaObject>
#include <QObject>
#include <QPointF>
#include <QString>
#include <QVariant>
#include <QtGlobal>
#include <QVector>
#include "../vwidgets/smart_guides.h"

class QGraphicsLineItem;

#include "../vabstractpoint.h"
#include "../vmisc/def.h"
#include "../vwidgets/vscenepoint.h"

template <class T> class QSharedPointer;
class PointDragOverlay;

/**
 * @brief The VToolSinglePoint class parent for all tools what create points.
 */
class VToolSinglePoint: public VAbstractPoint, public VScenePoint
{
    Q_OBJECT
public:
                     VToolSinglePoint(VAbstractPattern *doc, VContainer *data, quint32 id,
                                      const QColor &lineColor, QGraphicsItem * parent = nullptr);
    virtual         ~VToolSinglePoint() override;

    virtual int      type() const override {return Type;}
    enum { Type = UserType + static_cast<int>(Tool::SinglePoint)};

    QString          name() const;
    void             setName(const QString &name);

    void             SetEnabled(bool enabled);

    virtual void     GroupVisibility(quint32 object, bool visible) override;
    virtual bool     isPointNameVisible(quint32 id) const override;
    virtual void     setPointNameVisiblity(quint32 id, bool visible) override;
    virtual void     setPointNamePosition(quint32 id, const QPointF &pos) override;

public slots:
    void             pointnameChangedPosition(const QPointF &pos);
    virtual void     Disable(bool disable, const QString &draftBlockName) override;
    virtual void     EnableToolMove(bool move) override;
    void             pointChosen();
    void             pointSelected(bool selected);
    virtual void     FullUpdateFromFile() override;
    virtual void     AllowHover(bool enabled) override;
    virtual void     AllowSelecting(bool enabled) override;
    void             allowTextHover(bool enabled);
    void             allowTextSelectable(bool enabled);
    virtual void     ToolSelectionType(const SelectionType &type) override;

protected:
    virtual void     updatePointNameVisibility(quint32 id, bool visible) override;
    virtual void     updatePointNamePosition(quint32 id, const QPointF &pos) override;
    virtual void     mousePressEvent(QGraphicsSceneMouseEvent *event) override;
    virtual void     mouseReleaseEvent ( QGraphicsSceneMouseEvent * event ) override;
    virtual void     mouseMoveEvent(QGraphicsSceneMouseEvent *event) override;
    virtual void     keyPressEvent(QKeyEvent *event) override;
    virtual void     hoverEnterEvent(QGraphicsSceneHoverEvent *event) override;
    virtual QVariant itemChange ( GraphicsItemChange change, const QVariant &value ) override;
    virtual void     keyReleaseEvent(QKeyEvent * event) override;
    virtual void     contextMenuEvent (QGraphicsSceneContextMenuEvent * event ) override;
    virtual void     SaveOptions(QDomElement &tag, QSharedPointer<VGObject> &obj) override;

private:
    Q_DISABLE_COPY(VToolSinglePoint)

    // Dragging the point with the mouse (only while the arrow tool is active).
    bool              m_dragEnabled{true}; // the app starts in arrow mode, like the label
    bool              m_pressed{false};
    bool              m_dragging{false};
    bool              m_dragForbidden{false};
    QPointF           m_dragStart;
    QPointF           m_dragTarget;
    bool              m_dragSnap45{false};
    PointDragOverlay *m_overlay{nullptr};
    bool              m_dragFree{false};     // the drop makes the point free
    bool              m_dragFreeOnly{false}; // this kind of point can only be dragged by freeing it
    QVector<QPointF>  m_guidePoints;         // other points the drag lines up with
    QGraphicsLineItem *m_guideX{nullptr};
    QGraphicsLineItem *m_guideY{nullptr};
    GuideHit          m_guideHit;

    bool              startDrag();
    void              updateDrag(const QPointF &scenePos, Qt::KeyboardModifiers modifiers);
    void              finishDrag(Qt::KeyboardModifiers modifiers);
    void              cancelDrag();
    bool              snapTarget(const QPointF &scenePos, QPointF &target) const;
    void              nudge(const QPointF &delta);
    QPointF           alignToGuides(const QPointF &target);
    void              updateGuideLines(const QPointF &landed);
    void              clearGuideLines();
};

#endif // VTOOLSINGLEPOINT_H
