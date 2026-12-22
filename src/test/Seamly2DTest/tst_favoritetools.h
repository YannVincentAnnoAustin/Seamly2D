/******************************************************************************
 *   @file   tst_favoritetools.h
 **  @brief  Tests for the favorites of the tool palette.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#ifndef TST_FAVORITETOOLS_H
#define TST_FAVORITETOOLS_H

#include <QObject>

class TST_FavoriteTools : public QObject
{
    Q_OBJECT
public:
    explicit TST_FavoriteTools(QObject *parent = nullptr);

private slots:
    void init() const;
    void cleanupTestCase() const;

    void firstStartHasDefaults() const;
    void newDefaultIsOfferedOnce() const;
    void emptiedListStaysEmpty() const;
    void changesSurviveReload() const;
    void moveStepsOverUnknownKeys() const;
    void unknownKeysSurvive() const;

    void pageShowsKnownToolsInOrder() const;
    void clickOnFavoriteClicksOriginal() const;
    void favoriteOfActionTriggersIt() const;
    void statesAreMirrored() const;
    void contextMenuOnPaletteButton() const;
    void contextMenuOnFavoritesPage() const;
    void rightClickOnDisabledButton() const;
    void hintOnlyWhenEmpty() const;
    void pageGetsTheHeightItNeeds() const;
};

#endif // TST_FAVORITETOOLS_H
