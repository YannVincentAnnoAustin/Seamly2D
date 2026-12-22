#ifndef TST_FREEBLOCK_H
#define TST_FREEBLOCK_H

#include <QObject>

class TST_FreeBlock : public QObject
{
    Q_OBJECT
public:
    explicit TST_FreeBlock(QObject *parent = nullptr);

private slots:
    void pointsBecomeSingle() const;
    void visibleLinesStay() const;
    void trueDartsBecomeTwoPoints() const;
    void cutArcHalvesKeptWhenUsed() const;
    void orderKept() const;
    void alreadyFreeChangesNothing() const;
    void formulasBecomeNumbers() const;
    void olderCurvesGetHandles() const;
    void unevaluableFormulaAborts() const;
    void operationBecomesObjects() const;
    void missingEndPointsAreCreated() const;
    void arcCopyGetsCenter() const;
    void groupsFollowTheirObjects() const;
    void referencedIdsFindsPieceNodes() const;
};

#endif // TST_FREEBLOCK_H
