/***************************************************************************
 **  @file   point_drag.h
 **
 **  @brief  Rules for dragging and nudging points with the mouse and the keyboard.
 **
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
 **  along with Seamly2D. If not, see <http://www.gnu.org/licenses/>.
 **************************************************************************/

#ifndef POINT_DRAG_H
#define POINT_DRAG_H

#include <QCoreApplication>
#include <QDomElement>
#include <QMap>
#include <QPointF>
#include <QString>
#include <QVector>
#include <Qt>

#include <functional>

#include "../../../undocommands/move_points.h"

class VAbstractPattern;
class VContainer;
class QWidget;

/** What the modifier keys mean while a point is dragged. */
struct DragMode
{
    bool makeFree{false};     ///< the point becomes a free point
    bool snap{false};         ///< snap to the nearest point
    bool keepChildren{false}; ///< endLine children stay where they are
    bool snap45{false};       ///< 45 degree steps
};

/**
 * @brief The PointDrag class knows how each kind of point reacts when it is dragged to a scene position.
 * A point stays a point of its kind: its own length, angle or x/y are rewritten, nothing else.
 */
class PointDrag
{
    Q_DECLARE_TR_FUNCTIONS(PointDrag)
public:
    /** True for single, endLine, alongLine, normal, bisector, shoulder, cutSpline, cutSplinePath and cutArc. */
    static bool canDrag(const QString &toolType);

    /** New attribute values (in pattern units) when the point is dragged to @p scenePos (pixels). */
    static QMap<QString, QString> attributesFor(const QDomElement &tool, const VContainer *data, QPointF scenePos,
                                                bool snap45);

    /** Where the point lands with the values attributesFor() returns. */
    static QPointF previewPosition(const QDomElement &tool, const VContainer *data, QPointF scenePos, bool snap45);

    /** The point the dragged point hangs on (base point, first point, shoulder point, curve start ...). */
    static QPointF anchor(const QDomElement &tool, const VContainer *data);

    /**
     * Changes that keep the endLine points built directly on @p toolId where they are when it moves. The points are
     * searched below @p root. @p positionOf gives a child's current scene position: the dragged tool's own container
     * does not hold points created after it.
     */
    static QVector<PointAttributeChange> keepChildren(const QDomElement &root, quint32 toolId, QPointF newPosition,
                                                      const VContainer *data,
                                                      const std::function<QPointF(quint32)> &positionOf);

    /** Attributes of @p changes whose current value in @p tool is a formula rather than a plain number. */
    static QStringList formulaAttributes(const QDomElement &tool, const QMap<QString, QString> &changes);

    /** Key scheme values, see VCommonSettings::keyScheme(). */
    enum KeyScheme { ClassicKeys = 0, IllustratorKeys = 1 };

    /**
     * Illustrator-like: Option = make free, Cmd = snap, Cmd+Option = keep children, Shift = 45 degrees.
     * Classic: Alt = snap, Ctrl = keep children, Shift+Alt = make free, Shift = 45 degrees.
     * (Qt names: on macOS Option = Alt, Cmd = Control.)
     */
    static DragMode dragMode(Qt::KeyboardModifiers modifiers, int keyScheme);

    /** dragMode() with the key scheme from the settings. */
    static DragMode dragMode(Qt::KeyboardModifiers modifiers);

    /** Free points (single) always move, other points only if their kind can be dragged and the block is baked. */
    static bool mayDrag(const QString &toolType, bool blockBaked);

    /** Status bar text when a dependent point can't be dragged yet. */
    static QString bakeFirstMessage();
};

#endif // POINT_DRAG_H
