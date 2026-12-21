/******************************************************************************
 *   @file   reorder_draft_blocks.cpp
 **  @brief  Changes the order of the draft blocks (steps) in the pattern file.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#include "reorder_draft_blocks.h"

#include <QRegularExpression>
#include <QSet>
#include <QVector>

#include "../ifc/xml/draftblock_duplicator.h"
#include "../ifc/xml/vabstractpattern.h"
#include "../vmisc/logging.h"

namespace
{
const QString tagDraftBlock = QStringLiteral("draftBlock");
const QString attrName      = QStringLiteral("name");
const QString attrId        = QStringLiteral("id");

// Attributes that hold the id of another object. Collected from the attribute names of the pattern schema
// (ifcdef.cpp, vabstractpattern.cpp, the tool classes) and checked against the files of the pattern collection:
// no other attribute there holds an object id. The same list as in draftblock_duplicator.cpp, without "id".
const QSet<QString> &referenceAttributes()
{
    static const QSet<QString> attributes{
        QStringLiteral("idObject"),      QStringLiteral("idTool"),            QStringLiteral("firstPoint"),
        QStringLiteral("secondPoint"),   QStringLiteral("thirdPoint"),        QStringLiteral("basePoint"),
        QStringLiteral("pShoulder"),     QStringLiteral("p1Line"),            QStringLiteral("p2Line"),
        QStringLiteral("splinePath"),    QStringLiteral("spline"),            QStringLiteral("p1Line1"),
        QStringLiteral("p1Line2"),       QStringLiteral("p2Line1"),           QStringLiteral("p2Line2"),
        QStringLiteral("center"),        QStringLiteral("axisP1"),            QStringLiteral("axisP2"),
        QStringLiteral("arc"),           QStringLiteral("elArc"),             QStringLiteral("curve"),
        QStringLiteral("curve1"),        QStringLiteral("curve2"),            QStringLiteral("firstArc"),
        QStringLiteral("secondArc"),     QStringLiteral("c1Center"),          QStringLiteral("c2Center"),
        QStringLiteral("tangent"),       QStringLiteral("cCenter"),           QStringLiteral("point1"),
        QStringLiteral("point2"),        QStringLiteral("point3"),            QStringLiteral("point4"),
        QStringLiteral("dartP1"),        QStringLiteral("dartP2"),            QStringLiteral("dartP3"),
        QStringLiteral("baseLineP1"),    QStringLiteral("baseLineP2"),        QStringLiteral("pSpline"),
        QStringLiteral("start"),         QStringLiteral("end"),               QStringLiteral("path"),
        QStringLiteral("object"),        QStringLiteral("tool"),              QStringLiteral("centerAnchor"),
        QStringLiteral("topLeftAnchor"), QStringLiteral("bottomRightAnchor"), QStringLiteral("topAnchor"),
        QStringLiteral("bottomAnchor"),  QStringLiteral("centerPin"),         QStringLiteral("topLeftPin"),
        QStringLiteral("bottomRightPin"), QStringLiteral("topPin"),           QStringLiteral("bottomPin")};
    return attributes;
}

// Variables the program builds from point names: Line_A_B, AngleLine_A_B, Spl_A_B, Arc_A_12 and so on.
const QStringList &variablePrefixes()
{
    static const QStringList prefixes{
        QStringLiteral("Line"),            QStringLiteral("AngleLine"),       QStringLiteral("Spl"),
        QStringLiteral("SplPath"),         QStringLiteral("Arc"),             QStringLiteral("ElArc"),
        QStringLiteral("Angle1Spl"),       QStringLiteral("Angle2Spl"),       QStringLiteral("Angle1SplPath"),
        QStringLiteral("Angle2SplPath"),   QStringLiteral("C1LengthSpl"),     QStringLiteral("C2LengthSpl"),
        QStringLiteral("C1LengthSplPath"), QStringLiteral("C2LengthSplPath"), QStringLiteral("RadiusArc"),
        QStringLiteral("Angle1Arc"),       QStringLiteral("Angle2Arc"),       QStringLiteral("Radius1ElArc"),
        QStringLiteral("Radius2ElArc"),    QStringLiteral("Angle1ElArc"),     QStringLiteral("Angle2ElArc")};
    return prefixes;
}

bool toId(const QString &text, quint32 &id)
{
    bool ok = false;
    id = text.trimmed().toUInt(&ok);
    return ok && id > 0;
}

QVector<QDomElement> draftBlocks(const QDomElement &pattern)
{
    QVector<QDomElement> blocks;
    for (QDomElement child = pattern.firstChildElement(tagDraftBlock); !child.isNull();
         child = child.nextSiblingElement(tagDraftBlock))
    {
        blocks.append(child);
    }
    return blocks;
}

/** What one draft block defines and what it refers to. */
struct BlockFacts
{
    QString        name;
    QSet<quint32>  defined;     // ids written in the block
    QSet<quint32>  referenced;  // ids its objects refer to
    QStringList    pointNames;  // names of its points, with the copies made by operations
    QSet<QString>  variables;   // "_A_B_" for every Line_A_B, Spl_A_B, ... in its formulas
};

