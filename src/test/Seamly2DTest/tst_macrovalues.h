/******************************************************************************
 *   @file   tst_macrovalues.h
 **  @brief  Tests for reading and changing the values a basic block is calculated with.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#ifndef TST_MACROVALUES_H
#define TST_MACROVALUES_H

#include <QObject>

class TST_MacroValues : public QObject
{
    Q_OBJECT
public:
    explicit TST_MacroValues(QObject *parent = nullptr);

private slots:
    void readsIndividualMeasurements() const;
    void readsMultisizeBaseValues() const;
    void refusesOtherFiles() const;
    void readsBlock() const;
    void calculatesInFileOrder() const;
    void measurementsReachVariablesInPatternUnit() const;
    void numberFromInput_data() const;
    void numberFromInput() const;
    void copyHoldsEditedValuesAsNumbers() const;
    void dependentMeasurementsFollowInTheCopy() const;
    void multisizeFileIsCopiedUnchanged() const;
    void blockCopyChangesOnlyEditedVariables() const;
    void originalsAreNeverChanged() const;
};

#endif // TST_MACROVALUES_H
