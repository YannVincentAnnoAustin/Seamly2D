/******************************************************************************
 *   @file   trace_out_tool.cpp
 **  @brief  The tool "Trace Out" in the draft view: Option+click in a closed area copies its outline beside the block.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#include "trace_out_tool.h"

#include <QApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QEvent>
#include <QGraphicsObject>
#include <QGraphicsScene>
#include <QGraphicsSceneContextMenuEvent>
#include <QGraphicsSceneMouseEvent>
#include <QGraphicsView>
#include <QKeyEvent>
#include <QContextMenuEvent>
#include <QMap>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QTimer>

#include <functional>

#include "../core/application_2d.h"
#include "../ifc/xml/vabstractpattern.h"
#include "../vgeometry/vabstractcurve.h"
#include "../vpatterndb/vcontainer.h"
#include "../vtools/dialogs/tools/piece/pattern_piece_dialog.h"
#include "../vtools/tools/drawTools/free_block.h"
#include "../vtools/tools/drawTools/operation/area_selection.h"
#include "../vtools/tools/drawTools/pivot_cut.h"
#include "../vtools/tools/drawTools/toolcurve/vabstractspline.h"
#include "../vtools/tools/drawTools/vdrawtool.h"
#include "../vwidgets/global.h"
#include "../vwidgets/vmaingraphicsview.h"

namespace
{
/** How near a right click must be to a point, line or curve, in screen pixels. */
const qreal pickRadius = 9;
/** How far beside a line the border of the flood fill may run, in pixels of its image. */
const qreal contourTolerance = 3.5;

QPointF toUnits(const QPointF &scenePos)
{
    return QPointF(qApp->fromPixel(scenePos.x()), qApp->fromPixel(scenePos.y()));
}

QPointF toScene(const QPointF &units)
{
    return QPointF(qApp->toPixel(units.x()), qApp->toPixel(units.y()));
}

/** An element with all it holds as text. The attributes are sorted: their order in a QDomElement is random. */
QString contentOf(const QDomElement &element)
{
    QStringList attributes;
    const QDomNamedNodeMap map = element.attributes();
    for (int i = 0; i < map.count(); ++i)
    {
        attributes << map.item(i).nodeName() + QLatin1Char('=') + map.item(i).nodeValue();
    }
    attributes.sort();
    QString text = QLatin1Char('<') + element.tagName() + QLatin1Char(' ') + attributes.join(QLatin1Char('|'))
                   + QLatin1Char('>');
    for (QDomElement e = element.firstChildElement(); !e.isNull(); e = e.nextSiblingElement())
    {
        text += contentOf(e);
    }
    return text + QStringLiteral("</>\n");
}

/**
 * Does @p action with somebody at hand who answers: questions with Yes, messages with OK, and picks @p entry in a
 * menu. @return what is wrong, empty if everything is right: exactly one message with @p expected must come, none if
 * it is empty, and @p entry must have been there.
 */
