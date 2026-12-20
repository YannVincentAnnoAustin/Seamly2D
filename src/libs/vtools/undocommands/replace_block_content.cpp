/***************************************************************************
 **  @file   replace_block_content.cpp
 **
 **  @brief  Undo command that swaps whole draft blocks, for changes that touch many elements.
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

#include "replace_block_content.h"

//---------------------------------------------------------------------------------------------------------------------
ReplaceBlockContent::ReplaceBlockContent(VAbstractPattern *doc, const QVector<DraftBlockSwap> &swaps,
                                         const QString &text, QUndoCommand *parent)
    : VUndoCommand(QDomElement(), doc, parent)
    , m_swaps(swaps)
{
    setText(text);
}

//---------------------------------------------------------------------------------------------------------------------
void ReplaceBlockContent::undo()
{
    qCDebug(vUndo, "Undo.");
    apply(false);
}

//---------------------------------------------------------------------------------------------------------------------
void ReplaceBlockContent::redo()
{
    qCDebug(vUndo, "Redo.");
    apply(true);
}

//---------------------------------------------------------------------------------------------------------------------
void ReplaceBlockContent::apply(bool forward)
{
    for (const DraftBlockSwap &swap : qAsConst(m_swaps))
    {
        QDomElement current = doc->getDraftBlockElement(swap.name);
        if (current.isNull())
        {
            qCDebug(vUndo, "Can't find draft block %s.", qUtf8Printable(swap.name));
            continue;
        }
        const QDomNode replacement = (forward ? swap.after : swap.before).cloneNode(true);
        current.parentNode().replaceChild(replacement, current);
    }
    emit NeedFullParsing();
}
