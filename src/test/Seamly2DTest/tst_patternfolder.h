/******************************************************************************
 *   @file   tst_patternfolder.h
 **  @brief  Tests for PatternFolder: the sheets of the pattern folder and the Illustrator script.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#ifndef TST_PATTERNFOLDER_H
#define TST_PATTERNFOLDER_H

#include <QObject>

class TST_PatternFolder : public QObject
{
    Q_OBJECT
public:
    explicit TST_PatternFolder(QObject *parent = nullptr);

private slots:
    void oneArtboardPerBlockInOrder() const;
    void rotatedAreaIsOneClosedFilledPath() const;
    void scissorsLineCarriesSymbolAt45Percent() const;
    void hiddenOldPositionIsExported() const;
    void blockWithoutGroupsIsPlain() const;
    void plainExportScriptIsUnchanged() const;

    void pivotIsMarkedAndLabelled() const;
    void arrowTurnsFromOldToNewLeg() const;
    void handColouredAreaIsFilled() const;
    void openAreaIsStrokedInstead() const;
    void handMarkedScissorsLineStartsAtItsFirstPoint() const;
    void sheetHoldsEverything() const;
    void pointNamesOnlyWhenAsked() const;
    void jsxIsPlainAsciiAndKeepsOrder() const;
    void scriptRunsInAMockIllustrator() const;
    void closedOutlinesDropLooseEnds() const;
    void closedOutlinesKeepCurves() const;
    void closedOutlinesJoinWhereLinesMeet() const;
    void rotationNeedsTwoPoints() const;
    void domGeometryReadsFreeObjects() const;
    void addToGroupCreatesAndExtends() const;
    void borderObjectsAddJoiningLines() const;
};

#endif // TST_PATTERNFOLDER_H
