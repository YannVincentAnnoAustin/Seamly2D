/***************************************************************************
 **  @file   line_style_presets.cpp
 **
 **  @brief  Ready-made line styles for the right-click menu of lines and curves.
 **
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

#include "line_style_presets.h"

#include <QAction>
#include <QColor>
#include <QDialog>
#include <QDialogButtonBox>
#include <QGraphicsItem>
#include <QGraphicsScene>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLineEdit>
#include <QMenu>
#include <QPainter>
#include <QPen>
#include <QPixmap>
#include <QPushButton>
#include <QSettings>
#include <QTableWidget>
#include <QVBoxLayout>

#include "../ifc/ifcdef.h"
#include "../ifc/xml/vabstractpattern.h"
#include "../vmisc/vabstractapplication.h"
#include "../vwidgets/color_combobox.h"
#include "../vwidgets/linetype_combobox.h"
#include "../vwidgets/lineweight_combobox.h"
#include "../../undocommands/savetooloptions.h"
#include "vdrawtool.h"

namespace
{
const QString settingsGroup   = QStringLiteral("lineStylePresets");
const QString presetAction    = QStringLiteral("lineStylePreset");
const QString editAction      = QStringLiteral("lineStylePresetEdit");

/// @brief styleAttributes the attribute names a tool uses for its line type and color.
bool styleAttributes(const QDomElement &element, QString &typeAttr, QString &colorAttr)
{
    if (element.hasAttribute(AttrPenStyle))
    {
        typeAttr = AttrPenStyle;
        colorAttr = AttrColor;
        return true;
    }
    if (element.hasAttribute(AttrLineType))
    {
        typeAttr = AttrLineType;
        colorAttr = AttrLineColor;
        return true;
    }
    return false;
}

/// @brief toolOf the draw tool an item belongs to (the item itself or one of its parents).
VDrawTool *toolOf(QGraphicsItem *item)
{
    while (item != nullptr)
    {
        if (auto *tool = dynamic_cast<VDrawTool *>(item))
        {
            return tool;
        }
        item = item->parentItem();
    }
    return nullptr;
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
QVector<LineStylePreset> LineStylePresets::defaults()
{
    return {
        {tr("Main contour"),  LineTypeSolidLine,   QStringLiteral("0.7"),  ColorBlack},
        {tr("Style line"),    LineTypeSolidLine,   QStringLiteral("0.35"), ColorBlack},
        {tr("Helper line"),   LineTypeDashLine,    QStringLiteral("0.18"), ColorCornFlowerBlue},
        {tr("Grainline"),     LineTypeDashDotLine, QStringLiteral("0.25"), ColorBlue},
        {tr("Invisible"),     LineTypeNone,        QStringLiteral("0.35"), ColorBlack},
    };
}

//---------------------------------------------------------------------------------------------------------------------
QVector<LineStylePreset> LineStylePresets::presets()
{
    QSettings settings;
    const int count = settings.beginReadArray(settingsGroup);
    QVector<LineStylePreset> list;
    for (int i = 0; i < count; ++i)
    {
        settings.setArrayIndex(i);
        list.append({settings.value("name").toString(), settings.value("lineType").toString(),
                     settings.value("lineWeight").toString(), settings.value("color").toString()});
    }
    settings.endArray();
    return count > 0 ? list : defaults();
}

//---------------------------------------------------------------------------------------------------------------------
void LineStylePresets::setPresets(const QVector<LineStylePreset> &presets)
{
    QSettings settings;
    settings.remove(settingsGroup);
    settings.beginWriteArray(settingsGroup, static_cast<int>(presets.size()));
    for (int i = 0; i < presets.size(); ++i)
    {
        settings.setArrayIndex(i);
        settings.setValue("name", presets.at(i).name);
        settings.setValue("lineType", presets.at(i).lineType);
        settings.setValue("lineWeight", presets.at(i).lineWeight);
        settings.setValue("color", presets.at(i).color);
    }
    settings.endArray();
}

//---------------------------------------------------------------------------------------------------------------------
bool LineStylePresets::hasLineStyle(const QDomElement &element)
{
    QString typeAttr;
    QString colorAttr;
    return !element.isNull() && styleAttributes(element, typeAttr, colorAttr);
}

//---------------------------------------------------------------------------------------------------------------------
QIcon LineStylePresets::icon(const LineStylePreset &preset)
{
    QPixmap pixmap(40, 14);
    pixmap.fill(Qt::transparent);
    if (preset.lineType != LineTypeNone)
    {
        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing);
        QColor color(preset.color);
        if (!color.isValid())
        {
            color = Qt::black;
        }
        // 0.35 mm is drawn 2 px wide, thicker and thinner lines in proportion.
        const qreal width = qBound(1.0, preset.lineWeight.toDouble() / 0.35 * 2.0, 7.0);
        QPen pen(color, width, lineTypeToPenStyle(preset.lineType), Qt::FlatCap);
        painter.setPen(pen);
        painter.drawLine(QPointF(2, 7), QPointF(38, 7));
    }
    return QIcon(pixmap);
}

//---------------------------------------------------------------------------------------------------------------------
/// @brief addMenu add the "Line style" submenu to a tool's context menu, if the tool draws a line or curve.
QMenu *LineStylePresets::addMenu(QMenu *menu, const QDomElement &element)
{
    if (menu == nullptr || !hasLineStyle(element))
    {
        return nullptr;
    }

    QMenu *styles = new QMenu(tr("Line style"), menu);
    const QVector<LineStylePreset> list = presets();
    for (int i = 0; i < list.size(); ++i)
    {
        QAction *action = styles->addAction(icon(list.at(i)), list.at(i).name);
        action->setObjectName(presetAction);
        action->setData(i);
    }
    styles->addSeparator();
    QAction *edit = styles->addAction(tr("Edit line styles..."));
    edit->setObjectName(editAction);

    QList<QAction *> actions = menu->actions();
    menu->insertMenu(actions.isEmpty() ? nullptr : actions.constFirst(), styles);
    menu->insertSeparator(actions.isEmpty() ? nullptr : actions.constFirst());
    return styles;
}

//---------------------------------------------------------------------------------------------------------------------
/**
 * @brief handle apply a chosen line style. Applies to all selected lines and curves when the clicked tool is part of
 * the selection, otherwise only to the clicked tool.
 * @return true if the action belonged to the line style menu.
 */
