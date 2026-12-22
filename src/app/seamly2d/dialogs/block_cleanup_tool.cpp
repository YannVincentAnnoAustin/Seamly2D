/******************************************************************************
 *   @file   block_cleanup_tool.cpp
 **  @brief  "Clean Up Basic Block" in the draft view: a preview in red, clicks, one undo step.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#include "block_cleanup_tool.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QEvent>
#include <QGraphicsEllipseItem>
#include <QGraphicsPathItem>
#include <QGraphicsScene>
#include <QGraphicsSceneMouseEvent>
#include <QGraphicsView>
#include <QImage>
#include <QKeyEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPushButton>
#include <QTextStream>
#include <QTimer>
#include <QUndoStack>

#include "../core/application_2d.h"
#include "../ifc/xml/vabstractpattern.h"
#include "../vtools/tools/drawTools/free_block.h"
#include "../vtools/tools/drawTools/free_geometry.h"
#include "../vwidgets/global.h"
#include "block_cleanup_dialog.h"

namespace
{
/** How near a click must be to a point, line or curve, in screen pixels. */
const qreal pickRadius = 9;
/** Lines nearer than this lie on top of each other (mm). */
const qreal sameLine = 0.3;
const QColor doomed(0xff, 0x1a, 0x1a);
const qreal  overlayZ = 10000;

QPointF toUnits(const QPointF &scenePos)
{
    return QPointF(qApp->fromPixel(scenePos.x()), qApp->fromPixel(scenePos.y()));
}

