/***************************************************************************
 **  @file   svg_frame_filter.cpp
 **
 **  @brief  Drops SVG elements that lie completely outside the export frame.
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

#include "svg_frame_filter.h"

#include <QPolygonF>
#include <QRegularExpression>
#include <QStringList>
#include <QTransform>

namespace
{
const qreal tolerance = 1.0;

QTransform transformOf(const QDomElement &element)
{
    static const QRegularExpression matrix(QStringLiteral("matrix\\(([^)]*)\\)"));
    const QRegularExpressionMatch match = matrix.match(element.attribute(QStringLiteral("transform")));
    if (!match.hasMatch())
    {
        return QTransform();
    }
    const QStringList values = match.captured(1).split(QRegularExpression(QStringLiteral("[\\s,]+")),
                                                       Qt::SkipEmptyParts);
    if (values.size() != 6)
    {
        return QTransform();
    }
    return QTransform(values.at(0).toDouble(), values.at(1).toDouble(), values.at(2).toDouble(),
                      values.at(3).toDouble(), values.at(4).toDouble(), values.at(5).toDouble());
}

QVector<qreal> numbers(const QString &text)
{
    static const QRegularExpression number(QStringLiteral("-?\\d*\\.?\\d+(?:[eE][-+]?\\d+)?"));
    QVector<qreal> list;
    QRegularExpressionMatchIterator i = number.globalMatch(text);
    while (i.hasNext())
    {
        list.append(i.next().captured(0).toDouble());
    }
    return list;
}

qreal number(const QDomElement &element, const char *name)
{
    return element.attribute(QLatin1String(name)).toDouble();
}

/** The element's own points in its coordinates. Empty for elements that draw nothing themselves. */
QPolygonF geometry(const QDomElement &element)
{
    const QString tag = element.tagName();
    QPolygonF points;
    auto addPairs = [&points](const QVector<qreal> &values)
    {
        for (int i = 0; i + 1 < values.size(); i += 2)
        {
            points.append(QPointF(values.at(i), values.at(i + 1)));
        }
    };
    auto addBox = [&points](qreal x, qreal y, qreal width, qreal height)
    {
        points << QPointF(x, y) << QPointF(x + width, y + height);
    };

    if (tag == QLatin1String("path"))
    {
        addPairs(numbers(element.attribute(QStringLiteral("d"))));
    }
    else if (tag == QLatin1String("polyline") || tag == QLatin1String("polygon"))
    {
        addPairs(numbers(element.attribute(QStringLiteral("points"))));
    }
    else if (tag == QLatin1String("circle"))
    {
        const qreal r = number(element, "r");
        addBox(number(element, "cx") - r, number(element, "cy") - r, 2 * r, 2 * r);
    }
    else if (tag == QLatin1String("ellipse"))
    {
        const qreal rx = number(element, "rx");
        const qreal ry = number(element, "ry");
        addBox(number(element, "cx") - rx, number(element, "cy") - ry, 2 * rx, 2 * ry);
    }
    else if (tag == QLatin1String("rect") || tag == QLatin1String("image"))
    {
        addBox(number(element, "x"), number(element, "y"), number(element, "width"), number(element, "height"));
    }
    else if (tag == QLatin1String("line"))
    {
        points << QPointF(number(element, "x1"), number(element, "y1"))
               << QPointF(number(element, "x2"), number(element, "y2"));
    }
    else if (tag == QLatin1String("text"))
    {
        points << QPointF(number(element, "x"), number(element, "y"));
    }
    return points;
}

bool isDrawing(const QDomElement &element)
{
    static const QStringList tags{QStringLiteral("path"), QStringLiteral("polyline"), QStringLiteral("polygon"),
                                  QStringLiteral("circle"), QStringLiteral("ellipse"), QStringLiteral("rect"),
                                  QStringLiteral("image"), QStringLiteral("line"), QStringLiteral("text")};
    return tags.contains(element.tagName()) && element.attribute(QStringLiteral("id")) != QLatin1String("SeamlyFrame");
}

bool outside(const QRectF &box, const QRectF &frame)
{
    const QRectF area = frame.adjusted(-tolerance, -tolerance, tolerance, tolerance);
    return box.right() < area.left() || box.left() > area.right() || box.bottom() < area.top()
           || box.top() > area.bottom();
}

int filter(QDomElement parent, const QTransform &parentTransform, const QRectF &frame)
{
    int removed = 0;
    QDomElement child = parent.firstChildElement();
    while (!child.isNull())
    {
        QDomElement next = child.nextSiblingElement();
        const QTransform transform = transformOf(child) * parentTransform;
        if (isDrawing(child))
        {
            const QPolygonF points = geometry(child);
            if (!points.isEmpty() && outside(transform.map(points).boundingRect(), frame))
            {
                parent.removeChild(child);
                ++removed;
            }
        }
        else if (child.tagName() == QLatin1String("g"))
        {
            const bool hadChildren = !child.firstChildElement().isNull();
            removed += filter(child, transform, frame);
            if (hadChildren && child.firstChildElement().isNull())
            {
                parent.removeChild(child);
            }
        }
        child = next;
    }
    return removed;
}
}

//---------------------------------------------------------------------------------------------------------------------
int removeOutsideFrame(QDomElement root, const QRectF &frame)
{
    return filter(root, QTransform(), frame);
}
