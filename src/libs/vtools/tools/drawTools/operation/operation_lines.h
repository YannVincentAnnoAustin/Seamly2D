/***************************************************************************
 **  @file   operation_lines.h
 **
 **  @brief  Helpers that keep lines attached when rotating, mirroring or moving, and snap moved points.
 **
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

#ifndef OPERATION_LINES_H
#define OPERATION_LINES_H

#include <QCoreApplication>
#include <QPointF>
#include <QString>
#include <QVector>
#include <functional>

#include "../ifc/ifcdef.h"
#include "../vmisc/def.h"

class QCheckBox;
class QDialog;
class QGraphicsScene;
class QWidget;
class VContainer;

/** A line between two points, with the look of the line it was found on. */
struct OperationLine
{
    quint32 first{NULL_ID};
    quint32 second{NULL_ID};
    QString lineType;
    QString lineWeight;
    QString lineColor;
};

/** A source point of an operation that was snapped onto an existing point while dragging. */
struct OperationSnap
{
    bool    valid{false};
    quint32 moving{NULL_ID};   // the selected point that is moved
    quint32 target{NULL_ID};   // the existing point it lands on
    qreal   angle{0};          // the numeric value the visualization hands to the dialog
    qreal   length{0};
};

class OperationLines
{
    Q_DECLARE_TR_FUNCTIONS(OperationLines)
public:
    /** "Keep lines" option of the rotation, mirror and move tools. On by default. */
    static bool keepLines();
    static void setKeepLines(bool keep);

    /** Lines drawn by line tools and point tools whose both ends are in @p pointIds. */
    static QVector<OperationLine> find(const QGraphicsScene *scene, const QVector<quint32> &pointIds);

    /** Adds the "Keep lines" check box to an operation dialog, above @p before. */
    static QCheckBox *addKeepLinesCheckBox(QDialog *dialog, QWidget *before);

    /**
     * Finds the existing point of the active draft block that is closest to one of the moved points.
     * @param transform maps a point of the selection to where the operation puts it
     * @return true when a point lies within a few screen pixels
     */
    static bool findSnap(const VContainer *data, QGraphicsScene *scene, const QVector<quint32> &objects,
                         const std::function<QPointF(const QPointF &)> &transform, quint32 &moving,
                         quint32 &target);

    /** True while the snap key (Option on macOS, Alt elsewhere) is held. */
    static bool snapKeyDown();
};

#endif // OPERATION_LINES_H