QPointF toScene(const QPointF &units)
{
    return QPointF(qApp->toPixel(units.x()), qApp->toPixel(units.y()));
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
BlockCleanupTool::BlockCleanupTool(QGraphicsScene *scene, VAbstractPattern *doc, QWidget *window)
    : QObject(window)
    , m_scene(scene)
    , m_doc(doc)
    , m_window(window)
{
    // The suggestion was made for the drawing as it was.
    connect(m_doc, &VAbstractPattern::activeDraftBlockChanged, this, &BlockCleanupTool::stop);
}

//---------------------------------------------------------------------------------------------------------------------
BlockCleanupTool::~BlockCleanupTool()
{
    if (m_dialog != nullptr)
    {
        delete m_dialog.data();
    }
}

//---------------------------------------------------------------------------------------------------------------------
QDomElement BlockCleanupTool::draftBlock() const
{
    return m_doc->getDraftBlockElement(m_doc->getActiveDraftBlockName());
}

//---------------------------------------------------------------------------------------------------------------------
QString BlockCleanupTool::hint() const
{
    return tr("<b>Clean Up Basic Block:</b> What is red will be removed. Click a line, curve or point to keep it or to "
              "remove it as well. <b>Enter</b> removes, <b>Esc</b> cancels.");
}

//---------------------------------------------------------------------------------------------------------------------
bool BlockCleanupTool::start(QString *message)
{
    stop();
    const QDomElement block = draftBlock();
    const QDomElement calculation = block.firstChildElement(VAbstractPattern::TagCalculation);
    if (calculation.isNull() || !FreeBlock::isFree(calculation))
    {
        if (message != nullptr)
        {
            *message = tr("This draft block is not independent yet. Bake the measurements with "
                          "'Make everything independent' first.");
        }
        return false;
    }
    m_plan = BlockCleanup::analyse(block);
    m_active = true;
    m_scene->installEventFilter(this);
    openDialog();
    refresh();
    emit prompt(hint());
    return true;
}

//---------------------------------------------------------------------------------------------------------------------
void BlockCleanupTool::stop()
{
    if (!m_active)
    {
        return;
    }
    m_active = false;
    m_scene->removeEventFilter(this);
    clearMarks();
    if (m_dialog != nullptr)
    {
        m_dialog->disconnect(this);
        m_dialog->hide();
        m_dialog->deleteLater();
        m_dialog.clear();
    }
    m_plan = CleanupPlan();
    emit prompt(QString());
    emit stopped();
}

//---------------------------------------------------------------------------------------------------------------------
void BlockCleanupTool::openDialog()
{
    m_dialog = new BlockCleanupDialog(m_window);
    switch (m_plan.rule)
    {
        case CleanupPlan::Rule::AllDrawn:
            m_dialog->setNote(tr("The outlines of this block are not drawn with solid lines. Only invisible lines, double "
                                 "lines and loose points are marked: click the lines that should go."));
            break;
        case CleanupPlan::Rule::Solid:
            m_dialog->setNote(tr("The outlines of this block are not closed, so all solid lines stay."));
            break;
        case CleanupPlan::Rule::Outlines:
        default:
            break;
    }
    connect(m_dialog.data(), &BlockCleanupDialog::previewToggled, this, &BlockCleanupTool::refresh);
    connect(m_dialog.data(), &QDialog::accepted, this, &BlockCleanupTool::accept);
    connect(m_dialog.data(), &QDialog::rejected, this, &BlockCleanupTool::stop);
    // At the edge of the drawing, which has to be seen and clicked.
    const QList<QGraphicsView *> views = m_scene->views();
    if (!views.isEmpty())
    {
        const QWidget *paper = views.constFirst()->viewport();
        m_dialog->adjustSize();
        m_dialog->move(paper->mapToGlobal(QPoint(qMax(0, paper->width() - m_dialog->frameGeometry().width() - 20), 20)));
    }
    m_dialog->show();
}

//---------------------------------------------------------------------------------------------------------------------
bool BlockCleanupTool::eventFilter(QObject *watched, QEvent *event)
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
            if (mouse->button() == Qt::RightButton)
            {
                event->accept();
                // Not from inside the event: stopping removes this filter.
                QTimer::singleShot(0, this, &BlockCleanupTool::stop);
                return true;
            }
            if (mouse->button() != Qt::LeftButton)
            {
                return false; // the middle button moves the drawing
            }
            event->accept();
            if (event->type() == QEvent::GraphicsSceneMousePress) // a double click is one click
            {
                click(mouse->scenePos());
            }
            return true;
        }
        case QEvent::GraphicsSceneMouseRelease:
            if (static_cast<QGraphicsSceneMouseEvent *>(event)->button() != Qt::LeftButton)
            {
                return false;
            }
            event->accept();
            return true;
        case QEvent::GraphicsSceneContextMenu:
            event->accept();
            return true;
        case QEvent::KeyPress:
        {
            const int key = static_cast<QKeyEvent *>(event)->key();
            if (key == Qt::Key_Escape)
            {
                event->accept();
                QTimer::singleShot(0, this, &BlockCleanupTool::stop);
                return true;
            }
            if (key == Qt::Key_Return || key == Qt::Key_Enter)
            {
                event->accept();
                QTimer::singleShot(0, this, &BlockCleanupTool::accept);
                return true;
            }
            if (key == Qt::Key_Delete || key == Qt::Key_Backspace)
            {
                event->accept(); // nothing may change the drawing below the preview
                return true;
            }
            return false;
        }
        default:
            return false;
    }
}

//---------------------------------------------------------------------------------------------------------------------
void BlockCleanupTool::click(const QPointF &scenePos)
{
    const qreal scale = qMax(0.01, sceneScale(m_scene));
    const quint32 id = m_plan.pick(toUnits(scenePos), qApp->fromPixel(pickRadius / scale));
    if (id == 0)
    {
        emit prompt(hint());
        return;
    }
    QString message;
    if (!m_plan.toggle(id, &message))
    {
        emit prompt(message);
        return;
    }
    refresh();
    emit prompt(hint());
}

//---------------------------------------------------------------------------------------------------------------------
void BlockCleanupTool::clearMarks()
{
    qDeleteAll(m_marks);
    m_marks.clear();
}

