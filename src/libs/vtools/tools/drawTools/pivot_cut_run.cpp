/******************************************************************************
 *   @file   pivot_cut_run.cpp
 **  @brief  PivotCut on the open pattern: one undo step.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#include "pivot_cut.h"

#include <QSet>

#include "../../../ifc/xml/vabstractpattern.h"
#include "../../../vmisc/vabstractapplication.h"
#include "../../../vpatterndb/vcontainer.h"
#include "../../undocommands/replace_block_content.h"

//---------------------------------------------------------------------------------------------------------------------
bool PivotCut::run(VAbstractPattern *doc, const QString &blockName, const PivotCutRequest &request, QString *error)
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
            *error = tr("There is no draft block to cut.");
        }
        return false;
    }

    // Point names in use anywhere in the pattern.
    QSet<QString> names;
    const QDomNodeList points = doc->documentElement().elementsByTagName(VAbstractPattern::TagPoint);
    for (int i = 0; i < points.size(); ++i)
    {
        const QDomElement point = points.at(i).toElement();
        for (const QString &attribute : {QStringLiteral("name"), QStringLiteral("name1"), QStringLiteral("name2")})
        {
            if (point.hasAttribute(attribute))
            {
                names.insert(point.attribute(attribute));
            }
        }
    }
    int counter = 0;
    const auto newName = [&names, &counter]()
    {
        QString name;
        do
        {
            name = QStringLiteral("S%1").arg(++counter);
        } while (names.contains(name) || !VContainer::IsUnique(name));
        names.insert(name);
        return name;
    };

    // The block the pattern holds is only replaced by the undo command; the cut is made in a copy.
    QDomElement after = block.cloneNode(true).toElement();
    if (!apply(after, request, []() { return VContainer::getNextId(); }, newName, error))
    {
        return false;
    }
    const QVector<DraftBlockSwap> list{{blockName, block.cloneNode(true).toElement(), after}};
    auto *command = new ReplaceBlockContent(doc, list, tr("cut and pivot"));
    QObject::connect(command, &ReplaceBlockContent::NeedFullParsing, doc, &VAbstractPattern::NeedFullParsing);
    qApp->getUndoStack()->push(command);
    return true;
}
