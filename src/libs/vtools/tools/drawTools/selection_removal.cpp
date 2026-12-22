/******************************************************************************
 *   @file   selection_removal.cpp
 **  @brief  Deletes everything that is selected in the draft view, by key or from the context menu.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#include "selection_removal.h"

#include <QGraphicsItem>
#include <QGraphicsProxyWidget>
#include <QGraphicsTextItem>
#include <QKeyEvent>
#include <QMessageBox>
#include <QTimer>
#include <QUndoStack>

#include "../../../ifc/ifcdef.h"
#include "../../../ifc/exception/vexception.h"
#include "../../../ifc/xml/vabstractpattern.h"
#include "../../../vmisc/vabstractapplication.h"
#include "../../../vpatterndb/vcontainer.h"
#include "../../../vpatterndb/variables/vinternalvariable.h"
#include "../../../vwidgets/vmaingraphicsscene.h"
#include "../../../vwidgets/vmaingraphicsview.h"
#include "../../undocommands/delete_draftblock.h"
#include "../../undocommands/replace_block_content.h"
#include "free_block.h"
#include "object_removal.h"
#include "pivot_cut.h"
#include "toolpoint/toolsinglepoint/basepoint_tool.h"
#include "vdrawtool.h"

namespace
{
/** The tool an item belongs to: a name belongs to its point, a result of an operation to the operation. */
VDrawTool *toolOf(QGraphicsItem *item)
{
    for (; item != nullptr; item = item->parentItem())
    {
        if (auto *tool = dynamic_cast<VDrawTool *>(item))
        {
            return tool;
        }
    }
    return nullptr;
}

/** True if @p item takes text, which needs Delete and Backspace itself. */
bool takesText(const QGraphicsItem *item)
{
    if (const auto *text = dynamic_cast<const QGraphicsTextItem *>(item))
    {
        return text->textInteractionFlags().testFlag(Qt::TextEditable);
    }
    return dynamic_cast<const QGraphicsProxyWidget *>(item) != nullptr;
}

QDomElement activeBlock(VAbstractPattern *doc)
{
    return doc->getDraftBlockElement(doc->getActiveDraftBlockName());
}

QDomElement calculationOf(const QDomElement &block)
{
    return block.firstChildElement(VAbstractPattern::TagCalculation);
}

/** The variables (lengths, angles) object @p id gives to formulas. */
QStringList variablesOf(quint32 id, const QDomElement &calculation)
{
    QStringList names;
    const VDataTool *tool = VAbstractPattern::getTool(id);
    if (tool == nullptr)
    {
        return names;
    }
    const VContainer data = tool->getData();
    const QHash<QString, QSharedPointer<VInternalVariable>> *variables = data.DataVariables();
    for (auto i = variables->constBegin(); i != variables->constEnd(); ++i)
    {
        if (i.value()->Filter(id))
        {
            names.append(i.key());
        }
    }
    // The variables of a line only know its points.
    for (QDomElement e = calculation.firstChildElement(VAbstractPattern::TagLine); !e.isNull();
         e = e.nextSiblingElement(VAbstractPattern::TagLine))
    {
        if (e.attribute(VDomDocument::AttrId).toUInt() == id)
        {
            const QString line = QStringLiteral("%1_%2")
                                     .arg(data.GetGObject(e.attribute(AttrFirstPoint).toUInt())->name(),
                                          data.GetGObject(e.attribute(AttrSecondPoint).toUInt())->name());
            names << line_ + line << angleLine_ + line;
        }
    }
    return names;
}

QSet<quint32> usedInFormulas(VAbstractPattern *doc, const QDomElement &calculation, const QSet<quint32> &ids)
{
    QHash<quint32, QStringList> names;
    QStringList all;
    for (quint32 id : ids)
    {
        names.insert(id, variablesOf(id, calculation));
        all += names.value(id);
    }
    QSet<quint32> used;
    if (!doc->isVariableUsed(all)) // the usual case, and looking is slow
    {
        return used;
    }
    for (auto i = names.constBegin(); i != names.constEnd(); ++i)
    {
        if (doc->isVariableUsed(i.value()))
        {
            used.insert(i.key());
        }
    }
    return used;
}

void tell(const QString &text)
{
    QMessageBox::information(qApp->getMainWindow(), SelectionRemoval::tr("Delete"), text);
}

