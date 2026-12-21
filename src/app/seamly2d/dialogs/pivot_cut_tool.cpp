/******************************************************************************
 *   @file   pivot_cut_tool.cpp
 **  @brief  "Cut and Pivot" in the draft view: three clicks, a window for the rotation, a preview.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#include "pivot_cut_tool.h"

#include <QEvent>
#include <QGraphicsScene>
#include <QGraphicsSceneMouseEvent>
#include <QGraphicsView>
#include <QKeyEvent>
#include <QTimer>

#include "../core/application_2d.h"
#include "../ifc/xml/vabstractpattern.h"
#include "../vmisc/def.h"
#include "../vmisc/vcommonsettings.h"
#include "../vtools/tools/drawTools/free_block.h"
#include "../vtools/tools/drawTools/pivot_cut_overlay.h"
#include "../vwidgets/global.h"
#include "pivot_cut_dialog.h"

namespace
{
/** How near a click must be to a point, line or curve, in screen pixels. */
const qreal pickRadius = 9;
/** Less movement than this between press and release is a click, not a drag (screen pixels). */
const qreal dragStart = 4;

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
PivotCutTool::PivotCutTool(QGraphicsScene *scene, VAbstractPattern *doc, QWidget *window)
    : QObject(window)
    , m_scene(scene)
    , m_doc(doc)
    , m_window(window)
{}

//---------------------------------------------------------------------------------------------------------------------
PivotCutTool::~PivotCutTool()
{
    if (m_dialog != nullptr)
    {
        delete m_dialog.data();
    }
}

//---------------------------------------------------------------------------------------------------------------------
PivotCutDialog *PivotCutTool::dialog() const
{
    return m_dialog.data();
}

//---------------------------------------------------------------------------------------------------------------------
QDomElement PivotCutTool::draftBlock() const
{
    return m_doc->getDraftBlockElement(m_doc->getActiveDraftBlockName());
}

//---------------------------------------------------------------------------------------------------------------------
QDomElement PivotCutTool::calculation() const
{
    return draftBlock().firstChildElement(VAbstractPattern::TagCalculation);
}

//---------------------------------------------------------------------------------------------------------------------
bool PivotCutTool::start(QString *message)
{
    stop();
    const QDomElement calc = calculation();
    if (calc.isNull() || !FreeBlock::isFree(calc))
    {
        if (message != nullptr)
        {
            *message = tr("This draft block is not independent yet. Bake the measurements with "
                          "'Make everything independent' first.");
        }
        return false;
    }
    m_active = true;
    m_clicks.reset();
    m_angle = 0;
    m_hasDragAngle = false;
    m_dragging = false;
    m_overlay.reset(new PivotCutOverlay(m_scene));
    m_scene->installEventFilter(this);
    for (QGraphicsView *view : m_scene->views())
    {
        view->viewport()->setCursor(Qt::CrossCursor);
    }
    emit prompt(m_clicks.prompt());
    return true;
}

//---------------------------------------------------------------------------------------------------------------------
void PivotCutTool::stop()
{
    if (!m_active)
    {
        return;
    }
    m_active = false;
    m_dragging = false;
    m_scene->removeEventFilter(this);
    for (QGraphicsView *view : m_scene->views())
    {
        view->viewport()->unsetCursor();
    }
    m_overlay.reset();
    if (m_dialog != nullptr)
    {
        m_dialog->disconnect(this);
        m_dialog->hide();
        m_dialog->deleteLater();
        m_dialog.clear();
    }
    m_clicks.reset();
    emit prompt(QString());
    emit stopped();
}

//---------------------------------------------------------------------------------------------------------------------
bool PivotCutTool::eventFilter(QObject *watched, QEvent *event)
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
                QTimer::singleShot(0, this, &PivotCutTool::stop);
                return true;
            }
            if (mouse->button() != Qt::LeftButton)
            {
                return false; // the middle button moves the drawing
            }
            press(mouse->scenePos());
            event->accept();
            return true;
        }
        case QEvent::GraphicsSceneMouseMove:
        {
            if (!m_dragging)
            {
                return false;
            }
            auto *mouse = static_cast<QGraphicsSceneMouseEvent *>(event);
            drag(mouse->scenePos(), !(mouse->modifiers() & Qt::AltModifier));
            event->accept();
            return true;
        }
        case QEvent::GraphicsSceneMouseRelease:
        {
            auto *mouse = static_cast<QGraphicsSceneMouseEvent *>(event);
            if (mouse->button() != Qt::LeftButton)
            {
                return false;
            }
            release();
            event->accept();
            return true;
        }
        case QEvent::GraphicsSceneContextMenu:
            event->accept();
            return true;
        case QEvent::KeyPress:
            if (static_cast<QKeyEvent *>(event)->key() == Qt::Key_Escape)
            {
                event->accept();
                QTimer::singleShot(0, this, &PivotCutTool::stop);
                return true;
            }
            return false;
        default:
            return false;
    }
}

//---------------------------------------------------------------------------------------------------------------------
void PivotCutTool::click(const QPointF &scenePos)
{
    if (m_active)
    {
        press(scenePos);
        release();
    }
}

//---------------------------------------------------------------------------------------------------------------------
void PivotCutTool::press(const QPointF &scenePos)
{
    const QPointF pos = toUnits(scenePos);
    if (m_clicks.step() == PivotCutClicks::Step::Adjust)
    {
        // The three clicks are done: a press starts turning the part by hand.
        m_dragging = true;
        m_moved = false;
        m_pressPos = pos;
        m_angleAtPress = m_angle;
        return;
    }
    const qreal scale = qMax(0.01, sceneScale(m_scene));
    const PivotCutPick pick = PivotCut::pick(calculation(), pos, qApp->fromPixel(pickRadius / scale));
    QString message;
    if (!m_clicks.click(calculation(), pick, &message))
    {
        emit prompt(message);
        return;
    }
    updateMarks();
    emit prompt(m_clicks.prompt());
    if (m_clicks.step() == PivotCutClicks::Step::Adjust)
    {
        openDialog();
    }
}

