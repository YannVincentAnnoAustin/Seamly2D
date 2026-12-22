/******************************************************************************
 *   @file   tst_favoritetools.cpp
 **  @brief  Tests for the favorites of the tool palette.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#include "tst_favoritetools.h"

#include "../vmisc/vabstractapplication.h"
#include "../vmisc/vcommonsettings.h"
#include "../vwidgets/favorite_tools.h"
#include "../vwidgets/favorite_tools_page.h"

#include <QAction>
#include <QContextMenuEvent>
#include <QFormLayout>
#include <QLabel>
#include <QMenu>
#include <QPointer>
#include <QScrollArea>
#include <QSignalSpy>
#include <QToolBox>
#include <QToolButton>
#include <QWindow>
#include <QtTest>

namespace
{
const QString line = QStringLiteral("line_ToolButton");
const QString arc = QStringLiteral("arc_ToolButton");
const QString cut = QStringLiteral("pivotCut_Action");
const QString macro = QStringLiteral("macro_Action");

void store(const QStringList &keys)
{
    FavoriteTools favorites;
    const QStringList old = favorites.keys();
    for (const QString &key : old)
    {
        favorites.remove(key);
    }
    for (const QString &key : keys)
    {
        favorites.add(key);
    }
}

/** A palette like the one of the main window: the Favorites page, a page with two tools and one with an action. */
struct Palette
{
    QToolBox            box;
    FavoriteToolsPage  *page{new FavoriteToolsPage};
    QToolButton        *lineButton{new QToolButton};
    QToolButton        *arcButton{new QToolButton};
    QToolButton        *cutButton{new QToolButton};
    QAction             cutAction{QStringLiteral("Cut and Pivot")};
    QAction             macroAction{QStringLiteral("&Macro...")};

    Palette()
    {
        auto *tools = new QWidget;
        auto *form = new QFormLayout(tools);
        form->addRow(lineButton, arcButton);
        form->addRow(cutButton);
        box.addItem(page, QStringLiteral("Favorites"));
        box.addItem(tools, QStringLiteral("Tools"));

        lineButton->setObjectName(line);
        lineButton->setToolTip(QStringLiteral("Line (Alt+L)"));
        lineButton->setIconSize(QSize(32, 32));
        lineButton->setCheckable(true);
        arcButton->setObjectName(arc);
        arcButton->setCheckable(true);
        cutAction.setObjectName(cut);
        cutAction.setCheckable(true);
        cutAction.setToolTip(QStringLiteral("Cut to a pivot point"));
        macroAction.setObjectName(macro);
        cutButton->setObjectName(QStringLiteral("pivotCut_ToolButton"));
        cutButton->setDefaultAction(&cutAction);

        page->addToolsOf(&box);
        page->addTool(&macroAction);
        page->addTool(&cutAction);
    }

    QToolButton *favorite(const QString &key) const { return page->favoriteButton(key); }
};

QStringList texts(const QMenu &menu)
{
    QStringList list;
    const QList<QAction *> actions = menu.actions();
    for (const QAction *action : actions)
    {
        if (!action->isSeparator())
        {
            list.append(action->text());
        }
    }
    return list;
}

QAction *entry(const QMenu &menu, const QString &text)
{
    const QList<QAction *> actions = menu.actions();
    for (QAction *action : actions)
    {
        if (action->text() == text)
        {
            return action;
        }
    }
    return nullptr;
}

const QString addText = QStringLiteral("Add to Favorites");
const QString removeText = QStringLiteral("Remove from Favorites");
const QString upText = QStringLiteral("Move up");
const QString downText = QStringLiteral("Move down");
} // namespace

//---------------------------------------------------------------------------------------------------------------------
TST_FavoriteTools::TST_FavoriteTools(QObject *parent)
    : QObject(parent)
{}

