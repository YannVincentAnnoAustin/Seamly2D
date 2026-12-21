/******************************************************************************
 *   @file   tst_stepswidget.h
 **  @brief  Tests for the list of steps.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#ifndef TST_STEPSWIDGET_H
#define TST_STEPSWIDGET_H

#include <QObject>

class TST_StepsWidget : public QObject
{
    Q_OBJECT
public:
    explicit TST_StepsWidget(QObject *parent = nullptr);

private slots:
    void rowsFollowTheBlocks() const;
    void fillingTheListAsksForNothing() const;
    void emptyPatternShowsEmptyList() const;
    void clickChoosesStep() const;
    void buttonsAskForTheOpenStep() const;
    void moveButtonsStopAtTheEnds() const;
    void lastStepCannotBeDeleted() const;
    void sameBlocksKeepTheirRows() const;
    void targetRowOfADrop() const;
    void autoNewStepIsOffAndStored() const;
};

#endif // TST_STEPSWIDGET_H