//---------------------------------------------------------------------------------------------------------------------
/// Paints what goes and counts it.
void BlockCleanupTool::refresh()
{
    if (!m_active || m_dialog == nullptr)
    {
        return;
    }
    clearMarks();
    const bool shown = m_dialog->isPreviewShown();
    const auto add = [this](QGraphicsItem *item)
    {
        item->setZValue(overlayZ);
        item->setAcceptedMouseButtons(Qt::NoButton);
        item->setAcceptHoverEvents(false);
        m_scene->addItem(item);
        m_marks.append(item);
    };

    const qreal tolerance = sameLine * FreeGeo::unitsPerMm(draftBlock());
    QPainterPath drawn;
    QPainterPath invisible;
    const QVector<quint32> lines = m_plan.goingEdges();
    const QVector<quint32> points = m_plan.goingPoints();
    int doubles = 0;
    for (quint32 id : lines)
    {
        // A line that stays keeps its look, even with a double under it.
        const CleanupPlan::Edge edge = m_plan.edges.value(id);
        const QVector<QPolygonF> parts = m_plan.uncovered(id, tolerance);
        doubles += parts.isEmpty() && !edge.outline.isEmpty() ? 1 : 0;
        for (const QPolygonF &part : parts)
        {
            QPolygonF scene;
            scene.reserve(part.size());
            for (const QPointF &p : part)
            {
                scene << toScene(p);
            }
            (edge.drawn ? drawn : invisible).addPolygon(scene);
        }
    }
    m_dialog->setCounts(static_cast<int>(lines.size()), static_cast<int>(points.size()), doubles);
    if (!shown)
    {
        return;
    }
    QPen pen(doomed, 2);
    pen.setCosmetic(true);
    auto *solid = new QGraphicsPathItem(drawn);
    solid->setPen(pen);
    add(solid);
    pen.setWidthF(1);
    pen.setStyle(Qt::DotLine);
    auto *dotted = new QGraphicsPathItem(invisible);
    dotted->setPen(pen);
    add(dotted);
    for (quint32 id : points)
    {
        auto *ring = new QGraphicsEllipseItem(-4, -4, 8, 8);
        ring->setPen(QPen(doomed, 1.5));
        ring->setBrush(QColor(doomed.red(), doomed.green(), doomed.blue(), 70));
        ring->setFlag(QGraphicsItem::ItemIgnoresTransformations);
        ring->setPos(toScene(m_plan.points.value(id).pos));
        add(ring);
    }
}

//---------------------------------------------------------------------------------------------------------------------
void BlockCleanupTool::accept()
{
    if (!m_active)
    {
        return;
    }
    const QSet<quint32> going = m_plan.going();
    stop();
    if (!going.isEmpty())
    {
        emit accepted(going);
    }
}

