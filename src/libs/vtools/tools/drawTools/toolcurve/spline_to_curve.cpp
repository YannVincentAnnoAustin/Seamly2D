/***************************************************************************
 **  @file   spline_to_curve.cpp
 **
 **  @brief  Replaces a spline (spline path) by one curve of about the same shape.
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

#include "spline_to_curve.h"

#include <QDomNamedNodeMap>
#include <QDomNodeList>
#include <QGraphicsPathItem>
#include <QGraphicsScene>
#include <QLineF>
#include <QLocale>
#include <QMessageBox>
#include <QPainterPath>
#include <QPen>
#include <QPushButton>
#include <QRegularExpression>
#include <QUndoStack>

#include <cmath>

#include "../../../../ifc/xml/vabstractpattern.h"
#include "../../../../vgeometry/curve_fit.h"
#include "../../../../vgeometry/vsplinepath.h"
#include "../../../../ifc/ifcdef.h"
#include "../../../../vmisc/def.h"
#include "../../../../vmisc/vabstractapplication.h"
#include "../../../../vpatterndb/vcontainer.h"
#include "../../../undocommands/bake_formulas.h"
#include "../../../undocommands/replace_block_content.h"

namespace
{
const QString tagSpline        = QStringLiteral("spline");
const QString tagPoint         = QStringLiteral("point");
const QString tagNode          = QStringLiteral("node");
const QString tagOperation     = QStringLiteral("operation");
const QString tagItem          = QStringLiteral("item");
const QString attrId           = QStringLiteral("id");
const QString attrIdObject     = QStringLiteral("idObject");
const QString attrType         = QStringLiteral("type");
const QString attrName         = QStringLiteral("name");
const QString attrSplinePath   = QStringLiteral("splinePath");
const QString attrSpline       = QStringLiteral("spline");
const QString typePath         = QStringLiteral("pathInteractive");
const QString typeOldPath      = QStringLiteral("path");
const QString typeCurve        = QStringLiteral("simpleInteractive");
const QString typeModelingPath = QStringLiteral("modelingPath");
const QString typeModelingCurve = QStringLiteral("modelingSpline");
const QString typeCutPath      = QStringLiteral("cutSplinePath");
const QString typeCutCurve     = QStringLiteral("cutSpline");
const QString previewColor     = QStringLiteral("#ff2e7e");

QList<QDomElement> elements(const QDomElement &root, const QString &tag)
{
    QList<QDomElement> list;
    const QDomNodeList nodes = root.elementsByTagName(tag);
    for (int i = 0; i < nodes.size(); ++i)
    {
        list.append(nodes.at(i).toElement());
    }
    return list;
}

void collectElements(const QDomElement &parent, QList<QDomElement> &list)
{
    for (QDomElement child = parent.firstChildElement(); !child.isNull(); child = child.nextSiblingElement())
    {
        list.append(child);
        collectElements(child, list);
    }
}

/** All descendants of @p root. QDomElement::elementsByTagName() does not take "*". */
QList<QDomElement> allElements(const QDomElement &root)
{
    QList<QDomElement> list;
    collectElements(root, list);
    return list;
}

bool isPathElement(const QDomElement &element, quint32 id)
{
    const QString type = element.attribute(attrType);
    return element.attribute(attrId).toUInt() == id && (type == typePath || type == typeOldPath);
}

qreal normalizedAngle(qreal angle)
{
    angle = std::fmod(angle, 360.0);
    return angle < 0 ? angle + 360.0 : angle;
}

QPainterPath curvePath(const QPointF &start, const QPointF &end, qreal angle1, qreal angle2, const CubicFit &fit)
{
    QPainterPath path(start);
    path.cubicTo(start + QLineF::fromPolar(fit.length1, angle1).p2(), end + QLineF::fromPolar(fit.length2, angle2).p2(),
                 end);
    return path;
}

QString uniqueCurveName(const QString &baseName, quint32 &duplicate)
{
    duplicate = 0;
    QString name = baseName;
    while (!VContainer::IsUnique(name))
    {
        ++duplicate;
        name = baseName + QStringLiteral("_%1").arg(duplicate);
    }
    return name;
}
}

