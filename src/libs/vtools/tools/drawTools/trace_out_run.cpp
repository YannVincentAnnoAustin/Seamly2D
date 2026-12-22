/******************************************************************************
 *   @file   trace_out_run.cpp
 **  @brief  TraceOut on the open pattern: one undo step. Apart from trace_out.cpp, which needs no application.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#include "trace_out.h"

#include "../../../ifc/xml/vabstractpattern.h"
#include "../../../vmisc/vabstractapplication.h"
#include "../../../vpatterndb/vcontainer.h"
#include "../../undocommands/replace_block_content.h"
#include "pivot_cut.h"

//---------------------------------------------------------------------------------------------------------------------
bool TraceOut::run(VAbstractPattern *doc, const QString &blockName, const TraceRequest &request, TraceResult *result,
                   QString *error)
{
    if (doc == nullptr)
    {
        return false;
    }
    const QDomElement block = doc->getDraftBlockElement(blockName);
    if (block.isNull())
    {
        if (error != nullptr)
        {
            *error = tr("There is no draft block to trace from.");
        }
        return false;
    }

    // The block the pattern holds is only replaced by the undo command; the copy of the outline is made in a copy
    // of the block.
    QDomElement after = block.cloneNode(true).toElement();
    TraceRequest inCopy = request;
    if (inCopy.groupName.isEmpty())
    {
        inCopy.groupName = freeGroupName(doc->documentElement(), QDomElement());
    }
    if (!apply(after, inCopy, []() { return VContainer::getNextId(); },
               PivotCut::pointNames(doc->documentElement(), QDomElement()), result, error))
    {
        return false;
    }
    const QVector<DraftBlockSwap> list{{blockName, block.cloneNode(true).toElement(), after}};
    auto *command = new ReplaceBlockContent(doc, list, tr("trace out"));
    QObject::connect(command, &ReplaceBlockContent::NeedFullParsing, doc, &VAbstractPattern::NeedFullParsing);
    qApp->getUndoStack()->push(command);
    return true;
}