QString answered(const std::function<void()> &action, const QString &expected, const QString &entry = QString())
{
    QStringList messages;
    QStringList problems;
    int questions = 0;
    bool chosen = false;
    QTimer person;
    person.setInterval(20);
    QObject::connect(&person, &QTimer::timeout, &person, [&]()
    {
        if (auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget()))
        {
            const QList<QAction *> actions = menu->actions();
            QStringList entries;
            for (QAction *candidate : actions)
            {
                entries << candidate->text() + (candidate->isEnabled() ? QString() : QStringLiteral(" (off)"));
                if (candidate->text() == entry && candidate->isEnabled() && !chosen)
                {
                    chosen = true;
                    menu->setActiveAction(candidate);
                    QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
                    QApplication::sendEvent(menu, &enter);
                    return;
                }
            }
            problems << QStringLiteral("in the menu: %1").arg(entries.join(QStringLiteral(", ")));
            menu->close();
            return;
        }
        QWidget *window = QApplication::activeModalWidget();
        if (window == nullptr)
        {
            return;
        }
        QAbstractButton *button = nullptr;
        if (auto *box = qobject_cast<QMessageBox *>(window))
        {
            button = box->button(QMessageBox::Yes);
            if (button == nullptr)
            {
                button = box->button(QMessageBox::Ok);
                messages << box->text();
                qInfo().noquote() << "message:" << box->text();
            }
        }
        else if (auto *buttons = window->findChild<QDialogButtonBox *>())
        {
            button = buttons->button(QDialogButtonBox::Yes);
        }
        if (button == nullptr)
        {
            problems << QStringLiteral("a window that can't be answered: %1").arg(window->windowTitle());
            window->close();
            return;
        }
        const auto *message = qobject_cast<QMessageBox *>(window);
        qInfo().noquote() << "answered:" << window->windowTitle() << button->text();
        questions += message != nullptr && button == message->button(QMessageBox::Ok) ? 0 : 1;
        button->click();
    });
    person.start();
    action();
    for (int i = 0; i < 5; ++i)
    {
        QCoreApplication::processEvents(); // what was put off until the event is over
    }
    person.stop();
    if (questions > 1)
    {
        problems << QStringLiteral("%1 questions").arg(questions);
    }
    if (!entry.isEmpty() && !chosen)
    {
        problems << QStringLiteral("no entry \"%1\" that can be chosen").arg(entry);
    }
    if (expected.isEmpty() ? !messages.isEmpty() : (messages.size() != 1 || !messages.first().contains(expected)))
    {
        problems << QStringLiteral("%1 message(s): %2").arg(messages.size()).arg(messages.join(QLatin1Char('|')));
    }
    return problems.join(QStringLiteral("; "));
}

/** The area an Option+click would trace, as a tint. A QObject, so a pointer to it knows when the scene deleted it. */
class AreaTint : public QGraphicsObject
{
public:
    AreaTint()
    {
        setAcceptedMouseButtons(Qt::NoButton);
        setAcceptHoverEvents(false);
        setZValue(-1000);
    }

    void setImage(const QImage &image, const QRectF &rect)
    {
        prepareGeometryChange();
        m_image = image;
        m_rect = rect;
        update();
    }

    virtual QRectF boundingRect() const override { return m_rect; }

    virtual void paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *) override
    {
        if (!m_image.isNull())
        {
            painter->setRenderHint(QPainter::SmoothPixmapTransform, true);
            painter->drawImage(m_rect, m_image);
        }
    }

private:
    QImage m_image;
    QRectF m_rect;
};
} // namespace

//---------------------------------------------------------------------------------------------------------------------
TraceOutTool::TraceOutTool(QGraphicsScene *scene, VAbstractPattern *doc, const VContainer *data, QWidget *window)
    : QObject(window)
    , m_scene(scene)
    , m_doc(doc)
    , m_data(data)
    , m_window(window)
{
    // The area under the pointer was found in the drawing as it was.
    connect(m_doc, &VAbstractPattern::patternChanged, this, [this]() { dropHover(); });
    connect(m_doc, &VAbstractPattern::activeDraftBlockChanged, this, [this]() { dropHover(); });
}

//---------------------------------------------------------------------------------------------------------------------
TraceOutTool::~TraceOutTool()
{
    if (m_highlight != nullptr)
    {
        delete m_highlight.data();
    }
}

//---------------------------------------------------------------------------------------------------------------------
QString TraceOutTool::notIndependentText()
{
    return tr("This draft block is not independent yet. Bake the measurements with "
              "'Make everything independent' first.");
}

//---------------------------------------------------------------------------------------------------------------------
QDomElement TraceOutTool::draftBlock() const
{
    return m_doc->getDraftBlockElement(m_doc->getActiveDraftBlockName());
}

//---------------------------------------------------------------------------------------------------------------------
QDomElement TraceOutTool::calculation() const
{
    return draftBlock().firstChildElement(VAbstractPattern::TagCalculation);
}

//---------------------------------------------------------------------------------------------------------------------
bool TraceOutTool::isFree() const
{
    const QDomElement calc = calculation();
    return !calc.isNull() && FreeBlock::isFree(calc);
}

//---------------------------------------------------------------------------------------------------------------------
QString TraceOutTool::hint() const
{
    return tr("<b>Trace Out:</b> Hold <b>Option</b> and click inside a closed area to copy its outline beside the "
              "block, or right-click in the area. Right-click a traced outline to make a pattern piece. "
              "<b>Esc</b> ends the tool.");
}

