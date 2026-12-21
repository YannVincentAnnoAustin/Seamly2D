#ifndef TST_POINTDRAG_H
#define TST_POINTDRAG_H

#include <QObject>

class TST_PointDrag : public QObject
{
    Q_OBJECT
public:
    explicit TST_PointDrag(QObject *parent = nullptr);

private slots:
    void endLineLengthAndAngle() const;
    void endLineSnapsTo45Degrees() const;
    void alongLineProjectsOntoLine() const;
    void alongLineBehindFirstPointIsNegative() const;
    void shoulderLengthFromShoulderPoint() const;
    void cutSplineBackwardMeasuresFromEnd() const;
    void intersectionsCannotBeDragged() const;
    void keepChildrenUsesChildPositionLookup() const;
    void dragModeIllustrator() const;
    void dragModeClassic() const;
    void mayDragRules() const;
};

#endif // TST_POINTDRAG_H
