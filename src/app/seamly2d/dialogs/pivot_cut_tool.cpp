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

#include <QApplication>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QEvent>
#include <QGraphicsScene>
#include <QGraphicsSceneMouseEvent>
#include <QGraphicsView>
#include <QImage>
#include <QKeyEvent>
#include <QPainter>
#include <QPushButton>
#include <QTextStream>
#include <QTimer>
#include <QUndoStack>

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
    m_clicks.setChooseLines(qApp->Settings()->value(chooseLinesKey(), false).toBool());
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
            event->accept();
            if (event->type() == QEvent::GraphicsSceneMouseDoubleClick
                && m_clicks.step() == PivotCutClicks::Step::Choose)
            {
                return true; // the first click chose the line; the second of a double click must not take it out
            }
            press(mouse->scenePos());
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
        {
            auto *key = static_cast<QKeyEvent *>(event);
            if (key->key() == Qt::Key_Escape)
            {
                event->accept();
                QTimer::singleShot(0, this, &PivotCutTool::stop);
                return true;
            }
            const bool choosing = m_clicks.step() == PivotCutClicks::Step::Choose;
            if ((key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) && choosing)
            {
                event->accept();
                finishChoice();
                return true;
            }
            if (key->key() == Qt::Key_Backspace && m_clicks.chooseLines()
                && (choosing || m_clicks.step() == PivotCutClicks::Step::Adjust))
            {
                event->accept();
                back();
                return true;
            }
            // Nothing is deleted in the middle of a cut.
            return key->key() == Qt::Key_Backspace || key->key() == Qt::Key_Delete;
        }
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
    const bool choosing = m_clicks.step() == PivotCutClicks::Step::Choose;
    const PivotCutPick pick = PivotCut::pick(calculation(), pos, qApp->fromPixel(pickRadius / scale),
                                             choosing ? PivotCut::Pick::Lines : PivotCut::Pick::Any);
    QString message;
    if (!m_clicks.click(calculation(), pick, &message))
    {
        emit prompt(message);
        return;
    }
    updateMarks();
    showStep();
}

//---------------------------------------------------------------------------------------------------------------------
/// Brings the status bar, the window and the drawing to the step the clicks have reached.
void PivotCutTool::showStep()
{
    using Step = PivotCutClicks::Step;
    const Step step = m_clicks.step();
    QString text = m_clicks.prompt();
    if (step == Step::Side)
    {
        text += QLatin1Char(' ') + tr("Or switch on 'Choose the lines yourself' in the window.");
    }
    else if (step == Step::Adjust && m_clicks.chooseLines())
    {
        text += QLatin1Char(' ') + tr("Backspace goes back to choosing the lines.");
    }
    emit prompt(text);
    if (step == Step::Pivot || step == Step::Cut)
    {
        return;
    }
    if (m_dialog == nullptr)
    {
        openDialog();
    }
    showChosen();
    m_dialog->setChooseLines(m_clicks.chooseLines());
    if (step == Step::Adjust)
    {
        m_info = PivotCut::analyse(calculation(), m_clicks.request());
        m_dialog->setHint(QString());
        m_dialog->setPhase(PivotCutDialog::Phase::Adjust);
        m_dialog->setDart(m_info.otherLeg != 0);
        m_dialog->raise();
        m_dialog->activateWindow(); // Enter makes the cut from here on
        refresh();
        return;
    }
    m_angle = 0;
    m_hasDragAngle = false;
    m_info = PivotCutInfo();
    m_overlay->clearPreview();
    m_dialog->setPhase(step == Step::Choose ? PivotCutDialog::Phase::Choose : PivotCutDialog::Phase::Side);
    m_dialog->setHint(step == Step::Choose
                          ? tr("%n line(s) chosen. OK or Enter when the part is complete.", "",
                               static_cast<int>(m_clicks.chosen().size()))
                          : QString());
}

//---------------------------------------------------------------------------------------------------------------------
void PivotCutTool::setChooseLines(bool on)
{
    qApp->Settings()->setValue(chooseLinesKey(), on);
    m_clicks.setChooseLines(on);
    showStep();
}

//---------------------------------------------------------------------------------------------------------------------
void PivotCutTool::finishChoice()
{
    QString message;
    if (m_clicks.finish(calculation(), &message))
    {
        showStep();
        return;
    }
    emit prompt(message);
    if (m_dialog != nullptr)
    {
        m_dialog->setHint(message);
    }
}

//---------------------------------------------------------------------------------------------------------------------
void PivotCutTool::back()
{
    if (m_clicks.back())
    {
        showStep();
    }
}

//---------------------------------------------------------------------------------------------------------------------
/// Colours the chosen lines while they are being chosen.
void PivotCutTool::showChosen()
{
    QVector<QPair<QPolygonF, QPointF>> lines;
    if (m_clicks.step() == PivotCutClicks::Step::Choose)
    {
        PivotCutRequest request = m_clicks.request();
        request.edges = m_clicks.chosen();
        const QVector<QPolygonF> outlines = PivotCut::chosenOutlines(calculation(), request);
        for (int i = 0; i < outlines.size(); ++i)
        {
            QPolygonF scene;
            for (const QPointF &p : outlines.at(i))
            {
                scene << toScene(p);
            }
            lines.append({scene, toScene(request.edges.at(i).pos)});
        }
    }
    m_overlay->setChosen(lines);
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
                        step != PivotCutClicks::Step::Pivot && step != PivotCutClicks::Step::Cut,
                        toScene(m_clicks.cutPos()));
}

