/******************************************************************************
 *   @file   favorite_tools_page.cpp
 **  @brief  The page "Favorites" of the tool palette.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#include "favorite_tools_page.h"

#include <QAction>
#include <QContextMenuEvent>
#include <QEvent>
#include <QFormLayout>
#include <QLabel>
#include <QMenu>
#include <QScrollArea>
#include <QTimer>
#include <QToolButton>

namespace
{
const char *const keyProperty = "favoriteKey"; // on the original buttons and on the favorites

/**
 * A text of several lines with a fixed size of its own. A plain QLabel makes its height depend on the width, and the
 * layouts around a QToolBox page do not pass that on: the last line would be cut off.
 */
class HintLabel : public QLabel
{
public:
    explicit HintLabel(QWidget *parent = nullptr)
        : QLabel(parent)
    {
        setWordWrap(true);
        setAlignment(Qt::AlignLeft | Qt::AlignTop);
    }

    virtual bool  hasHeightForWidth() const override { return false; }
    virtual QSize sizeHint() const override { return QSize(columnWidth, heightForWidth(columnWidth)); }
    virtual QSize minimumSizeHint() const override { return sizeHint(); }

private:
    static constexpr int columnWidth = 100; // the narrowest toolbox leaves this much
};
} // namespace

//---------------------------------------------------------------------------------------------------------------------
FavoriteToolsPage::FavoriteToolsPage(QWidget *parent)
    : QWidget(parent)
    , m_favorites()
    , m_tools()
    , m_shown()
    , m_buttons()
    , m_layout(new QFormLayout(this)) // the layout of the other pages, so the buttons stand at the same place
    , m_hint(new HintLabel(this))
    , m_toldHeight(-1)
{
    m_layout->setVerticalSpacing(4);
    m_layout->setContentsMargins(8, 8, 8, 8);
    m_hint->setObjectName(QStringLiteral("favoritesHint_Label"));
    retranslate();
    rebuild();
}

//---------------------------------------------------------------------------------------------------------------------
void FavoriteToolsPage::addToolsOf(const QWidget *palette)
{
    const QList<QToolButton *> buttons = palette->findChildren<QToolButton *>();
    for (QToolButton *button : buttons)
    {
        if (!isAncestorOf(button))
        {
            addTool(button);
        }
    }
}

//---------------------------------------------------------------------------------------------------------------------
void FavoriteToolsPage::addTool(QToolButton *button)
{
    QAction *action = button->defaultAction();
    const QString key = action != nullptr ? action->objectName() : button->objectName();
    if (key.isEmpty())
    {
        return;
    }
    if (Tool *tool = findTool(key))
    {
        tool->button = button;
    }
    else
    {
        m_tools.append({key, button, action});
    }
    button->setProperty(keyProperty, key);
    button->installEventFilter(this);
    toolAdded(key);
}

//---------------------------------------------------------------------------------------------------------------------
void FavoriteToolsPage::addTool(QAction *action)
{
    const QString key = action->objectName();
    if (key.isEmpty() || findTool(key) != nullptr)
    {
        return;
    }
    m_tools.append({key, nullptr, action});
    toolAdded(key);
}

//---------------------------------------------------------------------------------------------------------------------
FavoriteToolsPage::Tool *FavoriteToolsPage::findTool(const QString &key)
{
    for (Tool &tool : m_tools)
    {
        if (tool.key == key)
        {
            return &tool;
        }
    }
    return nullptr;
}

//---------------------------------------------------------------------------------------------------------------------
void FavoriteToolsPage::toolAdded(const QString &key)
{
    if (m_favorites.contains(key))
    {
        rebuild();
    }
}

//---------------------------------------------------------------------------------------------------------------------
void FavoriteToolsPage::addFavorite(const QString &key)
{
    m_favorites.add(key);
    rebuild();
}

//---------------------------------------------------------------------------------------------------------------------
void FavoriteToolsPage::removeFavorite(const QString &key)
{
    m_favorites.remove(key);
    rebuild();
}

