/******************************************************************************
 *   @file   macro_values.cpp
 **  @brief  Reads and changes the values a basic block is calculated with, without the application's data.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#include "macro_values.h"

#include <QDir>
#include <QDomDocument>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSharedPointer>
#include <QTextStream>
#include <QtMath>

#include "../qmuparser/qmuparsererror.h"
#include "../vmisc/def.h"
#include "../vpatterndb/calculator.h"
#include "../vpatterndb/variables/vinternalvariable.h"

namespace
{
const QString aName = QStringLiteral("name");
const QString aValue = QStringLiteral("value");
const QString aBase = QStringLiteral("base");
const QString aFormula = QStringLiteral("formula");
const QString aDescription = QStringLiteral("description");
const QString aFullName = QStringLiteral("full_name");
const QString tagM = QStringLiteral("m");

bool loadXml(const QString &fileName, QDomDocument &doc, QString *error)
{
    QFile file(fileName);
    if (!file.open(QIODevice::ReadOnly))
    {
        *error = MacroValues::tr("The file \"%1\" can not be opened.").arg(QDir::toNativeSeparators(fileName));
        return false;
    }
    QString message;
    int line = 0;
    if (!doc.setContent(&file, &message, &line))
    {
        *error = MacroValues::tr("The file \"%1\" can not be read (line %2: %3).")
                     .arg(QDir::toNativeSeparators(fileName)).arg(line).arg(message);
        return false;
    }
    return true;
}

bool saveXml(const QDomDocument &doc, const QString &fileName, QString *error)
{
    QSaveFile file(fileName);
    if (file.open(QIODevice::WriteOnly))
    {
        QTextStream stream(&file);
        doc.save(stream, 4);
        stream.flush();
        if (file.commit())
        {
            return true;
        }
    }
    *error = MacroValues::tr("The file \"%1\" can not be written.").arg(QDir::toNativeSeparators(fileName));
    return false;
}

/** The elements that hold the variables of a pattern: "variable" today, "increment" in older files. */
QVector<QDomElement> variableElements(const QDomDocument &doc)
{
    QVector<QDomElement> elements;
    for (const QString &group : {QStringLiteral("variables"), QStringLiteral("increments")})
    {
        const QDomElement parent = doc.documentElement().firstChildElement(group);
        for (QDomElement e = parent.firstChildElement(); !e.isNull(); e = e.nextSiblingElement())
        {
            if (e.hasAttribute(aName))
            {
                elements.append(e);
            }
        }
    }
    return elements;
}

QVector<QDomElement> measurementElements(const QDomDocument &doc)
{
    QVector<QDomElement> elements;
    const QDomNodeList list = doc.elementsByTagName(tagM);
    for (int i = 0; i < list.size(); ++i)
    {
        const QDomElement e = list.at(i).toElement();
        if (e.hasAttribute(aName))
        {
            elements.append(e);
        }
    }
    return elements;
}

MacroValues::Kind kindOf(const QDomDocument &doc)
{
    const QString root = doc.documentElement().tagName();
    if (root == QLatin1String("smis") || root == QLatin1String("vit"))
    {
        return MacroValues::Kind::Individual;
    }
    if (root == QLatin1String("smms") || root == QLatin1String("vst"))
    {
        return MacroValues::Kind::Multisize;
    }
    return MacroValues::Kind::Unknown;
}

using Variables = QHash<QString, QSharedPointer<VInternalVariable>>;

void define(Variables &variables, const QString &name, qreal value)
{
    QSharedPointer<VInternalVariable> variable(new VInternalVariable());
    variable->SetName(name);
    *variable->GetValue() = value;
    variables.insert(name, variable);
}