//---------------------------------------------------------------------------------------------------------------------
bool TraceOutTool::start(QString *message)
{
    stop();
    if (!isFree())
    {
        if (message != nullptr)
        {
            *message = notIndependentText();
        }
        return false;
    }
    m_active = true;
    m_scene->installEventFilter(this);
    emit prompt(hint());
    return true;
}

//---------------------------------------------------------------------------------------------------------------------
void TraceOutTool::stop()
{
    if (!m_active)
    {
        return;
    }
    m_active = false;
    m_scene->removeEventFilter(this);
    dropHover();
    emit prompt(QString());
    emit stopped();
}

//---------------------------------------------------------------------------------------------------------------------
void TraceOutTool::dropHover()
{
    m_hoverArea.clear();
    if (m_highlight != nullptr)
    {
        delete m_highlight.data();
    }
}

//---------------------------------------------------------------------------------------------------------------------
bool TraceOutTool::eventFilter(QObject *watched, QEvent *event)
{
    if (!m_active || watched != m_scene)
    {
        return QObject::eventFilter(watched, event);
    }
    switch (event->type())
    {
        case QEvent::GraphicsSceneMousePress:
        case QEvent::GraphicsSceneMouseDoubleClick:
        {
            auto *mouse = static_cast<QGraphicsSceneMouseEvent *>(event);
            if (mouse->button() != Qt::LeftButton || !mouse->modifiers().testFlag(Qt::AltModifier))
            {
                dropHover(); // the click may move something
                return false; // every other click belongs to the drawing
            }
            event->accept();
            traceAndTell(mouse->scenePos());
            return true;
        }
        case QEvent::GraphicsSceneMouseRelease:
        {
            auto *mouse = static_cast<QGraphicsSceneMouseEvent *>(event);
            if (mouse->button() == Qt::LeftButton && mouse->modifiers().testFlag(Qt::AltModifier))
            {
                event->accept(); // the press was ours
                return true;
            }
            return false;
        }
        case QEvent::GraphicsSceneMouseMove:
        {
            auto *mouse = static_cast<QGraphicsSceneMouseEvent *>(event);
            hover(mouse->scenePos(), mouse->buttons() == Qt::NoButton && mouse->modifiers().testFlag(Qt::AltModifier));
            return false;
        }
        case QEvent::GraphicsSceneContextMenu:
        {
            auto *menuEvent = static_cast<QGraphicsSceneContextMenuEvent *>(event);
            if (contextMenu(menuEvent->scenePos(), menuEvent->screenPos()))
            {
                event->accept();
                return true;
            }
            return false; // nothing of ours here: the usual menu
        }
        case QEvent::KeyPress:
            if (static_cast<QKeyEvent *>(event)->key() == Qt::Key_Escape)
            {
                event->accept();
                // Not from inside the event: stopping removes this filter.
                QTimer::singleShot(0, this, &TraceOutTool::stop);
                return true;
            }
            return false;
        default:
            return false;
    }
}

//---------------------------------------------------------------------------------------------------------------------
/// Shows the area an Option+click would trace.
void TraceOutTool::hover(const QPointF &scenePos, bool option)
{
    if (!option || !isFree())
    {
        if (m_highlight != nullptr)
        {
            m_highlight->hide();
        }
        return;
    }
    if (m_hoverArea.isNull())
    {
        m_hoverArea.reset(new AreaSelection(m_scene, m_data, m_doc->getActiveDraftBlockName(),
                                            AreaSelection::borderWeights()));
    }
    if (m_highlight != nullptr && m_highlight->isVisible() && m_hoverArea->contains(scenePos))
    {
        return;
    }
    if (!m_hoverArea->find(scenePos))
    {
        if (m_highlight != nullptr)
        {
            m_highlight->hide();
        }
        return;
    }
    QColor color(QStringLiteral("#2e9bff"));
    color.setAlpha(60);
    if (m_highlight == nullptr)
    {
        m_highlight = new AreaTint();
        m_scene->addItem(m_highlight.data());
    }
    static_cast<AreaTint *>(m_highlight.data())->setImage(m_hoverArea->highlight(color), m_hoverArea->highlightRect());
    m_highlight->show();
}

