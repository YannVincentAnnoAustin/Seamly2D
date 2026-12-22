/******************************************************************************
 *   @file   block_cleanup_run.cpp
 **  @brief  BlockCleanup on the open pattern: one undo step.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#include "block_cleanup.h"

#include "../../../ifc/xml/vabstractpattern.h"
#include "../../../vmisc/vabstractapplication.h"
#include "../../undocommands/replace_block_content.h"

//---------------------------------------------------------------------------------------------------------------------
bool BlockCleanup::run(VAbstractPattern *doc, const QString &blockName, const QSet<quint32> &going, QString *error)
{
    const auto fail = [error](const QString &message)
    {
        if (error != nullptr)
        {
            *error = message;
        }
        return false;
    };
    const QDomElement block = doc != nullptr ? doc->getDraftBlockElement(blockName) : QDomElement();
    if (block.isNull())
    {
        return fail(tr("There is no draft block to clean up."));
    }
    if (going.isEmpty())
    {
        return fail(tr("There is nothing to remove."));
    }
    const QHash<quint32, CleanupPlan::Lock> locks = locked(block);
    for (quint32 id : going)
    {
        if (locks.contains(id))
        {
            return fail(tr("The object %1 is still used and can't be removed.").arg(id));
        }
    }

    // The block the pattern holds is only replaced by the undo command; the lines are taken out of a copy.
    QDomElement after = block.cloneNode(true).toElement();
    if (!apply(after, going, error))
    {
        return false;
    }
    const QVector<DraftBlockSwap> list{{blockName, block.cloneNode(true).toElement(), after}};
    auto *command = new ReplaceBlockContent(doc, list, tr("clean up basic block"));
    QObject::connect(command, &ReplaceBlockContent::NeedFullParsing, doc, &VAbstractPattern::NeedFullParsing);
    qApp->getUndoStack()->push(command);
    return true;
}
