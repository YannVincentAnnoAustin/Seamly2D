/******************************************************************************
 *   @file   block_use.cpp
 **  @brief  What pattern pieces, formulas and other draft blocks use of a free draft block.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#include "block_use.h"

#include <QDomDocument>
#include <QRegularExpression>
#include <QVector>

#include <algorithm>

#include "free_geometry.h"

namespace
{
/** The attributes with which objects and pattern pieces refer to an object. */
const QStringList &referenceAttributes()
{
    static const QStringList list{
        QStringLiteral("idObject"), QStringLiteral("object"), QStringLiteral("basePoint"), QStringLiteral("basepoint"),
        QStringLiteral("firstPoint"), QStringLiteral("secondPoint"), QStringLiteral("thirdPoint"),
        QStringLiteral("point1"), QStringLiteral("point2"), QStringLiteral("point3"), QStringLiteral("point4"),
        QStringLiteral("center"), QStringLiteral("c1Center"), QStringLiteral("c2Center"), QStringLiteral("cCenter"),
        QStringLiteral("pSpline"), QStringLiteral("pShoulder"), QStringLiteral("axisP1"), QStringLiteral("axisP2"),
        QStringLiteral("baseLineP1"), QStringLiteral("baseLineP2"), QStringLiteral("dartP1"), QStringLiteral("dartP2"),
        QStringLiteral("dartP3"), QStringLiteral("p1Line"), QStringLiteral("p2Line"), QStringLiteral("p1Line1"),
        QStringLiteral("p2Line1"), QStringLiteral("p1Line2"), QStringLiteral("p2Line2"), QStringLiteral("curve"),
        QStringLiteral("curve1"), QStringLiteral("curve2"), QStringLiteral("spline"), QStringLiteral("splinePath"),
        QStringLiteral("arc"), QStringLiteral("firstArc"), QStringLiteral("secondArc")};
    return list;
}

/** @p name as a whole word after a "_" and before the end or another "_", as A and B in Line_A_B. */
QRegularExpression inFormula(const QString &name)
{
    return QRegularExpression(QStringLiteral("_%1(?![^\\W_])").arg(QRegularExpression::escape(name)),
                              QRegularExpression::UseUnicodePropertiesOption);
}

bool anyMatch(const QStringList &texts, const QString &part, const QRegularExpression &expression)
{
    return std::any_of(texts.cbegin(), texts.cend(), [&](const QString &text)
                       { return text.contains(part) && expression.match(text).hasMatch(); });
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
BlockUse::BlockUse(const QDomElement &calculation)
{
    const QDomElement own = calculation.parentNode().toElement();
    const QString tagDraftBlock = QStringLiteral("draftBlock");
    QVector<QDomElement> stack;
    for (const QDomElement &root : {own, calculation.ownerDocument().documentElement()})
    {
        for (QDomElement e = root.firstChildElement(); !e.isNull(); e = e.nextSiblingElement())
        {
            stack.append(e);
        }
    }
    while (!stack.isEmpty())
    {
        const QDomElement e = stack.takeLast();
        if (e == calculation || e.tagName() == FreeGeo::tagGroups
            || (e.tagName() == tagDraftBlock && e.attribute(FreeGeo::aName) == own.attribute(FreeGeo::aName)))
        {
            continue;
        }
        for (const QString &attribute : referenceAttributes())
        {
            if (e.hasAttribute(attribute))
            {
                m_ids.insert(e.attribute(attribute));
            }
        }
        const QDomNamedNodeMap attributes = e.attributes();
        for (int i = 0; i < attributes.count(); ++i)
        {
            const QString value = attributes.item(i).nodeValue();
            if (value.contains(QLatin1Char('_')))
            {
                m_formulas.append(value);
            }
        }
        for (QDomElement child = e.firstChildElement(); !child.isNull(); child = child.nextSiblingElement())
        {
            stack.append(child);
        }
    }
}

//---------------------------------------------------------------------------------------------------------------------
bool BlockUse::names(const QString &name) const
{
    return !name.isEmpty() && anyMatch(m_formulas, name, inFormula(name));
}

//---------------------------------------------------------------------------------------------------------------------
bool BlockUse::measures(const QString &a, const QString &b) const
{
    const auto between = [this](const QString &from, const QString &to)
    {
        const QString pair = from + QLatin1Char('_') + to;
        return anyMatch(m_formulas, pair, inFormula(pair));
    };
    return between(a, b) || between(b, a);
}