//---------------------------------------------------------------------------------------------------------------------
QString SplineToCurve::renameCurveVariables(const QString &formula, const QVector<QPair<QString, QString>> &renames,
                                            bool singleSegment, bool *segmentUsed)
{
    QString result = formula;
    for (const auto &rename : renames)
    {
        if (!result.contains(rename.first))
        {
            continue;
        }
        const QRegularExpression pattern(QStringLiteral("(?<![\\w#])(Angle1|Angle2|C1Length|C2Length)?")
                                         + QRegularExpression::escape(rename.first)
                                         + QStringLiteral("(_Seg_(\\d+))?(?!\\w)"),
                                         QRegularExpression::UseUnicodePropertiesOption);
        QString renamed;
        int last = 0;
        QRegularExpressionMatchIterator i = pattern.globalMatch(result);
        while (i.hasNext())
        {
            const QRegularExpressionMatch match = i.next();
            renamed += result.mid(last, match.capturedStart() - last);
            const bool segment = match.capturedLength(2) > 0;
            if (segment && !(singleSegment && match.captured(3) == QLatin1String("1")))
            {
                if (segmentUsed != nullptr)
                {
                    *segmentUsed = true;
                }
                renamed += match.captured(0);
            }
            else
            {
                renamed += match.captured(1) + rename.second;
            }
            last = match.capturedEnd();
        }
        renamed += result.mid(last);
        result = renamed;
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
QString SplineToCurve::rewrite(QDomElement root, const SplineToCurveChange &change, bool *changed)
{
    if (changed != nullptr)
    {
        *changed = false;
    }

    // Checks first, so that nothing changes when the path cannot be converted.
    for (const QDomElement &operation : elements(root, tagOperation))
    {
        for (const QDomElement &item : elements(operation, tagItem))
        {
            if (item.attribute(attrIdObject).toUInt() == change.pathId)
            {
                return tr("This spline is moved, rotated or mirrored by an operation. Remove it from the operation "
                          "first.");
            }
        }
    }
    const QList<QDomElement> everything = allElements(root);
    for (const QDomElement &element : everything)
    {
        const QDomNamedNodeMap attributes = element.attributes();
        for (int i = 0; i < attributes.size(); ++i)
        {
            bool segmentUsed = false;
            renameCurveVariables(attributes.item(i).nodeValue(), change.renames, change.singleSegment, &segmentUsed);
            if (segmentUsed)
            {
                return tr("A formula uses a single segment of this spline (%1). Change that formula first.")
                    .arg(attributes.item(i).nodeValue());
            }
        }
    }

    bool any = false;

    // The tool element: same id, so everything that points at the spline now points at the curve.
    for (QDomElement &path : elements(root, tagSpline))
    {
        if (!isPathElement(path, change.pathId))
        {
            continue;
        }
        QDomElement curve = root.ownerDocument().createElement(tagSpline);
        curve.setAttribute(attrId, QString::number(change.pathId));
        curve.setAttribute(attrType, typeCurve);
        curve.setAttribute(QStringLiteral("point1"), QString::number(change.point1));
        curve.setAttribute(QStringLiteral("point4"), QString::number(change.point4));
        curve.setAttribute(QStringLiteral("angle1"), change.angle1);
        curve.setAttribute(QStringLiteral("length1"), change.length1);
        curve.setAttribute(QStringLiteral("angle2"), change.angle2);
        curve.setAttribute(QStringLiteral("length2"), change.length2);
        if (change.duplicate > 0)
        {
            curve.setAttribute(QStringLiteral("duplicate"), QString::number(change.duplicate));
        }
        for (const QString &style : {QStringLiteral("color"), QStringLiteral("penStyle"), QStringLiteral("lineWeight")})
        {
            if (path.hasAttribute(style))
            {
                curve.setAttribute(style, path.attribute(style));
            }
        }
        path.parentNode().replaceChild(curve, path);
        any = true;
    }

    // Modeling copies used by pieces, and the piece nodes that point at them.
    QList<quint32> curveIds{change.pathId};
    for (QDomElement &modeling : elements(root, tagSpline))
    {
        if (modeling.attribute(attrType) == typeModelingPath
            && modeling.attribute(attrIdObject).toUInt() == change.pathId)
        {
            modeling.setAttribute(attrType, typeModelingCurve);
            curveIds.append(modeling.attribute(attrId).toUInt());
            any = true;
        }
    }
    for (QDomElement &node : elements(root, tagNode))
    {
        if (node.attribute(attrType) == VAbstractPattern::NodeSplinePath
            && curveIds.contains(node.attribute(attrIdObject).toUInt()))
        {
            node.setAttribute(attrType, VAbstractPattern::NodeSpline);
            any = true;
        }
    }

    // Points that cut the spline now cut the curve.
    for (QDomElement &cut : elements(root, tagPoint))
    {
        if (cut.attribute(attrType) == typeCutPath && cut.attribute(attrSplinePath).toUInt() == change.pathId)
        {
            cut.setAttribute(attrType, typeCutCurve);
            cut.removeAttribute(attrSplinePath);
            cut.setAttribute(attrSpline, QString::number(change.pathId));
            any = true;
        }
    }

    // Formulas.
    for (QDomElement element : allElements(root))
    {
        const QDomNamedNodeMap attributes = element.attributes();
        for (int i = 0; i < attributes.size(); ++i)
        {
            const QString name = attributes.item(i).nodeName();
            if (name == attrName || name == attrId)
            {
                continue;
            }
            const QString value = attributes.item(i).nodeValue();
            const QString renamed = renameCurveVariables(value, change.renames, change.singleSegment, nullptr);
            if (renamed != value)
            {
                element.setAttribute(name, renamed);
                any = true;
            }
        }
    }

    if (changed != nullptr)
    {
        *changed = any;
    }
    return QString();
}

//---------------------------------------------------------------------------------------------------------------------
bool SplineToCurve::run(VAbstractPattern *doc, const VContainer *data, quint32 splinePathId, QWidget *parent)
{
    const QSharedPointer<VSplinePath> path = data->GeometricObject<VSplinePath>(splinePathId);
    if (path.isNull() || path->CountSubSpl() < 1)
    {
        return false;
    }
    const VSpline firstSpline = path->GetSpline(1);
    const VSpline lastSpline = path->GetSpline(path->CountSubSpl());
    const qreal angle1 = normalizedAngle(firstSpline.GetStartAngle());
    const qreal angle2 = normalizedAngle(lastSpline.GetEndAngle());
    const QPointF start = static_cast<QPointF>(path->FirstPoint());
    const QPointF end = static_cast<QPointF>(path->LastPoint());
    const bool singleSegment = path->CountSubSpl() == 1;
    CubicFit fit;
    if (singleSegment)
    {
        // Already one curve: take it as it is, formulas included.
        fit.length1 = firstSpline.GetC1Length();
        fit.length2 = firstSpline.GetC2Length();
    }
    else
    {
        fit = fitCubicWithTangents(path->getPoints(), angle1, angle2);
    }

    // Preview over the spline while the question is open.
    QGraphicsPathItem *preview = nullptr;
    if (QGraphicsScene *scene = qApp->getCurrentScene())
    {
        QPen pen(QColor(previewColor), 2);
        pen.setCosmetic(true);
        preview = scene->addPath(curvePath(start, end, angle1, angle2, fit), pen);
        preview->setZValue(10000);
    }

    QString text = tr("The spline is replaced by one curve from its first to its last point, with the same start "
                      "and end direction. The pink line shows the curve.");
    if (!singleSegment)
    {
        text += QLatin1Char(' ') + tr("The handle lengths become fixed numbers.");
    }
    text += QStringLiteral("\n\n")
            + tr("Largest deviation: %1 mm").arg(QLocale().toString(FromPixel(fit.maxDeviation, Unit::Mm), 'f', 1));
    QMessageBox box(QMessageBox::Question, tr("Convert to curve"), text, QMessageBox::NoButton, parent);
    QPushButton *convert = box.addButton(tr("Convert"), QMessageBox::AcceptRole);
    box.addButton(QMessageBox::Cancel);
    box.setDefaultButton(convert);
    box.exec();
    delete preview;
    if (box.clickedButton() != convert)
    {
        return false;
    }

    SplineToCurveChange change;
    change.pathId = splinePathId;
    change.point1 = path->FirstPoint().id();
    change.point4 = path->LastPoint().id();
    change.singleSegment = singleSegment;
    if (singleSegment)
    {
        change.angle1 = firstSpline.GetStartAngleFormula();
        change.angle2 = firstSpline.GetEndAngleFormula();
        change.length1 = firstSpline.GetC1LengthFormula();
        change.length2 = firstSpline.GetC2LengthFormula();
    }
    else
    {
        change.angle1 = BakeFormulas::number(angle1);
        change.angle2 = BakeFormulas::number(angle2);
        change.length1 = BakeFormulas::number(FromPixel(fit.length1, *data->GetPatternUnit()));
        change.length2 = BakeFormulas::number(FromPixel(fit.length2, *data->GetPatternUnit()));
    }
    const QString firstName = path->FirstPoint().name();
    const QString lastName = path->LastPoint().name();
    const QString curveName = uniqueCurveName(QString(SPL_) + firstName + QLatin1Char('_') + lastName,
                                              change.duplicate);
    change.renames.append({path->name(), curveName});

    // The two parts of each cut become curves too.
    for (const QDomElement &cut : elements(doc->documentElement(), tagPoint))
    {
        if (cut.attribute(attrType) == typeCutPath && cut.attribute(attrSplinePath).toUInt() == splinePathId)
        {
            const QString cutName = cut.attribute(attrName);
            change.renames.append({splPath + QLatin1Char('_') + firstName + QLatin1Char('_') + cutName,
                                   QString(SPL_) + firstName + QLatin1Char('_') + cutName});
            change.renames.append({splPath + QLatin1Char('_') + cutName + QLatin1Char('_') + lastName,
                                   QString(SPL_) + cutName + QLatin1Char('_') + lastName});
        }
    }

    QVector<DraftBlockSwap> swaps;
    for (const QDomElement &block : elements(doc->documentElement(), VAbstractPattern::TagDraftBlock))
    {
        QDomElement after = block.cloneNode(true).toElement();
        bool changed = false;
        const QString error = rewrite(after, change, &changed);
        if (!error.isEmpty())
        {
            QMessageBox::warning(parent, tr("Convert to curve"), error);
            return false;
        }
        if (changed)
        {
            swaps.append({block.attribute(attrName), block.cloneNode(true).toElement(), after});
        }
    }
    if (swaps.isEmpty())
    {
        return false;
    }

    auto *command = new ReplaceBlockContent(doc, swaps, tr("convert spline to curve"));
    QObject::connect(command, &ReplaceBlockContent::NeedFullParsing, doc, &VAbstractPattern::NeedFullParsing);
    qApp->getUndoStack()->push(command);
    return true;
}
