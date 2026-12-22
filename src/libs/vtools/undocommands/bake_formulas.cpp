/***************************************************************************
 **  @file   bake_formulas.cpp
 **
 **  @brief  Undo command that replaces formulas by their values (bake measurements).
 **
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 **
 **  Seamly2D is distributed in the hope that it will be useful,
 **  but WITHOUT ANY WARRANTY; without even the implied warranty of
 **  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 **  GNU General Public License for more details.
 **
 **  You should have received a copy of the GNU General Public License
 **  along with Seamly2D. If not, see <http://www.gnu.org/licenses/>.
 **************************************************************************/

#include "bake_formulas.h"

#include <QDomElement>
#include <QDomNode>

#include "../ifc/xml/vabstractpattern.h"
#include "../vmisc/logging.h"
#include "../vpatterndb/calculator.h"
#include "../vpatterndb/vcontainer.h"
#include "../qmuparser/qmuparsererror.h"
#include "../qmuparser/qmutokenparser.h"
#include "../ifc/ifcdef.h"
#include "../vgeometry/vpointf.h"
#include "../vmisc/vabstractapplication.h"
#include "../vmisc/def.h"

#include <QLineF>
#include <QScopedPointer>

//---------------------------------------------------------------------------------------------------------------------
/// @brief pathOf the child element indexes that lead from the document element to @p element.
QVector<int> BakeFormulas::pathOf(const QDomElement &element)
{
    QVector<int> path;
    QDomNode node = element;
    const QDomElement root = element.ownerDocument().documentElement();
    while (!node.isNull() && node != root)
    {
        int index = 0;
        for (QDomNode sibling = node.previousSibling(); !sibling.isNull(); sibling = sibling.previousSibling())
        {
            if (sibling.isElement())
            {
                ++index;
            }
        }
        path.prepend(index);
        node = node.parentNode();
    }
    return path;
}

//---------------------------------------------------------------------------------------------------------------------
/// @brief evaluate calculate a formula (internal format) with the current variables. False if it can't be calculated.
bool BakeFormulas::evaluate(const VContainer *data, const QString &formula, qreal &value)
{
    try
    {
        Calculator calculator;
        value = calculator.EvalFormula(data->DataVariables(), formula);
        return !qIsInf(value) && !qIsNaN(value);
    }
    catch (const qmu::QmuParserError &)
    {
        return false;
    }
}

//---------------------------------------------------------------------------------------------------------------------
/// @brief number a value as it is written into the file: up to 4 decimals, no trailing zeros.
QString BakeFormulas::number(qreal value)
{
    QString text = QString::number(value, 'f', 4);
    if (text.contains(QLatin1Char('.')))
    {
        while (text.endsWith(QLatin1Char('0')))
        {
            text.chop(1);
        }
        if (text.endsWith(QLatin1Char('.')))
        {
            text.chop(1);
        }
    }
    return text == QLatin1String("-0") ? QStringLiteral("0") : text;
}

//---------------------------------------------------------------------------------------------------------------------
/**
 * @brief bake the value of @p formula. CurrentLength of a point on a line is the line's length; any other
 * CurrentLength or CurrentSeamAllowance stays, with all other variables replaced by their values.
 * @return false if nothing could be baked.
 */
bool BakeFormulas::bake(const VContainer *data, const QDomElement &element, const QString &formula, QString &result)
{
    if (!formula.contains(currentLength) && !formula.contains(currentSeamAllowance))
    {
        qreal value = 0;
        if (!evaluate(data, formula, value))
        {
            return false;
        }
        result = number(value);
        return true;
    }

    QMap<int, QString> tokens;
    try
    {
        QScopedPointer<qmu::QmuTokenParser> parser(new qmu::QmuTokenParser(formula, false, false));
        tokens = parser->GetTokens();
    }
    catch (const qmu::QmuParserError &)
    {
        return false;
    }

    // The length of the line a point "on line" is placed on.
    QString lineLength;
    if (element.tagName() == QLatin1String("point") && element.attribute(AttrType) == QLatin1String("alongLine"))
    {
        try
        {
            const auto first = data->GeometricObject<VPointF>(element.attribute(AttrFirstPoint).toUInt());
            const auto second = data->GeometricObject<VPointF>(element.attribute(AttrSecondPoint).toUInt());
            lineLength = number(qApp->fromPixel(QLineF(static_cast<QPointF>(*first),
                                                       static_cast<QPointF>(*second)).length()));
        }
        catch (...)
        {
            lineLength.clear();
        }
    }

    const auto *variables = data->DataVariables();
    QString text = formula;
    bool changed = false;
    bool complete = true;
    QMapIterator<int, QString> i(tokens);
    i.toBack();
    while (i.hasPrevious())
    {
        i.previous();
        const QString &token = i.value();
        QString replacement;
        if (token == currentLength && !lineLength.isEmpty())
        {
            replacement = lineLength;
        }
        else if (token == currentLength || token == currentSeamAllowance)
        {
            complete = false;
            continue;
        }
        else if (variables->contains(token))
        {
            replacement = number(*variables->value(token)->GetValue());
        }
        else
        {
            continue;
        }
        if (text.mid(i.key(), token.size()) != token)
        {
            return false;
        }
        text.replace(i.key(), token.size(), QLatin1Char('(') + replacement + QLatin1Char(')'));
        changed = true;
    }

    if (complete)
    {
        qreal value = 0;
        if (!evaluate(data, text, value))
        {
            return false;
        }
        result = number(value);
        return true;
    }
    if (!changed)
    {
        return false;
    }
    result = text;
    return true;
}