//---------------------------------------------------------------------------------------------------------------------
void PivotCutTool::openDialog()
{
    const Unit unit = qApp->patternUnit();
    const int decimals = unit == Unit::Mm ? 1 : (unit == Unit::Inch ? 3 : 2);
    m_dialog = new PivotCutDialog(QLatin1Char(' ') + UnitsToStr(unit, true), decimals, m_window);
    m_dialog->setNewStep(qApp->Settings()->value(autoNewStepKey(), false).toBool());
    connect(m_dialog.data(), &PivotCutDialog::changed, this, &PivotCutTool::refresh);
    connect(m_dialog.data(), &PivotCutDialog::chooseLinesToggled, this, &PivotCutTool::setChooseLines);
    connect(m_dialog.data(), &PivotCutDialog::choiceFinished, this, &PivotCutTool::finishChoice);
    connect(m_dialog.data(), &PivotCutDialog::backPressed, this, &PivotCutTool::back);
    connect(m_dialog.data(), &QDialog::accepted, this, &PivotCutTool::accept);
    connect(m_dialog.data(), &QDialog::rejected, this, &PivotCutTool::stop);
    // The user still has to click in the drawing: the window stays out of its middle, and the keys stay with it.
    m_dialog->setAttribute(Qt::WA_ShowWithoutActivating);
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
    if (m_dialog == nullptr || m_overlay.isNull() || m_clicks.step() != PivotCutClicks::Step::Adjust)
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

//---------------------------------------------------------------------------------------------------------------------
bool PivotCutTool::runScript(const QString &script, QString *error)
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
    QString before;
    QString after;
    const QStringList steps = script.split(QLatin1Char(';'), Qt::SkipEmptyParts);
    for (const QString &step : steps)
    {
        const QString what = step.section(QLatin1Char(':'), 0, 0).trimmed();
        const QString value = step.section(QLatin1Char(':'), 1).trimmed();
        bool ok = true;
        if (what == QLatin1String("block"))
        {
            ok = m_doc->getActiveDraftBlockName() == value;
        }
        else if (what == QLatin1String("start"))
        {
            QString message;
            if (!start(&message))
            {
                return fail(message);
            }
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
            const int key = value == QLatin1String("enter")       ? Qt::Key_Return
                            : value == QLatin1String("backspace") ? Qt::Key_Backspace
                            : value == QLatin1String("esc")       ? Qt::Key_Escape
                                                                  : 0;
            ok = key != 0;
            QKeyEvent event(QEvent::KeyPress, key, Qt::NoModifier);
            QApplication::sendEvent(views.constFirst(), &event);
        }
        else if (what == QLatin1String("choose") || what == QLatin1String("newstep"))
        {
            ok = m_dialog != nullptr && m_dialog->isVisible();
            if (ok)
            {
                auto *box = m_dialog->findChild<QCheckBox *>(what == QLatin1String("choose")
                                                                 ? QStringLiteral("chooseLines")
                                                                 : QStringLiteral("newStep"));
                ok = box != nullptr && box->isEnabled();
                if (ok && box->isChecked() != (value == QLatin1String("on")))
                {
                    box->click();
                }
            }
        }
        else if (what == QLatin1String("set"))
        {
            const QString field = value.section(QLatin1Char('='), 0, 0);
            const double number = value.section(QLatin1Char('='), 1).toDouble();
            ok = m_dialog != nullptr && m_clicks.step() == PivotCutClicks::Step::Adjust;
            if (ok && field == QLatin1String("close"))
            {
                m_dialog->setMode(PivotCutDialog::Mode::Close);
                ok = m_dialog->mode() == PivotCutDialog::Mode::Close;
            }
            else if (ok)
            {
                auto *box = m_dialog->findChild<QDoubleSpinBox *>(field);
                ok = box != nullptr && box->isEnabled();
                if (ok)
                {
                    box->setValue(number);
                }
            }
        }
        else if (what == QLatin1String("ok"))
        {
            QPushButton *button = nullptr;
            if (m_dialog != nullptr)
            {
                if (const auto *box = m_dialog->findChild<QDialogButtonBox *>())
                {
                    button = box->button(QDialogButtonBox::Ok);
                }
            }
            ok = button != nullptr && button->isEnabled();
            if (ok)
            {
                before = blockText();
                button->click();
            }
        }
        else if (what == QLatin1String("undo") || what == QLatin1String("redo"))
        {
            const bool undo = what == QLatin1String("undo");
            after = undo ? blockText() : after;
            if (undo)
            {
                qApp->getUndoStack()->undo();
            }
            else
            {
                qApp->getUndoStack()->redo();
            }
            QCoreApplication::processEvents();
            ok = blockText() == (undo ? before : after) && before != after;
        }
        else if (what == QLatin1String("chosen"))
        {
            ok = m_clicks.chosen().size() == value.toInt();
        }
        else if (what == QLatin1String("step"))
        {
            QString now = QStringLiteral("off");
            if (m_active)
            {
                switch (m_clicks.step())
                {
                    case PivotCutClicks::Step::Pivot:  now = QStringLiteral("pivot"); break;
                    case PivotCutClicks::Step::Cut:    now = QStringLiteral("cut"); break;
                    case PivotCutClicks::Step::Side:   now = QStringLiteral("side"); break;
                    case PivotCutClicks::Step::Choose: now = QStringLiteral("choose"); break;
                    case PivotCutClicks::Step::Adjust:
                    default:                           now = QStringLiteral("adjust"); break;
                }
            }
            if (now != value)
            {
                return fail(QStringLiteral("%1: the tool is at \"%2\" (%3)").arg(step, now, m_dialog != nullptr
                                                                                 ? m_dialog->hint() : QString()));
            }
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
            return fail(QStringLiteral("failed: %1").arg(step));
        }
    }
    return true;
}
