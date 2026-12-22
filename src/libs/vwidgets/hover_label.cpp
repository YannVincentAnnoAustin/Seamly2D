/**************************************************************************
 **  @file   hover_label.cpp
 **  @brief  Small label next to the cursor naming the object under it (Illustrator-like smart guide label).
 **
 **  This source code is part of the Seamly2D project, a pattern making
 **  program to create and model patterns of clothing.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 **************************************************************************/

#include "hover_label.h"

#include <QBrush>
#include <QFont>
#include <QGraphicsRectItem>
#include <QGraphicsScene>
#include <QGraphicsSimpleTextItem>
#include <QPen>

//---------------------------------------------------------------------------------------------------------------------
/** The scene may delete the box itself (QGraphicsScene::clear() when the pattern is rebuilt). The box then tells
 *  its label, so the label never touches a deleted item. */
class HoverLabel::Box : public QGraphicsRectItem
{
public:
    explicit Box(HoverLabel *owner) : m_owner(owner) {}
    ~Box() override
    {
        if (m_owner != nullptr)
        {
            m_owner->m_box = nullptr;
            m_owner->m_text = nullptr;
        }
    }
    HoverLabel *m_owner;
};

//---------------------------------------------------------------------------------------------------------------------
HoverLabel::~HoverLabel()
{
    destroy();
}

//---------------------------------------------------------------------------------------------------------------------
void HoverLabel::show(QGraphicsScene *scene, const QPointF &scenePos, const QString &text)
{
    if (scene == nullptr || text.isEmpty())
    {
        hide();
        return;
    }
    if (m_scene != scene)
    {
        destroy();
        m_scene = scene;
    }
    if (m_box == nullptr)
    {
        m_box = new Box(this);
        m_box->setFlag(QGraphicsItem::ItemIgnoresTransformations, true);
        m_box->setPen(QPen(QColor(255, 0, 170)));
        m_box->setBrush(QColor(255, 255, 255, 230));
        m_box->setZValue(10001);
        m_box->setAcceptedMouseButtons(Qt::NoButton);
        m_text = new QGraphicsSimpleTextItem(m_box);
        m_text->setAcceptedMouseButtons(Qt::NoButton); // not disabled: a disabled item swallows the right click
        QFont font = m_text->font();
        font.setPointSizeF(9);
        m_text->setFont(font);
        m_text->setBrush(QColor(255, 0, 170));
        scene->addItem(m_box);
    }
    m_text->setText(text);
    const QRectF bounds = m_text->boundingRect();
    m_text->setPos(4, 2);
    m_box->setRect(0, 0, bounds.width() + 8, bounds.height() + 4);
    m_box->setPos(scenePos);
    // Offset in screen pixels: the box ignores the zoom.
    m_box->setTransform(QTransform::fromTranslate(14, 14));
    m_box->show();
}

//---------------------------------------------------------------------------------------------------------------------
void HoverLabel::hide()
{
    if (m_box != nullptr)
    {
        m_box->hide();
    }
}

//---------------------------------------------------------------------------------------------------------------------
void HoverLabel::destroy()
{
    if (m_box != nullptr)
    {
        Box *box = m_box;
        box->m_owner = nullptr;
        if (box->scene() != nullptr)
        {
            box->scene()->removeItem(box);
        }
        delete box;
    }
    m_box = nullptr;
    m_text = nullptr;
}
