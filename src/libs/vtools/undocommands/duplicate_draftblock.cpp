/***************************************************************************
 **  @file   duplicate_draftblock.cpp
 **
 **  @brief  Undo command that inserts a copy of a draft block.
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

#include "duplicate_draftblock.h"

#include <QComboBox>
#include <QDomNode>

#include "../ifc/xml/vabstractpattern.h"
#include "../vmisc/logging.h"

//---------------------------------------------------------------------------------------------------------------------
DuplicateDraftBlock::DuplicateDraftBlock(VAbstractPattern *doc, const QDomElement &block, const QString &sourceName,
                                         const QString &insertAfterName, QComboBox *combo, QUndoCommand *parent)
    : VUndoCommand(QDomElement(), doc, parent)
    , m_block(block)
    , m_newName(block.attribute(VAbstractPattern::AttrName))
    , m_sourceName(sourceName)
    , m_insertAfterName(insertAfterName)
    , m_combo(combo)
{
    setText(tr("duplicate draft block %1").arg(sourceName));
}

//---------------------------------------------------------------------------------------------------------------------
void DuplicateDraftBlock::undo()
{
    qCDebug(vUndo, "Undo.");

    selectBlock(m_sourceName);
    QDomElement rootElement = doc->documentElement();
    const QDomElement block = doc->getDraftBlockElement(m_newName);
    if (!block.isNull())
    {
        m_block = block;
        rootElement.removeChild(block);
    }
    emit NeedFullParsing();
}

//---------------------------------------------------------------------------------------------------------------------
void DuplicateDraftBlock::redo()
{
    qCDebug(vUndo, "Redo.");

    QDomElement rootElement = doc->documentElement();
    QDomElement after = doc->getDraftBlockElement(m_insertAfterName);
    if (after.isNull())
    {
        after = doc->getDraftBlockElement(m_sourceName);
    }
    if (after.isNull())
    {
        rootElement.appendChild(m_block);
    }
    else
    {
        rootElement.insertAfter(m_block, after);
    }
    emit NeedFullParsing();
    selectBlock(m_newName);
}

//---------------------------------------------------------------------------------------------------------------------
void DuplicateDraftBlock::selectBlock(const QString &name)
{
    if (m_combo.isNull())
    {
        doc->changeActiveDraftBlock(name);
        return;
    }
    const int index = m_combo->findText(name);
    if (index != -1)
    {
        m_combo->setCurrentIndex(index);
    }
}
