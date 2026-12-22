/***************************************************************************
 **  @file   area_selection.cpp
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

#include "area_selection.h"

#include <algorithm>
#include <limits>

#include <QGraphicsLineItem>
#include <QGraphicsPathItem>
#include <QGraphicsScene>
#include <QPainter>
#include <QPair>
#include <QPainterPath>
#include <QSettings>
#include <QSet>
#include <QSharedPointer>

#include "../ifc/ifcdef.h"
#include "../vgeometry/vabstractcurve.h"
#include "../vpatterndb/vcontainer.h"
#include "../vwidgets/vabstractsimple.h"
#include "../vwidgets/vsimplepoint.h"
#include "../toolpoint/toolsinglepoint/vtoolsinglepoint.h"
#include "../toolcurve/vabstractspline.h"
#include "../vdrawtool.h"

namespace
{
const QString settingWeights   = QStringLiteral("operations/areaSelectionWeights");
const int     maxImageSide     = 2400;   // pixels
const int     borderRadius     = 3;      // pixels a point may sit away from the filled area

/// @brief toolOf the draw tool an item belongs to (the item itself or one of its parents).
VDrawTool *toolOf(QGraphicsItem *item)
{
    while (item != nullptr)
    {
        if (auto *tool = dynamic_cast<VDrawTool *>(item))
        {
            return tool;
        }
        item = item->parentItem();
    }
    return nullptr;
}

/// @brief curveStyle line type and weight of the curve shown by a path item.
bool curveStyle(QGraphicsItem *item, VDrawTool *tool, const VContainer *data, QString &type, QString &weight)
{
    quint32 id = NULL_ID;
    if (auto *simple = dynamic_cast<VAbstractSimple *>(item))
    {
        id = simple->getObjectId();
    }
    else if (dynamic_cast<QGraphicsItem *>(tool) == item)
    {
        id = tool->getId();
    }
    if (id == NULL_ID)
    {
        return false;
    }
    try
    {
        const QSharedPointer<VAbstractCurve> curve = data->GeometricObject<VAbstractCurve>(id);
        type = curve->GetPenStyle();
        weight = curve->getLineWeight();
        return true;
    }
    catch (...)
    {
        return false;
    }
}

struct DrawnLine
{
    QPainterPath path;
    QString      weight;
};

/// @brief drawnLines visible lines and curves of @p block with their line weight, without lines of type "none".
QVector<DrawnLine> drawnLines(QGraphicsScene *scene, const VContainer *data, const QString &block)
{
    QVector<DrawnLine> lines;
    const QList<QGraphicsItem *> all = scene->items();
    for (QGraphicsItem *item : all)
    {
        if (!item->isVisible())
        {
            continue;
        }
        VDrawTool *tool = toolOf(item);
        if (tool == nullptr || tool->getDraftBlockName() != block)
        {
            continue;
        }
        const bool isTool = dynamic_cast<QGraphicsItem *>(tool) == item;

        QString type;
        QString weight;
        QPainterPath path;
        if (auto *line = dynamic_cast<QGraphicsLineItem *>(item))
        {
            // The tool's own line, or the line a point tool draws to its base point (not the point name leader).
            if (!isTool && !item->flags().testFlag(QGraphicsItem::ItemStacksBehindParent))
            {
                continue;
            }
            type = tool->getLineType();
            weight = tool->getLineWeight();
            path.moveTo(item->mapToScene(line->line().p1()));
            path.lineTo(item->mapToScene(line->line().p2()));
        }
        else if (auto *curve = dynamic_cast<QGraphicsPathItem *>(item))
        {
            if (!curveStyle(item, tool, data, type, weight))
            {
                continue;
            }
            path = item->mapToScene(curve->path());
        }
        else
        {
            continue;
        }

        if (type == LineTypeNone)
        {
            continue;
        }
        lines.append({path, QString::number(weight.toDouble())});
    }
    return lines;
}

const int outlineTolerance = 5;   // pixels a border object may sit away from the outline
const int spanEndTolerance = 4;   // outline steps a point may sit away from a curve end and still count as its end

bool sameWeight(const QString &a, const QString &b)
{
    return qAbs(a.toDouble() - b.toDouble()) < 1e-6;
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
QVector<AreaNode> orderOutline(const QVector<AreaBorderItem> &items, int contourLength)
{
    const int n = qMax(1, contourLength);
    auto wrap = [n](int index) { return ((index % n) + n) % n; };

    struct Span
    {
        int begin;
        int length;
    };
    struct Keyed
    {
        AreaNode node;
        qreal    key;
    };

    QVector<Span>  spans;
    QVector<Keyed> keyed;
    for (const AreaBorderItem &item : items)
    {
        if (!item.isCurve)
        {
            keyed.append({{item.id, false, false}, static_cast<qreal>(wrap(item.startIndex))});
            continue;
        }
        const int  forward = wrap(item.endIndex - item.startIndex);
        const bool reverse = forward * 2 > n;
        const int  begin = wrap(reverse ? item.endIndex : item.startIndex);
        const int  length = reverse ? n - forward : forward;
        spans.append({begin, length});
        qreal key = begin + length / 2.0;
        if (key >= n)
        {
            key -= n;
        }
        keyed.append({{item.id, true, reverse}, key});
    }

    // a point between the ends of a curve is covered by the curve
    keyed.erase(std::remove_if(keyed.begin(), keyed.end(),
                               [&spans, &wrap](const Keyed &k)
                               {
                                   if (k.node.isCurve)
                                   {
                                       return false;
                                   }
                                   const int index = static_cast<int>(k.key);
                                   return std::any_of(spans.cbegin(), spans.cend(),
                                                      [&](const Span &span)
                                                      {
                                                          const int d = wrap(index - span.begin);
                                                          return d > spanEndTolerance
                                                                 && d < span.length - spanEndTolerance;
                                                      });
                               }),
                keyed.end());

    std::stable_sort(keyed.begin(), keyed.end(), [](const Keyed &a, const Keyed &b) { return a.key < b.key; });

    QVector<AreaNode> nodes;
    nodes.reserve(keyed.size());
    for (const Keyed &k : qAsConst(keyed))
    {
        nodes.append(k.node);
    }
    return nodes;
}

//---------------------------------------------------------------------------------------------------------------------
AreaSelection::AreaSelection(QGraphicsScene *scene, const VContainer *data, const QString &draftBlock,
                             const QStringList &borderWeights)
    : m_scene(scene)
    , m_data(data)
    , m_block(draftBlock)
    , m_borderWeights(borderWeights)
{
    drawWalls();
}

//---------------------------------------------------------------------------------------------------------------------
QStringList AreaSelection::borderWeights()
{
    return QSettings().value(settingWeights, QStringList()).toStringList();
}

//---------------------------------------------------------------------------------------------------------------------
void AreaSelection::setBorderWeights(const QStringList &weights)
{
    QSettings().setValue(settingWeights, weights);
}

//---------------------------------------------------------------------------------------------------------------------
QMap<QString, int> AreaSelection::weightsInBlock(QGraphicsScene *scene, const VContainer *data,
                                                 const QString &draftBlock)
{
    QMap<QString, int> counts;
    const QVector<DrawnLine> lines = drawnLines(scene, data, draftBlock);
    for (const DrawnLine &line : lines)
    {
        ++counts[line.weight];
    }
    return counts;
}

//---------------------------------------------------------------------------------------------------------------------
void AreaSelection::drawWalls()
{
    QVector<QPainterPath> walls;
    QRectF bounds;

    const QVector<DrawnLine> lines = drawnLines(m_scene, m_data, m_block);
    for (const DrawnLine &line : lines)
    {
        if (!m_borderWeights.isEmpty()
            && std::none_of(m_borderWeights.cbegin(), m_borderWeights.cend(),
                            [&line](const QString &weight) { return sameWeight(weight, line.weight); }))
        {
            continue;
        }
        walls.append(line.path);
        bounds = bounds.isNull() ? line.path.boundingRect() : bounds.united(line.path.boundingRect());
    }

    if (walls.isEmpty() || bounds.isNull())
    {
        return;
    }

    const qreal margin = qMax(bounds.width(), bounds.height()) * 0.05 + 10;
    m_rect = bounds.adjusted(-margin, -margin, margin, margin);
    m_scale = qMin(1.0, maxImageSide / qMax(m_rect.width(), m_rect.height()));
    const QSize size(qMax(1, qCeil(m_rect.width() * m_scale)), qMax(1, qCeil(m_rect.height() * m_scale)));

    m_walls = QImage(size, QImage::Format_Grayscale8);
    m_walls.fill(255);
    QPainter painter(&m_walls);
    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.scale(m_scale, m_scale);
    painter.translate(-m_rect.topLeft());
    QPen pen(Qt::black, 1.6 / m_scale, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);
    for (const QPainterPath &path : qAsConst(walls))
    {
        painter.drawPath(path);
    }
}

//---------------------------------------------------------------------------------------------------------------------
QPoint AreaSelection::toImage(const QPointF &scenePos) const
{
    const QPointF p = (scenePos - m_rect.topLeft()) * m_scale;
    return QPoint(qFloor(p.x()), qFloor(p.y()));
}

//---------------------------------------------------------------------------------------------------------------------
bool AreaSelection::find(const QPointF &scenePos)
{
    m_found = false;
    m_fill.clear();
    if (m_walls.isNull())
    {
        return false;
    }

    const int w = m_walls.width();
    const int h = m_walls.height();
    QPoint start = toImage(scenePos);
    if (start.x() <= 0 || start.y() <= 0 || start.x() >= w - 1 || start.y() >= h - 1)
    {
        return false;
    }

    auto isFree = [this](int x, int y) { return m_walls.constScanLine(y)[x] > 127; };
    if (!isFree(start.x(), start.y()))
    {   // clicked exactly on a line: start next to it
        bool moved = false;
        for (int r = 1; r <= 3 && !moved; ++r)
        {
            for (const QPoint &d : {QPoint(r, 0), QPoint(-r, 0), QPoint(0, r), QPoint(0, -r)})
            {
                const QPoint p = start + d;
                if (p.x() > 0 && p.y() > 0 && p.x() < w - 1 && p.y() < h - 1 && isFree(p.x(), p.y()))
                {
                    start = p;
                    moved = true;
                    break;
                }
            }
        }
        if (!moved)
        {
            return false;
        }
    }

    m_fill = QVector<quint8>(w * h, 0);
    QVector<int> stack;
    stack.reserve(4096);
    stack.append(start.y() * w + start.x());
    m_fill[stack.constLast()] = 1;
    while (!stack.isEmpty())
    {
        const int index = stack.takeLast();
        const int x = index % w;
        const int y = index / w;
        if (x == 0 || y == 0 || x == w - 1 || y == h - 1)
        {   // reached the edge of the drawing: the shape is not closed
            m_fill.clear();
            return false;
        }
        const int next[4] = {index - 1, index + 1, index - w, index + w};
        for (int n : next)
        {
            if (m_fill.at(n) == 0 && isFree(n % w, n / w))
            {
                m_fill[n] = 1;
                stack.append(n);
            }
        }
    }

    m_found = true;
    return true;
}

//---------------------------------------------------------------------------------------------------------------------
bool AreaSelection::isNearFill(const QPoint &pixel, int radius) const
{
    const int w = m_walls.width();
    const int h = m_walls.height();
    for (int y = qMax(0, pixel.y() - radius); y <= qMin(h - 1, pixel.y() + radius); ++y)
    {
        for (int x = qMax(0, pixel.x() - radius); x <= qMin(w - 1, pixel.x() + radius); ++x)
        {
            if (m_fill.at(y * w + x) != 0)
            {
                return true;
            }
        }
    }
    return false;
}

//---------------------------------------------------------------------------------------------------------------------
bool AreaSelection::contains(const QPointF &scenePos) const
{
    if (!m_found)
    {
        return false;
    }
    const QPoint p = toImage(scenePos);
    if (p.x() < 0 || p.y() < 0 || p.x() >= m_walls.width() || p.y() >= m_walls.height())
    {
        return false;
    }
    return m_fill.at(p.y() * m_walls.width() + p.x()) != 0;
}

//---------------------------------------------------------------------------------------------------------------------
/// @brief items the selectable points and curves on the border of the found area or inside it.
QList<QGraphicsItem *> AreaSelection::items() const
{
    QList<QGraphicsItem *> result;
    if (!m_found)
    {
        return result;
    }

    const QList<QGraphicsItem *> all = m_scene->items();
    for (QGraphicsItem *item : all)
    {
        if (!item->isVisible() || !item->flags().testFlag(QGraphicsItem::ItemIsSelectable))
        {
            continue;
        }
        VDrawTool *tool = toolOf(item);
        if (tool == nullptr || tool->getDraftBlockName() != m_block)
        {
            continue;
        }

        if (dynamic_cast<VToolSinglePoint *>(item) != nullptr || dynamic_cast<VSimplePoint *>(item) != nullptr)
        {
            if (isNearFill(toImage(item->mapToScene(QPointF())), borderRadius))
            {
                result.append(item);
            }
        }
        else if (auto *curve = dynamic_cast<QGraphicsPathItem *>(item))
        {
            if (dynamic_cast<VAbstractSpline *>(item) == nullptr && dynamic_cast<VAbstractSimple *>(item) == nullptr)
            {
                continue;
            }
            const QPainterPath path = item->mapToScene(curve->path());
            const int samples = 24;
            int inside = 0;
            for (int i = 0; i <= samples; ++i)
            {
                if (isNearFill(toImage(path.pointAtPercent(static_cast<qreal>(i) / samples)), borderRadius))
                {
                    ++inside;
                }
            }
            if (inside >= samples - 1)
            {
                result.append(item);
            }
        }
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
/**
 * @brief traceContour the outer border of the found area, clockwise on screen (Moore neighbour tracing).
 *
 * The flood fill never touches the image edge, so every neighbour of a filled pixel is inside the image.
 */
