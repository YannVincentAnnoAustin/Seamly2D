/******************************************************************************
 *   @file   favorite_tools.cpp
 **  @brief  The favorites of the tool palette: which tools, in which order. Kept in the settings.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#include "favorite_tools.h"

#include "../vmisc/vabstractapplication.h"
#include "../vmisc/vcommonsettings.h"

const QString FavoriteTools::settingFavorites = QStringLiteral("toolBox/favorites");
const QString FavoriteTools::settingOffered = QStringLiteral("toolBox/favoritesOffered");

//---------------------------------------------------------------------------------------------------------------------
FavoriteTools::FavoriteTools()
    : m_keys()
{
    load();
}

//---------------------------------------------------------------------------------------------------------------------
QStringList FavoriteTools::defaults()
{
    return {QStringLiteral("macro_Action"), QStringLiteral("makeBlockIndependent_Action"),
            QStringLiteral("pivotCut_Action"), QStringLiteral("traceOut_Action"),
            QStringLiteral("cleanUpBlock_Action")};
}

//---------------------------------------------------------------------------------------------------------------------
void FavoriteTools::load()
{
    const VCommonSettings *settings = qApp->Settings();
    if (!settings->contains(settingFavorites))
    {
        m_keys = defaults();
        return;
    }
    m_keys = settings->value(settingFavorites).toString().split(QLatin1Char(' '), Qt::SkipEmptyParts);
    m_keys.removeDuplicates();

    // Lists of the first version do not say what they were offered: these four.
    const QString first = QStringLiteral("macro_Action makeBlockIndependent_Action pivotCut_Action traceOut_Action");
    const QStringList offered = settings->value(settingOffered, first).toString().split(QLatin1Char(' '));
    const QStringList now = defaults();
    for (const QString &key : now)
    {
        if (!offered.contains(key) && !m_keys.contains(key))
        {
            m_keys.append(key);
        }
    }
}

//---------------------------------------------------------------------------------------------------------------------
/**
 * @brief save store the list as one text. An empty QStringList does not come back as "set, but empty" everywhere.
 * From now on the list has had every default there is.
 */
void FavoriteTools::save() const
{
    qApp->Settings()->setValue(settingFavorites, m_keys.join(QLatin1Char(' ')));
    qApp->Settings()->setValue(settingOffered, defaults().join(QLatin1Char(' ')));
}

//---------------------------------------------------------------------------------------------------------------------
bool FavoriteTools::add(const QString &key)
{
    load();
    if (key.isEmpty() || m_keys.contains(key))
    {
        return false;
    }
    m_keys.append(key);
    save();
    return true;
}

//---------------------------------------------------------------------------------------------------------------------
bool FavoriteTools::remove(const QString &key)
{
    load();
    if (!m_keys.removeOne(key))
    {
        return false;
    }
    save();
    return true;
}

//---------------------------------------------------------------------------------------------------------------------
bool FavoriteTools::move(const QString &key, int step, const QStringList &shown)
{
    load();
    const int from = static_cast<int>(m_keys.indexOf(key));
    const int place = static_cast<int>(shown.indexOf(key));
    if (from < 0 || place < 0 || place + step < 0 || place + step >= shown.size())
    {
        return false;
    }
    const int to = static_cast<int>(m_keys.indexOf(shown.at(place + step)));
    if (to < 0 || to == from)
    {
        return false;
    }
    m_keys.swapItemsAt(from, to);
    save();
    return true;
}
