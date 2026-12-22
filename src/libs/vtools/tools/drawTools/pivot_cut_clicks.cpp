/******************************************************************************
 *   @file   pivot_cut_clicks.cpp
 **  @brief  The three clicks of "Cut and Pivot" and the rotation by dragging, without any GUI.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#include "pivot_cut_clicks.h"

#include <QLineF>
#include <QtMath>

#include <algorithm>

namespace
{
QVector<quint32> pointsOf(const QDomElement &calculation, quint32 objectId)
{
    QVector<quint32> ids;
    const QString text = QString::number(objectId);
    for (QDomElement e = calculation.firstChildElement(); !e.isNull(); e = e.nextSiblingElement())
    {
        if (e.attribute(QStringLiteral("id")) != text)
        {
            continue;
        }
        for (const QString &attribute : {QStringLiteral("firstPoint"), QStringLiteral("secondPoint"),
                                         QStringLiteral("point1"), QStringLiteral("point4")})
        {
            if (e.hasAttribute(attribute))
            {
                ids.append(e.attribute(attribute).toUInt());
            }
        }
        for (QDomElement c = e.firstChildElement(QStringLiteral("pathPoint")); !c.isNull();
             c = c.nextSiblingElement(QStringLiteral("pathPoint")))
        {
            ids.append(c.attribute(QStringLiteral("pSpline")).toUInt());
        }
    }
    return ids;
}

QPointF positionOf(const QDomElement &calculation, quint32 pointId)
{
    const QString text = QString::number(pointId);
    for (QDomElement e = calculation.firstChildElement(QStringLiteral("point")); !e.isNull();
         e = e.nextSiblingElement(QStringLiteral("point")))
    {
        if (e.attribute(QStringLiteral("id")) == text)
        {
            return QPointF(e.attribute(QStringLiteral("x")).toDouble(), e.attribute(QStringLiteral("y")).toDouble());
        }
    }
    return QPointF();
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
QString PivotCutClicks::prompt() const
{
    switch (m_step)
    {
        case Step::Pivot:
            return tr("Click the pivot point (for a dart: its tip)");
        case Step::Cut:
            return tr("Click where to cut: a point on the edge, or a line or curve");
        case Step::Side:
            return tr("Click the part that rotates (for a dart: the end of the dart leg)");
        case Step::Choose:
            return tr("Click the lines and curves of the part that rotates one after the other, for a dart its leg too. "
                      "A second click takes a line out, Backspace the last one. Enter finishes.");
        case Step::Adjust:
        default:
            return tr("Set the rotation in the window, or drag in the drawing to rotate. Hold Alt (Option) to rotate "
                      "without snapping.");
    }
}

//---------------------------------------------------------------------------------------------------------------------
void PivotCutClicks::reset()
{
    m_step = Step::Pivot;
    m_request = PivotCutRequest();
    m_pivotPos = QPointF();
    m_cutPos = QPointF();
    m_chosen.clear();
}

//---------------------------------------------------------------------------------------------------------------------
void PivotCutClicks::setChooseLines(bool on)
{
    if (on == m_chooseLines)
    {
        return;
    }
    m_chooseLines = on;
    m_chosen.clear();
    m_request.edges.clear();
    m_request.sidePoint = 0;
    if (m_step == Step::Side || m_step == Step::Choose || m_step == Step::Adjust)
    {
        m_step = on ? Step::Choose : Step::Side;
    }
}

//---------------------------------------------------------------------------------------------------------------------
bool PivotCutClicks::finish(const QDomElement &calculation, QString *message)
{
    if (m_step != Step::Choose)
    {
        return false;
    }
    QString problem;
    PivotCutRequest request = m_request;
    request.edges = m_chosen;
    if (m_chosen.isEmpty())
    {
        problem = tr("No line is chosen yet. Click the lines and curves of the part that rotates.");
    }
    else
    {
        const PivotCutInfo info = PivotCut::analyse(calculation, request);
        if (info.valid)
        {
            m_request = request;
            m_step = Step::Adjust;
            return true;
        }
        problem = info.error;
    }
    if (message != nullptr)
    {
        *message = problem;
    }
    return false;
}

//---------------------------------------------------------------------------------------------------------------------
bool PivotCutClicks::back()
{
    if (m_step == Step::Adjust && m_chooseLines)
    {
        m_request.edges.clear();
        m_step = Step::Choose;
        return true;
    }
    if (m_step == Step::Choose && !m_chosen.isEmpty())
    {
        m_chosen.removeLast();
        return true;
    }
    return false;
}

//---------------------------------------------------------------------------------------------------------------------
bool PivotCutClicks::click(const QDomElement &calculation, const PivotCutPick &pick, QString *message)
{
    const auto refuse = [message](const QString &text)
    {
        if (message != nullptr)
        {
            *message = text;
        }
        return false;
    };

    switch (m_step)
    {
        case Step::Pivot:
            if (pick.point == 0)
            {
                return refuse(tr("The pivot must be a point. Click a point."));
            }
            m_request.pivot = pick.point;
            m_pivotPos = pick.pos;
            m_step = Step::Cut;
            return true;
        case Step::Cut:
            if (pick.point == 0 && pick.object == 0)
            {
                return refuse(tr("Nothing to cut here. Click a point on the edge, or a line or curve."));
            }
            if (pick.point == m_request.pivot)
            {
                return refuse(tr("The cut must start away from the pivot."));
            }
            m_request.cutPoint = pick.point;
            m_request.cutObject = pick.point == 0 ? pick.object : 0;
            m_request.cutPos = pick.pos;
            m_cutPos = pick.pos;
            m_step = m_chooseLines ? Step::Choose : Step::Side;
            return true;
        case Step::Side:
        {
            // A point is taken as it is. Of a line or curve the ends are tried, the one nearest to the click first.
            QVector<quint32> candidates;
            if (pick.point != 0)
            {
                candidates.append(pick.point);
            }
            else if (pick.object != 0)
            {
                candidates = pointsOf(calculation, pick.object);
                const QPointF at = pick.pos;
                std::sort(candidates.begin(), candidates.end(), [&calculation, at](quint32 a, quint32 b)
                {
                    return QLineF(positionOf(calculation, a), at).length()
                           < QLineF(positionOf(calculation, b), at).length();
                });
            }
            if (candidates.isEmpty())
            {
                return refuse(tr("Click a point, a line or a curve of the part that rotates."));
            }
            QString problem;
            for (quint32 candidate : qAsConst(candidates))
            {
                PivotCutRequest request = m_request;
                request.sidePoint = candidate;
                const PivotCutInfo info = PivotCut::analyse(calculation, request);
                if (info.valid)
                {
                    m_request = request;
                    m_step = Step::Adjust;
                    return true;
                }
                if (problem.isEmpty())
                {
                    problem = info.error;
                }
            }
            return refuse(problem);
        }
        case Step::Choose:
        {
            if (pick.object == 0)
            {
                return refuse(tr("There is no line or curve here."));
            }
            // Of lines that lie on each other the click may find another one than the last time.
            auto known = std::find_if(m_chosen.begin(), m_chosen.end(), [&pick](const TraceEdge &edge)
                                      { return edge.object == pick.object; });
            if (known == m_chosen.end())
            {
                known = std::find_if(m_chosen.begin(), m_chosen.end(), [&](const TraceEdge &edge)
                                     { return PivotCut::isSameLine(calculation, {edge.object, pick.pos}, pick.object); });
            }
            if (known != m_chosen.end())
            {
                m_chosen.erase(known);
            }
            else
            {
                m_chosen.append({pick.object, pick.pos});
            }
            return true;
        }
        case Step::Adjust:
        default:
            return true;
    }
}

//---------------------------------------------------------------------------------------------------------------------
qreal PivotCutClicks::dragAngle(const QPointF &pivot, const QPointF &press, const QPointF &now, qreal angleAtPress,
                                const QVector<qreal> &snapAngles, bool snap)
{
    if (QLineF(pivot, press).length() <= 0 || QLineF(pivot, now).length() <= 0)
    {
        return angleAtPress;
    }
    qreal turned = std::fmod(QLineF(pivot, now).angle() - QLineF(pivot, press).angle(), 360.0);
    if (turned > 180)
    {
        turned -= 360;
    }
    else if (turned <= -180)
    {
        turned += 360;
    }
    const qreal angle = angleAtPress + turned;
    if (!snap)
    {
        return angle;
    }
    QVector<qreal> snaps = snapAngles;
    snaps.append(0);
    return PivotCut::snapped(angle, snaps, snapTolerance());
}
