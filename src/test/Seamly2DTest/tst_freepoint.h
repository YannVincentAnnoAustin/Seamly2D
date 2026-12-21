#ifndef TST_FREEPOINT_H
#define TST_FREEPOINT_H

#include <QObject>

class TST_FreePoint : public QObject
{
    Q_OBJECT
public:
    explicit TST_FreePoint(QObject *parent = nullptr);

private slots:
    void keepsIdNameAndLabel() const;
    void keepsVisibleLine() const;
    void noLineWhenInvisible() const;
    void keepsBothLinesOfIntersectXY() const;
    void refusesExcludedTypes() const;
    void removesPointWithItsLines() const;
    void undoRestoresOriginal() const;
    void originIsFirstPoint() const;
};

#endif // TST_FREEPOINT_H
