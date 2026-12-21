/******************************************************************************
 *   @file   favorite_tools_page.h
 **  @brief  The page "Favorites" of the tool palette.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#ifndef FAVORITE_TOOLS_PAGE_H
#define FAVORITE_TOOLS_PAGE_H

#include <QHash>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QWidget>

#include "favorite_tools.h"

class QAction;
class QFormLayout;
class QLabel;
class QMenu;
class QToolButton;

/**
 * @brief The FavoriteToolsPage class shows a second button for every favorite tool. The tools are made known with
 * addToolsOf() and addTool(). A favorite does nothing on its own: it clicks the original button or triggers the menu
 * action, and it shows the original's icon, tooltip, enabled and checked state.
 *
 * The page also gives the original buttons their right-click menu "Add to Favorites" / "Remove from Favorites".
 */
class FavoriteToolsPage : public QWidget
{
    Q_OBJECT
public:
    explicit FavoriteToolsPage(QWidget *parent = nullptr);
    virtual ~FavoriteToolsPage() = default;

    /** Makes every tool button below @p palette known, except the ones of this page. */
    void addToolsOf(const QWidget *palette);
    /** Makes a button known. A button with a default action stands for that action. */
    void addTool(QToolButton *button);
    /** Makes a menu action known that may have no button in the palette. */
    void addTool(QAction *action);

    /** The favorites on the page, in order. Keys that name no known tool are not among them. */
    QStringList  shownKeys() const { return m_shown; }
    bool         hasFavorites() const { return !m_shown.isEmpty(); }
    QToolButton *favoriteButton(const QString &key) const { return m_buttons.value(key); }

    void addFavorite(const QString &key);
    void removeFavorite(const QString &key);
    void moveFavorite(const QString &key, int step);

    /**
     * Fills the right-click menu of the tool @p key. @p onThisPage: of its button on the Favorites page; there @p key
     * is empty for a click beside the buttons.
     */
    void fillMenu(QMenu *menu, const QString &key, bool onThisPage);

protected:
    virtual bool eventFilter(QObject *watched, QEvent *event) override;
    virtual void contextMenuEvent(QContextMenuEvent *event) override;
    virtual void changeEvent(QEvent *event) override;

private:
    Q_DISABLE_COPY(FavoriteToolsPage)

    struct Tool
    {
        QString               key;
        QPointer<QToolButton> button; // in the palette; null for an action that has none
        QPointer<QAction>     action; // null for a plain button
    };

    FavoriteTools                 m_favorites;
    QVector<Tool>                 m_tools;
    QStringList                   m_shown;
    QHash<QString, QToolButton *> m_buttons;
    QFormLayout                  *m_layout;
    QLabel                       *m_hint;
    int                           m_toldHeight; // what the scroll area of the page knows

    Tool        *findTool(const QString &key);
    void         toolAdded(const QString &key);
    void         rebuild();
    void         tellHeight();
    QToolButton *makeButton(const Tool &tool);
    bool         showMenu(const QString &key, bool onThisPage, const QPoint &globalPos);
    void         retranslate();
};

#endif // FAVORITE_TOOLS_PAGE_H
