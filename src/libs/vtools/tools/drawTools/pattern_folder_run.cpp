/******************************************************************************
 *   @file   pattern_folder_run.cpp
 **  @brief  PatternFolder on the open pattern: marking for the pattern folder as an undo step.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#include "pattern_folder.h"

#include "../../../ifc/xml/vabstractpattern.h"
#include "../../../vmisc/vabstractapplication.h"
#include "../../../vpatterndb/vcontainer.h"
#include "../../undocommands/replace_block_content.h"

//---------------------------------------------------------------------------------------------------------------------
bool PatternFolder::mark(VAbstractPattern *doc, const QString &blockName, const QString &groupName,
                         const QVector<quint32> &ids, const QString &undoText)
{
    if (doc == nullptr)
    {
        return false;
    }
    const QDomElement block = doc->getDraftBlockElement(blockName);
    if (block.isNull())
    {
        return false;
    }

    // The block the pattern holds is only replaced by the undo command; the group is filled in a copy.
    QDomElement after = block.cloneNode(true).toElement();
    if (!addToGroup(after, groupName, ids, []() { return VContainer::getNextId(); }))
    {
        return false;
    }
    const QVector<DraftBlockSwap> list{{blockName, block.cloneNode(true).toElement(), after}};
    auto *command = new ReplaceBlockContent(doc, list, undoText);
    QObject::connect(command, &ReplaceBlockContent::NeedFullParsing, doc, &VAbstractPattern::NeedFullParsing);
    qApp->getUndoStack()->push(command);
    return true;
}
