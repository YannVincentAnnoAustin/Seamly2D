/******************************************************************************
 *   @file   steps_widget.cpp
 **  @brief  The list of steps: one row for every draft block, in file order.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#include "steps_widget.h"

#include <QAction>
#include <QCheckBox>
#include <QCursor>
#include <QDrag>
#include <QDropEvent>
#include <QHBoxLayout>
#include <QListWidget>
#include <QMenu>
#include <QMimeData>
#include <QSignalBlocker>
#include <QToolButton>
#include <QVBoxLayout>

#include <functional>

#include "../vmisc/vabstractapplication.h"
#include "../vmisc/vcommonsettings.h"

const QString StepsWidget::settingAutoNewStep = QStringLiteral("steps/autoNewStep");

namespace
{
/**
 * A list whose rows can be dragged. A drop is only reported: the rows stay as they are until the pattern changed
 * and the list is filled again.
 */
class StepsList : public QListWidget
{
public:
    explicit StepsList(QWidget *parent = nullptr)
        : QListWidget(parent)
    {}

    std::function<void(int, int)> dropped; // row that was dragged, row in front of which it was dropped

    /** A narrow column: the names of the steps are short, the drawing needs the room. */
    virtual QSize sizeHint() const override { return QSize(150, 160); }

protected:
    // The view's own startDrag() removes the dragged row after a move. Here nothing is removed.
    virtual void startDrag(Qt::DropActions supportedActions) override
    {
        Q_UNUSED(supportedActions)
        QListWidgetItem *item = currentItem();
        if (item == nullptr)
        {
            return;
        }
        const int from = row(item);
        m_insertBefore = -1;

        const QModelIndex index = indexFromItem(item);
        const QRect rect = visualRect(index);
        QDrag *drag = new QDrag(this);
        drag->setMimeData(model()->mimeData(QModelIndexList{index}));
        drag->setPixmap(viewport()->grab(rect));
        drag->setHotSpot(viewport()->mapFromGlobal(QCursor::pos()) - rect.topLeft());
        drag->exec(Qt::MoveAction, Qt::MoveAction);

        const int insertBefore = m_insertBefore;
        m_insertBefore = -1;
        if (insertBefore >= 0 && dropped)
        {
            // Report after the mouse event is over: the answer may be a message box or a new list.
            QMetaObject::invokeMethod(this, [this, from, insertBefore]() { dropped(from, insertBefore); },
                                      Qt::QueuedConnection);
        }
    }

    virtual void dropEvent(QDropEvent *event) override
    {
        if (event->source() != this)
        {
            event->ignore();
            return;
        }
        m_insertBefore = count();
        const QPoint pos = event->position().toPoint();
        const QModelIndex index = indexAt(pos);
        if (index.isValid())
        {
            m_insertBefore = pos.y() < visualRect(index).center().y() ? index.row() : index.row() + 1;
        }
        event->setDropAction(Qt::MoveAction);
        event->accept();
        setState(QAbstractItemView::NoState);
        viewport()->update();
    }

private:
    int m_insertBefore{-1};
};

