/***************************************************************************
 **  @file   point_drag.cpp
 **
 **  @brief  Rules for dragging and nudging points with the mouse and the keyboard.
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

#include "point_drag.h"

#include <QCheckBox>
#include <QDomNodeList>
#include <QLineF>
#include <QMessageBox>
#include <QtMath>

#include "../../../../ifc/ifcdef.h"
#include "../../../../ifc/xml/vabstractpattern.h"
#include "../../../../vgeometry/vabstractcurve.h"
#include "../../../../vgeometry/vpointf.h"
#include "../../../../vmisc/def.h"
#include "../../../../vmisc/vabstractapplication.h"
#include "../../../../vmisc/vcommonsettings.h"
#include "../../../../vpatterndb/vcontainer.h"
#include "../../../undocommands/bake_formulas.h"
#include "toolsinglepoint/toollinepoint/vtoolbisector.h"
#include "toolsinglepoint/toollinepoint/vtoolnormal.h"

namespace
{
const QString typeSingle        = QStringLiteral("single");
const QString typeEndLine       = QStringLiteral("endLine");
const QString typeAlongLine     = QStringLiteral("alongLine");
const QString typeNormal        = QStringLiteral("normal");
const QString typeBisector      = QStringLiteral("bisector");
const QString typeShoulder      = QStringLiteral("shoulder");
const QString typeCutSpline     = QStringLiteral("cutSpline");
const QString typeCutSplinePath = QStringLiteral("cutSplinePath");
const QString typeCutArc        = QStringLiteral("cutArc");

//---------------------------------------------------------------------------------------------------------------------
QPointF pointOf(const VContainer *data, const QDomElement &tool, const QString &attribute)
{
    return static_cast<QPointF>(*data->GeometricObject<VPointF>(tool.attribute(attribute).toUInt()));
}

//---------------------------------------------------------------------------------------------------------------------
QString unitValue(const VContainer *data, qreal pixels)
{
    return BakeFormulas::number(FromPixel(pixels, *data->GetPatternUnit()));
}

//---------------------------------------------------------------------------------------------------------------------
QPointF unitVector(const QPointF &from, const QPointF &to)
{
    const qreal length = QLineF(from, to).length();
    return qFuzzyIsNull(length) ? QPointF(1, 0) : (to - from) / length;
}

//---------------------------------------------------------------------------------------------------------------------
qreal dot(const QPointF &a, const QPointF &b)
{
    return a.x() * b.x() + a.y() * b.y();
}

/** A straight line along which a point slides: origin + direction * length. */
struct Slide
{
    QPointF origin;
    QPointF direction;
};

//---------------------------------------------------------------------------------------------------------------------
bool slideOf(const QDomElement &tool, const VContainer *data, Slide &slide)
{
    const QString type = tool.attribute(AttrType);
    if (type == typeAlongLine)
    {
        slide.origin = pointOf(data, tool, AttrFirstPoint);
        slide.direction = unitVector(slide.origin, pointOf(data, tool, AttrSecondPoint));
        return true;
    }
    if (type == typeNormal)
    {
        slide.origin = pointOf(data, tool, AttrFirstPoint);
        const QPointF farPoint = VToolNormal::FindPoint(slide.origin, pointOf(data, tool, AttrSecondPoint), 1000,
                                                   tool.attribute(AttrAngle, QStringLiteral("0")).toDouble());
        slide.direction = unitVector(slide.origin, farPoint);
        return true;
    }
    if (type == typeBisector)
    {
        slide.origin = pointOf(data, tool, AttrSecondPoint);
        const QPointF farPoint = VToolBisector::FindPoint(pointOf(data, tool, AttrFirstPoint), slide.origin,
                                                     pointOf(data, tool, AttrThirdPoint), 1000);
        slide.direction = unitVector(slide.origin, farPoint);
        return true;
    }
    return false;
}

/** Closest point on a curve and the length along the curve up to it. */
struct CurveHit
{
    QPointF point;
    qreal   along{0};
    qreal   total{0};
};

//---------------------------------------------------------------------------------------------------------------------
QString curveAttribute(const QString &type)
{
    if (type == typeCutSpline)
    {
        return QStringLiteral("spline");
    }
    if (type == typeCutSplinePath)
    {
        return QStringLiteral("splinePath");
    }
    return AttrArc;
}

