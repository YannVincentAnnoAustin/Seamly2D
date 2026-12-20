#ifndef TST_BAKEDETECT_H
#define TST_BAKEDETECT_H

#include <QObject>

class TST_BakeDetect : public QObject
{
    Q_OBJECT
public:
    explicit TST_BakeDetect(QObject *parent = nullptr);

private slots:
    void isBakedCases_data() const;
    void isBakedCases() const;
};

#endif // TST_BAKEDETECT_H
