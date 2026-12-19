/***************************************************************************
 **  @file   operation_lines.cpp
 **
 **  @brief  Helpers that keep lines attached when rotating, mirroring or moving, and snap moved points.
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

#include "operation_lines.h"

#include <QBoxLayout>
#include <QCheckBox>
#include <QDialog>
#include <QGraphicsItem>
#include <QGraphicsScene>
#include <QGuiApplication>
#include <QLayout>
#include <QLineF>
#include <QSet>
#include <QSettings>
#include <QtMath>

#include "../ifc/exception/vexceptionbadid.h"
#include "../ifc/ifcdef.h"
#include "../ifc/xml/vabstractpattern.h"
#include "../vgeometry/vpointf.h"
#include "../vmisc/vabstractapplication.h"
#include "../vpatterndb/vcontainer.h"
#include "../vwidgets/global.h"
#include "../vdrawtool.h"
#include "../vtoolline.h"
#include "../toolpoint/toolsinglepoint/toollinepoint/vtoollinepoint.h"

namespace
{
const QString settingKeepLines = QStringLiteral("operations/keepLines");

//---------------------------------------------------------------------------------------------------------------------
QBoxLayout *layoutContaining(QLayout *layout, QWidget *widget)
{
    if (layout == nullptr)
    {
        return nullptr;
    }
    if (layout->indexOf(widget) >= 0)
    {
        return qobject_cast<QBoxLayout *>(layout);
    }
    for (int i = 0; i < layout->count(); ++i)
    {
        if (QBoxLayout *found = layoutContaining(layout->itemAt(i)->layout(), widget))
        {
            return found;
        }
    }
    return nullptr;
}
}

//---------------------------------------------------------------------------------------------------------------------
bool OperationLines::keepLines()
{
    return QSettings().value(settingKeepLines, true).toBool();
}

//---------------------------------------------------------------------------------------------------------------------
void OperationLines::setKeepLines(bool keep)
{
    QSettings().setValue(settingKeepLines, keep);
}

//---------------------------------------------------------------------------------------------------------------------
QVector<OperationLine> OperationLines::find(const QGraphicsScene *scene, const QVector<quint32> &pointIds)
{
    QVector<OperationLine> lines;
    if (scene == nullptr)
    {
        return lines;
    }

    const QSet<quint32> ids(pointIds.cbegin(), pointIds.cend());
    QSet<QPair<quint32, quint32>> seen;

    auto add = [&](quint32 first, quint32 second, const QString &type, const QString &weight, const QString &color)
    {
        if (first == second || !ids.contains(first) || !ids.contains(second) || type == LineTypeNone)
        {
            return;
        }
        const QPair<quint32, quint32> key(qMin(first, second), qMax(first, second));
        if (seen.contains(key))
        {
            return;
        }
        seen.insert(key);
        lines.append(OperationLine{first, second, type, weight, color});
    };

    const QList<QGraphicsItem *> items = scene->items();
    for (QGraphicsItem *item : items)
    {
        if (auto *line = dynamic_cast<VToolLine *>(item))
        {
            add(line->GetFirstPoint(), line->GetSecondPoint(), line->getLineType(), line->getLineWeight(),
                line->getLineColor());
        }
        else if (auto *point = dynamic_cast<VToolLinePoint *>(item))
        {
            add(point->GetBasePointId(), point->getId(), point->getLineType(), point->getLineWeight(),
                point->getLineColor());
        }
    }
    return lines;
}

//---------------------------------------------------------------------------------------------------------------------
QCheckBox *OperationLines::addKeepLinesCheckBox(QDialog *dialog, QWidget *before)
{
    auto *checkBox = new QCheckBox(tr("Keep lines between the copied points"), dialog);
    checkBox->setToolTip(tr("Draws the lines that connect the selected points again between their copies."));
    checkBox->setChecked(keepLines());
    QObject::connect(checkBox, &QCheckBox::toggled, checkBox, [](bool checked) { setKeepLines(checked); });

    if (QBoxLayout *layout = layoutContaining(dialog->layout(), before))
    {
        layout->insertWidget(layout->indexOf(before), checkBox);
    }
    else if (dialog->layout() != nullptr)
    {
        dialog->layout()->addWidget(checkBox);
    }
    return checkBox;
}

//---------------------------------------------------------------------------------------------------------------------
bool OperationLines::findSnap(const VContainer *data, QGraphicsScene *scene, const QVector<quint32> &objects,
                              const std::function<QPointF(const QPointF &)> &transform, quint32 &moving,
                              quint32 &target)
{
    if (data == nullptr || scene == nullptr || objects.isEmpty())
    {
        return false;
    }

    const qreal scale = sceneScale(scene);
    const qreal tolerance = 14.0 / (scale > 0 ? scale : 1.0);

    VAbstractPattern *doc = qApp->getCurrentDocument();
    const QString block = doc != nullptr ? doc->getActiveDraftBlockName() : QString();

    // Points of the active draft block that are not part of the selection.
    const QSet<quint32> selected(objects.cbegin(), objects.cend());
    QVector<QPair<quint32, QPointF>> candidates;
    const QHash<quint32, QSharedPointer<VGObject>> *objectsData = data->DataGObjects();
    for (auto it = objectsData->cbegin(); it != objectsData->cend(); ++it)
    {
        const QSharedPointer<VGObject> &obj = it.value();
        if (obj.isNull() || static_cast<GOType>(obj->getType()) != GOType::Point || obj->getMode() != Draw::Calculation
            || selected.contains(it.key()))
        {
            continue;
        }
        try
        {
            auto *tool = dynamic_cast<VDrawTool *>(VAbstractPattern::getTool(obj->getIdTool()));
            if (tool == nullptr || (!block.isEmpty() && tool->getDraftBlockName() != block))
            {
                continue;
            }
        }
        catch (const VExceptionBadId &)
        {
            continue;
        }
        candidates.append(qMakePair(it.key(), static_cast<QPointF>(*obj.staticCast<VPointF>())));
    }

    qreal best = tolerance;
    bool found = false;
    for (quint32 id : objects)
    {
        const QSharedPointer<VGObject> obj = data->GetGObject(id);
        if (static_cast<GOType>(obj->getType()) != GOType::Point)
        {
            continue;
        }
        const QPointF moved = transform(static_cast<QPointF>(*obj.staticCast<VPointF>()));
        for (const auto &candidate : qAsConst(candidates))
        {
            const qreal distance = QLineF(moved, candidate.second).length();
            if (distance < best)
            {
                best = distance;
                moving = id;
                target = candidate.first;
                found = true;
            }
        }
    }
    return found;
}

//---------------------------------------------------------------------------------------------------------------------
bool OperationLines::snapKeyDown()
{
    return QGuiApplication::keyboardModifiers().testFlag(Qt::AltModifier);
}
