/******************************************************************************
 *   @file   insert_baked_block.cpp
 **  @brief  Takes the baked, independent draft blocks of another pattern file into the open pattern.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#include "insert_baked_block.h"

#include <QComboBox>
#include <QHash>
#include <QSet>
#include <algorithm>
#include <limits>

#include "../ifc/xml/draftblock_duplicator.h"
#include "../ifc/xml/vabstractpattern.h"
#include "../tools/drawTools/free_block.h"
#include "../vmisc/logging.h"
#include "bake_formulas.h"

namespace
{
const QString aName = QStringLiteral("name");
const QString aType = QStringLiteral("type");
const QString aX = QStringLiteral("x");
const QString aY = QStringLiteral("y");
const QString tagPoint = QStringLiteral("point");
const QString typeSingle = QStringLiteral("single");

bool isId(const QString &text)
{
    if (text.isEmpty())
    {
        return false;
    }
    for (const QChar c : text)
    {
        if (!c.isDigit())
        {
            return false;
        }
    }
    return true;
}

QVector<QDomElement> draftBlocksOf(const QDomElement &root)
{
    QVector<QDomElement> blocks;
    for (QDomElement e = root.firstChildElement(); !e.isNull(); e = e.nextSiblingElement())
    {
        if (e.tagName() == VAbstractPattern::TagDraftBlock)
        {
            blocks.append(e);
        }
    }
    return blocks;
}

/**
 * Every id below @p root that stands for an object: the ids the elements carry, and the objects a union of pieces
 * creates without an element of their own (the file only lists them as children of the union).
 */
QVector<quint32> objectIds(const QDomElement &root)
{
    QVector<quint32> ids = DraftBlockDuplicator::definedIds(root);
    const QDomNodeList children = root.elementsByTagName(QStringLiteral("child"));
    for (int i = 0; i < children.size(); ++i)
    {
        const QString text = children.at(i).toElement().text().trimmed();
        if (isId(text))
        {
            ids.append(text.toUInt());
        }
    }
    return ids;
}

template <typename F>
void forEachElement(const QDomElement &root, F visit)
{
    QVector<QDomElement> stack{root};
    while (!stack.isEmpty())
    {
        const QDomElement element = stack.takeLast();
        visit(element);
        for (QDomElement e = element.lastChildElement(); !e.isNull(); e = e.previousSiblingElement())
        {
            stack.append(e);
        }
    }
}

/** The lengths a baked block stores in pattern units, by tag. Everything else is an angle, a count or pixels. */
const QHash<QString, QStringList> &lengthAttributes()
{
    static const QHash<QString, QStringList> attributes{
        {QStringLiteral("point"),
         {QStringLiteral("x"), QStringLiteral("y"), QStringLiteral("mx"), QStringLiteral("my")}},
        {QStringLiteral("spline"), {QStringLiteral("length1"), QStringLiteral("length2")}},
        {QStringLiteral("pathPoint"), {QStringLiteral("length1"), QStringLiteral("length2")}},
        {QStringLiteral("arc"), {QStringLiteral("radius"), QStringLiteral("length")}},
        {QStringLiteral("elArc"), {QStringLiteral("radius1"), QStringLiteral("radius2")}},
        {QStringLiteral("piece"), {QStringLiteral("mx"), QStringLiteral("my"), QStringLiteral("width")}},
        {QStringLiteral("node"),
         {QStringLiteral("before"), QStringLiteral("after"), QStringLiteral("notchLength"),
          QStringLiteral("notchWidth")}},
        {QStringLiteral("data"), {QStringLiteral("width"), QStringLiteral("height")}},
        {QStringLiteral("patternInfo"), {QStringLiteral("width"), QStringLiteral("height")}},
        {QStringLiteral("grainline"), {QStringLiteral("length"), QStringLiteral("arrowLength")}}};
    return attributes;
}

QString number(qreal value)
{
    return QString::number(value, 'g', 12);
}