//---------------------------------------------------------------------------------------------------------------------
bool BlockCleanupTool::runScript(const QString &script, QString *error)
{
    const auto fail = [error](const QString &text)
    {
        if (error != nullptr)
        {
            *error = text;
        }
        return false;
    };
    const auto blockText = [this]()
    {
        QString text;
        QTextStream stream(&text);
        draftBlock().save(stream, 0);
        return text;
    };
    const QList<QGraphicsView *> views = m_scene->views();
    if (views.isEmpty())
    {
        return fail(QStringLiteral("the draft scene has no view"));
    }
    const auto press = [this](QDialogButtonBox::StandardButton which)
    {
        const auto *box = m_dialog != nullptr ? m_dialog->findChild<QDialogButtonBox *>() : nullptr;
        QPushButton *button = box != nullptr ? box->button(which) : nullptr;
        const bool ok = button != nullptr && button->isEnabled();
        if (ok)
        {
            button->click();
        }
        return ok;
    };
    QString before;
    QString after;
    int stepsBefore = 0;
    const QStringList steps = script.split(QLatin1Char(';'), Qt::SkipEmptyParts);
    for (const QString &step : steps)
    {
        const QString what = step.section(QLatin1Char(':'), 0, 0).trimmed();
        const QString value = step.section(QLatin1Char(':'), 1).trimmed();
        QString problem;
        bool ok = true;
        if (what == QLatin1String("block"))
        {
            const QList<QComboBox *> boxes = m_window->findChildren<QComboBox *>();
            for (QComboBox *box : boxes) // the list of the draft blocks in the toolbar, as a person uses it
            {
                if (box->findText(m_doc->getActiveDraftBlockName()) != -1 && box->findText(value) != -1)
                {
                    box->setCurrentIndex(box->findText(value));
                }
            }
            ok = m_doc->getActiveDraftBlockName() == value;
        }
        else if (what == QLatin1String("start"))
        {
            before = blockText();
            stepsBefore = qApp->getUndoStack()->index();
            ok = start(&problem);
        }
        else if (what == QLatin1String("click"))
        {
            const QPointF at = toScene(QPointF(value.section(QLatin1Char(','), 0, 0).toDouble(),
                                               value.section(QLatin1Char(','), 1, 1).toDouble()));
            for (QEvent::Type type : {QEvent::GraphicsSceneMousePress, QEvent::GraphicsSceneMouseRelease})
            {
                QGraphicsSceneMouseEvent event(type);
                event.setScenePos(at);
                event.setButton(Qt::LeftButton);
                event.setButtons(type == QEvent::GraphicsSceneMousePress ? Qt::LeftButton : Qt::NoButton);
                QApplication::sendEvent(m_scene, &event);
            }
        }
        else if (what == QLatin1String("key"))
        {
            QKeyEvent event(QEvent::KeyPress, value == QLatin1String("enter") ? Qt::Key_Return : Qt::Key_Escape,
                            Qt::NoModifier);
            QApplication::sendEvent(m_scene, &event);
        }
        else if (what == QLatin1String("ok"))
        {
            ok = press(QDialogButtonBox::Ok);
        }
        else if (what == QLatin1String("cancel"))
        {
            ok = press(QDialogButtonBox::Cancel);
        }
        else if (what == QLatin1String("preview"))
        {
            auto *box = m_dialog != nullptr ? m_dialog->findChild<QCheckBox *>(QStringLiteral("preview")) : nullptr;
            ok = box != nullptr;
            if (ok)
            {
                box->setChecked(value == QLatin1String("on"));
                ok = m_marks.isEmpty() == (value != QLatin1String("on"));
            }
        }
        else if (what == QLatin1String("undo"))
        {
            after = blockText();
            qApp->getUndoStack()->undo();
            QCoreApplication::processEvents();
            ok = blockText() == before && before != after && qApp->getUndoStack()->index() == stepsBefore;
        }
        else if (what == QLatin1String("redo"))
        {
            qApp->getUndoStack()->redo();
            QCoreApplication::processEvents();
            ok = blockText() == after;
        }
        else if (what == QLatin1String("same"))
        {
            ok = blockText() == before && qApp->getUndoStack()->index() == stepsBefore;
        }
        else if (what == QLatin1String("counts"))
        {
            problem = QStringLiteral("%1,%2").arg(m_plan.goingEdges().size()).arg(m_plan.goingPoints().size());
            ok = problem == value;
        }
        else if (what == QLatin1String("stays") || what == QLatin1String("goes"))
        {
            ok = m_plan.going().contains(value.toUInt()) == (what == QLatin1String("goes"));
        }
        else if (what == QLatin1String("off"))
        {
            ok = !m_active && m_dialog == nullptr && m_marks.isEmpty();
        }
        else if (what == QLatin1String("shot"))
        {
            const QRectF area = m_scene->itemsBoundingRect();
            const qreal zoom = 1800.0 / qMax(1.0, qMax(area.width(), area.height()));
            QImage image((area.size() * zoom).toSize(), QImage::Format_RGB32);
            image.fill(Qt::white);
            QPainter painter(&image);
            painter.setRenderHint(QPainter::Antialiasing);
            m_scene->render(&painter, QRectF(image.rect()), area);
            painter.end();
            ok = image.save(value);
        }
        else if (what == QLatin1String("window"))
        {
            ok = m_dialog != nullptr && m_dialog->grab().save(value);
        }
        else
        {
            return fail(QStringLiteral("unknown step: %1").arg(step));
        }
        QCoreApplication::processEvents();
        if (!ok)
        {
            return fail(QStringLiteral("failed: %1 (%2)").arg(step, problem));
        }
    }
    return true;
}