bool LineStylePresets::handle(QAction *action, VAbstractPattern *doc, quint32 toolId, QGraphicsItem *item)
{
    if (action == nullptr)
    {
        return false;
    }
    if (action->objectName() == editAction)
    {
        edit(qApp->getMainWindow());
        return true;
    }
    if (action->objectName() != presetAction)
    {
        return false;
    }

    const QVector<LineStylePreset> list = presets();
    const int index = action->data().toInt();
    if (index < 0 || index >= list.size())
    {
        return true;
    }

    QList<quint32> ids;
    bool clickedIsSelected = false;
    if (item != nullptr && item->scene() != nullptr)
    {
        const QList<QGraphicsItem *> selected = item->scene()->selectedItems();
        for (QGraphicsItem *selectedItem : selected)
        {
            if (VDrawTool *tool = toolOf(selectedItem))
            {
                if (!ids.contains(tool->getId()))
                {
                    ids.append(tool->getId());
                }
                if (tool->getId() == toolId)
                {
                    clickedIsSelected = true;
                }
            }
        }
    }
    if (!clickedIsSelected)
    {
        ids = {toolId};
    }

    apply(doc, ids, list.at(index));
    return true;
}

//---------------------------------------------------------------------------------------------------------------------
void LineStylePresets::apply(VAbstractPattern *doc, const QList<quint32> &toolIds, const LineStylePreset &preset)
{
    if (doc == nullptr)
    {
        return;
    }

    QList<SaveToolOptions *> commands;
    for (quint32 id : toolIds)
    {
        const QDomElement oldElement = doc->elementById(id);
        QString typeAttr;
        QString colorAttr;
        if (oldElement.isNull() || !styleAttributes(oldElement, typeAttr, colorAttr))
        {
            continue;
        }
        QDomElement newElement = oldElement.cloneNode().toElement();
        newElement.setAttribute(typeAttr, preset.lineType);
        newElement.setAttribute(colorAttr, preset.color);
        newElement.setAttribute(AttrLineWeight, preset.lineWeight);

        auto *command = new SaveToolOptions(oldElement, newElement, doc, id);
        QObject::connect(command, &SaveToolOptions::NeedLiteParsing, doc, &VAbstractPattern::LiteParseTree);
        commands.append(command);
    }

    if (commands.isEmpty())
    {
        return;
    }
    if (commands.size() > 1)
    {
        qApp->getUndoStack()->beginMacro(tr("change line style"));
    }
    for (SaveToolOptions *command : commands)
    {
        qApp->getUndoStack()->push(command);
    }
    if (commands.size() > 1)
    {
        qApp->getUndoStack()->endMacro();
    }
}