/** Multiplies every length below @p block by @p scale. False names the first value that is not a plain number. */
bool scaleLengths(const QDomElement &block, qreal scale, QString *problem)
{
    bool ok = true;
    forEachElement(block, [&](const QDomElement &e)
    {
        const auto attributes = lengthAttributes().constFind(e.tagName());
        if (attributes == lengthAttributes().constEnd() || !ok)
        {
            return;
        }
        QDomElement element = e;
        for (const QString &attribute : attributes.value())
        {
            if (!element.hasAttribute(attribute) || element.attribute(attribute).trimmed().isEmpty())
            {
                continue;
            }
            bool isNumber = false;
            const qreal value = element.attribute(attribute).toDouble(&isNumber);
            if (!isNumber)
            {
                ok = false;
                *problem = element.attribute(attribute);
                return;
            }
            element.setAttribute(attribute, number(value * scale));
        }
    });
    return ok;
}

void shiftPoints(const QDomElement &block, qreal dx, qreal dy)
{
    const QDomElement calculation = block.firstChildElement(VAbstractPattern::TagCalculation);
    for (QDomElement e = calculation.firstChildElement(tagPoint); !e.isNull(); e = e.nextSiblingElement(tagPoint))
    {
        if (e.attribute(aType) == typeSingle)
        {
            e.setAttribute(aX, number(e.attribute(aX).toDouble() + dx));
            e.setAttribute(aY, number(e.attribute(aY).toDouble() + dy));
        }
    }
}

