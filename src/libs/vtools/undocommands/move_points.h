/***************************************************************************
 **  @file   move_points.h
 **
 **  @brief  Undo command that moves points by changing their length, angle or position.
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

#ifndef MOVE_POINTS_H
#define MOVE_POINTS_H

#include <QElapsedTimer>
#include <QString>
#include <QVector>

#include "vundocommand.h"

/** One attribute of a point tool that a drag or a nudge changes. */
struct PointAttributeChange
{
    quint32 toolId{0};
    QString attribute;
    QString oldValue;
    QString newValue;
};

/**
 * @brief The MovePoints class changes attributes of point tools (length, angle, x, y) in one undo step.
 * Nudges with the arrow keys are mergeable: presses on the same points within a second become one step. A drag of
 * several points gives all its commands the same gesture number and is one step as a whole.
 */
class MovePoints : public VUndoCommand
{
    Q_OBJECT
public:
                  MovePoints(VAbstractPattern *doc, const QVector<PointAttributeChange> &changes, bool mergeable,
                             QUndoCommand *parent = nullptr);
    virtual      ~MovePoints() override = default;

    /** Makes this a step of drag number @p gesture (not 0): steps with the same number merge however long it takes. */
    void          setGesture(quint32 gesture) { m_gesture = gesture; }

    virtual void  undo() override;
    virtual void  redo() override;
    virtual int   id() const override;
    virtual bool  mergeWith(const QUndoCommand *command) override;

signals:
    void          NeedLiteParsing(const Document &parse);

private:
    Q_DISABLE_COPY(MovePoints)
    QVector<PointAttributeChange> m_changes;
    bool                          m_mergeable;
    quint32                       m_gesture{0};
    QElapsedTimer                 m_timer;

    void          apply(bool forward);
    QStringList   keys() const;
};

#endif // MOVE_POINTS_H