void evaluate(MacroValue &item, const Variables &variables)
{
    item.value = 0;
    item.ok = false;
    QString formula = item.formula;
    formula.replace(QLatin1Char('\n'), QLatin1Char(' '));
    if (formula.trimmed().isEmpty())
    {
        item.ok = true;
        return;
    }
    try
    {
        Calculator calculator;
        const qreal result = calculator.EvalFormula(&variables, formula);
        if (!qIsInf(result) && !qIsNaN(result))
        {
            item.value = result;
            item.ok = true;
        }
    }
    catch (const qmu::QmuParserError &)
    {
        item.ok = false;
    }
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
MacroValues::Measurements MacroValues::readMeasurements(const QString &fileName)
{
    Measurements result;
    QDomDocument doc;
    if (!loadXml(fileName, doc, &result.error))
    {
        return result;
    }
    result.kind = kindOf(doc);
    if (result.kind == Kind::Unknown)
    {
        result.error = tr("\"%1\" is not a measurement file.").arg(QFileInfo(fileName).fileName());
        return result;
    }
    const QDomElement root = doc.documentElement();
    result.unit = root.firstChildElement(QStringLiteral("unit")).text().trimmed();
    result.baseSize = root.firstChildElement(QStringLiteral("size")).attribute(aBase).toInt();
    result.baseHeight = root.firstChildElement(QStringLiteral("height")).attribute(aBase).toInt();

    for (const QDomElement &e : measurementElements(doc))
    {
        MacroValue item;
        item.name = e.attribute(aName);
        item.description = e.attribute(aFullName);
        const QString description = e.attribute(aDescription);
        if (!description.isEmpty())
        {
            item.description += item.description.isEmpty() ? description : QStringLiteral(" - ") + description;
        }
        item.formula = result.kind == Kind::Multisize ? e.attribute(aBase, QStringLiteral("0"))
                                                      : e.attribute(aValue, QStringLiteral("0"));
        result.values.append(item);
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
MacroValues::Block MacroValues::readBlock(const QString &fileName)
{
    Block result;
    QDomDocument doc;
    if (!loadXml(fileName, doc, &result.error))
    {
        return result;
    }
    const QDomElement root = doc.documentElement();
    if (root.tagName() != QLatin1String("pattern"))
    {
        result.error = tr("\"%1\" is not a pattern file.").arg(QFileInfo(fileName).fileName());
        return result;
    }
    result.patternName = root.firstChildElement(QStringLiteral("patternName")).text().trimmed();
    result.description = root.firstChildElement(QStringLiteral("description")).text().trimmed();
    result.unit = root.firstChildElement(QStringLiteral("unit")).text().trimmed();
    result.measurementLink = root.firstChildElement(QStringLiteral("measurements")).text().trimmed();
    if (!result.measurementLink.isEmpty())
    {
        result.measurementFile = QDir::cleanPath(QFileInfo(fileName).absoluteDir()
                                                     .absoluteFilePath(result.measurementLink));
    }
    for (const QString &tag : {QStringLiteral("draftBlock"), QStringLiteral("draw")})
    {
        for (QDomElement e = root.firstChildElement(tag); !e.isNull(); e = e.nextSiblingElement(tag))
        {
            result.draftBlocks.append(e.attribute(aName));
        }
    }
    for (const QDomElement &e : variableElements(doc))
    {
        MacroValue item;
        item.name = e.attribute(aName);
        item.description = e.attribute(aDescription);
        item.formula = e.attribute(aFormula, QStringLiteral("0"));
        result.variables.append(item);
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
void MacroValues::calculate(Measurements &measurements, Block &block)
{
    const Unit measurementUnit = StrToUnits(measurements.unit.isEmpty() ? QStringLiteral("cm") : measurements.unit);
    const Unit patternUnit = StrToUnits(block.unit.isEmpty() ? measurements.unit.isEmpty() ? QStringLiteral("cm")
                                                                                            : measurements.unit
                                                             : block.unit);
    Variables inFileUnit;
    Variables inPatternUnit;
    for (MacroValue &item : measurements.values)
    {
        evaluate(item, inFileUnit);
        define(inFileUnit, item.name, item.value);
        define(inPatternUnit, item.name, UnitConvertor(item.value, measurementUnit, patternUnit));
    }
    for (MacroValue &item : block.variables)
    {
        evaluate(item, inPatternUnit);
        define(inPatternUnit, item.name, item.value);
    }
}

//---------------------------------------------------------------------------------------------------------------------
bool MacroValues::numberFromInput(const QString &text, QString &number)
{
    QString candidate = text.trimmed();
    static const QRegularExpression decimalComma(QStringLiteral("^[+-]?\\d*,\\d+$"));
    if (decimalComma.match(candidate).hasMatch())
    {
        candidate.replace(QLatin1Char(','), QLatin1Char('.'));
    }
    bool ok = false;
    const qreal value = candidate.toDouble(&ok);
    if (!ok || qIsInf(value) || qIsNaN(value))
    {
        return false;
    }
    number = candidate;
    return true;
}

//---------------------------------------------------------------------------------------------------------------------
QStringList MacroValues::editedNames(const QVector<MacroValue> &values)
{
    QStringList names;
    for (const MacroValue &item : values)
    {
        if (item.edited)
        {
            names.append(item.name);
        }
    }
    return names;
}

//---------------------------------------------------------------------------------------------------------------------
bool MacroValues::writeMeasurementCopy(const QString &source, const QString &copy, const Measurements &measurements,
                                       QString *error)
{
    QString problem;
    QDomDocument doc;
    bool ok = loadXml(source, doc, &problem);
    if (ok && kindOf(doc) == Kind::Individual)
    {
        QHash<QString, QString> edits;
        for (const MacroValue &item : measurements.values)
        {
            if (item.edited)
            {
                edits.insert(item.name, item.formula);
            }
        }
        for (QDomElement e : measurementElements(doc))
        {
            const auto edit = edits.constFind(e.attribute(aName));
            if (edit != edits.constEnd())
            {
                e.setAttribute(aValue, edit.value());
            }
        }
        ok = saveXml(doc, copy, &problem);
    }
    else if (ok)
    {
        QFile::remove(copy);
        ok = QFile::copy(source, copy);
        if (ok)
        {
            QFile::setPermissions(copy, QFile::permissions(copy) | QFileDevice::WriteOwner);
        }
        else
        {
            problem = tr("The file \"%1\" can not be written.").arg(QDir::toNativeSeparators(copy));
        }
    }
    if (!ok && error != nullptr)
    {
        *error = problem;
    }
    return ok;
}

//---------------------------------------------------------------------------------------------------------------------
bool MacroValues::writeBlockCopy(const QString &source, const QString &copy, const Block &block, QString *error)
{
    QString problem;
    QDomDocument doc;
    bool ok = loadXml(source, doc, &problem);
    if (ok)
    {
        QHash<QString, QString> edits;
        for (const MacroValue &item : block.variables)
        {
            if (item.edited)
            {
                edits.insert(item.name, item.formula);
            }
        }
        for (QDomElement e : variableElements(doc))
        {
            const auto edit = edits.constFind(e.attribute(aName));
            if (edit != edits.constEnd())
            {
                e.setAttribute(aFormula, edit.value());
            }
        }
        ok = saveXml(doc, copy, &problem);
    }
    if (!ok && error != nullptr)
    {
        *error = problem;
    }
    return ok;
}
