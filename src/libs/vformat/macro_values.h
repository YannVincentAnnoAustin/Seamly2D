/******************************************************************************
 *   @file   macro_values.h
 **  @brief  Reads and changes the values a basic block is calculated with, without the application's data.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#ifndef MACRO_VALUES_H
#define MACRO_VALUES_H

#include <QCoreApplication>
#include <QString>
#include <QStringList>
#include <QVector>

/** One measurement of a measurement file or one variable (increment) of a pattern file. */
struct MacroValue
{
    QString name;
    QString description;
    QString formula;        // what the file holds: a number or a formula
    qreal   value{0};       // the calculated value, see MacroValues::calculate
    bool    ok{false};      // false: the formula could not be calculated
    bool    edited{false};  // true: the user typed a new value; @c formula is that value
};

/**
 * @brief The MacroValues class is what the macro window knows about a basic block and a measurement file. It reads
 * the files as plain XML and never writes to them: changed values only go into copies (writeMeasurementCopy,
 * writeBlockCopy), which a second run of the program then calculates the block from.
 *
 * Nothing here touches the open pattern's variables (VContainer), so looking at another measurement file can not
 * disturb the pattern on screen.
 */
class MacroValues
{
    Q_DECLARE_TR_FUNCTIONS(MacroValues)
public:
    enum class Kind { Unknown, Individual, Multisize };

    struct Measurements
    {
        Kind                kind{Kind::Unknown};
        QString             unit;
        int                 baseSize{0};
        int                 baseHeight{0};
        QVector<MacroValue> values;
        QString             error;      // empty if the file could be read
    };

    struct Block
    {
        QString             patternName;
        QString             description;
        QString             unit;
        QString             measurementLink;    // as written in the file
        QString             measurementFile;    // the absolute path it points to; empty without a link
        QStringList         draftBlocks;
        QVector<MacroValue> variables;
        QString             error;
    };

    static Measurements readMeasurements(const QString &fileName);
    static Block        readBlock(const QString &fileName);

    /**
     * Calculates @c value and @c ok of all measurements and variables, in file order, each from the ones before
     * it. Variables see the measurements in the unit of the pattern.
     */
    static void calculate(Measurements &measurements, Block &block);

    /**
     * What the user typed as a new value, as it goes into the file: a decimal comma becomes a point.
     * @return false if @p text is not a number
     */
    static bool numberFromInput(const QString &text, QString &number);

    /**
     * Writes @p source to @p copy with the edited values of @p measurements as plain numbers. Unedited values
     * keep their formulas, so measurements calculated from an edited one follow. A multisize file is copied as it
     * is. @p source is not changed.
     */
    static bool writeMeasurementCopy(const QString &source, const QString &copy, const Measurements &measurements,
                                     QString *error);
    /** The same for the variables of a pattern file. */
    static bool writeBlockCopy(const QString &source, const QString &copy, const Block &block, QString *error);

    /** The names of @p values that were edited. */
    static QStringList editedNames(const QVector<MacroValue> &values);
};

#endif // MACRO_VALUES_H
