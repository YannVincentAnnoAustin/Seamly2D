/******************************************************************************
 *   @file   tst_traceout.h
 **  @brief  Tests for TraceOut: an independent copy of the outline of a part beside a free draft block.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#ifndef TST_TRACEOUT_H
#define TST_TRACEOUT_H

#include <QObject>

class TST_TraceOut : public QObject
{
    Q_OBJECT
public:
    explicit TST_TraceOut(QObject *parent = nullptr);

private slots:
    void copiesOutline() const;
    void originalUntouched() const;
    void curvesAreTrimmed() const;
    void shiftedClear() const;
    void notFreeIsRefused() const;
    void tracingTwiceKeepsNamesAndIdsUnique() const;
    void curveAndLinesThatCrossBeyond() const;

    // beyond the plan
    void pathKeepsItsInnerNodes() const;
    void arcIsTrimmedAndGetsItsOwnCentre() const;
    void eitherWayRoundGivesTheSamePart() const;
    void errorsChangeNothing() const;
    void staysClearOfOtherBlocks() const;
    void copyIsInAGroupOfItsOwn() const;
    void copyHasNoFormulasAndUsesOnlyFreeKinds() const;
    void edgesAreFoundAlongAContour() const;
    void contourIgnoresLinesThatOnlyCross() const;
    void groupOutlineGivesThePiecePath() const;
    void groupOutlineOnlyForClosedTraces() const;
};

#endif // TST_TRACEOUT_H
