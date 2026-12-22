/***************************************************************************
 **  @file   area_selection.h
 **
 **  @brief  Select everything on and inside a closed shape with one click (Option+click in operation tools).
 **
 **
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 **
 **  Seamly2D is distributed in the hope that it will be useful,
 **  but WITHOUT ANY WARRANTY; without even the implied warranty of
 **  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 **  GNU General Public License for more details.
 **
 **  You should have received a copy of the GNU General Public License
 **  along with Seamly2D. If not, see <http://www.gnu.org/licenses/>.
 **************************************************************************/

#ifndef AREA_SELECTION_H
#define AREA_SELECTION_H

#include <QCoreApplication>
#include <QImage>
#include <QList>
#include <QMap>
#include <QPointF>
#include <QPolygonF>
#include <QRectF>
#include <QString>
#include <QStringList>
#include <QVector>

class QGraphicsItem;
class QGraphicsScene;
class VContainer;

/** @brief AreaNode one object of a shape's border, in the order of a pattern piece main path. */
struct AreaNode
{
    quint32 id{0};
    bool    isCurve{false};
    bool    reverse{false};
};

/**
 * @brief AreaBorderItem a point or curve on a shape's border with its position along the outline.
 *
 * The outline is a closed loop of @c contourLength steps. A point has startIndex == endIndex. A curve has the index
 * of its first and of its last point.
 */
struct AreaBorderItem
{
    quint32 id{0};
    bool    isCurve{false};
    int     startIndex{0};
    int     endIndex{0};
};

/**
 * @brief orderOutline sort border objects clockwise along the outline.
 *
 * A curve is reversed when its last point comes before its first point going around (the shorter way decides, so a
 * curve across the outline's start is not reversed by mistake). A point between a curve's ends is dropped, the
 * curve already covers it.
 */
QVector<AreaNode> orderOutline(const QVector<AreaBorderItem> &items, int contourLength);

/**
 * @brief The AreaSelection class finds the closed shape around a click.
 *
 * The visible lines and curves of the active draft block are drawn into an image and the area around the click is
 * flood filled. Points and curves on the border of that area or inside it are the result. Drawing instead of
 * building a graph of the lines means crossing lines and curves that end on a line work without extra rules.
 */
class AreaSelection
{
    Q_DECLARE_TR_FUNCTIONS(AreaSelection)

public:
    /** @p borderWeights: line weights (mm, as in the pattern file) that count as border. Empty = all lines. */
    AreaSelection(QGraphicsScene *scene, const VContainer *data, const QString &draftBlock,
                  const QStringList &borderWeights);

    static QStringList borderWeights();
    static void        setBorderWeights(const QStringList &weights);

    /** @brief weightsInBlock visible lines and curves of @p draftBlock per line weight. */
    static QMap<QString, int> weightsInBlock(QGraphicsScene *scene, const VContainer *data, const QString &draftBlock);

    /** @brief find the area around @p scenePos. False if the click is not inside a closed shape. */
    bool                   find(const QPointF &scenePos);
    bool                   contains(const QPointF &scenePos) const;
    QList<QGraphicsItem *> items() const;
    QImage                 highlight(const QColor &color) const;

    /** @brief outline points and curves on the border of the found area, clockwise, for a pattern piece. */
    QVector<AreaNode>      outline() const;
    QRectF                 highlightRect() const;

    /** @brief contour the border of the found area in scene coordinates, clockwise, one point per image pixel. */
    QPolygonF              contour() const;
    /** @brief pixelSize the size of an image pixel in scene units: how exact contour() is. */
    qreal                  pixelSize() const { return m_scale > 0 ? 1.0 / m_scale : 1.0; }

private:
    QGraphicsScene    *m_scene;
    const VContainer  *m_data;
    QString            m_block;
    QStringList        m_borderWeights;

    QRectF             m_rect;       // scene area covered by the image
    qreal              m_scale{1};   // image pixels per scene unit
    QImage             m_walls;      // white = free, black = line
    QVector<quint8>    m_fill;       // 1 = inside the found area
    bool               m_found{false};

    void   drawWalls();
    QPoint toImage(const QPointF &scenePos) const;
    bool   isNearFill(const QPoint &pixel, int radius) const;
    QVector<QPoint> traceContour() const;
};

#endif // AREA_SELECTION_H
