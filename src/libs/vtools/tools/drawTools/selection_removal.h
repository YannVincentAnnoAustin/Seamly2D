/******************************************************************************
 *   @file   selection_removal.h
 **  @brief  Deletes everything that is selected in the draft view, by key or from the context menu.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#ifndef SELECTION_REMOVAL_H
#define SELECTION_REMOVAL_H

#include <QObject>
#include <QSet>

class QGraphicsItem;
class QGraphicsScene;
class QKeyEvent;
class VAbstractPattern;
class VMainGraphicsScene;

/**
 * @brief The SelectionRemoval class answers Delete and Backspace in the draft view, instead of the object that has
 * the keyboard focus: all selected points, lines, curves and arcs go in one undo step. In an independent draft block
 * ObjectRemoval decides what goes with them and what must stay; in other blocks the tools do. What stays is told in
 * one message. A tool that needs these keys installs its own filter on the scene, which then comes first.
 */
class SelectionRemoval : public QObject
{
    Q_OBJECT
public:
    SelectionRemoval(VMainGraphicsScene *scene, VAbstractPattern *doc, QObject *parent = nullptr);
    virtual ~SelectionRemoval() override = default;

    /** The selected tools of the active draft block; without a selection the one that has the focus. */
    static QSet<quint32> selected(const QGraphicsScene *scene, VAbstractPattern *doc);

    /** What "Delete" in the context menu of @p item means: the selection if @p item belongs to it, else @p id. */
    static QSet<quint32> targets(const QGraphicsItem *item, quint32 id, VAbstractPattern *doc);

    static bool isFreeBlock(VAbstractPattern *doc);

    /**
     * Asks if the settings want it, deletes the objects @p ids of the active draft block and says what stayed.
     * The pattern is parsed again, which deletes every item of the scene: never call it from an item, see removeLater.
     */
    static void remove(VAbstractPattern *doc, const QSet<quint32> &ids);

    /** remove() once the event at hand is over. */
    static void removeLater(VAbstractPattern *doc, const QSet<quint32> &ids);

protected:
    virtual bool eventFilter(QObject *watched, QEvent *event) override;

private:
    Q_DISABLE_COPY(SelectionRemoval)

    VMainGraphicsScene *m_scene;
    VAbstractPattern   *m_doc;
    bool                m_enabled{true}; ///< false while a tool is active

    static void removeFromFreeBlock(VAbstractPattern *doc, const QSet<quint32> &ids);
    static void removeFromOtherBlock(VAbstractPattern *doc, const QSet<quint32> &ids);
    static void removeDraftBlock(VAbstractPattern *doc);
    static bool confirmed();
};

#endif // SELECTION_REMOVAL_H
