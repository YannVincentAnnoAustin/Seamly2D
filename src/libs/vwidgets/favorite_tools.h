/******************************************************************************
 *   @file   favorite_tools.h
 **  @brief  The favorites of the tool palette: which tools, in which order. Kept in the settings.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#ifndef FAVORITE_TOOLS_H
#define FAVORITE_TOOLS_H

#include <QString>
#include <QStringList>

/**
 * @brief The FavoriteTools class is the ordered list of the tools the user picked as favorites. A tool is named by a
 * key, the object name of its button or menu action. Keys this version does not know stay in the list.
 *
 * A default that a new version brings is added once to a list that is already stored. If the user takes it out, it
 * stays out.
 *
 * Every change reads the stored list first and stores the result, so a second window loses nothing.
 */
class FavoriteTools
{
public:
    FavoriteTools();

    static const QString settingFavorites;
    /** The defaults this list has had: one that is not among them came with a newer version and is added once. */
    static const QString settingOffered;
    /** The favorites of someone who never changed them. */
    static QStringList defaults();

    void        load();
    QStringList keys() const { return m_keys; }
    bool        contains(const QString &key) const { return m_keys.contains(key); }

    /** Puts @p key at the end. @return false if nothing changed. */
    bool add(const QString &key);
    bool remove(const QString &key);
    /** Moves @p key by one place (@p step is -1 or 1) among @p shown, the keys the user can see, in their order. */
    bool move(const QString &key, int step, const QStringList &shown);

private:
    QStringList m_keys;

    void save() const;
};

#endif // FAVORITE_TOOLS_H