//---------------------------------------------------------------------------------------------------------------------
/// The places the other draft blocks take, in units of the pattern: the copy is put clear of them.
QVector<QRectF> TraceOutTool::otherBlocks() const
{
    const QString active = m_doc->getActiveDraftBlockName();
    QHash<QString, QRectF> rects;
    const QList<QGraphicsItem *> items = m_scene->items();
    for (QGraphicsItem *item : items)
    {
        if (item->parentItem() != nullptr || !item->isVisible())
        {
            continue;
        }
        auto *tool = dynamic_cast<VDrawTool *>(item);
        if (tool == nullptr || tool->getDraftBlockName() == active)
        {
            continue;
        }
        const QRectF itemRect = item->mapRectToScene(item->boundingRect() | item->childrenBoundingRect());
        QRectF &blockRect = rects[tool->getDraftBlockName()];
        blockRect = blockRect.isNull() ? itemRect : blockRect.united(itemRect);
    }
    QVector<QRectF> list;
    for (const QRectF &rect : qAsConst(rects))
    {
        list.append(QRectF(toUnits(rect.topLeft()), toUnits(rect.bottomRight())));
    }
    return list;
}

//---------------------------------------------------------------------------------------------------------------------
bool TraceOutTool::traceAt(const QPointF &scenePos, QString *message, TraceResult *result)
{
    const auto fail = [message](const QString &text)
    {
        if (message != nullptr)
        {
            *message = text;
        }
        return false;
    };
    if (!isFree())
    {
        return fail(notIndependentText());
    }
    const QString blockName = m_doc->getActiveDraftBlockName();
    QPolygonF contour;
    qreal tolerance = 0;
    {
        // Found anew for every click: the drawing may have changed since the pointer came here.
        AreaSelection area(m_scene, m_data, blockName, AreaSelection::borderWeights());
        if (!area.find(scenePos))
        {
            return fail(tr("No closed area found here. The outline must be drawn with the chosen border lines "
                           "(Tools > Area Selection: Border Lines…)."));
        }
        const QPolygonF sceneContour = area.contour();
        contour.reserve(sceneContour.size());
        for (const QPointF &p : sceneContour)
        {
            contour << toUnits(p);
        }
        tolerance = qApp->fromPixel(contourTolerance * area.pixelSize());
    }

    TraceRequest request;
    request.edges = TraceOut::edgesAlongContour(calculation(), contour, {}, tolerance);
    if (request.edges.size() < 2)
    {
        return fail(tr("The border of this area can't be traced: it is not made of lines, curves and arcs of this "
                       "draft block alone."));
    }
    request.occupied = otherBlocks();
    dropHover(); // tracing parses the pattern again, which empties the scene
    QString error;
    TraceResult made;
    if (!TraceOut::run(m_doc, blockName, request, &made, &error))
    {
        return fail(error);
    }
    if (result != nullptr)
    {
        *result = made;
    }
    if (message != nullptr)
    {
        *message = tr("The outline was copied beside the block as \"%1\": %n new point(s).", "",
                      static_cast<int>(made.points.size())).arg(made.groupName);
    }
    emit traced(made.groupName);
    return true;
}

//---------------------------------------------------------------------------------------------------------------------
void TraceOutTool::traceAndTell(const QPointF &scenePos)
{
    QString message;
    traceAt(scenePos, &message);
    emit prompt(message);
}