void collect(const QDomElement &element, BlockFacts &facts)
{
    static const QRegularExpression token(QStringLiteral("[#@]?[\\p{L}_][\\p{L}\\p{N}_]*"));

    quint32 id = 0;
    const QString tag = element.tagName();
    const bool isDestination = tag == QLatin1String("item")
                               && element.parentNode().toElement().tagName() == QLatin1String("destination");
    const bool isTrueDarts = tag == QLatin1String("point")
                             && element.attribute(QStringLiteral("type")) == QLatin1String("trueDarts");

    const QDomNamedNodeMap attributes = element.attributes();
    for (int i = 0; i < attributes.size(); ++i)
    {
        const QDomAttr attribute = attributes.item(i).toAttr();
        const QString key = attribute.name();
        const QString value = attribute.value();
        if (key == attrId)
        {
            if (toId(value, id))
            {
                facts.defined.insert(id);
            }
        }
        else if (referenceAttributes().contains(key))
        {
            if (toId(value, id))
            {
                // The results of an operation and the two points of a true dart are created by the element itself.
                const bool creates = (isDestination && key == QLatin1String("idObject"))
                                     || (isTrueDarts && (key == QLatin1String("point1") || key == QLatin1String("point2")));
                (creates ? facts.defined : facts.referenced).insert(id);
            }
        }
        else if (value.contains(QLatin1Char('_')))
        {
            QRegularExpressionMatchIterator it = token.globalMatch(value);
            while (it.hasNext())
            {
                const QString word = it.next().captured();
                const int split = word.indexOf(QLatin1Char('_'));
                if (split > 0 && variablePrefixes().contains(word.left(split)))
                {
                    facts.variables.insert(word.mid(split) + QLatin1Char('_'));
                }
            }
        }
    }

    // Anchors of a piece are listed as text: <record>12</record>.
    if (tag == QLatin1String("record") && element.firstChildElement().isNull() && toId(element.text(), id))
    {
        facts.referenced.insert(id);
    }

    for (QDomElement child = element.firstChildElement(); !child.isNull(); child = child.nextSiblingElement())
    {
        collect(child, facts);
    }
}

QVector<BlockFacts> collectFacts(const QDomElement &pattern)
{
    QVector<BlockFacts> all;
    const QVector<QDomElement> blocks = draftBlocks(pattern);
    for (const QDomElement &block : blocks)
    {
        BlockFacts facts;
        facts.name = block.attribute(attrName);
        collect(block, facts);
        facts.pointNames = DraftBlockDuplicator::blockNames(block).all();
        all.append(facts);
    }
    return all;
}