//---------------------------------------------------------------------------------------------------------------------
void FavoriteToolsPage::moveFavorite(const QString &key, int step)
{
    m_favorites.move(key, step, m_shown);
    rebuild();
}

//---------------------------------------------------------------------------------------------------------------------
/// @brief rebuild put a button on the page for every favorite that names a known tool, two in a row.
void FavoriteToolsPage::rebuild()
{
    while (m_layout->rowCount() > 0)
    {
        const QFormLayout::TakeRowResult row = m_layout->takeRow(0);
        delete row.labelItem;
        delete row.fieldItem;
    }
    for (QToolButton *button : qAsConst(m_buttons))
    {
        button->hide();
        button->deleteLater(); // it may be the one whose menu or click brought us here
    }
    m_buttons.clear();
    m_shown.clear();

    QToolButton *left = nullptr;
    const QStringList keys = m_favorites.keys();
    for (const QString &key : keys)
    {
        const Tool *tool = findTool(key);
        if (tool == nullptr || (tool->button.isNull() && tool->action.isNull()))
        {
            continue;
        }
        QToolButton *button = makeButton(*tool);
        m_shown.append(key);
        m_buttons.insert(key, button);
        const int row = static_cast<int>(m_shown.size() - 1) / 2;
        m_layout->setWidget(row, left == nullptr ? QFormLayout::LabelRole : QFormLayout::FieldRole, button);
        left = left == nullptr ? button : nullptr;
    }

    m_hint->setVisible(m_shown.isEmpty());
    if (m_shown.isEmpty())
    {
        m_layout->addRow(m_hint);
    }
    tellHeight();
}

//---------------------------------------------------------------------------------------------------------------------
/**
 * @brief tellHeight give the page the room its rows need. A QToolBox puts every page into a scroll area, and that
 * asks a page for its size only once, when it gets the page. So it gets the page again.
 */
void FavoriteToolsPage::tellHeight()
{
    QWidget *viewport = parentWidget();
    auto *area = viewport != nullptr ? qobject_cast<QScrollArea *>(viewport->parentWidget()) : nullptr;
    const int height = sizeHint().height();
    if (area == nullptr || area->widget() != this || height == m_toldHeight)
    {
        return;
    }
    m_toldHeight = height;
    const bool fill = autoFillBackground();
    area->takeWidget();
    area->setWidget(this);
    setAutoFillBackground(fill);
    area->updateGeometry();
}

//---------------------------------------------------------------------------------------------------------------------
QToolButton *FavoriteToolsPage::makeButton(const Tool &tool)
{
    auto *favorite = new QToolButton(this);
    favorite->setObjectName(QStringLiteral("favorite_") + tool.key);
    favorite->setProperty(keyProperty, tool.key);
    favorite->installEventFilter(this);
    favorite->setIconSize(QSize(32, 32));
    if (!tool.action.isNull())
    {
        favorite->setDefaultAction(tool.action); // keeps everything in step
        return favorite;
    }

    QToolButton *original = tool.button;
    favorite->setIconSize(original->iconSize());
    favorite->setText(original->text());
    favorite->setIcon(original->icon());
    favorite->setToolTip(original->toolTip());
    favorite->setCheckable(original->isCheckable());
    favorite->setChecked(original->isChecked());
    favorite->setEnabled(original->isEnabled());

    // The tools ask for the sender and look at the checked state of their own button: let that button be clicked.
    connect(favorite, &QToolButton::clicked, original, [original, guard = QPointer<QToolButton>(favorite)]()
    {
        original->click();
        if (!guard.isNull())
        {
            guard->setChecked(original->isChecked());
        }
    });
    connect(original, &QToolButton::toggled, favorite, &QToolButton::setChecked);
    return favorite;
}