QToolButton *makeButton(QAction *action, const QString &sign, QWidget *parent)
{
    auto *button = new QToolButton(parent);
    button->setText(sign);
    button->setToolTip(action->text().remove(QStringLiteral("…")));
    button->setAutoRaise(true);
    button->setFocusPolicy(Qt::NoFocus);
    button->setEnabled(action->isEnabled());
    QObject::connect(button, &QToolButton::clicked, action, &QAction::trigger);
    QObject::connect(action, &QAction::changed, button, [button, action]() { button->setEnabled(action->isEnabled()); });
    return button;
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
StepsWidget::StepsWidget(QWidget *parent)
    : QWidget(parent)
    , m_list(nullptr)
    , m_newButton(nullptr)
    , m_renameButton(nullptr)
    , m_deleteButton(nullptr)
    , m_upButton(nullptr)
    , m_downButton(nullptr)
    , m_newAction(new QAction(tr("New step from this one"), this))
    , m_renameAction(new QAction(tr("Rename…"), this))
    , m_deleteAction(new QAction(tr("Delete…"), this))
    , m_upAction(new QAction(tr("Move up"), this))
    , m_downAction(new QAction(tr("Move down"), this))
    , m_autoNewStep(new QCheckBox(tr("Create a new step\nautomatically"), this))
    , m_names()
{
    auto *list = new StepsList(this);
    m_list = list;
    m_list->setObjectName(QStringLiteral("steps_ListWidget"));
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    m_list->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_list->setDragDropMode(QAbstractItemView::InternalMove);
    m_list->setDefaultDropAction(Qt::MoveAction);
    m_list->setDropIndicatorShown(true);
    m_list->setContextMenuPolicy(Qt::CustomContextMenu);
    m_list->setUniformItemSizes(true);
    m_list->setMinimumSize(150, 60);
    m_list->setToolTip(tr("Every draft block is a step. Click a step to work in it; drag it to change the order."));

    m_newButton = makeButton(m_newAction, QStringLiteral("+"), this);
    m_newButton->setObjectName(QStringLiteral("newStep_ToolButton"));
    m_renameButton = makeButton(m_renameAction, QStringLiteral("✎"), this);
    m_renameButton->setObjectName(QStringLiteral("renameStep_ToolButton"));
    m_deleteButton = makeButton(m_deleteAction, QStringLiteral("−"), this);
    m_deleteButton->setObjectName(QStringLiteral("deleteStep_ToolButton"));
    m_upButton = makeButton(m_upAction, QStringLiteral("↑"), this);
    m_upButton->setObjectName(QStringLiteral("stepUp_ToolButton"));
    m_downButton = makeButton(m_downAction, QStringLiteral("↓"), this);
    m_downButton->setObjectName(QStringLiteral("stepDown_ToolButton"));

    m_autoNewStep->setObjectName(QStringLiteral("autoNewStep_CheckBox"));
    m_autoNewStep->setToolTip(tr("Create a new step automatically.\n"
                                 "Off: Cut and Pivot changes the open step; you create new steps yourself.\n"
                                 "On: the step is copied first and the change is made in the copy."));
    m_autoNewStep->setChecked(autoNewStep());
    // Two lines, and no minimum width from the text: the dock is a narrow column.
    m_autoNewStep->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);

    auto *buttons = new QHBoxLayout;
    buttons->setContentsMargins(0, 0, 0, 0);
    buttons->setSpacing(2);
    buttons->addWidget(m_newButton);
    buttons->addWidget(m_renameButton);
    buttons->addWidget(m_deleteButton);
    buttons->addStretch(1);
    buttons->addWidget(m_upButton);
    buttons->addWidget(m_downButton);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->setSpacing(4);
    layout->addWidget(m_list, 1);
    layout->addLayout(buttons);
    layout->addWidget(m_autoNewStep);

    connect(m_list, &QListWidget::currentRowChanged, this, [this](int row)
    {
        updateActions();
        if (row >= 0)
        {
            emit stepChosen(row);
        }
    });
    connect(m_list, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *item)
    {
        emit renameRequested(m_list->row(item));
    });
    connect(m_list, &QListWidget::customContextMenuRequested, this, [this](const QPoint &pos)
    {
        QListWidgetItem *item = m_list->itemAt(pos);
        if (item == nullptr)
        {
            return;
        }
        m_list->setCurrentItem(item); // the actions work on the open step
        QMenu menu(this);
        menu.addAction(m_newAction);
        menu.addAction(m_renameAction);
        menu.addAction(m_deleteAction);
        menu.addSeparator();
        menu.addAction(m_upAction);
        menu.addAction(m_downAction);
        menu.exec(m_list->viewport()->mapToGlobal(pos));
    });
    list->dropped = [this](int from, int insertBefore)
    {
        requestMove(from, targetRow(from, insertBefore, static_cast<int>(m_names.size())));
    };

    connect(m_newAction, &QAction::triggered, this, [this]()
    {
        if (activeRow() >= 0)
        {
            emit newStepRequested(activeRow());
        }
    });
    connect(m_renameAction, &QAction::triggered, this, [this]()
    {
        if (activeRow() >= 0)
        {
            emit renameRequested(activeRow());
        }
    });
    connect(m_deleteAction, &QAction::triggered, this, [this]()
    {
        if (activeRow() >= 0 && m_names.size() > 1)
        {
            emit deleteRequested(activeRow());
        }
    });
    connect(m_upAction, &QAction::triggered, this, [this]() { requestMove(activeRow(), activeRow() - 1); });
    connect(m_downAction, &QAction::triggered, this, [this]() { requestMove(activeRow(), activeRow() + 1); });
    connect(m_autoNewStep, &QCheckBox::toggled, this, [](bool on) { setAutoNewStep(on); });

    updateActions();
}