//---------------------------------------------------------------------------------------------------------------------
CurveHit curveHit(const QDomElement &tool, const VContainer *data, const QPointF &scenePos)
{
    const QString type = tool.attribute(AttrType);
    const auto curve = data->GeometricObject<VAbstractCurve>(tool.attribute(curveAttribute(type)).toUInt());
    const QVector<QPointF> points = curve->getPoints();

    CurveHit hit;
    qreal bestDistance = -1;
    qreal walked = 0;
    for (int i = 0; i + 1 < points.size(); ++i)
    {
        const QPointF a = points.at(i);
        const QPointF b = points.at(i + 1);
        const qreal segment = QLineF(a, b).length();
        qreal t = 0;
        if (segment > 0)
        {
            t = qBound(0.0, dot(scenePos - a, b - a) / (segment * segment), 1.0);
        }
        const QPointF onSegment = a + (b - a) * t;
        const qreal distance = QLineF(onSegment, scenePos).length();
        if (bestDistance < 0 || distance < bestDistance)
        {
            bestDistance = distance;
            hit.point = onSegment;
            hit.along = walked + segment * t;
        }
        walked += segment;
    }
    hit.total = walked;
    return hit;
}

//---------------------------------------------------------------------------------------------------------------------
QLineF endLineOf(const QDomElement &tool, const VContainer *data, const QPointF &scenePos, bool snap45)
{
    QLineF line(pointOf(data, tool, AttrBasePoint), scenePos);
    if (snap45)
    {
        line.setAngle(qRound(line.angle() / 45.0) * 45.0);
    }
    return line;
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
bool PointDrag::canDrag(const QString &toolType)
{
    static const QStringList types{typeSingle, typeEndLine, typeAlongLine, typeNormal, typeBisector, typeShoulder,
                                   typeCutSpline, typeCutSplinePath, typeCutArc};
    return types.contains(toolType);
}

//---------------------------------------------------------------------------------------------------------------------
QMap<QString, QString> PointDrag::attributesFor(const QDomElement &tool, const VContainer *data, QPointF scenePos,
                                                bool snap45)
{
    QMap<QString, QString> result;
    const QString type = tool.attribute(AttrType);
    if (type == typeSingle)
    {
        result.insert(AttrX, unitValue(data, scenePos.x()));
        result.insert(AttrY, unitValue(data, scenePos.y()));
    }
    else if (type == typeEndLine)
    {
        const QLineF line = endLineOf(tool, data, scenePos, snap45);
        qreal angle = line.angle();
        if (qFuzzyCompare(angle + 1, 361.0))
        {
            angle = 0;
        }
        result.insert(AttrLength, unitValue(data, line.length()));
        result.insert(AttrAngle, BakeFormulas::number(angle));
    }
    else if (type == typeShoulder)
    {
        const QPointF p1 = pointOf(data, tool, AttrP1Line);
        const QPointF direction = unitVector(p1, pointOf(data, tool, AttrP2Line));
        const QPointF onLine = p1 + direction * dot(scenePos - p1, direction);
        result.insert(AttrLength, unitValue(data, QLineF(pointOf(data, tool, AttrPShoulder), onLine).length()));
    }
    else if (type == typeCutSpline || type == typeCutSplinePath || type == typeCutArc)
    {
        const CurveHit hit = curveHit(tool, data, scenePos);
        const bool backward = tool.attribute(AttrDirection) == QLatin1String("backward");
        result.insert(AttrLength, unitValue(data, backward ? hit.total - hit.along : hit.along));
    }
    else
    {
        Slide slide;
        if (slideOf(tool, data, slide))
        {
            result.insert(AttrLength, unitValue(data, dot(scenePos - slide.origin, slide.direction)));
        }
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
QPointF PointDrag::previewPosition(const QDomElement &tool, const VContainer *data, QPointF scenePos, bool snap45)
{
    const QString type = tool.attribute(AttrType);
    if (type == typeEndLine)
    {
        return endLineOf(tool, data, scenePos, snap45).p2();
    }
    if (type == typeShoulder)
    {
        const QPointF p1 = pointOf(data, tool, AttrP1Line);
        const QPointF direction = unitVector(p1, pointOf(data, tool, AttrP2Line));
        return p1 + direction * dot(scenePos - p1, direction);
    }
    if (type == typeCutSpline || type == typeCutSplinePath || type == typeCutArc)
    {
        return curveHit(tool, data, scenePos).point;
    }
    Slide slide;
    if (slideOf(tool, data, slide))
    {
        return slide.origin + slide.direction * dot(scenePos - slide.origin, slide.direction);
    }
    return scenePos;
}

//---------------------------------------------------------------------------------------------------------------------
QPointF PointDrag::anchor(const QDomElement &tool, const VContainer *data)
{
    const QString type = tool.attribute(AttrType);
    if (type == typeEndLine)
    {
        return pointOf(data, tool, AttrBasePoint);
    }
    if (type == typeShoulder)
    {
        return pointOf(data, tool, AttrPShoulder);
    }
    if (type == typeCutSpline || type == typeCutSplinePath || type == typeCutArc)
    {
        const auto curve = data->GeometricObject<VAbstractCurve>(tool.attribute(curveAttribute(type)).toUInt());
        const QVector<QPointF> points = curve->getPoints();
        if (points.isEmpty())
        {
            return QPointF();
        }
        return tool.attribute(AttrDirection) == QLatin1String("backward") ? points.last() : points.first();
    }
    Slide slide;
    if (slideOf(tool, data, slide))
    {
        return slide.origin;
    }
    return static_cast<QPointF>(*data->GeometricObject<VPointF>(tool.attribute(VDomDocument::AttrId).toUInt()));
}

//---------------------------------------------------------------------------------------------------------------------
QVector<PointAttributeChange> PointDrag::keepChildren(const QDomElement &root, quint32 toolId, QPointF newPosition,
                                                      const VContainer *data,
                                                      const std::function<QPointF(quint32)> &positionOf)
{
    QVector<PointAttributeChange> changes;
    const QDomNodeList points = root.elementsByTagName(VAbstractPattern::TagPoint);
    for (int i = 0; i < points.size(); ++i)
    {
        const QDomElement child = points.at(i).toElement();
        if (child.attribute(AttrType) != typeEndLine || child.attribute(AttrBasePoint).toUInt() != toolId)
        {
            continue;
        }
        const quint32 childId = child.attribute(VDomDocument::AttrId).toUInt();
        const QLineF line(newPosition, positionOf(childId));
        changes.append({childId, AttrLength, child.attribute(AttrLength), unitValue(data, line.length())});
        changes.append({childId, AttrAngle, child.attribute(AttrAngle), BakeFormulas::number(line.angle())});
    }
    return changes;
}

//---------------------------------------------------------------------------------------------------------------------
QStringList PointDrag::formulaAttributes(const QDomElement &tool, const QMap<QString, QString> &changes)
{
    QStringList formulas;
    for (auto i = changes.constBegin(); i != changes.constEnd(); ++i)
    {
        bool ok = false;
        tool.attribute(i.key()).toDouble(&ok);
        if (!ok)
        {
            formulas.append(i.key());
        }
    }
    return formulas;
}

//---------------------------------------------------------------------------------------------------------------------
DragMode PointDrag::dragMode(Qt::KeyboardModifiers modifiers, int keyScheme)
{
    const bool alt = modifiers & Qt::AltModifier;
    const bool control = modifiers & Qt::ControlModifier;
    const bool shift = modifiers & Qt::ShiftModifier;
    DragMode mode;
    if (keyScheme == ClassicKeys)
    {
        mode.makeFree = shift && alt;
        mode.snap = alt && !shift;
        mode.keepChildren = control;
        mode.snap45 = shift && !alt;
        return mode;
    }
    mode.makeFree = alt && !control;
    mode.snap = control && !alt;
    mode.keepChildren = control && alt;
    mode.snap45 = shift;
    return mode;
}

//---------------------------------------------------------------------------------------------------------------------
DragMode PointDrag::dragMode(Qt::KeyboardModifiers modifiers)
{
    return dragMode(modifiers, qApp->Settings()->keyScheme());
}

//---------------------------------------------------------------------------------------------------------------------
bool PointDrag::mayDrag(const QString &toolType, bool blockBaked)
{
    if (toolType == typeSingle)
    {
        return true;
    }
    return canDrag(toolType) && blockBaked;
}

//---------------------------------------------------------------------------------------------------------------------
QString PointDrag::bakeFirstMessage()
{
    return tr("Bake the measurements first (Tools > Bake Measurements…). Then dependent points can be dragged.");
}
