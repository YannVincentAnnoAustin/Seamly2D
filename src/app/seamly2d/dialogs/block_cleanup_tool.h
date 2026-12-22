/******************************************************************************
 *   @file   block_cleanup_tool.h
 **  @brief  "Clean Up Basic Block" in the draft view: a preview in red, clicks, one undo step.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#ifndef BLOCK_CLEANUP_TOOL_H
#define BLOCK_CLEANUP_TOOL_H

#include <QDomElement>
#include <QList>
#include <QObject>
#include <QPointF>
#include <QPointer>
#include <QSet>
#include <QString>

#include "../vtools/tools/drawTools/block_cleanup.h"

class BlockCleanupDialog;
class QGraphicsItem;
class QGraphicsScene;
class QWidget;
class VAbstractPattern;

/**
 * @brief The BlockCleanupTool class runs "Clean Up Basic Block" on the active draft block. While it is active, what
 * would go is red in the draft view and a small window tells how much it is. A click on a line, curve or point turns
 * it round. OK removes it in one undo step; Esc, a right click or Cancel changes nothing.
 */
class BlockCleanupTool : public QObject
{
    Q_OBJECT
public:
    BlockCleanupTool(QGraphicsScene *scene, VAbstractPattern *doc, QWidget *window);
    virtual ~BlockCleanupTool() override;

    bool isActive() const { return m_active; }

    /** Shows the suggestion. @return false with @p message if the active draft block is not independent. */
    bool start(QString *message);
    /** Ends the tool without changing the pattern. */
    void stop();

    /**
     * Runs the tool without a person, to try it where there is no screen (environment variable SEAMLY2D_CLEAN_UP
     * together with --bakeFree). Steps, separated by ';', positions in units of the pattern: "block:NAME" shows that
     * draft block, "start", "click:X,Y", "key:esc", "key:enter", "ok", "cancel", "preview:on|off", "undo", "redo",
     * "counts:LINES,POINTS" checks what would go, "stays:ID" and "goes:ID" check one object, "off" checks that the
     * tool has ended, "same" that the block is as it was at the start, "shot:FILE" and "window:FILE" save pictures.
     * @return false with @p error at the first step that fails.
     */
    bool runScript(const QString &script, QString *error);

signals:
    /** What the user should do next or what just happened, for the status bar. */
    void prompt(const QString &text);
    /** OK was pressed: remove these objects from the active draft block. The tool has ended. */
    void accepted(const QSet<quint32> &going);
    /** The tool ended. */
    void stopped();

protected:
    virtual bool eventFilter(QObject *watched, QEvent *event) override;

private:
    Q_DISABLE_COPY(BlockCleanupTool)
    QGraphicsScene              *m_scene;
    VAbstractPattern            *m_doc;
    QWidget                     *m_window;
    bool                         m_active{false};
    CleanupPlan                  m_plan;
    QPointer<BlockCleanupDialog> m_dialog;
    QList<QGraphicsItem *>       m_marks;    // the red lines and points; they belong to the scene

    QDomElement draftBlock() const;
    QString     hint() const;
    void        openDialog();
    void        click(const QPointF &scenePos);
    void        accept();
    void        refresh();
    void        clearMarks();
};

#endif // BLOCK_CLEANUP_TOOL_H
