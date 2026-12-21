/******************************************************************************
 *   @file   pivot_cut_overlay.cpp
 **  @brief  Preview of "Cut and Pivot" in the draft view.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#include "pivot_cut_overlay.h"

#include <QBrush>
#include <QFont>
#include <QGraphicsEllipseItem>
#include <QGraphicsLineItem>
#include <QGraphicsPathItem>
#include <QGraphicsScene>
#include <QGraphicsSimpleTextItem>
#include <QPainterPath>
#include <QPen>

#include "../../../vwidgets/global.h"

namespace
{
const QColor accent(0xff, 0x2e, 0x7e);
const QColor scissors(0xd0, 0x1c, 0x1c);
const QColor choice(0x00, 0x8c, 0xff);
const qreal  overlayZ = 10000;

QRectF around(const QPointF &center, qreal radius)
{
    return QRectF(center.x() - radius, center.y() - radius, 2 * radius, 2 * radius);
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
PivotCutOverlay::PivotCutOverlay(QGraphicsScene *scene)
    : m_scene(scene)
    , m_pivot(new QGraphicsEllipseItem())
    , m_cutPoint(new QGraphicsEllipseItem())
    , m_cut(new QGraphicsLineItem())
    , m_opened(new QGraphicsLineItem())
    , m_rotated(new QGraphicsPathItem())
    , m_chosen(new QGraphicsPathItem())
{
    QPen mark(accent, 1.5);
    mark.setCosmetic(true);
    m_pivot->setPen(mark);
    m_pivot->setBrush(QColor(accent.red(), accent.green(), accent.blue(), 80));
    QPen cutMark(scissors, 1.5);
    cutMark.setCosmetic(true);
    m_cutPoint->setPen(cutMark);
    m_cutPoint->setBrush(Qt::NoBrush);

    QPen cut(scissors, 1.5, Qt::DashLine);
    cut.setCosmetic(true);
    m_cut->setPen(cut);
    m_opened->setPen(cut);

    QPen rotated(accent, 2);
    rotated.setCosmetic(true);
    m_rotated->setPen(rotated);
    m_rotated->setBrush(Qt::NoBrush);

    QPen chosen(choice, 4);
    chosen.setCosmetic(true);
    m_chosen->setPen(chosen);
    m_chosen->setBrush(Qt::NoBrush);

    for (QGraphicsItem *item : {static_cast<QGraphicsItem *>(m_pivot), static_cast<QGraphicsItem *>(m_cutPoint),
                                static_cast<QGraphicsItem *>(m_cut), static_cast<QGraphicsItem *>(m_opened),
                                static_cast<QGraphicsItem *>(m_rotated), static_cast<QGraphicsItem *>(m_chosen)})
    {
        item->setZValue(overlayZ);
        item->setAcceptedMouseButtons(Qt::NoButton);
        item->setAcceptHoverEvents(false);
        item->setVisible(false);
        m_scene->addItem(item);
    }
}

//---------------------------------------------------------------------------------------------------------------------
PivotCutOverlay::~PivotCutOverlay()
{
    delete m_pivot;
    delete m_cutPoint;
    delete m_cut;
    delete m_opened;
    delete m_rotated;
    delete m_chosen;
    qDeleteAll(m_numbers);
}

//---------------------------------------------------------------------------------------------------------------------
void PivotCutOverlay::setMarks(bool hasPivot, const QPointF &pivot, bool hasCut, const QPointF &cut)
{
    const qreal scale = qMax(0.01, sceneScale(m_scene));
    m_pivot->setVisible(hasPivot);
    m_cutPoint->setVisible(hasCut);
    m_cut->setVisible(hasPivot && hasCut);
    if (hasPivot)
    {
        m_pivot->setRect(around(pivot, 6.0 / scale));
    }
    if (hasCut)
    {
        m_cutPoint->setRect(around(cut, 5.0 / scale));
        m_cut->setLine(QLineF(pivot, cut));
    }
}

//---------------------------------------------------------------------------------------------------------------------
void PivotCutOverlay::setPreview(const QVector<QPolygonF> &rotated, const QLineF &opened)
{
    QPainterPath path;
    for (const QPolygonF &line : rotated)
    {
        path.addPolygon(line);
    }
    m_rotated->setPath(path);
    m_rotated->setVisible(!rotated.isEmpty());
    m_opened->setLine(opened);
    m_opened->setVisible(opened.length() > 0);
}

//---------------------------------------------------------------------------------------------------------------------
void PivotCutOverlay::clearPreview()
{
    m_rotated->setVisible(false);
    m_opened->setVisible(false);
}

//---------------------------------------------------------------------------------------------------------------------
void PivotCutOverlay::setChosen(const QVector<QPair<QPolygonF, QPointF>> &chosen)
{
    qDeleteAll(m_numbers);
    m_numbers.clear();
    QPainterPath path;
    for (const QPair<QPolygonF, QPointF> &line : chosen)
    {
        path.addPolygon(line.first);
        auto *number = new QGraphicsSimpleTextItem(QString::number(m_numbers.size() + 1));
        QFont font = number->font();
        font.setPointSize(14);
        font.setBold(true);
        number->setFont(font);
        number->setBrush(choice);
        number->setPos(line.second);
        number->setFlag(QGraphicsItem::ItemIgnoresTransformations);
        number->setAcceptedMouseButtons(Qt::NoButton);
        number->setZValue(overlayZ);
        m_scene->addItem(number);
        m_numbers.append(number);
    }
    m_chosen->setPath(path);
    m_chosen->setVisible(!chosen.isEmpty());
}
