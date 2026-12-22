/******************************************************************************
 *   @file   trace_out_tool.h
 **  @brief  The tool "Trace Out" in the draft view: Option+click in a closed area copies its outline beside the block.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#ifndef TRACE_OUT_TOOL_H
#define TRACE_OUT_TOOL_H

#include <QDomElement>
#include <QObject>
#include <QPointF>
#include <QPointer>
#include <QSharedPointer>
#include <QStringList>
#include <QVector>

#include "../vtools/tools/drawTools/trace_out.h"

class AreaSelection;
class QGraphicsObject;
class QGraphicsScene;
class QWidget;
class VAbstractPattern;
class VContainer;

/**
 * @brief The TraceOutTool class runs "Trace Out" on the active draft block. While it is active, Option+click
 * (Qt::AltModifier) in a closed area copies the border of that area as new free points, lines and curves to the
 * right of the block, in one undo step; the original is not touched. A right click offers the same ("Trace out this
 * area") and, on an outline that was traced, "Make Pattern Piece". Every other click goes on to the drawing, so the
 * copy can be modelled right away.
 *
 * The area is found by AreaSelection (the same flood fill Option+click uses for pattern pieces), the copy is made
 * by TraceOut.
 */
class TraceOutTool : public QObject
{
    Q_OBJECT
public:
    TraceOutTool(QGraphicsScene *scene, VAbstractPattern *doc, const VContainer *data, QWidget *window);
    virtual ~TraceOutTool() override;

    bool isActive() const { return m_active; }

    /** Waits for clicks. @return false with @p message if the active draft block is not independent. */
    bool start(QString *message);
    /** Ends the tool. */
    void stop();

    /**
     * Traces the closed area around @p scenePos out of the active draft block, in one undo step.
     * @return false with @p message if there is no closed area there or the block is not independent; then nothing
     * changes.
     */
    bool traceAt(const QPointF &scenePos, QString *message, TraceResult *result = nullptr);

    /**
     * The outline that was traced and lies under @p scenePos (on one of its lines, curves or points, or inside
     * it), as the main path of a pattern piece. Empty if there is none.
     */
    QVector<AreaNode> tracedOutlineAt(const QPointF &scenePos, QString *groupName = nullptr) const;

    /** The entries the right-click menu has at @p scenePos (their texts). For tests. */
    QStringList menuEntriesAt(const QPointF &scenePos) const;

    /**
     * Runs clicks without a person, to try the tool where there is no screen (environment variable
     * SEAMLY2D_TRACE_OUT together with --bakeFree). Steps, separated by ';', positions in units of the pattern:
     * "alt:X,Y" Option+click, "menu:X,Y:Text" right click and the menu entry with that text, "undo" one step back
     * (checks that the block is as before the last click), "accept" OK in the pattern piece window,
     * "band:X1,Y1:X2,Y2" selects what the rectangle touches, "drag:X,Y:DX,DY:N" presses there and drags with the
     * mouse (checks that curves are drawn at their points and that N free points moved, all by the same distance).
     * "click:X,Y" clicks there with the mouse, "click:X,Y:add" with Ctrl held down,
     * "key:delete:TEXT" and "key:backspace:TEXT" press that key, "context:X,Y:ENTRY:TEXT" chooses ENTRY in the menu
     * of the object there (both answer questions with Yes, and exactly one message with TEXT must come, none if TEXT
     * is missing), "original" goes back to the pattern as it was loaded, before it was made independent.
     * @return false with @p error at the first step that fails.
     */
    bool runScript(const QString &script, QString *error);

    static QString notIndependentText();

signals:
    /** What the user should do next or what just happened, for the status bar. */
    void prompt(const QString &text);
    /** An outline was traced into the group @p groupName. */
    void traced(const QString &groupName);
    /** "Make Pattern Piece" was chosen on a traced outline. */
    void makePiece(const QVector<AreaNode> &nodes);
    /** The tool ended. */
    void stopped();

protected:
    virtual bool eventFilter(QObject *watched, QEvent *event) override;

private:
    Q_DISABLE_COPY(TraceOutTool)
    QGraphicsScene               *m_scene;
    VAbstractPattern             *m_doc;
    const VContainer             *m_data;
    QWidget                      *m_window;
    bool                          m_active{false};
    QSharedPointer<AreaSelection> m_hoverArea;      // the area under the pointer while Option is held
    QPointer<QGraphicsObject>     m_highlight;      // the scene deletes it when the pattern is parsed again

    QDomElement draftBlock() const;
    QDomElement calculation() const;
    bool        isFree() const;
    QString     hint() const;
    void        hover(const QPointF &scenePos, bool option);
    void        dropHover();
    bool        contextMenu(const QPointF &scenePos, const QPoint &screenPos);
    void        traceAndTell(const QPointF &scenePos);
    QVector<QRectF> otherBlocks() const;
    QString     dragAndCheck(const QPointF &from, const QPointF &delta, const QString &expected);
};

#endif // TRACE_OUT_TOOL_H
