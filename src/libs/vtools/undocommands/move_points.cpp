/***************************************************************************
 **  @file   move_points.cpp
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

#include "move_points.h"

#include <QDomElement>
#include <QSet>

#include "../ifc/xml/vabstractpattern.h"
#include "../vmisc/logging.h"

namespace
{
const qint64 mergeIntervalMs = 1000;
}

//---------------------------------------------------------------------------------------------------------------------
MovePoints::MovePoints(VAbstractPattern *doc, const QVector<PointAttributeChange> &changes, bool mergeable,
                       QUndoCommand *parent)
    : VUndoCommand(QDomElement(), doc, parent)
    , m_changes(changes)
    , m_mergeable(mergeable)
    , m_timer()
{
    QSet<quint32> tools;
    for (const PointAttributeChange &change : changes)
    {
        tools.insert(change.toolId);
    }
    setText(tools.size() > 1 ? tr("move points") : tr("move point"));
    if (!changes.isEmpty())
    {
        nodeId = changes.first().toolId;
    }
    m_timer.start();
}

//---------------------------------------------------------------------------------------------------------------------
void MovePoints::undo()
{
    qCDebug(vUndo, "Undo.");
    apply(false);
}

//---------------------------------------------------------------------------------------------------------------------
void MovePoints::redo()
{
    qCDebug(vUndo, "Redo.");
    apply(true);
}

//---------------------------------------------------------------------------------------------------------------------
int MovePoints::id() const
{
    return static_cast<int>(UndoCommand::MovePoints);
}

//---------------------------------------------------------------------------------------------------------------------
bool MovePoints::mergeWith(const QUndoCommand *command)
{
    const auto *other = dynamic_cast<const MovePoints *>(command);
    if (other == nullptr || !m_mergeable || !other->m_mergeable || m_gesture != other->m_gesture
        || (m_gesture == 0 && m_timer.elapsed() > mergeIntervalMs) || keys() != other->keys())
    {
        return false;
    }
    for (int i = 0; i < m_changes.size(); ++i)
    {
        m_changes[i].newValue = other->m_changes.at(i).newValue;
    }
    m_timer.restart();
    return true;
}

//---------------------------------------------------------------------------------------------------------------------
QStringList MovePoints::keys() const
{
    QStringList list;
    for (const PointAttributeChange &change : m_changes)
    {
        list.append(QString::number(change.toolId) + QLatin1Char(':') + change.attribute);
    }
    return list;
}

//---------------------------------------------------------------------------------------------------------------------
void MovePoints::apply(bool forward)
{
    for (const PointAttributeChange &change : qAsConst(m_changes))
    {
        QDomElement element = doc->elementById(change.toolId);
        if (element.isElement())
        {
            doc->SetAttribute(element, change.attribute, forward ? change.newValue : change.oldValue);
        }
        else
        {
            qCDebug(vUndo, "Can't find tool with id = %u.", change.toolId);
        }
    }
    emit NeedLiteParsing(Document::LiteParse);
}