//---------------------------------------------------------------------------------------------------------------------
QVector<AreaNode> TraceOutTool::tracedOutlineAt(const QPointF &scenePos, QString *groupName) const
{
    const QDomElement block = draftBlock();
    const QDomElement calc = calculation();
    if (calc.isNull() || !FreeBlock::isFree(calc))
    {
        return {};
    }
    // On a point, line or curve of a traced outline.
    const qreal scale = qMax(0.01, sceneScale(m_scene));
    const PivotCutPick pick = PivotCut::pick(calc, toUnits(scenePos), qApp->fromPixel(pickRadius / scale));
    for (quint32 id : {pick.point, pick.object})
    {
        const QVector<AreaNode> nodes = TraceOut::groupOutline(block, id, groupName);
        if (!nodes.isEmpty())
        {
            return nodes;
        }
    }
    // Inside one: the border of the area there is a traced outline.
    AreaSelection area(m_scene, m_data, m_doc->getActiveDraftBlockName(), AreaSelection::borderWeights());
    if (!area.find(scenePos))
    {
        return {};
    }
    QPolygonF contour;
    for (const QPointF &p : area.contour())
    {
        contour << toUnits(p);
    }
    const QVector<TraceEdge> edges = TraceOut::edgesAlongContour(calc, contour, {},
                                                                 qApp->fromPixel(contourTolerance * area.pixelSize()));
    if (edges.isEmpty())
    {
        return {};
    }
    QString name;
    const QVector<AreaNode> nodes = TraceOut::groupOutline(block, edges.constFirst().object, &name);
    if (nodes.isEmpty())
    {
        return {};
    }
    // Every edge of the border must be of that outline, else the area is only partly bordered by it.
    for (const TraceEdge &edge : edges)
    {
        QString other;
        if (TraceOut::groupOutline(block, edge.object, &other).isEmpty() || other != name)
        {
            return {};
        }
    }
    if (groupName != nullptr)
    {
        *groupName = name;
    }
    return nodes;
}

//---------------------------------------------------------------------------------------------------------------------
QStringList TraceOutTool::menuEntriesAt(const QPointF &scenePos) const
{
    QStringList entries;
    if (!isFree())
    {
        return entries;
    }
    AreaSelection area(m_scene, m_data, m_doc->getActiveDraftBlockName(), AreaSelection::borderWeights());
    if (area.find(scenePos))
    {
        entries << tr("Trace out this area");
    }
    if (!tracedOutlineAt(scenePos).isEmpty())
    {
        entries << tr("Make Pattern Piece");
    }
    return entries;
}

//---------------------------------------------------------------------------------------------------------------------
/// The right-click menu. @return false if there is nothing to offer at this place.
bool TraceOutTool::contextMenu(const QPointF &scenePos, const QPoint &screenPos)
{
    const QStringList entries = menuEntriesAt(scenePos);
    if (entries.isEmpty())
    {
        return false;
    }
    dropHover();
    QMenu menu(m_window);
    QAction *trace = entries.contains(tr("Trace out this area")) ? menu.addAction(tr("Trace out this area")) : nullptr;
    QAction *piece = entries.contains(tr("Make Pattern Piece")) ? menu.addAction(tr("Make Pattern Piece")) : nullptr;
    const QAction *chosen = nullptr;
    connect(&menu, &QMenu::triggered, &menu, [&chosen](QAction *action) { chosen = action; });
    menu.exec(screenPos);
    if (chosen == nullptr)
    {
        return true;
    }
    if (chosen == trace)
    {
        traceAndTell(scenePos);
    }
    else if (chosen == piece)
    {
        const QVector<AreaNode> nodes = tracedOutlineAt(scenePos);
        if (!nodes.isEmpty())
        {
            // Not from inside the event: the pattern piece tool ends this one.
            QTimer::singleShot(0, this, [this, nodes]() { emit makePiece(nodes); });
        }
    }
    return true;
}

//---------------------------------------------------------------------------------------------------------------------
/**
 * @brief dragAndCheck drags with real mouse events on the view and checks what is drawn afterwards.
 * @param from where to press, in scene coordinates.
 * @param delta how far to drag.
 * @param expected number of free points that must have moved, empty to skip that check.
 * @return what is wrong, empty if everything is right.
 */