QString uniqueBlockName(const QString &base, const QSet<QString> &taken)
{
    if (!taken.contains(base))
    {
        return base;
    }
    int i = 2;
    while (taken.contains(base + QLatin1Char(' ') + QString::number(i)))
    {
        ++i;
    }
    return base + QLatin1Char(' ') + QString::number(i);
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
QRectF InsertBakedBlock::pointsRect(const QDomElement &element)
{
    qreal left = (std::numeric_limits<qreal>::max)();
    qreal top = left;
    qreal right = std::numeric_limits<qreal>::lowest();
    qreal bottom = right;
    bool found = false;
    forEachElement(element, [&](const QDomElement &e)
    {
        if (e.tagName() != tagPoint || e.attribute(aType) != typeSingle)
        {
            return;
        }
        bool okX = false;
        bool okY = false;
        const qreal x = e.attribute(aX).toDouble(&okX);
        const qreal y = e.attribute(aY).toDouble(&okY);
        if (okX && okY)
        {
            found = true;
            left = qMin(left, x);
            right = qMax(right, x);
            top = qMin(top, y);
            bottom = qMax(bottom, y);
        }
    });
    return found ? QRectF(QPointF(left, top), QPointF(right, bottom)) : QRectF();
}

//---------------------------------------------------------------------------------------------------------------------
QStringList InsertBakedBlock::danglingReferences(const QDomElement &root, const QDomElement &scope)
{
    QSet<QString> defined;
    for (const quint32 id : objectIds(scope))
    {
        defined.insert(QString::number(id));
    }

    // remapIds visits every place that holds an id; answering with the same id changes nothing.
    QSet<QString> references;
    DraftBlockDuplicator::remapIds(root, [&references](const QString &id)
    {
        if (id != QLatin1String("0"))
        {
            references.insert(id);
        }
        return id;
    });

    QStringList dangling;
    for (const QString &id : qAsConst(references))
    {
        if (!defined.contains(id))
        {
            dangling.append(id);
        }
    }
    std::sort(dangling.begin(), dangling.end(), [](const QString &a, const QString &b)
    {
        return a.toUInt() < b.toUInt();
    });
    return dangling;
}

//---------------------------------------------------------------------------------------------------------------------
InsertBakedBlock::Prepared InsertBakedBlock::prepare(const QDomDocument &source, QDomDocument &target,
                                                     const Options &options)
{
    Prepared result;
    const QVector<QDomElement> sourceBlocks = draftBlocksOf(source.documentElement());
    if (sourceBlocks.isEmpty())
    {
        result.error = tr("The file contains no draft block.");
        return result;
    }

    // --- only baked, independent blocks: nothing in them may need the measurements or variables of their file
    for (const QDomElement &block : sourceBlocks)
    {
        const QString blockName = block.attribute(aName);
        if (!FreeBlock::isFree(block.firstChildElement(VAbstractPattern::TagCalculation)))
        {
            result.error = tr("Draft block \"%1\" is not independent.").arg(blockName);
            return result;
        }
        QString formula;
        forEachElement(block, [&formula](const QDomElement &e)
        {
            for (const QString &attribute : DraftBlockDuplicator::formulaAttributes())
            {
                // The fold position of a label is a word, not a formula.
                if (formula.isEmpty() && attribute != QLatin1String("foldPosition") && e.hasAttribute(attribute)
                    && !BakeFormulas::isBaked(e.attribute(attribute)))
                {
                    formula = e.attribute(attribute);
                }
            }
        });
        if (!formula.isEmpty())
        {
            result.error = tr("Draft block \"%1\" still contains the formula \"%2\".").arg(blockName, formula);
            return result;
        }
    }

    // --- ids: the block keeps its inner order and moves as a whole behind everything the target uses
    const QVector<quint32> sourceIds = objectIds(source.documentElement());
    if (sourceIds.isEmpty())
    {
        result.error = tr("The file contains no objects.");
        return result;
    }
    const QStringList dangling = danglingReferences(source.documentElement(), source.documentElement());
    if (!dangling.isEmpty())
    {
        result.error = tr("The file refers to objects that do not exist (id %1).")
                           .arg(dangling.mid(0, 8).join(QStringLiteral(", ")));
        return result;
    }
    const quint32 sourceMin = *std::min_element(sourceIds.constBegin(), sourceIds.constEnd());
    const quint32 sourceMax = *std::max_element(sourceIds.constBegin(), sourceIds.constEnd());
    quint32 firstId = qMax<quint32>(options.minFreeId, 1);
    for (const quint32 id : objectIds(target.documentElement()))
    {
        firstId = qMax(firstId, id + 1);
    }
    if (static_cast<quint64>(firstId) + (sourceMax - sourceMin) >= (std::numeric_limits<quint32>::max)())
    {
        result.error = tr("The pattern has no room for more objects.");
        return result;
    }
    result.firstId = firstId;
    result.lastId = firstId + (sourceMax - sourceMin);
    const auto mapId = [firstId, sourceMin](const QString &id) -> QString
    {
        if (!isId(id) || id == QLatin1String("0"))
        {
            return id;
        }
        return QString::number(id.toUInt() - sourceMin + firstId);
    };

    // --- names in use
    QSet<QString> blockNames;
    QSet<QString> pointNames;
    for (const QDomElement &block : draftBlocksOf(target.documentElement()))
    {
        blockNames.insert(block.attribute(aName));
        const QStringList names = DraftBlockDuplicator::blockNames(block).all();
        for (const QString &name : names)
        {
            pointNames.insert(name);
        }
    }
    QSet<QString> incoming;
    for (const QDomElement &block : sourceBlocks)
    {
        const QStringList names = DraftBlockDuplicator::blockNames(block).all();
        for (const QString &name : names)
        {
            incoming.insert(name);
        }
    }
    // One suffix for the whole insert: the same block a second time gets "_2" everywhere, a third time "_3".
    QString suffix;
    for (int n = 2; suffix.isEmpty(); ++n)
    {
        const QString candidate = QLatin1Char('_') + QString::number(n);
        bool free = true;
        for (const QString &name : qAsConst(incoming))
        {
            if (pointNames.contains(name)
                && (pointNames.contains(name + candidate) || incoming.contains(name + candidate)))
            {
                free = false;
                break;
            }
        }
        if (free)
        {
            suffix = candidate;
        }
    }

    // --- the copies
    for (const QDomElement &sourceBlock : sourceBlocks)
    {
        QDomElement block = target.importNode(sourceBlock, true).toElement();

        // Background images belong to the file they came from: their place and their picture file stay there.
        QDomElement images = block.firstChildElement(VAbstractPattern::TagDraftImages);
        while (!images.isNull() && images.hasChildNodes())
        {
            images.removeChild(images.firstChild());
        }

        DraftBlockDuplicator::remapIds(block, mapId);

        const QString name = uniqueBlockName(block.attribute(aName), blockNames);
        blockNames.insert(name);
        block.setAttribute(aName, name);
        result.names.append(name);

        const QDomElement calculation = block.firstChildElement(VAbstractPattern::TagCalculation);
        for (QDomElement e = calculation.firstChildElement(tagPoint); !e.isNull();
             e = e.nextSiblingElement(tagPoint))
        {
            const QString pointName = e.attribute(aName);
            if (!pointName.isEmpty() && pointNames.contains(pointName))
            {
                const QString renamed = pointName + suffix;
                if (!DraftBlockDuplicator::isValidName(renamed))
                {
                    result = Prepared();
                    result.error = tr("The point name \"%1\" is already used and can not be changed to \"%2\".")
                                       .arg(pointName, renamed);
                    return result;
                }
                e.setAttribute(aName, renamed);
                result.renamedPoints.append(pointName + QStringLiteral(" -> ") + renamed);
            }
        }

        if (!qFuzzyCompare(options.scale, 1.0))
        {
            QString problem;
            if (!scaleLengths(block, options.scale, &problem))
            {
                result = Prepared();
                result.error = tr("The value \"%1\" can not be converted to the unit of the open pattern.")
                                   .arg(problem);
                return result;
            }
        }
        result.blocks.append(block);
    }
    for (const QDomElement &block : qAsConst(result.blocks))
    {
        const QDomElement calculation = block.firstChildElement(VAbstractPattern::TagCalculation);
        for (QDomElement e = calculation.firstChildElement(tagPoint); !e.isNull();
             e = e.nextSiblingElement(tagPoint))
        {
            pointNames.insert(e.attribute(aName));
        }
    }

    // --- place: blocks of one file keep their arrangement and move together
    if (options.place)
    {
        QRectF all;
        for (const QDomElement &block : qAsConst(result.blocks))
        {
            const QRectF rect = pointsRect(block);
            all = all.isNull() ? rect : (rect.isNull() ? all : all.united(rect));
        }
        if (!all.isNull())
        {
            for (const QDomElement &block : qAsConst(result.blocks))
            {
                shiftPoints(block, options.topLeft.x() - all.left(), options.topLeft.y() - all.top());
            }
        }
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
void InsertBakedBlock::insertBlocks(QDomElement root, const QVector<QDomElement> &blocks)
{
    QDomElement after;
    const QVector<QDomElement> existing = draftBlocksOf(root);
    if (!existing.isEmpty())
    {
        after = existing.last();
    }
    for (const QDomElement &block : blocks)
    {
        const QDomNode copy = block.cloneNode(true);
        after = (after.isNull() ? root.appendChild(copy) : root.insertAfter(copy, after)).toElement();
    }
}

//---------------------------------------------------------------------------------------------------------------------
void InsertBakedBlock::removeBlocks(QDomElement root, const QStringList &names)
{
    const QVector<QDomElement> existing = draftBlocksOf(root);
    for (const QDomElement &block : existing)
    {
        if (names.contains(block.attribute(aName)))
        {
            root.removeChild(block);
        }
    }
}

//---------------------------------------------------------------------------------------------------------------------
InsertBakedBlock::InsertBakedBlock(VAbstractPattern *doc, const QVector<QDomElement> &blocks,
                                   const QString &previousBlock, QComboBox *combo, QUndoCommand *parent)
    : VUndoCommand(QDomElement(), doc, parent)
    , m_blocks(blocks)
    , m_names()
    , m_previousBlock(previousBlock)
    , m_combo(combo)
{
    for (const QDomElement &block : blocks)
    {
        m_names.append(block.attribute(aName));
    }
    setText(tr("insert basic block %1").arg(m_names.join(QStringLiteral(", "))));
}

//---------------------------------------------------------------------------------------------------------------------
void InsertBakedBlock::undo()
{
    qCDebug(vUndo, "Undo.");

    selectBlock(m_previousBlock);
    removeBlocks(doc->documentElement(), m_names);
    emit NeedFullParsing();
}

//---------------------------------------------------------------------------------------------------------------------
void InsertBakedBlock::redo()
{
    qCDebug(vUndo, "Redo.");

    insertBlocks(doc->documentElement(), m_blocks);
    emit NeedFullParsing();
    if (!m_names.isEmpty())
    {
        selectBlock(m_names.first());
    }
}

//---------------------------------------------------------------------------------------------------------------------
void InsertBakedBlock::selectBlock(const QString &name)
{
    if (m_combo.isNull())
    {
        doc->changeActiveDraftBlock(name);
        return;
    }
    const int index = m_combo->findText(name);
    if (index != -1)
    {
        m_combo->setCurrentIndex(index);
    }
}
