#ifndef TST_SELECTIONMOVE_H
#define TST_SELECTIONMOVE_H

#include <QObject>

class TST_SelectionMove : public QObject
{
    Q_OBJECT
public:
    explicit TST_SelectionMove(QObject *parent = nullptr);

private slots:
    void selectedFreePoints() const;
    void pointsOfLinesCurvesAndArcs() const;
    void constructedPointsStay() const;
    void everyPointOnlyOnce() const;
    void shiftKeepsDistances() const;
    void oneDragIsOneUndoStep() const;
    void twoDragsAreTwoUndoSteps() const;
};

#endif // TST_SELECTIONMOVE_H