QString TraceOutTool::dragAndCheck(const QPointF &from, const QPointF &delta, const QString &expected)
{
    auto *view = qobject_cast<VMainGraphicsView *>(m_scene->views().value(0));
    if (view == nullptr)
    {
        return QStringLiteral("no view");
    }
    const auto freePoints = [this]()
    {
        QMap<QString, QPointF> points;
        const QDomNodeList all = draftBlock().elementsByTagName(QStringLiteral("point"));
        for (int i = 0; i < all.size(); ++i)
        {
            const QDomElement point = all.at(i).toElement();
            if (point.attribute(QStringLiteral("type")) == QLatin1String("single"))
            {
                points.insert(point.attribute(QStringLiteral("id")),
                              toScene(QPointF(point.attribute(QStringLiteral("x")).toDouble(),
                                              point.attribute(QStringLiteral("y")).toDouble())));
            }
        }
        return points;
    };
    const auto send = [view](QEvent::Type type, const QPointF &scenePos, Qt::MouseButton button,
                             Qt::MouseButtons buttons)
    {
        const QPoint pos = view->mapFromScene(scenePos);
        QMouseEvent event(type, pos, view->viewport()->mapToGlobal(pos), button, buttons, Qt::NoModifier);
        QApplication::sendEvent(view->viewport(), &event);
    };

    const QMap<QString, QPointF> before = freePoints();
    view->zoom100Percent(); // zoomed out, a pixel would be too coarse a step
    view->centerOn(from);
    send(QEvent::MouseMove, from, Qt::NoButton, Qt::NoButton);
    send(QEvent::MouseButtonPress, from, Qt::LeftButton, Qt::LeftButton);
    const int moves = 10;
    for (int i = 1; i <= moves; ++i)
    {
        send(QEvent::MouseMove, from + delta * i / moves, Qt::NoButton, Qt::LeftButton);
    }
    send(QEvent::MouseButtonRelease, from + delta, Qt::LeftButton, Qt::NoButton);
    QCoreApplication::processEvents();

    const qreal tolerance = 0.01; // pixels
    int moved = 0;
    QPointF movedBy;
    const QMap<QString, QPointF> after = freePoints();
    for (auto i = after.constBegin(); i != after.constEnd(); ++i)
    {
        const QPointF by = i.value() - before.value(i.key());
        if (QLineF(QPointF(), by).length() < tolerance)
        {
            continue;
        }
        if (moved > 0 && QLineF(movedBy, by).length() > tolerance)
        {
            return QStringLiteral("the points did not move by the same distance");
        }
        movedBy = by;
        ++moved;
    }
    if (!expected.isEmpty() && moved != expected.toInt())
    {
        return QStringLiteral("%1 points moved, not %2").arg(moved).arg(expected);
    }
    const QList<QGraphicsItem *> items = m_scene->items();
    for (QGraphicsItem *item : items)
    {
        const auto *spline = dynamic_cast<VAbstractSpline *>(item);
        const VDataTool *tool = spline != nullptr ? VAbstractPattern::getTool(spline->getId()) : nullptr;
        if (tool == nullptr)
        {
            continue;
        }
        if (!spline->pos().isNull())
        {
            return QStringLiteral("curve %1 is drawn shifted by %2,%3").arg(spline->getId()).arg(spline->pos().x())
                .arg(spline->pos().y());
        }
        const VContainer data = tool->getData();
        const QVector<QPointF> points = data.GeometricObject<VAbstractCurve>(spline->getId())->getPoints();
        if (QLineF(spline->mapToScene(spline->path().pointAtPercent(0)), points.constFirst()).length() > tolerance
            || QLineF(spline->mapToScene(spline->path().currentPosition()), points.constLast()).length() > tolerance)
        {
            return QStringLiteral("curve %1 is not drawn where its points are").arg(spline->getId());
        }
    }
    return QString();
}