//---------------------------------------------------------------------------------------------------------------------
void FavoriteToolsPage::fillMenu(QMenu *menu, const QString &key, bool onThisPage)
{
    if (!key.isEmpty())
    {
        if (m_favorites.contains(key))
        {
            menu->addAction(tr("Remove from Favorites"), this, [this, key]() { removeFavorite(key); });
        }
        else
        {
            menu->addAction(tr("Add to Favorites"), this, [this, key]() { addFavorite(key); });
        }
    }
    if (!onThisPage)
    {
        return;
    }
    if (!key.isEmpty())
    {
        menu->addSeparator();
        QAction *up = menu->addAction(tr("Move up"), this, [this, key]() { moveFavorite(key, -1); });
        up->setEnabled(!m_shown.isEmpty() && m_shown.first() != key);
        QAction *down = menu->addAction(tr("Move down"), this, [this, key]() { moveFavorite(key, 1); });
        down->setEnabled(!m_shown.isEmpty() && m_shown.last() != key);
        menu->addSeparator();
    }

    // Tools without a button on another page have no other place to be added from.
    for (const Tool &tool : qAsConst(m_tools))
    {
        if (!tool.button.isNull() || tool.action.isNull() || m_favorites.contains(tool.key))
        {
            continue;
        }
        const QString toolKey = tool.key;
        QString name = tool.action->text().remove(QLatin1Char('&'));
        name.remove(QStringLiteral("..."));
        menu->addAction(tr("Add \"%1\"").arg(name), this, [this, toolKey]() { addFavorite(toolKey); });
    }
}

//---------------------------------------------------------------------------------------------------------------------
bool FavoriteToolsPage::showMenu(const QString &key, bool onThisPage, const QPoint &globalPos)
{
    auto *menu = new QMenu(this);
    fillMenu(menu, key, onThisPage);
    if (menu->isEmpty())
    {
        delete menu;
        return false;
    }
    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->popup(globalPos);
    return true;
}

//---------------------------------------------------------------------------------------------------------------------
/// @brief eventFilter the right click on the buttons (a disabled button gets it as well), and changes of an original.
bool FavoriteToolsPage::eventFilter(QObject *watched, QEvent *event)
{
    auto *button = qobject_cast<QToolButton *>(watched);
    const QString key = button != nullptr ? button->property(keyProperty).toString() : QString();
    if (key.isEmpty())
    {
        return QWidget::eventFilter(watched, event);
    }
    const bool onThisPage = isAncestorOf(button);

    if (event->type() == QEvent::ContextMenu)
    {
        event->accept();
        showMenu(key, onThisPage, static_cast<QContextMenuEvent *>(event)->globalPos());
        return true;
    }
    QToolButton *favorite = m_buttons.value(key);
    if (!onThisPage && favorite != nullptr && favorite->defaultAction() == nullptr)
    {
        if (event->type() == QEvent::EnabledChange)
        {
            favorite->setEnabled(button->isEnabled());
        }
        else if (event->type() == QEvent::ToolTipChange)
        {
            favorite->setToolTip(button->toolTip());
        }
    }
    return QWidget::eventFilter(watched, event);
}

//---------------------------------------------------------------------------------------------------------------------
void FavoriteToolsPage::contextMenuEvent(QContextMenuEvent *event)
{
    event->setAccepted(showMenu(QString(), true, event->globalPos()));
}

//---------------------------------------------------------------------------------------------------------------------
void FavoriteToolsPage::changeEvent(QEvent *event)
{
    if (event->type() == QEvent::LanguageChange)
    {
        retranslate();
    }
    QWidget::changeEvent(event);
    if (event->type() == QEvent::LanguageChange || event->type() == QEvent::FontChange
        || event->type() == QEvent::StyleChange)
    {
        QTimer::singleShot(0, this, &FavoriteToolsPage::tellHeight);
    }
}

//---------------------------------------------------------------------------------------------------------------------
void FavoriteToolsPage::retranslate()
{
    m_hint->setText(tr("Right-click a tool on another page and choose \"Add to Favorites\"."));
}