/** dependsOn[i] holds the indexes of the blocks that block i needs. */
QVector<QSet<int>> collectDependencies(const QVector<BlockFacts> &facts)
{
    // Tools like "point on curve" create objects whose ids are not written in the file: the ids directly after
    // their own. Such an id belongs to the block of the nearest written id below it.
    QMap<quint32, int> owner;
    for (int i = 0; i < facts.size(); ++i)
    {
        for (const quint32 id : facts.at(i).defined)
        {
            owner.insert(id, i);
        }
    }

    QVector<QSet<int>> dependsOn(facts.size());
    for (int i = 0; i < facts.size(); ++i)
    {
        for (const quint32 id : facts.at(i).referenced)
        {
            auto it = owner.upperBound(id);
            if (it == owner.begin())
            {
                continue;
            }
            --it;
            if (it.value() != i)
            {
                dependsOn[i].insert(it.value());
            }
        }

        if (facts.at(i).variables.isEmpty())
        {
            continue;
        }
        for (int j = 0; j < facts.size(); ++j)
        {
            if (j == i || dependsOn.at(i).contains(j))
            {
                continue;
            }
            bool found = false;
            for (const QString &pointName : facts.at(j).pointNames)
            {
                if (facts.at(i).pointNames.contains(pointName))
                {
                    continue; // (not possible in a valid file) the block's own point wins
                }
                const QString needle = QLatin1Char('_') + pointName + QLatin1Char('_');
                for (const QString &variable : facts.at(i).variables)
                {
                    if (variable.contains(needle))
                    {
                        found = true;
                        break;
                    }
                }
                if (found)
                {
                    break;
                }
            }
            if (found)
            {
                dependsOn[i].insert(j);
            }
        }
    }
    return dependsOn;
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
ReorderDraftBlocks::ReorderDraftBlocks(VAbstractPattern *doc, const QStringList &newOrder, QUndoCommand *parent)
    : VUndoCommand(QDomElement(), doc, parent)
    , m_oldOrder(blockNames(doc->documentElement()))
    , m_newOrder(newOrder)
{
    setText(tr("change the order of the steps"));
}

//---------------------------------------------------------------------------------------------------------------------
void ReorderDraftBlocks::undo()
{
    qCDebug(vUndo, "Undo.");
    reorder(m_oldOrder);
}

//---------------------------------------------------------------------------------------------------------------------
void ReorderDraftBlocks::redo()
{
    qCDebug(vUndo, "Redo.");
    reorder(m_newOrder);
}

//---------------------------------------------------------------------------------------------------------------------
void ReorderDraftBlocks::reorder(const QStringList &order)
{
    if (!apply(doc->documentElement(), order))
    {
        qCDebug(vUndo, "The draft blocks changed, their order was left alone.");
        return;
    }
    emit NeedFullParsing();
}

//---------------------------------------------------------------------------------------------------------------------
ReorderDraftBlocks *ReorderDraftBlocks::create(VAbstractPattern *doc, const QStringList &newOrder, QString *error)
{
    if (error != nullptr)
    {
        error->clear();
    }
    if (doc == nullptr)
    {
        return nullptr;
    }
    const QDomElement pattern = doc->documentElement();
    if (blockNames(pattern) == newOrder)
    {
        return nullptr;
    }
    const QString problem = check(pattern, newOrder);
    if (!problem.isEmpty())
    {
        if (error != nullptr)
        {
            *error = problem;
        }
        return nullptr;
    }
    return new ReorderDraftBlocks(doc, newOrder);
}

//---------------------------------------------------------------------------------------------------------------------
QStringList ReorderDraftBlocks::blockNames(const QDomElement &pattern)
{
    QStringList names;
    const QVector<QDomElement> blocks = draftBlocks(pattern);
    for (const QDomElement &block : blocks)
    {
        names.append(block.attribute(attrName));
    }
    return names;
}

//---------------------------------------------------------------------------------------------------------------------
QStringList ReorderDraftBlocks::moved(const QStringList &order, int from, int to)
{
    QStringList result = order;
    if (from >= 0 && from < result.size() && to >= 0 && to < result.size() && from != to)
    {
        result.move(from, to);
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
QMap<QString, QStringList> ReorderDraftBlocks::dependencies(const QDomElement &pattern)
{
    const QVector<BlockFacts> facts = collectFacts(pattern);
    const QVector<QSet<int>> dependsOn = collectDependencies(facts);

    QMap<QString, QStringList> result;
    for (int i = 0; i < facts.size(); ++i)
    {
        QStringList names;
        for (int j = 0; j < facts.size(); ++j)
        {
            if (dependsOn.at(i).contains(j))
            {
                names.append(facts.at(j).name);
            }
        }
        result.insert(facts.at(i).name, names);
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
QString ReorderDraftBlocks::check(const QDomElement &pattern, const QStringList &newOrder)
{
    const QVector<BlockFacts> facts = collectFacts(pattern);

    QStringList names;
    for (const BlockFacts &block : facts)
    {
        names.append(block.name);
    }
    QStringList sortedOld = names;
    QStringList sortedNew = newOrder;
    sortedOld.sort();
    sortedNew.sort();
    if (sortedOld != sortedNew || sortedOld.removeDuplicates() > 0)
    {
        return tr("The steps changed in the meantime. Please try again.");
    }

    const QVector<QSet<int>> dependsOn = collectDependencies(facts);
    for (int i = 0; i < facts.size(); ++i)
    {
        for (const int j : dependsOn.at(i))
        {
            // Block i needs block j. Refuse if j is above i now and would be below it afterwards.
            if (j < i && newOrder.indexOf(names.at(i)) < newOrder.indexOf(names.at(j)))
            {
                return tr("The step \"%1\" cannot be placed above the step \"%2\": it is built on points or curves "
                          "of \"%2\".").arg(names.at(i), names.at(j));
            }
        }
    }
    return QString();
}

//---------------------------------------------------------------------------------------------------------------------
bool ReorderDraftBlocks::apply(QDomElement pattern, const QStringList &order)
{
    const QVector<QDomElement> blocks = draftBlocks(pattern);
    if (blocks.size() != order.size())
    {
        return false;
    }
    QVector<QDomElement> sorted;
    for (const QString &name : order)
    {
        for (const QDomElement &block : blocks)
        {
            if (block.attribute(attrName) == name && !sorted.contains(block))
            {
                sorted.append(block);
                break;
            }
        }
    }
    if (sorted.size() != blocks.size())
    {
        return false;
    }

    // A placeholder keeps every place a block had, so that comments or other elements between the blocks stay
    // where they are.
    QDomDocument document = pattern.ownerDocument();
    QVector<QDomNode> places;
    for (const QDomElement &block : blocks)
    {
        places.append(pattern.insertBefore(document.createElement(QStringLiteral("placeholder")), block));
    }
    for (const QDomElement &block : blocks)
    {
        pattern.removeChild(block);
    }
    for (int i = 0; i < places.size(); ++i)
    {
        pattern.replaceChild(sorted.at(i), places.at(i));
    }
    return true;
}
