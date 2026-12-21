/**************************************************************************
 **  @file   hover_label.h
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

#ifndef HOVER_LABEL_H
#define HOVER_LABEL_H

#include <QPointF>
#include <QString>

class QGraphicsScene;
class QGraphicsSimpleTextItem;
class QGraphicsRectItem;

class HoverLabel
{
public:
    HoverLabel() = default;
    ~HoverLabel();

    void show(QGraphicsScene *scene, const QPointF &scenePos, const QString &text);
    void hide();

private:
    Q_DISABLE_COPY(HoverLabel)
    class Box;
    friend class Box;
    QGraphicsScene          *m_scene{nullptr};
    Box                     *m_box{nullptr};
    QGraphicsSimpleTextItem *m_text{nullptr};

    void destroy();
};

#endif // HOVER_LABEL_H
