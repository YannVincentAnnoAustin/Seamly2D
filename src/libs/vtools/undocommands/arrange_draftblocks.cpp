/***************************************************************************
 **  @file   arrange_draftblocks.cpp
 **
 **  @brief  Undo command that moves the base points of draft blocks.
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

#include "arrange_draftblocks.h"

#include <QDomElement>

#include "../ifc/ifcdef.h"
#include "../ifc/xml/vabstractpattern.h"
#include "../vmisc/logging.h"

//---------------------------------------------------------------------------------------------------------------------
ArrangeDraftBlocks::ArrangeDraftBlocks(VAbstractPattern *doc, const QVector<PointMove> &moves, const QString &text,
                                       QUndoCommand *parent)
    : VUndoCommand(QDomElement(), doc, parent)
    , m_moves(moves)
{
    setText(text);
}

//---------------------------------------------------------------------------------------------------------------------
void ArrangeDraftBlocks::undo()
{
    qCDebug(vUndo, "Undo.");
    apply(false);
}

//---------------------------------------------------------------------------------------------------------------------
void ArrangeDraftBlocks::redo()
{
    qCDebug(vUndo, "Redo.");
    apply(true);
}

//---------------------------------------------------------------------------------------------------------------------
void ArrangeDraftBlocks::apply(bool forward)
{
    for (const PointMove &move : qAsConst(m_moves))
    {
        QDomElement element = doc->elementById(move.id, VAbstractPattern::TagPoint);
        if (element.isElement())
        {
            doc->SetAttribute(element, AttrX, forward ? move.newX : move.oldX);
            doc->SetAttribute(element, AttrY, forward ? move.newY : move.oldY);
        }
        else
        {
            qCDebug(vUndo, "Can't find point with id = %u.", move.id);
        }
    }
    emit NeedFullParsing();
}