//---------------------------------------------------------------------------------------------------------------------
bool TraceOutTool::runScript(const QString &script, QString *error)
{
    const auto fail = [error](const QString &text)
    {
        if (error != nullptr)
        {
            *error = text;
        }
        return false;
    };
    const auto position = [](const QString &text)
    {
        return toScene(QPointF(text.section(QLatin1Char(','), 0, 0).toDouble(),
                               text.section(QLatin1Char(','), 1, 1).toDouble()));
    };
    const auto blockText = [this]() { return contentOf(draftBlock()); };
    QStringList before; // the block before each change, for "undo"
    const QStringList steps = script.split(QLatin1Char(';'), Qt::SkipEmptyParts);
    for (const QString &step : steps)
    {
        const QString what = step.section(QLatin1Char(':'), 0, 0).trimmed();
        if (what == QLatin1String("accept"))
        {
            QCoreApplication::processEvents(); // the queued "make piece"
            PatternPieceDialog *dialog = nullptr;
            const QList<PatternPieceDialog *> dialogs = m_window->findChildren<PatternPieceDialog *>();
            for (PatternPieceDialog *found : dialogs)
            {
                dialog = found->isVisible() ? found : dialog;
            }
            if (dialog == nullptr)
            {
                return fail(QStringLiteral("accept: the pattern piece window is not open"));
            }
            // The OK button, as a person presses it.
            QPushButton *ok = nullptr;
            if (const auto *box = dialog->findChild<QDialogButtonBox *>())
            {
                ok = box->button(QDialogButtonBox::Ok);
            }
            if (ok == nullptr || !ok->isEnabled())
            {
                return fail(QStringLiteral("accept: OK can't be pressed in the pattern piece window"));
            }
            const int piecesBefore = static_cast<int>(m_doc->documentElement().elementsByTagName(QStringLiteral("piece")).size());
            ok->click();
            QCoreApplication::processEvents();
            if (m_doc->documentElement().elementsByTagName(QStringLiteral("piece")).size() != piecesBefore + 1)
            {
                return fail(QStringLiteral("accept: no pattern piece was added"));
            }
            continue;
        }
        if (what == QLatin1String("undo"))
        {
            // One step back must give the block as it was before the last click.
            qApp->getUndoStack()->undo();
            QCoreApplication::processEvents();
            if (before.isEmpty() || blockText() != before.takeLast())
            {
                return fail(QStringLiteral("undo: one step back did not give the block as it was"));
            }
            continue;
        }
        if (what == QLatin1String("original"))
        {
            stop();
            qApp->getUndoStack()->setIndex(0);
            QCoreApplication::processEvents();
            before.clear();
            continue;
        }
        if (what == QLatin1String("click") || what == QLatin1String("key") || what == QLatin1String("context"))
        {
            auto *view = qobject_cast<VMainGraphicsView *>(m_scene->views().value(0));
            if (view == nullptr)
            {
                return fail(QStringLiteral("no view"));
            }
            const bool isKey = what == QLatin1String("key");
            const QPointF at = position(step.section(QLatin1Char(':'), 1, 1));
            if (!isKey)
            {
                view->zoom100Percent();
                view->centerOn(at);
            }
            const QPoint pos = view->mapFromScene(at);
            const QPoint global = view->viewport()->mapToGlobal(pos);
            QString problem;
            if (what == QLatin1String("click"))
            {
                const Qt::KeyboardModifiers modifiers = step.section(QLatin1Char(':'), 2, 2) == QLatin1String("add")
                                                            ? Qt::ControlModifier : Qt::NoModifier;
                QMouseEvent press(QEvent::MouseButtonPress, pos, global, Qt::LeftButton, Qt::LeftButton, modifiers);
                QApplication::sendEvent(view->viewport(), &press);
                QMouseEvent release(QEvent::MouseButtonRelease, pos, global, Qt::LeftButton, Qt::NoButton, modifiers);
                QApplication::sendEvent(view->viewport(), &release);
                problem = m_scene->selectedItems().isEmpty() ? QStringLiteral("nothing is selected") : QString();
            }
            else if (isKey)
            {
                before.append(blockText());
                const int code = step.section(QLatin1Char(':'), 1, 1) == QLatin1String("delete") ? Qt::Key_Delete
                                                                                                : Qt::Key_Backspace;
                problem = answered([view, code]()
                {
                    QKeyEvent press(QEvent::KeyPress, code, Qt::NoModifier);
                    QApplication::sendEvent(view, &press);
                    QKeyEvent release(QEvent::KeyRelease, code, Qt::NoModifier);
                    QApplication::sendEvent(view, &release);
                }, step.section(QLatin1Char(':'), 2));
            }
            else
            {
                stop(); // this tool has a menu of its own
                before.append(blockText());
                problem = answered([view, pos, global]()
                {
                    QContextMenuEvent event(QContextMenuEvent::Mouse, pos, global);
                    QApplication::sendEvent(view->viewport(), &event);
                }, step.section(QLatin1Char(':'), 3), step.section(QLatin1Char(':'), 2, 2));
            }
            if (!problem.isEmpty())
            {
                return fail(QStringLiteral("%1: %2").arg(step, problem));
            }
            continue;
        }
        if (what == QLatin1String("band") || what == QLatin1String("drag"))
        {
            const QPointF first = position(step.section(QLatin1Char(':'), 1, 1));
            const QPointF second = position(step.section(QLatin1Char(':'), 2, 2));
            if (what == QLatin1String("band"))
            {
                QPainterPath area;
                area.addRect(QRectF(first, second).normalized());
                m_scene->setSelectionArea(area);
                continue;
            }
            before.append(blockText());
            const QString problem = dragAndCheck(first, second, step.section(QLatin1Char(':'), 3, 3));
            if (!problem.isEmpty())
            {
                return fail(QStringLiteral("%1: %2").arg(step, problem));
            }
            continue;
        }
        before.append(blockText());
        if (!m_active)
        {
            QString message;
            if (!start(&message))
            {
                return fail(message);
            }
        }
        const QPointF scenePos = position(step.section(QLatin1Char(':'), 1, 1));
        if (what == QLatin1String("alt"))
        {
            // The same events a real Option+click sends to the scene.
            const int groupsBefore = static_cast<int>(draftBlock().elementsByTagName(QStringLiteral("group")).size());
            for (QEvent::Type type : {QEvent::GraphicsSceneMousePress, QEvent::GraphicsSceneMouseRelease})
            {
                QGraphicsSceneMouseEvent event(type);
                event.setScenePos(scenePos);
                event.setButton(Qt::LeftButton);
                event.setButtons(type == QEvent::GraphicsSceneMousePress ? Qt::LeftButton : Qt::NoButton);
                event.setModifiers(Qt::AltModifier);
                QApplication::sendEvent(m_scene, &event);
            }
            if (draftBlock().elementsByTagName(QStringLiteral("group")).size() != groupsBefore + 1)
            {
                return fail(QStringLiteral("alt: nothing was traced at %1").arg(step));
            }
        }
        else if (what == QLatin1String("menu"))
        {
            const QString wanted = step.section(QLatin1Char(':'), 2);
            const int groupsBefore = static_cast<int>(draftBlock().elementsByTagName(QStringLiteral("group")).size());
            const QStringList entries = menuEntriesAt(scenePos);
            if (!entries.contains(wanted))
            {
                return fail(QStringLiteral("menu: no entry \"%1\" at %2 (there: %3)")
                                .arg(wanted, step, entries.join(QStringLiteral(", "))));
            }
            // The menu blocks until an entry is chosen: choose it as soon as the menu is up.
            bool chosen = false;
            QTimer picker;
            picker.setInterval(20);
            connect(&picker, &QTimer::timeout, this, [&chosen, wanted]()
            {
                auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
                if (menu == nullptr)
                {
                    return;
                }
                const QList<QAction *> actions = menu->actions();
                for (QAction *action : actions)
                {
                    if (action->text() == wanted && !chosen)
                    {
                        chosen = true;
                        menu->setActiveAction(action);
                        action->trigger();
                    }
                }
                menu->close();
            });
            picker.start();
            QGraphicsSceneContextMenuEvent event(QEvent::GraphicsSceneContextMenu);
            event.setScenePos(scenePos);
            event.setScreenPos(QPoint(100, 100));
            event.setReason(QGraphicsSceneContextMenuEvent::Mouse);
            QApplication::sendEvent(m_scene, &event);
            picker.stop();
            if (!chosen)
            {
                return fail(QStringLiteral("menu: the menu did not come up at %1").arg(step));
            }
            if (wanted == tr("Trace out this area")
                && draftBlock().elementsByTagName(QStringLiteral("group")).size() != groupsBefore + 1)
            {
                return fail(QStringLiteral("menu: nothing was traced at %1").arg(step));
            }
            QCoreApplication::processEvents();
        }
        else
        {
            return fail(QStringLiteral("unknown step: %1").arg(step));
        }
    }
    return true;
}