//---------------------------------------------------------------------------------------------------------------------
/// @brief edit a small dialog to rename, change, add and remove line styles.
bool LineStylePresets::edit(QWidget *parent)
{
    QDialog dialog(parent);
    dialog.setWindowTitle(tr("Line styles"));
    dialog.resize(760, 380);

    auto *table = new QTableWidget(0, 4, &dialog);
    table->setHorizontalHeaderLabels({tr("Name"), tr("Line type"), tr("Line weight"), tr("Color")});
    table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    table->verticalHeader()->setVisible(false);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);

    auto addRow = [table](const LineStylePreset &preset)
    {
        const int row = table->rowCount();
        table->insertRow(row);
        table->setItem(row, 0, new QTableWidgetItem(preset.name));
        auto *type = new LineTypeComboBox(table);
        type->setLineType(preset.lineType);
        table->setCellWidget(row, 1, type);
        auto *weight = new LineWeightComboBox(table);
        weight->setLineWeight(preset.lineWeight.toDouble());
        table->setCellWidget(row, 2, weight);
        auto *color = new ColorComboBox(table);
        color->setColor(preset.color);
        table->setCellWidget(row, 3, color);
    };
    auto fill = [table, addRow](const QVector<LineStylePreset> &list)
    {
        table->setRowCount(0);
        for (const LineStylePreset &preset : list)
        {
            addRow(preset);
        }
        table->resizeColumnsToContents();
        table->setColumnWidth(0, 170);
        table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Interactive);
        table->horizontalHeader()->setStretchLastSection(true);
    };
    fill(presets());

    auto *add = new QPushButton(tr("Add"), &dialog);
    auto *remove = new QPushButton(tr("Remove"), &dialog);
    auto *reset = new QPushButton(tr("Defaults"), &dialog);
    QObject::connect(add, &QPushButton::clicked, &dialog, [addRow, table]()
    {
        addRow({tr("New line style"), LineTypeSolidLine, DefaultLineWeight, ColorBlack});
        table->editItem(table->item(table->rowCount() - 1, 0));
    });
    QObject::connect(remove, &QPushButton::clicked, &dialog, [table]()
    {
        if (table->currentRow() >= 0)
        {
            table->removeRow(table->currentRow());
        }
    });
    QObject::connect(reset, &QPushButton::clicked, &dialog, [fill]() { fill(defaults()); });

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    auto *row = new QHBoxLayout;
    row->addWidget(add);
    row->addWidget(remove);
    row->addWidget(reset);
    row->addStretch();
    row->addWidget(buttons);

    auto *layout = new QVBoxLayout(&dialog);
    layout->addWidget(table);
    layout->addLayout(row);

    if (dialog.exec() != QDialog::Accepted)
    {
        return false;
    }

    QVector<LineStylePreset> list;
    for (int i = 0; i < table->rowCount(); ++i)
    {
        const QString name = table->item(i, 0) != nullptr ? table->item(i, 0)->text().trimmed() : QString();
        if (name.isEmpty())
        {
            continue;
        }
        auto *type = qobject_cast<LineTypeComboBox *>(table->cellWidget(i, 1));
        auto *weight = qobject_cast<LineWeightComboBox *>(table->cellWidget(i, 2));
        auto *color = qobject_cast<ColorComboBox *>(table->cellWidget(i, 3));
        list.append({name, type->getLineType(), QString::number(weight->getLineWeight()), color->getColor()});
    }
    setPresets(list);
    return true;
}
