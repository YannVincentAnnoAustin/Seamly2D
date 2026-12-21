/******************************************************************************
 *   @file   tst_stepswidget.cpp
 **  @brief  Tests for the list of steps.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#include "tst_stepswidget.h"

#include "../vmisc/vabstractapplication.h"
#include "../vmisc/vcommonsettings.h"
#include "../vwidgets/steps_widget.h"

#include <QCheckBox>
#include <QListWidget>
#include <QSignalSpy>
#include <QToolButton>
#include <QtTest>

namespace
{
const QStringList blocks{QStringLiteral("Basic block"), QStringLiteral("Dart to the side"), QStringLiteral("Flare")};

struct Spies
{
    QSignalSpy chosen;
    QSignalSpy created;
    QSignalSpy renamed;
    QSignalSpy deleted;
    QSignalSpy moved;

    explicit Spies(StepsWidget *widget)
        : chosen(widget, &StepsWidget::stepChosen)
        , created(widget, &StepsWidget::newStepRequested)
        , renamed(widget, &StepsWidget::renameRequested)
        , deleted(widget, &StepsWidget::deleteRequested)
        , moved(widget, &StepsWidget::moveRequested)
    {}

    int total() const
    {
        return static_cast<int>(chosen.count() + created.count() + renamed.count() + deleted.count() + moved.count());
    }
};

QToolButton *button(const StepsWidget &widget, const char *name)
{
    return widget.findChild<QToolButton *>(QString::fromLatin1(name));
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
TST_StepsWidget::TST_StepsWidget(QObject *parent)
    : QObject(parent)
{}

//---------------------------------------------------------------------------------------------------------------------
void TST_StepsWidget::rowsFollowTheBlocks() const
{
    StepsWidget widget;
    widget.setSteps(blocks, 1);
    QCOMPARE(widget.steps(), blocks);
    QCOMPARE(widget.rowTexts(), QStringList({QStringLiteral("1  Basic block"), QStringLiteral("2  Dart to the side"),
                                             QStringLiteral("3  Flare")}));
    QCOMPARE(widget.activeRow(), 1);

    // A block was deleted, another renamed: the numbers follow.
    widget.setSteps({QStringLiteral("Basic block"), QStringLiteral("Wide flare")}, 0);
    QCOMPARE(widget.rowTexts(), QStringList({QStringLiteral("1  Basic block"), QStringLiteral("2  Wide flare")}));
    QCOMPARE(widget.activeRow(), 0);

    // A row that does not exist highlights nothing.
    widget.setSteps(blocks, 7);
    QCOMPARE(widget.activeRow(), -1);
    widget.setSteps(blocks, -1);
    QCOMPARE(widget.activeRow(), -1);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_StepsWidget::fillingTheListAsksForNothing() const
{
    StepsWidget widget;
    Spies spies(&widget);
    widget.setSteps(blocks, 0);
    widget.setSteps(blocks, 2);
    widget.setSteps(QStringList(), -1);
    widget.setSteps(blocks, 1);
    QCOMPARE(spies.total(), 0);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_StepsWidget::emptyPatternShowsEmptyList() const
{
    StepsWidget widget;
    Spies spies(&widget);
    QCOMPARE(widget.rowTexts(), QStringList());
    QCOMPARE(widget.activeRow(), -1);

    widget.setSteps(QStringList(), -1);
    widget.setSteps(QStringList(), 3);
    QCOMPARE(widget.rowTexts(), QStringList());
    QCOMPARE(widget.activeRow(), -1);

    for (const char *name : {"newStep_ToolButton", "renameStep_ToolButton", "deleteStep_ToolButton",
                             "stepUp_ToolButton", "stepDown_ToolButton"})
    {
        QToolButton *b = button(widget, name);
        QVERIFY2(b != nullptr, name);
        QVERIFY2(!b->isEnabled(), name);
        b->click();
    }
    QCOMPARE(spies.total(), 0);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_StepsWidget::clickChoosesStep() const
{
    StepsWidget widget;
    widget.resize(220, 300);
    widget.setSteps(blocks, 0);
    Spies spies(&widget);

    auto *list = widget.findChild<QListWidget *>();
    QVERIFY(list != nullptr);
    QTest::mouseClick(list->viewport(), Qt::LeftButton, Qt::NoModifier, list->visualItemRect(list->item(2)).center());
    QCOMPARE(spies.chosen.count(), 1);
    QCOMPARE(spies.chosen.at(0).at(0).toInt(), 2);
    QCOMPARE(widget.activeRow(), 2);

    // A click on the open step asks for nothing.
    QTest::mouseClick(list->viewport(), Qt::LeftButton, Qt::NoModifier, list->visualItemRect(list->item(2)).center());
    QCOMPARE(spies.total(), 1);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_StepsWidget::buttonsAskForTheOpenStep() const
{
    StepsWidget widget;
    widget.setSteps(blocks, 1);
    Spies spies(&widget);

    button(widget, "newStep_ToolButton")->click();
    QCOMPARE(spies.created.count(), 1);
    QCOMPARE(spies.created.at(0).at(0).toInt(), 1);

    button(widget, "renameStep_ToolButton")->click();
    QCOMPARE(spies.renamed.count(), 1);
    QCOMPARE(spies.renamed.at(0).at(0).toInt(), 1);

    button(widget, "deleteStep_ToolButton")->click();
    QCOMPARE(spies.deleted.count(), 1);
    QCOMPARE(spies.deleted.at(0).at(0).toInt(), 1);

    button(widget, "stepUp_ToolButton")->click();
    QCOMPARE(spies.moved.count(), 1);
    QCOMPARE(spies.moved.at(0).at(0).toInt(), 1);
    QCOMPARE(spies.moved.at(0).at(1).toInt(), 0);

    button(widget, "stepDown_ToolButton")->click();
    QCOMPARE(spies.moved.count(), 2);
    QCOMPARE(spies.moved.at(1).at(0).toInt(), 1);
    QCOMPARE(spies.moved.at(1).at(1).toInt(), 2);

    // Nothing was changed by the widget itself.
    QCOMPARE(widget.steps(), blocks);
    QCOMPARE(widget.activeRow(), 1);
    QCOMPARE(spies.chosen.count(), 0);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_StepsWidget::moveButtonsStopAtTheEnds() const
{
    StepsWidget widget;
    widget.setSteps(blocks, 0);
    QVERIFY(!button(widget, "stepUp_ToolButton")->isEnabled());
    QVERIFY(button(widget, "stepDown_ToolButton")->isEnabled());

    widget.setSteps(blocks, 2);
    QVERIFY(button(widget, "stepUp_ToolButton")->isEnabled());
    QVERIFY(!button(widget, "stepDown_ToolButton")->isEnabled());

    widget.setSteps(blocks, 1);
    QVERIFY(button(widget, "stepUp_ToolButton")->isEnabled());
    QVERIFY(button(widget, "stepDown_ToolButton")->isEnabled());
}

//---------------------------------------------------------------------------------------------------------------------
void TST_StepsWidget::lastStepCannotBeDeleted() const
{
    StepsWidget widget;
    widget.setSteps({QStringLiteral("Only one")}, 0);
    Spies spies(&widget);
    QVERIFY(!button(widget, "deleteStep_ToolButton")->isEnabled());
    QVERIFY(button(widget, "newStep_ToolButton")->isEnabled());
    QVERIFY(button(widget, "renameStep_ToolButton")->isEnabled());
    QVERIFY(!button(widget, "stepUp_ToolButton")->isEnabled());
    QVERIFY(!button(widget, "stepDown_ToolButton")->isEnabled());
    button(widget, "deleteStep_ToolButton")->click();
    QCOMPARE(spies.total(), 0);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_StepsWidget::sameBlocksKeepTheirRows() const
{
    // While a row is being pressed or dragged the list is told the open step again; it must not be rebuilt then.
    StepsWidget widget;
    widget.setSteps(blocks, 0);
    auto *list = widget.findChild<QListWidget *>();
    QVERIFY(list != nullptr);
    const QListWidgetItem *second = list->item(1);
    widget.setSteps(blocks, 1);
    QCOMPARE(list->item(1), second);
    QCOMPARE(widget.activeRow(), 1);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_StepsWidget::targetRowOfADrop() const
{
    // Three rows. Dropped in front of row n (3 = behind the last one).
    QCOMPARE(StepsWidget::targetRow(0, 0, 3), 0);
    QCOMPARE(StepsWidget::targetRow(0, 1, 3), 0);
    QCOMPARE(StepsWidget::targetRow(0, 2, 3), 1);
    QCOMPARE(StepsWidget::targetRow(0, 3, 3), 2);
    QCOMPARE(StepsWidget::targetRow(2, 0, 3), 0);
    QCOMPARE(StepsWidget::targetRow(2, 1, 3), 1);
    QCOMPARE(StepsWidget::targetRow(2, 2, 3), 2);
    QCOMPARE(StepsWidget::targetRow(2, 3, 3), 2);
    QCOMPARE(StepsWidget::targetRow(1, 9, 3), 2);
    QCOMPARE(StepsWidget::targetRow(1, -4, 3), 0);
    QCOMPARE(StepsWidget::targetRow(5, 1, 3), 5);
    QCOMPARE(StepsWidget::targetRow(0, 0, 0), 0);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_StepsWidget::autoNewStepIsOffAndStored() const
{
    VCommonSettings *settings = qApp->Settings();
    const QVariant before = settings->value(StepsWidget::settingAutoNewStep);
    QCOMPARE(StepsWidget::settingAutoNewStep, QStringLiteral("steps/autoNewStep"));

    settings->remove(StepsWidget::settingAutoNewStep);
    QVERIFY(!StepsWidget::autoNewStep());
    {
        StepsWidget widget;
        auto *box = widget.findChild<QCheckBox *>(QStringLiteral("autoNewStep_CheckBox"));
        QVERIFY(box != nullptr);
        QVERIFY(!box->isChecked());
        // Looking at the switch stores nothing.
        QVERIFY(!settings->contains(StepsWidget::settingAutoNewStep));

        box->click();
        QVERIFY(StepsWidget::autoNewStep());
        QVERIFY(settings->value(StepsWidget::settingAutoNewStep).toBool());
    }
    {
        StepsWidget widget;
        auto *box = widget.findChild<QCheckBox *>(QStringLiteral("autoNewStep_CheckBox"));
        QVERIFY(box->isChecked());
        box->click();
        QVERIFY(!StepsWidget::autoNewStep());
    }

    if (before.isValid())
    {
        settings->setValue(StepsWidget::settingAutoNewStep, before);
    }
    else
    {
        settings->remove(StepsWidget::settingAutoNewStep);
    }
}