QVector<QPoint> AreaSelection::traceContour() const
{
    QVector<QPoint> contour;
    if (!m_found)
    {
        return contour;
    }
    const int w = m_walls.width();
    const int h = m_walls.height();
    auto filled = [this, w](const QPoint &p) { return m_fill.at(p.y() * w + p.x()) != 0; };

    int first = -1;
    for (int i = 0; i < m_fill.size(); ++i)
    {
        if (m_fill.at(i) != 0)
        {
            first = i;
            break;
        }
    }
    if (first < 0)
    {
        return contour;
    }

    // clockwise on screen (y down), starting west
    static const QPoint ring[8] = {QPoint(-1, 0), QPoint(-1, -1), QPoint(0, -1), QPoint(1, -1),
                                   QPoint(1, 0),  QPoint(1, 1),   QPoint(0, 1),  QPoint(-1, 1)};
    auto ringIndex = [](const QPoint &d)
    {
        for (int i = 0; i < 8; ++i)
        {
            if (ring[i] == d)
            {
                return i;
            }
        }
        return 0;
    };

    const QPoint start(first % w, first / w);
    QPoint p = start;
    QPoint back = start + ring[0]; // the topmost, leftmost pixel always has free space to its west
    const QPoint startBack = back;
    contour.append(start);
    const int limit = 4 * w * h;
    QVector<QPair<QPoint, int>> returns; // how the walk came back to the start: from where, after how many points
    for (int step = 0; step < limit; ++step)
    {
        const int k = ringIndex(back - p);
        bool moved = false;
        for (int i = 1; i <= 8; ++i)
        {
            const int index = (k + i) % 8;
            const QPoint c = p + ring[index];
            if (filled(c))
            {
                back = p + ring[(index + 7) % 8];
                p = c;
                moved = true;
                break;
            }
        }
        if (!moved || (p == start && back == startBack))
        {
            break;
        }
        if (p == start)
        {   // back at the start from another side: keep going until we enter it the first way (Jacob's rule)
            // The first way may never come again (the start pixel hangs on the area by a corner only). Then the
            // walk repeats itself: coming back the same way a second time ends it, without the second round.
            bool repeated = false;
            for (const QPair<QPoint, int> &seen : qAsConst(returns))
            {
                if (seen.first == back)
                {
                    contour.resize(seen.second);
                    repeated = true;
                    break;
                }
            }
            if (repeated)
            {
                break;
            }
            returns.append(qMakePair(back, static_cast<int>(contour.size())));
            continue;
        }
        contour.append(p);
    }
    Q_UNUSED(h)
    return contour;
}

