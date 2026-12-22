/******************************************************************************
 *   @file   tst_blockcleanup.h
 **  @brief  Tests for BlockCleanup: outlines and darts of a free draft block stay, construction lines go.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#ifndef TST_BLOCKCLEANUP_H
#define TST_BLOCKCLEANUP_H

#include <QObject>

class TST_BlockCleanup : public QObject
{
    Q_OBJECT
public:
    explicit TST_BlockCleanup(QObject *parent = nullptr);

private slots:
    void outlineAndDartStay() const;
    void dashedAndNoneGo() const;
    void loosePointsGo() const;
    void sharedPointStays() const;
    void doublesGo() const;
    void shortLineWithAnEndStays() const;
    void strayLineGoes() const;
    void lineAcrossADartGoes() const;
    void oldSeamBesideThePieceGoes() const;
    void otherPartWithoutPieceStays() const;
    void dashedFoldLineClosesTheOutline() const;
    void openOutlineStays() const;
    void fewSolidLinesKeepTheDrawing() const;
    void pieceUseProtects() const;
    void otherBlockAndFormulaProtect() const;
    void hiddenFolderCopiesAreLeftAlone() const;
    void togglingALineAndAPoint() const;
    void clickPrefersTheLineThatStays() const;
    void arcKeepsItsCentre() const;
    void applyTouchesNothingElse() const;
    void applyRefusesWhatIsStillNeeded() const;
    void groupEntriesGoToo() const;
    void firstElementStaysAPoint() const;
    void undoPutsTheBlockBack() const;
};

#endif // TST_BLOCKCLEANUP_H
