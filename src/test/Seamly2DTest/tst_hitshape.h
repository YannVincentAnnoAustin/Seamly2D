#ifndef TST_HITSHAPE_H
#define TST_HITSHAPE_H

#include <QObject>

class TST_HitShape : public QObject
{
    Q_OBJECT
public:
    explicit TST_HitShape(QObject *parent = nullptr);

private slots:
    void lineHitWidth() const;
    void lineHitWidthZoomed() const;
    void thickPenKeepsItsWidth() const;
    void lineHitWidthZoomedOut() const;
};

#endif // TST_HITSHAPE_H