//---------------------------------------------------------------------------------------------------------------------
void TST_FavoriteTools::init() const
{
    qApp->Settings()->remove(FavoriteTools::settingFavorites);
    qApp->Settings()->remove(FavoriteTools::settingOffered);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_FavoriteTools::cleanupTestCase() const
{
    qApp->Settings()->remove(FavoriteTools::settingFavorites);
    qApp->Settings()->remove(FavoriteTools::settingOffered);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_FavoriteTools::firstStartHasDefaults() const
{
    const QStringList expected{QStringLiteral("macro_Action"), QStringLiteral("makeBlockIndependent_Action"),
                               QStringLiteral("pivotCut_Action"), QStringLiteral("traceOut_Action"),
                               QStringLiteral("cleanUpBlock_Action")};
    QCOMPARE(FavoriteTools().keys(), expected);
    // Looking at them does not store them.
    QVERIFY(!qApp->Settings()->contains(FavoriteTools::settingFavorites));

    FavoriteTools favorites;
    QVERIFY(favorites.add(line));
    QCOMPARE(FavoriteTools().keys(), expected + QStringList{line});
}

//---------------------------------------------------------------------------------------------------------------------
void TST_FavoriteTools::newDefaultIsOfferedOnce() const
{
    // Stored by the first version: without Trace Out, which the user took out, and without a note what was offered.
    const QString cleanUp = QStringLiteral("cleanUpBlock_Action");
    qApp->Settings()->setValue(FavoriteTools::settingFavorites, QStringLiteral("pivotCut_Action line_ToolButton"));
    const QStringList expected{QStringLiteral("pivotCut_Action"), line, cleanUp};
    QCOMPARE(FavoriteTools().keys(), expected);
    QCOMPARE(FavoriteTools().keys(), expected); // looking twice adds nothing

    // Another change keeps it; taken out, it stays out.
    FavoriteTools favorites;
    QVERIFY(favorites.add(arc));
    QCOMPARE(FavoriteTools().keys(), expected + QStringList{arc});
    QVERIFY(favorites.remove(cleanUp));
    QCOMPARE(FavoriteTools().keys(), QStringList({QStringLiteral("pivotCut_Action"), line, arc}));
    QVERIFY(FavoriteTools().keys() == favorites.keys());

    // Who had added it already keeps the place.
    qApp->Settings()->remove(FavoriteTools::settingOffered);
    qApp->Settings()->setValue(FavoriteTools::settingFavorites, cleanUp + QLatin1Char(' ') + line);
    QCOMPARE(FavoriteTools().keys(), QStringList({cleanUp, line}));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_FavoriteTools::emptiedListStaysEmpty() const
{
    store({});
    QCOMPARE(FavoriteTools().keys(), QStringList());

    // Also after the settings went to the file and back: a new start of the program.
    qApp->Settings()->sync();
    const QSettings file(qApp->Settings()->fileName(), qApp->Settings()->format());
    QVERIFY(file.contains(FavoriteTools::settingFavorites));
    QCOMPARE(file.value(FavoriteTools::settingFavorites).toString(), QString());
}

//---------------------------------------------------------------------------------------------------------------------
void TST_FavoriteTools::changesSurviveReload() const
{
    store({line, arc, cut});
    QCOMPARE(FavoriteTools().keys(), QStringList({line, arc, cut}));

    FavoriteTools favorites;
    QVERIFY(!favorites.add(arc)); // no second time
    QVERIFY(!favorites.add(QString()));
    QVERIFY(favorites.contains(arc));
    QVERIFY(favorites.remove(arc));
    QVERIFY(!favorites.remove(arc));
    QVERIFY(!favorites.contains(arc));
    QCOMPARE(FavoriteTools().keys(), QStringList({line, cut}));

    QVERIFY(favorites.move(cut, -1, {line, cut}));
    QCOMPARE(FavoriteTools().keys(), QStringList({cut, line}));
    QVERIFY(!favorites.move(cut, -1, {cut, line}));
    QVERIFY(!favorites.move(line, 1, {cut, line}));
    QVERIFY(!favorites.move(arc, 1, {cut, line}));
    QVERIFY(favorites.move(cut, 1, {cut, line}));
    QCOMPARE(FavoriteTools().keys(), QStringList({line, cut}));

    // A second window changed the list in the meantime: nothing of it is lost.
    FavoriteTools other;
    QVERIFY(other.add(arc));
    QVERIFY(favorites.add(macro));
    QCOMPARE(FavoriteTools().keys(), QStringList({line, cut, arc, macro}));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_FavoriteTools::moveStepsOverUnknownKeys() const
{
    const QString future = QStringLiteral("future_ToolButton");
    store({line, future, arc});
    FavoriteTools favorites;
    // One step is one visible place, whatever hides in between.
    QVERIFY(favorites.move(arc, -1, {line, arc}));
    QCOMPARE(FavoriteTools().keys(), QStringList({arc, future, line}));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_FavoriteTools::unknownKeysSurvive() const
{
    const QString future = QStringLiteral("future_ToolButton");
    store({future, line});
    Palette palette;
    QCOMPARE(palette.page->shownKeys(), QStringList({line}));

    palette.page->addFavorite(arc);
    palette.page->removeFavorite(line);
    QCOMPARE(palette.page->shownKeys(), QStringList({arc}));
    QCOMPARE(FavoriteTools().keys(), QStringList({future, arc}));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_FavoriteTools::pageShowsKnownToolsInOrder() const
{
    store({cut, arc, line, macro});
    Palette palette;
    QCOMPARE(palette.page->shownKeys(), QStringList({cut, arc, line, macro}));

    // Two columns, row by row, like the other pages.
    auto *form = qobject_cast<QFormLayout *>(palette.page->layout());
    QVERIFY(form != nullptr);
    QCOMPARE(form->rowCount(), 2);
    QCOMPARE(form->itemAt(0, QFormLayout::LabelRole)->widget(), palette.favorite(cut));
    QCOMPARE(form->itemAt(0, QFormLayout::FieldRole)->widget(), palette.favorite(arc));
    QCOMPARE(form->itemAt(1, QFormLayout::LabelRole)->widget(), palette.favorite(line));
    QCOMPARE(form->itemAt(1, QFormLayout::FieldRole)->widget(), palette.favorite(macro));

    palette.page->moveFavorite(macro, -1);
    QCOMPARE(palette.page->shownKeys(), QStringList({cut, arc, macro, line}));
    QCOMPARE(form->rowCount(), 2);
    QCOMPARE(FavoriteTools().keys(), QStringList({cut, arc, macro, line}));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_FavoriteTools::clickOnFavoriteClicksOriginal() const
{
    store({line, arc});
    Palette palette;
    palette.box.setCurrentWidget(palette.page);
    QSignalSpy clicked(palette.lineButton, &QToolButton::clicked);

    palette.favorite(line)->click();
    QCOMPARE(clicked.count(), 1);
    QCOMPARE(clicked.at(0).at(0).toBool(), true);
    QVERIFY(palette.lineButton->isChecked());
    QVERIFY(palette.favorite(line)->isChecked());
    QCOMPARE(palette.box.currentWidget(), static_cast<QWidget *>(palette.page));

    // The tool ends itself at once (a message, a window that was closed): the favorite follows.
    connect(palette.arcButton, &QToolButton::clicked, palette.arcButton, [&palette]()
    {
        palette.lineButton->setChecked(false);
        palette.arcButton->setChecked(false);
    });
    palette.favorite(arc)->click();
    QVERIFY(!palette.arcButton->isChecked());
    QVERIFY(!palette.favorite(arc)->isChecked());
    QVERIFY(!palette.favorite(line)->isChecked());

    // A click on the running tool: the main window sets the button back, see MainWindow::SetToolButton.
    palette.lineButton->setChecked(true);
    connect(palette.lineButton, &QToolButton::clicked, palette.lineButton,
            [&palette]() { palette.lineButton->setChecked(true); });
    palette.favorite(line)->click();
    QCOMPARE(clicked.count(), 2);
    QVERIFY(palette.lineButton->isChecked());
    QVERIFY(palette.favorite(line)->isChecked());
}

//---------------------------------------------------------------------------------------------------------------------
void TST_FavoriteTools::favoriteOfActionTriggersIt() const
{
    store({cut, macro});
    Palette palette;
    QSignalSpy cutSpy(&palette.cutAction, &QAction::triggered);
    QSignalSpy macroSpy(&palette.macroAction, &QAction::triggered);

    palette.favorite(cut)->click();
    QCOMPARE(cutSpy.count(), 1);
    QVERIFY(palette.cutAction.isChecked());
    QVERIFY(palette.cutButton->isChecked());
    QVERIFY(palette.favorite(cut)->isChecked());
    palette.cutAction.setChecked(false);
    QVERIFY(!palette.favorite(cut)->isChecked());

    palette.favorite(macro)->click();
    QCOMPARE(macroSpy.count(), 1);
    QCOMPARE(palette.favorite(cut)->toolTip(), palette.cutAction.toolTip());
    QCOMPARE(palette.favorite(cut)->iconSize(), palette.favorite(macro)->iconSize());
}

//---------------------------------------------------------------------------------------------------------------------
void TST_FavoriteTools::statesAreMirrored() const
{
    store({line, cut});
    Palette palette;
    palette.lineButton->setEnabled(false);
    palette.lineButton->setChecked(true);
    palette.cutAction.setEnabled(false);
    QVERIFY(!palette.favorite(line)->isEnabled());
    QVERIFY(palette.favorite(line)->isChecked());
    QVERIFY(!palette.favorite(cut)->isEnabled());
    QCOMPARE(palette.favorite(line)->toolTip(), QStringLiteral("Line (Alt+L)"));
    QCOMPARE(palette.favorite(line)->iconSize(), QSize(32, 32));

    // A favorite that is made while the tool is off starts with the right state.
    palette.page->addFavorite(arc);
    QVERIFY(palette.favorite(arc)->isEnabled());
    QVERIFY(!palette.favorite(line)->isEnabled());
    QVERIFY(palette.favorite(line)->isChecked());

    palette.lineButton->setEnabled(true);
    palette.lineButton->setChecked(false);
    palette.lineButton->setToolTip(QStringLiteral("Linie (Alt+L)"));
    palette.cutAction.setEnabled(true);
    QVERIFY(palette.favorite(line)->isEnabled());
    QVERIFY(!palette.favorite(line)->isChecked());
    QCOMPARE(palette.favorite(line)->toolTip(), QStringLiteral("Linie (Alt+L)"));
    QVERIFY(palette.favorite(cut)->isEnabled());
}

//---------------------------------------------------------------------------------------------------------------------
void TST_FavoriteTools::contextMenuOnPaletteButton() const
{
    store({line});
    Palette palette;
    QMenu menu;
    palette.page->fillMenu(&menu, line, false);
    QCOMPARE(texts(menu), QStringList({removeText}));
    entry(menu, removeText)->trigger();
    QCOMPARE(palette.page->shownKeys(), QStringList());

    menu.clear();
    palette.page->fillMenu(&menu, line, false);
    QCOMPARE(texts(menu), QStringList({addText}));

    // The button of an action stands for the action: one favorite, not two.
    menu.clear();
    palette.page->fillMenu(&menu, cut, false);
    QCOMPARE(texts(menu), QStringList({addText}));
    entry(menu, addText)->trigger();
    QCOMPARE(FavoriteTools().keys(), QStringList({cut}));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_FavoriteTools::contextMenuOnFavoritesPage() const
{
    store({line, arc, macro});
    Palette palette;
    QMenu menu;
    palette.page->fillMenu(&menu, line, true);
    QCOMPARE(texts(menu), QStringList({removeText, upText, downText}));
    QVERIFY(!entry(menu, upText)->isEnabled());
    QVERIFY(entry(menu, downText)->isEnabled());
    entry(menu, downText)->trigger();
    QCOMPARE(palette.page->shownKeys(), QStringList({arc, line, macro}));

    menu.clear();
    palette.page->fillMenu(&menu, macro, true);
    QVERIFY(entry(menu, upText)->isEnabled());
    QVERIFY(!entry(menu, downText)->isEnabled());
    entry(menu, removeText)->trigger();
    QCOMPARE(palette.page->shownKeys(), QStringList({arc, line}));

    // The macro window has no button on another page: only this menu can bring it back.
    const QString addMacro = QStringLiteral("Add \"Macro\"");
    menu.clear();
    palette.page->fillMenu(&menu, QString(), true);
    QCOMPARE(texts(menu), QStringList({addMacro}));
    entry(menu, addMacro)->trigger();
    QCOMPARE(palette.page->shownKeys(), QStringList({arc, line, macro}));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_FavoriteTools::rightClickOnDisabledButton() const
{
    store({line});
    Palette palette;
    palette.lineButton->setEnabled(false);
    palette.box.resize(200, 400);
    palette.box.setCurrentIndex(1);
    palette.box.show();
    QVERIFY(QTest::qWaitForWindowExposed(&palette.box));

    // Without an open pattern all tools are off; choosing favorites must work all the same.
    const QPoint pos = palette.lineButton->mapTo(&palette.box, palette.lineButton->rect().center());
    QTest::mouseClick(palette.box.windowHandle(), Qt::RightButton, Qt::NoModifier, pos);
    QPointer<QMenu> menu = palette.page->findChild<QMenu *>();
    QVERIFY(!menu.isNull());
    QCOMPARE(texts(*menu), QStringList({removeText}));
    menu->close();
}

//---------------------------------------------------------------------------------------------------------------------
void TST_FavoriteTools::hintOnlyWhenEmpty() const
{
    store({});
    Palette palette;
    auto *hint = palette.page->findChild<QLabel *>();
    QVERIFY(hint != nullptr);
    QVERIFY(!hint->isHidden());
    QVERIFY(!palette.page->hasFavorites());

    palette.page->addFavorite(line);
    QVERIFY(hint->isHidden());
    QVERIFY(palette.page->hasFavorites());

    palette.page->removeFavorite(line);
    QVERIFY(!hint->isHidden());
}

//---------------------------------------------------------------------------------------------------------------------
void TST_FavoriteTools::pageGetsTheHeightItNeeds() const
{
    store({});
    Palette palette;
    palette.box.setCurrentWidget(palette.page);
    auto area = [&palette]() { return qobject_cast<QScrollArea *>(palette.page->parentWidget()->parentWidget()); };
    QVERIFY(area() != nullptr);
    area()->sizeHint();

    for (const QString &key : {line, arc, cut, macro})
    {
        palette.page->addFavorite(key);
        QCOMPARE(area()->sizeHint().height(), palette.page->sizeHint().height());
        QCOMPARE(palette.box.currentWidget(), static_cast<QWidget *>(palette.page));
    }
    for (const QString &key : {line, arc, cut, macro})
    {
        palette.page->removeFavorite(key);
        QCOMPARE(area()->sizeHint().height(), palette.page->sizeHint().height());
    }
    QCOMPARE(palette.box.indexOf(palette.page), 0);
}
