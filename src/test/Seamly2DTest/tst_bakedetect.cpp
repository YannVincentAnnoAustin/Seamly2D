#include "tst_bakedetect.h"

#include <QtTest>

#include "../vtools/undocommands/bake_formulas.h"

TST_BakeDetect::TST_BakeDetect(QObject *parent)
    : QObject(parent)
{}

void TST_BakeDetect::isBakedCases_data() const
{
    QTest::addColumn<QString>("formula");
    QTest::addColumn<bool>("expected");

    QTest::newRow("number")        << QStringLiteral("12.5")                   << true;
    QTest::newRow("empty")         << QString()                                << true;
    QTest::newRow("arithmetic")    << QStringLiteral("(3+4)*2")                << true;
    QTest::newRow("function")      << QStringLiteral("sqrt(16)+sin(1)")        << true;
    QTest::newRow("negative")      << QStringLiteral("-5")                     << true;
    QTest::newRow("currentLength") << QStringLiteral("CurrentLength/2")        << true;
    QTest::newRow("seamAllowance") << QStringLiteral("CurrentSeamAllowance*2") << true;
    QTest::newRow("measurement")   << QStringLiteral("bust_arc_f/2")           << false;
    QTest::newRow("line variable") << QStringLiteral("Line_A_A1+1")            << false;
    QTest::newRow("increment")     << QStringLiteral("#ease")                  << false;
    QTest::newRow("broken")        << QStringLiteral("3+*")                    << false;
}

void TST_BakeDetect::isBakedCases() const
{
    QFETCH(QString, formula);
    QFETCH(bool, expected);
    QCOMPARE(BakeFormulas::isBaked(formula), expected);
}