//---------------------------------------------------------------------------------------------------------------------
void StepsWidget::setSteps(const QStringList &names, int activeRow)
{
    const QSignalBlocker blocker(m_list);
    if (names != m_names || m_list->count() != names.size())
    {
        m_names = names;
        m_list->clear();
        for (int i = 0; i < names.size(); ++i)
        {
            auto *item = new QListWidgetItem(rowText(i, names.at(i)), m_list);
            item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled);
        }
    }
    if (activeRow < 0 || activeRow >= m_list->count())
    {
        activeRow = -1;
    }
    if (m_list->currentRow() != activeRow)
    {
        m_list->setCurrentRow(activeRow);
    }
    if (activeRow >= 0)
    {
        m_list->scrollToItem(m_list->item(activeRow));
    }
    updateActions();
}

//---------------------------------------------------------------------------------------------------------------------
QStringList StepsWidget::steps() const
{
    return m_names;
}

//---------------------------------------------------------------------------------------------------------------------
int StepsWidget::activeRow() const
{
    return m_list->currentRow();
}

//---------------------------------------------------------------------------------------------------------------------
QStringList StepsWidget::rowTexts() const
{
    QStringList texts;
    for (int i = 0; i < m_list->count(); ++i)
    {
        texts.append(m_list->item(i)->text());
    }
    return texts;
}

//---------------------------------------------------------------------------------------------------------------------
QString StepsWidget::rowText(int row, const QString &name)
{
    return QStringLiteral("%1  %2").arg(row + 1).arg(name);
}

//---------------------------------------------------------------------------------------------------------------------
int StepsWidget::targetRow(int from, int insertBefore, int count)
{
    if (count <= 0 || from < 0 || from >= count)
    {
        return from;
    }
    int to = qBound(0, insertBefore, count);
    if (to > from)
    {
        --to; // the dragged row leaves a gap above the place it is dropped in
    }
    return to;
}

//---------------------------------------------------------------------------------------------------------------------
bool StepsWidget::autoNewStep()
{
    return qApp->Settings()->value(settingAutoNewStep, false).toBool();
}

//---------------------------------------------------------------------------------------------------------------------
void StepsWidget::setAutoNewStep(bool on)
{
    if (autoNewStep() != on)
    {
        qApp->Settings()->setValue(settingAutoNewStep, on);
    }
}

//---------------------------------------------------------------------------------------------------------------------
void StepsWidget::showEvent(QShowEvent *event)
{
    // The switch can also be changed in the Cut and Pivot dialog.
    const QSignalBlocker blocker(m_autoNewStep);
    m_autoNewStep->setChecked(autoNewStep());
    QWidget::showEvent(event);
}

//---------------------------------------------------------------------------------------------------------------------
void StepsWidget::updateActions()
{
    const int row = activeRow();
    const int count = m_list->count();
    m_newAction->setEnabled(row >= 0);
    m_renameAction->setEnabled(row >= 0);
    m_deleteAction->setEnabled(row >= 0 && count > 1);
    m_upAction->setEnabled(row > 0);
    m_downAction->setEnabled(row >= 0 && row < count - 1);
}

//---------------------------------------------------------------------------------------------------------------------
void StepsWidget::requestMove(int from, int to)
{
    if (from < 0 || from >= m_names.size() || to < 0 || to >= m_names.size() || from == to)
    {
        return;
    }
    emit moveRequested(from, to);
}