//---------------------------------------------------------------------------------------------------------------------
bool BakeFormulas::isBaked(const QString &formula)
{
    const QString text = formula.trimmed();
    if (text.isEmpty())
    {
        return true;
    }
    bool isNumber = false;
    text.toDouble(&isNumber);
    if (isNumber)
    {
        return true;
    }

    QMap<int, QString> tokens;
    try
    {
        QScopedPointer<qmu::QmuTokenParser> parser(new qmu::QmuTokenParser(text, false, false));
        tokens = parser->GetTokens();
    }
    catch (const qmu::QmuParserError &)
    {
        return false;
    }

    for (const QString &token : qAsConst(tokens))
    {
        if (token.isEmpty())
        {
            continue;
        }
        const QChar first = token.at(0);
        const bool isName = first.isLetter() || first == QLatin1Char('_') || first == QLatin1Char('#')
                            || first == QLatin1Char('@');
        if (!isName)
        {
            continue; // operators
        }
        if (token == currentLength || token == currentSeamAllowance || builInFunctions.contains(token))
        {
            continue;
        }
        return false;
    }
    return true;
}

//---------------------------------------------------------------------------------------------------------------------
QVector<VFormulaField> BakeFormulas::collectFields(const VAbstractPattern *doc)
{
    QVector<VFormulaField> fields = doc->ListExpressions();
    // Control points of curves are formulas too, but not part of the list.
    auto addCurveFields = [doc, &fields](const QString &tag)
    {
        const QDomNodeList nodes = doc->elementsByTagName(tag);
        for (int i = 0; i < nodes.size(); ++i)
        {
            const QDomElement element = nodes.at(i).toElement();
            for (const QString &attribute : {AttrAngle1, AttrAngle2, AttrLength1, AttrLength2})
            {
                if (element.hasAttribute(attribute))
                {
                    fields.append({element.attribute(attribute), element, attribute});
                }
            }
        }
    };
    addCurveFields(VAbstractPattern::TagSpline);
    addCurveFields(AttrPathPoint);

    // So are the sizes of a piece's labels and of its grainline arrows. A block that goes into another pattern
    // (macro window) may not keep them: there the points and variables they name do not exist.
    auto addPieceFields = [doc, &fields](const QString &tag, const QStringList &attributes)
    {
        const QDomNodeList pieces = doc->elementsByTagName(VAbstractPattern::TagPiece);
        for (int i = 0; i < pieces.size(); ++i)
        {
            const QDomElement element = pieces.at(i).firstChildElement(tag);
            for (const QString &attribute : attributes)
            {
                if (!element.isNull() && element.hasAttribute(attribute))
                {
                    fields.append({element.attribute(attribute), element, attribute});
                }
            }
        }
    };
    addPieceFields(VAbstractPattern::TagData, {VAbstractPattern::AttrWidth, VAbstractPattern::AttrHeight});
    addPieceFields(VAbstractPattern::TagPatternInfo, {VAbstractPattern::AttrWidth, VAbstractPattern::AttrHeight});
    addPieceFields(VAbstractPattern::TagGrainline, {VAbstractPattern::AttrArrowLength});
    return fields;
}

//---------------------------------------------------------------------------------------------------------------------
QString BakeFormulas::blockOf(const QDomElement &element)
{
    for (QDomNode node = element; !node.isNull(); node = node.parentNode())
    {
        if (node.isElement() && node.toElement().tagName() == VAbstractPattern::TagDraftBlock)
        {
            return node.toElement().attribute(AttrName);
        }
    }
    return QString();
}

//---------------------------------------------------------------------------------------------------------------------
bool BakeFormulas::blockIsBaked(const VAbstractPattern *doc, const QString &blockName)
{
    if (doc == nullptr)
    {
        return false;
    }
    const QVector<VFormulaField> fields = collectFields(doc);
    for (const VFormulaField &field : fields)
    {
        if (blockOf(field.element) == blockName && !isBaked(field.expression))
        {
            return false;
        }
    }
    return true;
}

//---------------------------------------------------------------------------------------------------------------------
BakeFormulas::BakeFormulas(VAbstractPattern *doc, const QVector<Change> &changes, const QString &text,
                           QUndoCommand *parent)
    : VUndoCommand(QDomElement(), doc, parent)
    , m_changes(changes)
{
    setText(text);
}

//---------------------------------------------------------------------------------------------------------------------
void BakeFormulas::undo()
{
    qCDebug(vUndo, "Undo.");
    apply(false);
}

//---------------------------------------------------------------------------------------------------------------------
void BakeFormulas::redo()
{
    qCDebug(vUndo, "Redo.");
    apply(true);
}

//---------------------------------------------------------------------------------------------------------------------
QDomElement BakeFormulas::elementAt(const QVector<int> &path) const
{
    QDomElement element = doc->documentElement();
    for (int index : path)
    {
        QDomElement child = element.firstChildElement();
        for (int i = 0; i < index && !child.isNull(); ++i)
        {
            child = child.nextSiblingElement();
        }
        if (child.isNull())
        {
            return QDomElement();
        }
        element = child;
    }
    return element;
}

//---------------------------------------------------------------------------------------------------------------------
void BakeFormulas::apply(bool forward)
{
    for (const Change &change : qAsConst(m_changes))
    {
        QDomElement element = elementAt(change.path);
        if (element.isNull())
        {
            qCDebug(vUndo, "Can't find element for attribute %s.", qUtf8Printable(change.attribute));
            continue;
        }
        if (change.attribute.isEmpty())
        {   // formula stored as element text (e.g. variables in older files)
            QDomNode text = element.firstChild();
            if (text.isText())
            {
                text.setNodeValue(forward ? change.newValue : change.oldValue);
            }
        }
        else
        {
            element.setAttribute(change.attribute, forward ? change.newValue : change.oldValue);
        }
    }
    emit NeedFullParsing();
}
