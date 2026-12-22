/******************************************************************************
 *   @file   tst_pivotcut.h
 **  @brief  Tests for PivotCut: cut a free draft block to a pivot point and rotate one side.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#ifndef TST_PIVOTCUT_H
#define TST_PIVOTCUT_H

#include <QObject>

class TST_PivotCut : public QObject
{
    Q_OBJECT
public:
    explicit TST_PivotCut(QObject *parent = nullptr);

private slots:
    void analyseFindsDart() const;
    void closingMovesLegOntoOtherLeg() const;
    void cutPointIsDoubled() const;
    void crossedHelperLineIsSplit() const;
    void splineHandlesRotate() const;
    void overRotationAllowed() const;
    void cutOnCurveSplitsIt() const;
    void halfPlaneWithoutDart() const;
    void groupsWritten() const;
    void notFreeIsRefused() const;
    void selectionWins() const;
    void angleForOpeningMatchesChord() const;
    void unchangedOutside() const;

    // beyond the plan
    void edgeThroughCutPointIsSplit() const;
    void cutOnLineSplitsIt() const;
    void pathIsSplitAtTheCut() const;
    void pathNodeHandlesRotate() const;
    void arcsRotateAndSplit() const;
    void hingeCurveStaysRigid() const;
    void oldPositionIsLeftAlone() const;
    void secondCutExtendsGroups() const;
    void errorsChangeNothing() const;
    void snapAnglesPutLegOnLines() const;
    void clearFolderMarksRemovesCopies() const;
    void idsAndOrderStayValid() const;
    void otherPieceInTheWedgeStays() const;
    void centreLineIsNotTheOtherLeg() const;
    void helperOutlineCountsWhenThereIsNoOther() const;

    // the tool in the draft view, as far as it works without a window
    void pickFindsPointThenCurve() const;
    void clicksBuildTheRequest() const;
    void badClicksStayAtTheirStep() const;
    void dragTurnsAndSnaps() const;
    void previewShowsTheRotatedOutline() const;

    // the lines of the part chosen one by one
    void chosenLinesGiveTheAutomaticCut() const;
    void onlyChosenLinesRotate() const;
    void chosenLineIsTrimmedAtItsNeighbour() const;
    void throughLineIsSplitAndTheRestStays() const;
    void restWithSomethingOnItStays_data() const;
    void restWithSomethingOnItStays() const;
    void restBeyondTheCutStays() const;
    void chosenCurveIsTrimmedInShape() const;
    void sharedCornerIsDuplicated() const;
    void clockwiseOrNotIsTheSame() const;
    void openChainChangesNothing() const;
    void insideRotatesAndCrossingLinesAreSplit() const;
    void linesOnTheOutline() const;
    void chosenPartWithoutDart() const;
    void chosenCutOnCurve() const;
    void chosenCopiesTheOldPosition() const;
    void choiceClicksToggleAndFinish() const;
    void choiceCanBeSwitchedAnyTime() const;

    // small gaps, lines on each other, and what is left of the darts
    void cutBesideTheEdgeIsClosed_data() const;
    void cutBesideTheEdgeIsClosed() const;
    void otherLinesAtTheCutPointStay() const;
    void gapsBetweenNeighboursAreClosed() const;
    void cutLineMayBeChosenAnywhere() const;
    void shorterLineOnTheLegStandsForTheLeg() const;
    void secondArmholeTurnsWithTheFirst() const;
    void chordOfTheArmholeTurnsWithIt() const;
    void newDartHasTwoLegs() const;
    void closedDartIsOneLine_data() const;
    void closedDartIsOneLine() const;
    void closedDartKeepsWhatIsNeeded() const;
    void partOpensAtAClosedDart() const;
    void turningOnAddsNoThirdLeg() const;
    void hiddenCopiesAreNoDuplicates() const;
    void lineEndingOnACurveTakesItAlong() const;

    // on a real pattern file, see the comment in the .cpp
    void fileFromEnvironment() const;
};

#endif // TST_PIVOTCUT_H
