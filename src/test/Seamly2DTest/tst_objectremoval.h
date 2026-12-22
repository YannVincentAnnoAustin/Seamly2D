#ifndef TST_OBJECTREMOVAL_H
#define TST_OBJECTREMOVAL_H

#include <QObject>

class TST_ObjectRemoval : public QObject
{
    Q_OBJECT
public:
    explicit TST_ObjectRemoval(QObject *parent = nullptr);

private slots:
    void pointTakesWhatEndsAtIt() const;
    void centreTakesTheArc() const;
    void lineAloneLeavesItsPoints() const;
    void innerNodeLeavesTheCurve() const;
    void splitCurveBecomesWholeAgain() const;
    void severalNodesInARow() const;
    void curveOfAPieceStaysAPath() const;
    void wholePartGoes() const;
    void centreOutsideTheSelectionGoesWithThePart() const;
    void pieceProtects() const;
    void protectedLineProtectsItsPoint() const;
    void deletedPieceDoesNotProtect() const;
    void otherDraftBlockProtects() const;
    void operationProtects() const;
    void formulaProtects() const;
    void firstPointGoes() const;
    void lastPointChangesNothing() const;
    void groupsLoseTheirEntries() const;
    void hiddenOldPositionStays() const;
    void unknownIdsAreIgnored() const;
    void removeUnusedTakesOnlyTheGiven() const;
    void messageNamesObjectsAndUsers() const;
    void rightClickPassesTheHighlight() const;
};

#endif // TST_OBJECTREMOVAL_H