//---------------------------------------------------------------------------------------------------------------------
QPolygonF AreaSelection::contour() const
{
    QPolygonF points;
    const QVector<QPoint> pixels = traceContour();
    points.reserve(pixels.size());
    for (const QPoint &pixel : pixels)
    {
        points << m_rect.topLeft() + (QPointF(pixel) + QPointF(0.5, 0.5)) / m_scale;
    }
    return points;
}

//---------------------------------------------------------------------------------------------------------------------
QVector<AreaNode> AreaSelection::outline() const
{
    const QVector<QPoint> contour = traceContour();
    if (contour.size() < 3)
    {
        return {};
    }

    const int tolerance2 = outlineTolerance * outlineTolerance;
    auto nearest = [&contour](const QPoint &pixel, int &distance2)
    {
        int best = 0;
        distance2 = (std::numeric_limits<int>::max)();
        for (int i = 0; i < contour.size(); ++i)
        {
            const QPoint d = contour.at(i) - pixel;
            const int dd = d.x() * d.x() + d.y() * d.y();
            if (dd < distance2)
            {
                distance2 = dd;
                best = i;
            }
        }
        return best;
    };

    QVector<AreaBorderItem> border;
    QSet<quint32> seen;
    const QList<QGraphicsItem *> all = m_scene->items();
    for (QGraphicsItem *item : all)
    {
        if (!item->isVisible())
        {
            continue;
        }
        VDrawTool *tool = toolOf(item);
        if (tool == nullptr || tool->getDraftBlockName() != m_block)
        {
            continue;
        }

        quint32 id = NULL_ID;
        bool isCurve = false;
        if (dynamic_cast<VToolSinglePoint *>(item) != nullptr)
        {
            id = tool->getId();
        }
        else if (auto *simple = dynamic_cast<VSimplePoint *>(item))
        {
            id = simple->getObjectId();
        }
        else if (dynamic_cast<VAbstractSpline *>(item) != nullptr)
        {
            id = tool->getId();
            isCurve = true;
        }
        else if (dynamic_cast<QGraphicsPathItem *>(item) != nullptr)
        {
            if (auto *simple = dynamic_cast<VAbstractSimple *>(item))
            {
                id = simple->getObjectId();
                isCurve = true;
            }
        }
        if (id == NULL_ID || seen.contains(id))
        {
            continue;
        }

        if (!isCurve)
        {
            int distance2 = 0;
            const int index = nearest(toImage(item->mapToScene(QPointF())), distance2);
            if (distance2 <= tolerance2)
            {
                border.append({id, false, index, index});
                seen.insert(id);
            }
            continue;
        }

        QVector<QPointF> points;
        try
        {
            points = m_data->GeometricObject<VAbstractCurve>(id)->getPoints();
        }
        catch (...)
        {
            continue;
        }
        if (points.size() < 2)
        {
            continue;
        }
        // Only the middle of the curve has to follow the outline: where the curve meets a line at a sharp angle
        // the fill does not reach into the corner, so its ends can sit further away.
        const int samples = 24;
        const int skippedAtEnds = 3;
        bool onBorder = true;
        for (int i = skippedAtEnds; i <= samples - skippedAtEnds && onBorder; ++i)
        {
            int distance2 = 0;
            nearest(toImage(points.at((points.size() - 1) * i / samples)), distance2);
            onBorder = distance2 <= tolerance2;
        }
        if (!onBorder)
        {
            continue;
        }
        int distance2 = 0;
        const int startIndex = nearest(toImage(points.constFirst()), distance2);
        const int endIndex = nearest(toImage(points.constLast()), distance2);
        border.append({id, true, startIndex, endIndex});
        seen.insert(id);
    }

    return orderOutline(border, static_cast<int>(contour.size()));
}

//---------------------------------------------------------------------------------------------------------------------
QImage AreaSelection::highlight(const QColor &color) const
{
    if (!m_found)
    {
        return QImage();
    }
    const int w = m_walls.width();
    const int h = m_walls.height();
    QImage image(w, h, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    const QRgb rgb = qPremultiply(color.rgba());
    for (int y = 0; y < h; ++y)
    {
        auto *line = reinterpret_cast<QRgb *>(image.scanLine(y));
        const int row = y * w;
        for (int x = 0; x < w; ++x)
        {
            if (m_fill.at(row + x) != 0)
            {
                line[x] = rgb;
            }
        }
    }
    return image;
}

//---------------------------------------------------------------------------------------------------------------------
QRectF AreaSelection::highlightRect() const
{
    return m_rect;
}
