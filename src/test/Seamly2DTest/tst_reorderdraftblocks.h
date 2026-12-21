/******************************************************************************
 *   @file   tst_reorderdraftblocks.h
 **  @brief  Tests for the order of the draft blocks (steps).
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#ifndef TST_REORDERDRAFTBLOCKS_H
#define TST_REORDERDRAFTBLOCKS_H

#include <QObject>

class TST_ReorderDraftBlocks : public QObject
{
    Q_OBJECT
public:
    explicit TST_ReorderDraftBlocks(QObject *parent = nullptr);

private slots:
    void movesBlock() const;
    void undoRestoresOrder() const;
    void refusesDependencyViolation() const;
    void sameOrderIsNoCommand() const;
    void movedRows() const;
    void dependenciesFound() const;
    void formulaDependencyIsRefused() const;
    void hiddenIdsBelongToTheirTool() const;
    void independentBlocksMoveFreely() const;
    void existingViolationDoesNotBlockOtherMoves() const;
    void wrongNamesAreRefused() const;
    void otherElementsKeepTheirPlace() const;
};

#endif // TST_REORDERDRAFTBLOCKS_H
