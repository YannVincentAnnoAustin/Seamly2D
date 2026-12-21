/***************************************************************************
 **  @file   draftblock_duplicator.cpp
 **
 **  @brief  Creates a complete copy of a draft block inside a pattern document.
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

#include "draftblock_duplicator.h"

#include <QDomNamedNodeMap>
#include <QDomNode>
#include <QDomNodeList>
#include <QDomText>
#include <QRegularExpression>
#include <algorithm>

#include "../qmuparser/qmudef.h"

namespace
{
// Built-in variables that contain point names (longest first).
const QStringList &curvePrefixes()
{
    static QStringList prefixes;
    if (prefixes.isEmpty())
    {
        prefixes = QStringList {
            "Angle1SplPath", "Angle2SplPath", "C1LengthSplPath", "C2LengthSplPath", "Radius1ElArc",
            "Radius2ElArc", "Angle1ElArc", "Angle2ElArc", "C1LengthSpl", "C2LengthSpl", "Angle1Spl",
            "Angle2Spl", "RadiusArc", "Angle1Arc", "Angle2Arc", "AngleLine", "SplPath", "ElArc", "Line",
            "Spl", "Arc"};
        std::sort(prefixes.begin(), prefixes.end(),
                  [](const QString &a, const QString &b) { return a.length() > b.length(); });
    }
    return prefixes;
}

bool isUInt(const QString &s)
{
    if (s.isEmpty())
    {
        return false;
    }
    for (const QChar c : s)
    {
        if (!c.isDigit())
        {
            return false;
        }
    }
    return true;
}

QVector<QDomElement> childElements(const QDomElement &e)
{
    QVector<QDomElement> out;
    for (QDomNode n = e.firstChild(); !n.isNull(); n = n.nextSibling())
    {
        if (n.isElement())
        {
            out.append(n.toElement());
        }
    }
    return out;
}

template <typename F>
void walk(const QDomElement &e, F fn)
{
    fn(e);
    for (QDomNode n = e.firstChild(); !n.isNull(); n = n.nextSibling())
    {
        if (n.isElement())
        {
            walk(n.toElement(), fn);
        }
    }
}

QString applyAffix(const QString &name, const DraftBlockDuplicator::Options &o)
{
    return o.affixAtFront ? o.affix + name : name + o.affix;
}

// Planned names: old name -> new name, including names of operation results (source name + suffix).
QHash<QString, QString> planNames(const DraftBlockDuplicator::BlockNames &info,
                                  const DraftBlockDuplicator::Options &o)
{
    QHash<QString, QString> nameMap;
    QHash<QString, QString> newById;
    for (auto it = info.byId.constBegin(); it != info.byId.constEnd(); ++it)
    {
        if (info.explicitNames.contains(it.value()))
        {
            nameMap.insert(it.value(), applyAffix(it.value(), o));
            newById.insert(it.key(), applyAffix(it.value(), o));
        }
    }
    for (const QStringList &imp : info.implied)
    {
        const QString srcNew = newById.value(imp.at(1));
        if (srcNew.isEmpty())
        {
            continue;
        }
        nameMap.insert(imp.at(0), srcNew + imp.at(2));
        newById.insert(imp.at(3), srcNew + imp.at(2));
    }
    return nameMap;
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
// Attributes that hold an object id (pattern schema v0.7.6).
const QSet<QString> &DraftBlockDuplicator::idAttributes()
{
    static const QSet<QString> attrs {
        "id", "idObject", "idTool", "firstPoint", "secondPoint", "thirdPoint", "basePoint", "pShoulder",
        "p1Line", "p2Line", "splinePath", "spline", "p1Line1", "p1Line2", "p2Line1", "p2Line2", "center",
        "axisP1", "axisP2", "arc", "elArc", "curve", "curve1", "curve2", "firstArc", "secondArc", "c1Center",
        "c2Center", "tangent", "cCenter", "point1", "point2", "point3", "point4", "dartP1", "dartP2", "dartP3",
        "baseLineP1", "baseLineP2", "pSpline", "start", "end", "path", "object", "tool", "centerAnchor",
        "topLeftAnchor", "bottomRightAnchor", "topAnchor", "bottomAnchor", "centerPin", "topLeftPin",
        "bottomRightPin", "topPin", "bottomPin", "basepoint"};
    return attrs;
}

//---------------------------------------------------------------------------------------------------------------------
// Attributes that may contain a formula.
const QStringList &DraftBlockDuplicator::formulaAttributes()
{
    static const QStringList attrs {
        "length", "angle", "angle1", "angle2", "length1", "length2", "radius", "radius1", "radius2",
        "rotationAngle", "c1Radius", "c2Radius", "cRadius", "formula", "kAsm1", "kAsm2", "kCurve", "width",
        "height", "rotation", "before", "after", "foldPosition", "notchLength", "notchWidth", "notchAngle",
        "arrowLength", "f1", "f2"};
    return attrs;
}

//---------------------------------------------------------------------------------------------------------------------
QVector<quint32> DraftBlockDuplicator::definedIds(const QDomElement &block)
{
    QVector<quint32> ids;
    walk(block, [&ids](const QDomElement &e)
    {
        const QString id = e.attribute("id");
        if (isUInt(id))
        {
            ids.append(id.toUInt());
        }
        if (e.tagName() == "item" && e.parentNode().toElement().tagName() == "destination"
            && isUInt(e.attribute("idObject")))
        {
            ids.append(e.attribute("idObject").toUInt());
        }
        if (e.tagName() == "point" && e.attribute("type") == "trueDarts")
        {
            for (const QString &a : {QStringLiteral("point1"), QStringLiteral("point2")})
            {
                if (isUInt(e.attribute(a)))
                {
                    ids.append(e.attribute(a).toUInt());
                }
            }
        }
    });
    return ids;
}

//---------------------------------------------------------------------------------------------------------------------
void DraftBlockDuplicator::remapIds(const QDomElement &root, const std::function<QString(const QString &)> &mapId)
{
    walk(root, [&mapId](const QDomElement &e)
    {
        QDomElement el = e;
        const QString tag = el.tagName();
        const QDomNamedNodeMap attrs = el.attributes();
        QVector<QPair<QString, QString>> changes;
        for (int a = 0; a < attrs.count(); ++a)
        {
            const QDomAttr attr = attrs.item(a).toAttr();
            const QString an = attr.name();
            const QString av = attr.value();
            if (idAttributes().contains(an) && isUInt(av))
            {
                if ((an == "start" || an == "end" || an == "path") && tag != "record")
                {
                    continue;
                }
                if ((an == "object" || an == "tool") && tag != "item")
                {
                    continue;
                }
                if (an == "basepoint" && tag != "image")
                {
                    continue;
                }
                const QString nv = mapId(av);
                if (nv != av)
                {
                    changes.append(qMakePair(an, nv));
                }
            }
        }
        for (const auto &c : changes)
        {
            el.setAttribute(c.first, c.second);
        }
        // ids as text content (anchors, union tool children)
        if ((tag == "record" && el.parentNode().toElement().tagName() == "anchors") || tag == "child")
        {
            const QString t = el.text().trimmed();
            if (isUInt(t))
            {
                const QString nt = mapId(t);
                if (nt != t)
                {
                    while (el.hasChildNodes())
                    {
                        el.removeChild(el.firstChild());
                    }
                    el.appendChild(el.ownerDocument().createTextNode(nt));
                }
            }
        }
    });
}

//---------------------------------------------------------------------------------------------------------------------
QStringList DraftBlockDuplicator::BlockNames::all() const
{
    QStringList names = explicitNames;
    for (const QStringList &imp : implied)
    {
        names.append(imp.at(0));
    }
    return names;
}

//---------------------------------------------------------------------------------------------------------------------
bool DraftBlockDuplicator::FormulaContext::mapName(const QString &word, QString &out) const
{
    auto it = nameMap.constFind(word);
    if (it != nameMap.constEnd())
    {
        out = it.value();
        return true;
    }
    // copies made by operations: name + suffix (possibly several times)
    for (const QString &s : suffixes)
    {
        if (word.length() > s.length() && word.endsWith(s))
        {
            QString base;
            if (mapName(word.left(word.length() - s.length()), base))
            {
                out = base + s;
                return true;
            }
        }
    }
    return false;
}

//---------------------------------------------------------------------------------------------------------------------
bool DraftBlockDuplicator::FormulaContext::isName(const QString &word) const
{
    QString dummy;
    return otherNames.contains(word) || mapName(word, dummy);
}

//---------------------------------------------------------------------------------------------------------------------
QString DraftBlockDuplicator::renameFormula(const QString &formula, const FormulaContext &ctx)
{
    if (formula.isEmpty() || !formula.contains(QLatin1Char('_')))
    {
        return formula;
    }

    static const QRegularExpression token(QStringLiteral("[#@]?[\\p{L}_][\\p{L}\\p{N}_]*"));
    QString result;
    int last = 0;
    QRegularExpressionMatchIterator it = token.globalMatch(formula);
    while (it.hasNext())
    {
        const QRegularExpressionMatch m = it.next();
        result += formula.mid(last, m.capturedStart() - last);
        last = m.capturedEnd();
        QString tok = m.captured();

        if (!tok.startsWith(QLatin1Char('#')) && !tok.startsWith(QLatin1Char('@')))
        {
            for (const QString &pre : curvePrefixes())
            {
                if (!tok.startsWith(pre + QLatin1Char('_')))
                {
                    continue;
                }
                const bool isArc = pre.endsWith(QLatin1String("Arc"));
                const QStringList parts = tok.mid(pre.length() + 1).split(QLatin1Char('_'));
                const int n = parts.size();

                // Split the parts into words so that as much as possible consists of known point names
                // (point names may contain underscores).
                struct Best { int covered = 0; int words = 0; QVector<QPair<QString, bool>> list; };
                QVector<Best> best(n + 1);
                for (int i = n - 1; i >= 0; --i)
                {
                    bool have = false;
                    Best cand;
                    for (int j = n; j > i; --j)
                    {
                        const QString w = parts.mid(i, j - i).join(QLatin1Char('_'));
                        const bool known = ctx.isName(w);
                        if (!known && j - i > 1)
                        {
                            continue;
                        }
                        const Best &rest = best.at(j);
                        const int covered = rest.covered + (known ? j - i : 0);
                        const int words = rest.words + 1;
                        if (!have || covered > cand.covered || (covered == cand.covered && words < cand.words))
                        {
                            cand.covered = covered;
                            cand.words = words;
                            cand.list = rest.list;
                            cand.list.prepend(qMakePair(w, known));
                            have = true;
                        }
                    }
                    best[i] = cand;
                }

                QStringList out;
                bool seenName = false;
                bool idDone = false;
                const QVector<QPair<QString, bool>> &words = best.at(0).list;
                for (int q = 0; q < words.size(); ++q)
                {
                    const QString &w = words.at(q).first;
                    if (words.at(q).second)
                    {
                        QString mapped;
                        if (ctx.mapName(w, mapped))
                        {
                            out.append(mapped);
                        }
                        else
                        {
                            ctx.foreign.insert(w);
                            out.append(w);
                        }
                        seenName = true;
                        continue;
                    }
                    if (w == QLatin1String("Seg"))
                    {
                        out.append(w);
                        if (q + 1 < words.size())
                        {
                            out.append(words.at(++q).first);
                        }
                        continue;
                    }
                    if (isArc && seenName && !idDone)
                    {
                        static const QRegularExpression num(QStringLiteral("^(\\d+)(.*)$"));
                        const QRegularExpressionMatch mm = num.match(w);
                        if (mm.hasMatch())
                        {
                            out.append(ctx.mapId(mm.captured(1)) + mm.captured(2));
                            idDone = true;
                            continue;
                        }
                    }
                    out.append(w);
                }
                tok = pre + QLatin1Char('_') + out.join(QLatin1Char('_'));
                break;
            }
        }
        result += tok;
    }
    result += formula.mid(last);
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
DraftBlockDuplicator::BlockNames DraftBlockDuplicator::blockNames(const QDomElement &block)
{
    BlockNames info;
    const QDomElement calc = block.firstChildElement("calculation");
    if (calc.isNull())
    {
        return info;
    }
    for (const QDomElement &e : childElements(calc))
    {
        if (e.tagName() == "point")
        {
            if (e.hasAttribute("name") && !e.attribute("name").isEmpty())
            {
                info.byId.insert(e.attribute("id"), e.attribute("name"));
                info.explicitNames.append(e.attribute("name"));
            }
            if (e.attribute("type") == "trueDarts")
            {
                if (!e.attribute("name1").isEmpty())
                {
                    info.byId.insert(e.attribute("point1"), e.attribute("name1"));
                    info.explicitNames.append(e.attribute("name1"));
                }
                if (!e.attribute("name2").isEmpty())
                {
                    info.byId.insert(e.attribute("point2"), e.attribute("name2"));
                    info.explicitNames.append(e.attribute("name2"));
                }
            }
        }
        else if (e.tagName() == "operation")
        {
            const QString suffix = e.attribute("suffix");
            if (!suffix.isEmpty() && !info.suffixes.contains(suffix))
            {
                info.suffixes.append(suffix);
            }
            const QVector<QDomElement> src = childElements(e.firstChildElement("source"));
            const QVector<QDomElement> dst = childElements(e.firstChildElement("destination"));
            for (int i = 0; i < src.size() && i < dst.size(); ++i)
            {
                const QString srcId = src.at(i).attribute("idObject");
                if (info.byId.contains(srcId))
                {
                    const QString name = info.byId.value(srcId) + suffix; // Seamly names copies "name + suffix"
                    const QString dstId = dst.at(i).attribute("idObject");
                    info.byId.insert(dstId, name);
                    info.implied.append({name, srcId, suffix, dstId});
                }
            }
        }
    }
    std::sort(info.suffixes.begin(), info.suffixes.end(),
              [](const QString &a, const QString &b) { return a.length() > b.length(); });
    return info;
}

//---------------------------------------------------------------------------------------------------------------------
QVector<QDomElement> DraftBlockDuplicator::draftBlocks(const QDomDocument &doc)
{
    QVector<QDomElement> blocks;
    for (const QDomElement &e : childElements(doc.documentElement()))
    {
        if (e.tagName() == "draftBlock")
        {
            blocks.append(e);
        }
    }
    return blocks;
}

//---------------------------------------------------------------------------------------------------------------------
bool DraftBlockDuplicator::isValidName(const QString &name)
{
    static const QRegularExpression rx(NameRegExp());
    return rx.match(name).hasMatch();
}

//---------------------------------------------------------------------------------------------------------------------
bool DraftBlockDuplicator::isValidAffix(const QString &affix)
{
    return !affix.isEmpty() && isValidName(QStringLiteral("A") + affix);
}

//---------------------------------------------------------------------------------------------------------------------
QString DraftBlockDuplicator::suggestBlockName(const QDomDocument &doc, const QString &base)
{
    QSet<QString> names;
    for (const QDomElement &b : draftBlocks(doc))
    {
        names.insert(b.attribute("name"));
    }
    QString name = tr("%1 copy").arg(base);
    int i = 2;
    while (names.contains(name))
    {
        name = tr("%1 copy %2").arg(base).arg(i++);
    }
    return name;
}

//---------------------------------------------------------------------------------------------------------------------
QString DraftBlockDuplicator::suggestAffix(const QDomDocument &doc, const QString &sourceBlock, bool atFront)
{
    QSet<QString> existing;
    QDomElement src;
    for (const QDomElement &b : draftBlocks(doc))
    {
        for (const QString &n : blockNames(b).all())
        {
            existing.insert(n);
        }
        if (b.attribute("name") == sourceBlock)
        {
            src = b;
        }
    }
    if (src.isNull())
    {
        return atFront ? QStringLiteral("K") : QStringLiteral("k");
    }
    const BlockNames info = blockNames(src);
    const QStringList candidates = atFront ? QStringList{"K", "V", "B", "N", "X", "Y", "Z"}
                                           : QStringList{"k", "v", "b", "n", "x", "y", "z"};
    for (int round = 0; round < 50; ++round)
    {
        for (const QString &c : candidates)
        {
            Options o;
            o.affix = round ? c + QString::number(round + 1) : c;
            o.affixAtFront = atFront;
            const QHash<QString, QString> plan = planNames(info, o);
            bool ok = true;
            for (auto it = plan.constBegin(); it != plan.constEnd() && ok; ++it)
            {
                ok = !existing.contains(it.value()) && isValidName(it.value());
            }
            if (ok)
            {
                return o.affix;
            }
        }
    }
    return QStringLiteral("copy");
}

//---------------------------------------------------------------------------------------------------------------------
DraftBlockDuplicator::Result DraftBlockDuplicator::duplicate(const QDomDocument &doc, const Options &o,
                                                             quint32 minFreeId)
{
    Result r;
    const QVector<QDomElement> blocks = draftBlocks(doc);
    int srcIdx = -1;
    for (int i = 0; i < blocks.size(); ++i)
    {
        if (blocks.at(i).attribute("name") == o.sourceBlock)
        {
            srcIdx = i;
        }
    }
    if (srcIdx < 0)
    {
        r.error = tr("Draft block \"%1\" not found.").arg(o.sourceBlock);
        return r;
    }
    const QDomElement src = blocks.at(srcIdx);

    const QString blockName = o.newBlock.trimmed();
    if (blockName.isEmpty())
    {
        r.error = tr("Please enter a name for the new draft block.");
        return r;
    }
    for (const QDomElement &b : blocks)
    {
        if (b.attribute("name") == blockName)
        {
            r.error = tr("A draft block named \"%1\" already exists.").arg(blockName);
            return r;
        }
    }

    Options opt = o;
    opt.affix = o.affix.trimmed();
    if (opt.affix.isEmpty())
    {
        r.error = tr("Please enter an affix for the point names.");
        return r;
    }
    if (!isValidAffix(opt.affix))
    {
        r.error = tr("The affix must not contain spaces, dots, commas, brackets or math operators.");
        return r;
    }
    if (opt.affixAtFront && opt.affix.at(0).isDigit())
    {
        r.error = tr("An affix in front must not start with a digit, because point names must start with a "
                     "letter.");
        return r;
    }

    // --- id ownership and offset
    QVector<QPair<quint32, int>> owner;
    quint32 maxId = minFreeId > 0 ? minFreeId - 1 : 0;
    for (int bi = 0; bi < blocks.size(); ++bi)
    {
        for (quint32 id : definedIds(blocks.at(bi)))
        {
            owner.append(qMakePair(id, bi));
            maxId = qMax(maxId, id);
        }
    }
    std::sort(owner.begin(), owner.end(),
              [](const QPair<quint32, int> &a, const QPair<quint32, int> &b) { return a.first < b.first; });
    auto ownerOf = [&owner](quint32 id) -> int
    {   // explicit, or implicit (nearest smaller defined id)
        auto it = std::upper_bound(owner.begin(), owner.end(), id,
                                   [](quint32 v, const QPair<quint32, int> &p) { return v < p.first; });
        if (it == owner.begin())
        {
            return -1;
        }
        return (it - 1)->second;
    };
    const quint32 offset = static_cast<quint32>((static_cast<quint64>(maxId) + 10 + 999) / 1000 * 1000);
    r.offset = offset;
    int foreignIds = 0;
    auto mapId = [&](const QString &v) -> QString
    {
        if (!isUInt(v) || v == QLatin1String("0"))
        {
            return v;
        }
        const quint32 n = v.toUInt();
        if (ownerOf(n) == srcIdx)
        {
            return QString::number(n + offset);
        }
        ++foreignIds;
        return v;
    };

    // --- names
    const BlockNames info = blockNames(src);
    const QHash<QString, QString> nameMap = planNames(info, opt);

    QSet<QString> existing;
    for (const QDomElement &b : blocks)
    {
        for (const QString &n : blockNames(b).all())
        {
            existing.insert(n);
        }
    }
    QStringList clashes;
    QStringList invalid;
    for (auto it = nameMap.constBegin(); it != nameMap.constEnd(); ++it)
    {
        if (existing.contains(it.value()))
        {
            clashes.append(it.value());
        }
        if (!isValidName(it.value()))
        {
            invalid.append(it.value());
        }
    }
    clashes.sort();
    invalid.sort();
    if (!clashes.isEmpty())
    {
        r.error = tr("These point names already exist in the file: %1. Please choose another affix.")
                      .arg(clashes.mid(0, 12).join(QStringLiteral(", ")) + (clashes.size() > 12 ? " ..." : ""));
        return r;
    }
    if (!invalid.isEmpty())
    {
        r.error = tr("Invalid point names: %1").arg(invalid.mid(0, 12).join(QStringLiteral(", ")));
        return r;
    }

    FormulaContext ctx;
    ctx.nameMap = nameMap;
    ctx.otherNames = existing;
    ctx.suffixes = info.suffixes;
    ctx.mapId = mapId;

    // --- copy
    QDomElement copy = src.cloneNode(true).toElement();
    copy.setAttribute("name", blockName);

    const QDomElement calc = copy.firstChildElement("calculation");
    for (const QDomElement &e : childElements(calc))
    {
        if (e.tagName() != "point")
        {
            continue;
        }
        QDomElement el = e;
        if (!el.attribute("name").isEmpty())
        {
            el.setAttribute("name", nameMap.value(el.attribute("name"), el.attribute("name")));
        }
        if (el.attribute("type") == "trueDarts")
        {
            for (const QString &a : {QStringLiteral("name1"), QStringLiteral("name2")})
            {
                if (!el.attribute(a).isEmpty())
                {
                    el.setAttribute(a, nameMap.value(el.attribute(a), el.attribute(a)));
                }
            }
        }
    }

    auto clear = [](QDomElement el)
    {
        while (!el.isNull() && el.hasChildNodes())
        {
            el.removeChild(el.firstChild());
        }
    };
    QDomElement modeling = copy.firstChildElement("modeling");
    QDomElement pieces = copy.firstChildElement("pieces");
    QDomElement groups = copy.firstChildElement("groups");
    if (!opt.copyPieces)
    {
        clear(modeling);
        clear(pieces);
    }
    if (!opt.copyGroups)
    {
        clear(groups);
    }

    // ids and formulas
    remapIds(copy, mapId);
    walk(copy, [&](const QDomElement &e)
    {
        QDomElement el = e;
        for (const QString &fa : formulaAttributes())
        {
            if (el.hasAttribute(fa))
            {
                const QString v = el.attribute(fa);
                const QString nv = renameFormula(v, ctx);
                if (nv != v)
                {
                    el.setAttribute(fa, nv);
                    ++r.formulas;
                }
            }
        }
    });

    if (opt.copyPieces)
    {
        for (QDomElement pc : childElements(pieces))
        {
            if (pc.tagName() != "piece")
            {
                continue;
            }
            const QString name = pc.attribute("name") + opt.pieceSuffix;
            pc.setAttribute("name", name);
            r.pieces.append(name);
        }
    }
    if (opt.copyGroups)
    {
        for (QDomElement g : childElements(groups))
        {
            if (g.hasAttribute("name"))
            {
                g.setAttribute("name", g.attribute("name") + QStringLiteral(" (") + blockName + QLatin1Char(')'));
            }
        }
    }

    r.block = copy;
    r.points = nameMap.size();
    r.foreignIds = foreignIds;
    r.foreignNames = ctx.foreign.values();
    r.foreignNames.sort();
    for (const QString &n : info.explicitNames.mid(0, 4))
    {
        r.examples.append(n + QString::fromUtf8(" \u2192 ") + nameMap.value(n));
    }
    return r;
}