/** Puts @p after in place of @p before, as one undo step. */
void replaceBlock(VAbstractPattern *doc, const QDomElement &before, const QDomElement &after)
{
    const QVector<DraftBlockSwap> list{{before.attribute(AttrName), before.cloneNode(true).toElement(), after}};
    auto *command = new ReplaceBlockContent(doc, list, SelectionRemoval::tr("delete objects"));
    QObject::connect(command, &ReplaceBlockContent::NeedFullParsing, doc, &VAbstractPattern::NeedFullParsing);
    qApp->getUndoStack()->push(command);
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
SelectionRemoval::SelectionRemoval(VMainGraphicsScene *scene, VAbstractPattern *doc, QObject *parent)
    : QObject(parent)
    , m_scene(scene)
    , m_doc(doc)
{
    connect(scene, &VMainGraphicsScene::EnableToolMove, this, [this](bool move) { m_enabled = move; });
    scene->installEventFilter(this);
}

//---------------------------------------------------------------------------------------------------------------------
QSet<quint32> SelectionRemoval::selected(const QGraphicsScene *scene, VAbstractPattern *doc)
{
    QSet<quint32> ids;
    if (scene == nullptr)
    {
        return ids;
    }
    const QString block = doc->getActiveDraftBlockName();
    QList<QGraphicsItem *> items = scene->selectedItems();
    if (items.isEmpty() && scene->focusItem() != nullptr)
    {
        items.append(scene->focusItem());
    }
    for (QGraphicsItem *item : qAsConst(items))
    {
        const VDrawTool *tool = toolOf(item);
        if (tool != nullptr && tool->getDraftBlockName() == block)
        {
            ids.insert(tool->getId());
        }
    }
    return ids;
}

//---------------------------------------------------------------------------------------------------------------------
QSet<quint32> SelectionRemoval::targets(const QGraphicsItem *item, quint32 id, VAbstractPattern *doc)
{
    if (item != nullptr && item->scene() != nullptr && !item->scene()->selectedItems().isEmpty())
    {
        const QSet<quint32> ids = selected(item->scene(), doc);
        if (ids.contains(id))
        {
            return ids;
        }
    }
    return {id};
}

//---------------------------------------------------------------------------------------------------------------------
bool SelectionRemoval::isFreeBlock(VAbstractPattern *doc)
{
    const QDomElement calculation = calculationOf(activeBlock(doc));
    return !calculation.isNull() && FreeBlock::isFree(calculation);
}

//---------------------------------------------------------------------------------------------------------------------
bool SelectionRemoval::eventFilter(QObject *watched, QEvent *event)
{
    if (watched != m_scene || (event->type() != QEvent::KeyPress && event->type() != QEvent::KeyRelease))
    {
        return QObject::eventFilter(watched, event);
    }
    auto *key = static_cast<QKeyEvent *>(event);
    if ((key->key() != Qt::Key_Delete && key->key() != Qt::Key_Backspace) || takesText(m_scene->focusItem()))
    {
        return QObject::eventFilter(watched, event);
    }
    const QSet<quint32> ids = selected(m_scene, m_doc);
    if (ids.isEmpty())
    {
        return QObject::eventFilter(watched, event); // an image, or nothing
    }
    // The objects would delete themselves when the key is released: none of them gets either event.
    event->accept();
    const bool plain = (key->modifiers() & ~(Qt::KeypadModifier | Qt::ShiftModifier)) == Qt::NoModifier;
    if (event->type() == QEvent::KeyPress && !key->isAutoRepeat() && plain && m_enabled)
    {
        removeLater(m_doc, ids);
    }
    return true;
}

//---------------------------------------------------------------------------------------------------------------------
void SelectionRemoval::removeLater(VAbstractPattern *doc, const QSet<quint32> &ids)
{
    QTimer::singleShot(0, doc, [doc, ids]() { remove(doc, ids); });
}

//---------------------------------------------------------------------------------------------------------------------
void SelectionRemoval::remove(VAbstractPattern *doc, const QSet<quint32> &ids)
{
    // The same key twice before the first was answered: the objects are gone.
    QSet<quint32> present;
    const QDomElement calculation = calculationOf(activeBlock(doc));
    for (QDomElement e = calculation.firstChildElement(); !e.isNull(); e = e.nextSiblingElement())
    {
        const quint32 id = e.attribute(VDomDocument::AttrId).toUInt();
        if (ids.contains(id))
        {
            present.insert(id);
        }
    }
    if (present.isEmpty())
    {
        return;
    }
    if (FreeBlock::isFree(calculation))
    {
        removeFromFreeBlock(doc, present);
    }
    else
    {
        removeFromOtherBlock(doc, present);
    }
}

//---------------------------------------------------------------------------------------------------------------------
bool SelectionRemoval::confirmed()
{
    return VDrawTool::ConfirmDeletion() != QMessageBox::No;
}

//---------------------------------------------------------------------------------------------------------------------
void SelectionRemoval::removeFromFreeBlock(VAbstractPattern *doc, const QSet<quint32> &ids)
{
    const QDomElement before = activeBlock(doc);
    const QDomElement calculation = calculationOf(before);
    QDomElement after = before.cloneNode(true).toElement();
    RemovalContext context;
    context.nextId = []() { return VContainer::getNextId(); };
    context.newPointName = PivotCut::pointNames(doc->documentElement(), QDomElement());
    context.usedInFormulas = usedInFormulas(doc, calculation, ObjectRemoval::touched(calculation, ids));
    const RemovalResult result = ObjectRemoval::remove(after, ids, context);
    if (result.wouldBeEmpty)
    {
        removeDraftBlock(doc);
        return;
    }
    const QString message = result.kept.isEmpty()
                                ? QString()
                                : ObjectRemoval::keptText(calculation, result.kept, !result.changed);
    if (result.changed)
    {
        emit qApp->getSceneView()->itemClicked(nullptr); // the panel shows an object that may go
        if (!confirmed())
        {
            return;
        }
        replaceBlock(doc, before, after);
    }
    if (!message.isEmpty())
    {
        tell(message);
    }
}

//---------------------------------------------------------------------------------------------------------------------
/// @brief removeDraftBlock the last points are to go. A draft block can't be without a point, so it is the block that
/// goes, and only if the user says so.
void SelectionRemoval::removeDraftBlock(VAbstractPattern *doc)
{
    const QString name = doc->getActiveDraftBlockName();
    if (doc->draftBlockCount() < 2
        || !activeBlock(doc).firstChildElement(VAbstractPattern::TagPieces).firstChildElement().isNull())
    {
        tell(tr("Nothing was deleted. At least one point must stay in the draft block \"%1\".").arg(name));
        return;
    }
    const auto answer = QMessageBox::question(qApp->getMainWindow(), tr("Delete Draft Block"),
                                              tr("No point would be left in the draft block \"%1\". Delete the whole "
                                                 "draft block?").arg(name),
                                              QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes)
    {
        return;
    }
    emit qApp->getSceneView()->itemClicked(nullptr);
    auto *command = new DeleteDraftBlock(doc, name);
    connect(command, &DeleteDraftBlock::NeedFullParsing, doc, &VAbstractPattern::NeedFullParsing);
    qApp->getUndoStack()->push(command);
}

//---------------------------------------------------------------------------------------------------------------------
/// @brief removeFromOtherBlock in a block with formulas and dependencies only what nothing uses can go.
void SelectionRemoval::removeFromOtherBlock(VAbstractPattern *doc, const QSet<quint32> &ids)
{
    const QDomElement before = activeBlock(doc);
    const QDomElement calculation = calculationOf(before);
    QSet<quint32> unused;
    QVector<RemovalKept> kept;
    for (QDomElement e = calculation.firstChildElement(); !e.isNull(); e = e.nextSiblingElement())
    {
        const quint32 id = e.attribute(VDomDocument::AttrId).toUInt();
        auto *tool = ids.contains(id) ? dynamic_cast<VDrawTool *>(VAbstractPattern::getTool(id)) : nullptr;
        if (tool == nullptr)
        {
            continue;
        }
        if (ids.size() == 1 && tool->canBeDeleted())
        {
            // One object: as ever, by the tool itself.
            try
            {
                tool->deleteTool();
            }
            catch (const VExceptionToolWasDeleted &error)
            {
                Q_UNUSED(error)
            }
            return;
        }
        if (tool->canBeDeleted() && !BasePointTool::isBlockOrigin(e)) // the first point stands for the whole block
        {
            unused.insert(id);
            if (tool->isUsed()) // a free point only plain lines hang on: they go with it
            {
                const QVector<quint32> lines = FreePoint::plainLinesOf(calculation, id);
                for (quint32 line : lines)
                {
                    unused.insert(line);
                }
            }
            continue;
        }
        RemovalObstacle obstacle = ObjectRemoval::obstacle(before, id, {});
        if (obstacle.kind == RemovalObstacle::Kind::None)
        {
            obstacle.kind = RemovalObstacle::Kind::Tool;
        }
        kept.append({id, id, obstacle});
    }

    for (int i = kept.size() - 1; i >= 0; --i)
    {
        if (unused.contains(kept.at(i).id)) // a line that goes with its point
        {
            kept.removeAt(i);
        }
    }
    const QString message = kept.isEmpty()
                                ? QString()
                                : ObjectRemoval::keptText(calculation, kept, unused.isEmpty()) + QStringLiteral("\n\n")
                                      + tr("In this draft block objects still depend on each other. After \"Make Block "
                                           "Independent\" (menu Tools) every point can be deleted.");
    if (!unused.isEmpty())
    {
        emit qApp->getSceneView()->itemClicked(nullptr);
        if (!confirmed())
        {
            return;
        }
        QDomElement after = before.cloneNode(true).toElement();
        ObjectRemoval::removeUnused(after, unused);
        replaceBlock(doc, before, after);
    }
    if (!message.isEmpty())
    {
        tell(message);
    }
}