//---------------------------------------------------------------------------------------------------------------------
void PivotCutTool::drag(const QPointF &scenePos, bool snap)
{
    const QPointF pos = toUnits(scenePos);
    const qreal scale = qMax(0.01, sceneScale(m_scene));
    if (!m_moved && QLineF(toScene(m_pressPos), scenePos).length() * scale < dragStart)
    {
        return;
    }
    m_moved = true;
    if (m_dialog == nullptr)
    {
        return;
    }
    m_dragAngle = PivotCutClicks::dragAngle(m_clicks.pivotPos(), m_pressPos, pos, m_angleAtPress, m_info.snapAngles,
                                            snap);
    m_hasDragAngle = true;
    if (m_info.otherLeg != 0 && qAbs(m_dragAngle - m_info.closingAngle) < 1e-9)
    {
        m_dialog->setMode(PivotCutDialog::Mode::Close); // caught on "dart closed"
        refresh();
    }
    else
    {
        m_dialog->setAngleFromDrag(m_dragAngle);
    }
}

//---------------------------------------------------------------------------------------------------------------------
void PivotCutTool::release()
{
    if (!m_dragging)
    {
        return;
    }
    m_dragging = false;
    if (!m_moved && m_dialog != nullptr && m_info.otherLeg != 0)
    {
        // A plain click on the drawing closes the dart.
        m_dialog->setMode(PivotCutDialog::Mode::Close);
        refresh();
    }
}

//---------------------------------------------------------------------------------------------------------------------
void PivotCutTool::updateMarks()
{
    if (m_overlay.isNull())
    {
        return;
    }
    const PivotCutClicks::Step step = m_clicks.step();
    m_overlay->setMarks(step != PivotCutClicks::Step::Pivot, toScene(m_clicks.pivotPos()),
                        step == PivotCutClicks::Step::Side || step == PivotCutClicks::Step::Adjust,
                        toScene(m_clicks.cutPos()));
}

//---------------------------------------------------------------------------------------------------------------------
void PivotCutTool::openDialog()
{
    m_info = PivotCut::analyse(calculation(), m_clicks.request());
    const Unit unit = qApp->patternUnit();
    const int decimals = unit == Unit::Mm ? 1 : (unit == Unit::Inch ? 3 : 2);
    m_dialog = new PivotCutDialog(QLatin1Char(' ') + UnitsToStr(unit, true), decimals, m_window);
    m_dialog->setDart(m_info.otherLeg != 0);
    m_dialog->setNewStep(qApp->Settings()->value(autoNewStepKey(), false).toBool());
    connect(m_dialog.data(), &PivotCutDialog::changed, this, &PivotCutTool::refresh);
    connect(m_dialog.data(), &QDialog::accepted, this, &PivotCutTool::accept);
    connect(m_dialog.data(), &QDialog::rejected, this, &PivotCutTool::stop);
    m_dialog->show();
    refresh();
}

//---------------------------------------------------------------------------------------------------------------------
PivotCutRequest PivotCutTool::request() const
{
    PivotCutRequest request = m_clicks.request();
    request.angle = m_angle;
    request.keepOldPosition = m_dialog == nullptr || m_dialog->keepOldPosition();
    return request;
}

//---------------------------------------------------------------------------------------------------------------------
void PivotCutTool::refresh()
{
    if (m_dialog == nullptr || m_overlay.isNull())
    {
        return;
    }
    const QDomElement calc = calculation();
    const PivotCutRequest base = m_clicks.request();
    switch (m_dialog->mode())
    {
        case PivotCutDialog::Mode::Close:
            m_angle = m_info.closingAngle;
            break;
        case PivotCutDialog::Mode::Percent:
            m_angle = m_info.closingAngle * m_dialog->percent() / 100.0;
            break;
        case PivotCutDialog::Mode::Opening:
            m_angle = PivotCut::angleForOpening(calc, base, m_dialog->opening());
            break;
        case PivotCutDialog::Mode::Angle:
        default:
            // The window shows two decimals; a drag that caught on a line keeps its exact angle.
            m_angle = m_hasDragAngle && qAbs(m_dialog->angle() - m_dragAngle) < 0.006 ? m_dragAngle : m_dialog->angle();
            break;
    }
    const qreal percent = qAbs(m_info.closingAngle) > 1e-9 ? m_angle / m_info.closingAngle * 100.0 : 0;
    m_dialog->showRotation(m_angle, PivotCut::openingForAngle(calc, base, m_angle), percent);

    const PivotCutPreview preview = PivotCut::preview(draftBlock(), request());
    if (!preview.valid)
    {
        m_overlay->clearPreview();
        return;
    }
    QVector<QPolygonF> rotated;
    rotated.reserve(preview.rotated.size());
    for (const QPolygonF &line : preview.rotated)
    {
        QPolygonF scene;
        scene.reserve(line.size());
        for (const QPointF &p : line)
        {
            scene << toScene(p);
        }
        rotated.append(scene);
    }
    m_overlay->setPreview(rotated, QLineF(toScene(preview.opened.p1()), toScene(preview.opened.p2())));
}

//---------------------------------------------------------------------------------------------------------------------
void PivotCutTool::accept()
{
    if (m_dialog == nullptr)
    {
        return;
    }
    refresh();
    const PivotCutRequest cut = request();
    const bool newStep = m_dialog->newStep();
    qApp->Settings()->setValue(autoNewStepKey(), newStep);
    stop();
    emit accepted(cut, newStep);
}
