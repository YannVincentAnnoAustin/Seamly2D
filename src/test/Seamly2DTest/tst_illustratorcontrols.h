#ifndef TST_ILLUSTRATORCONTROLS_H
#define TST_ILLUSTRATORCONTROLS_H

#include <QObject>

class TST_IllustratorControls : public QObject
{
    Q_OBJECT
public:
    explicit TST_IllustratorControls(QObject *parent = nullptr);

private slots:
    void rubberBandModeByDirection() const;
    void groupMatesCollectsAllGroups() const;
    void stepsBackWithinSameUndoIndex() const;
    void patternChangeEndsSelectionUndo() const;
    void ignoresDuplicates() const;
    void endLineParent() const;
    void childrenOfBasePoint() const;
    void operationResultsBelongToOperation() const;
    void numericAttributesAreNotReferences() const;
    void alignsHorizontally() const;
    void alignsBothAxes() const;
    void nothingOutsideTolerance() const;
    void hoverLabelSurvivesSceneClear() const;
};

#endif // TST_ILLUSTRATORCONTROLS_H
