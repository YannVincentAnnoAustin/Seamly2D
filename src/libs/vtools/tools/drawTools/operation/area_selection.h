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
#include <QRectF>
#include <QString>
#include <QStringList>
#include <QVector>

class QGraphicsItem;
class QGraphicsScene;
class VContainer;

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
    QRectF                 highlightRect() const;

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
};

#endif // AREA_SELECTION_H
