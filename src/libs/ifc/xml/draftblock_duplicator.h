/***************************************************************************
 **  @file   draftblock_duplicator.h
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

#ifndef DRAFTBLOCK_DUPLICATOR_H
#define DRAFTBLOCK_DUPLICATOR_H

#include <QCoreApplication>
#include <QDomDocument>
#include <QDomElement>
#include <QHash>
#include <QMap>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>

/**
 * @brief The DraftBlockDuplicator class builds a copy of a draft block.
 *
 * The copy gets
 *  - new ids for every object (a constant offset, so that ids Seamly reserves implicitly,
 *    e.g. for the two arcs of "cut arc", stay consistent),
 *  - a prefix or suffix on every point name (point names must be unique in the whole file),
 *  - formulas rewritten to the new names and ids (Line_A_B, Spl_A_B, Arc_A_12, ...),
 *  - optionally copies of its pieces, internal paths and groups.
 *
 * The class only builds the element; inserting it is done by the DuplicateDraftBlock undo command.
 */
class DraftBlockDuplicator
{
    Q_DECLARE_TR_FUNCTIONS(DraftBlockDuplicator)
public:
    struct Options
    {
        QString sourceBlock;
        QString newBlock;
        QString affix;
        bool    affixAtFront   = false;
        bool    copyPieces     = true;
        bool    copyGroups     = true;
        QString pieceSuffix;
    };

    struct Result
    {
        QDomElement block;            // the new <draftBlock> element (not yet inserted)
        QString     error;            // empty on success
        quint32     offset   = 0;
        int         points   = 0;
        int         formulas = 0;
        QStringList pieces;
        QStringList foreignNames;     // names of other draft blocks referenced in formulas
        int         foreignIds = 0;   // object references to other draft blocks
        QStringList examples;
    };

    /**
     * @param doc        the pattern document
     * @param options    what to copy and how to name it
     * @param minFreeId  the first id that is guaranteed to be unused (e.g. VContainer::getId() + 1)
     */
    static Result duplicate(const QDomDocument &doc, const Options &options, quint32 minFreeId = 0);

    /** A point name affix that does not collide with existing names. */
    static QString suggestAffix(const QDomDocument &doc, const QString &sourceBlock, bool atFront);

    /** A free draft block name based on @p base ("<base> copy", "<base> copy 2", ...). */
    static QString suggestBlockName(const QDomDocument &doc, const QString &base);

    static bool isValidName(const QString &name);
    static bool isValidAffix(const QString &affix);

    /** Rewrites point names (and arc ids) inside the built-in variables of a formula. Public for tests. */
    struct FormulaContext;
    static QString renameFormula(const QString &formula, const FormulaContext &ctx);

    struct BlockNames
    {
        QHash<QString, QString> byId;                 // id -> point name
        QStringList             explicitNames;        // names written in the file
        QVector<QStringList>    implied;              // [name, source id, suffix, destination id]
        QStringList             suffixes;             // operation suffixes, longest first
        QStringList all() const;
    };
    static BlockNames blockNames(const QDomElement &block);

    /** Names of the attributes that hold an object id, and of those that may hold a formula. */
    static const QSet<QString> &idAttributes();
    static const QStringList &formulaAttributes();

    /** Every id an element below @p root defines, the ones Seamly creates implicitly for operations included. */
    static QVector<quint32> definedIds(const QDomElement &root);

    /**
     * Passes every object id that @p root and the elements below it define or refer to through @p mapId and writes
     * the answer back: id attributes, and ids that stand as text (anchors of a piece, children of a union).
     * Shared by the duplicator and by the macro window, so both know the same set of references.
     */
    static void remapIds(const QDomElement &root, const std::function<QString(const QString &)> &mapId);

private:
    static QVector<QDomElement> draftBlocks(const QDomDocument &doc);
};

struct DraftBlockDuplicator::FormulaContext
{
    QHash<QString, QString> nameMap;      // old point name -> new point name (this block)
    QSet<QString>           otherNames;   // point names of the whole file
    QStringList             suffixes;     // operation suffixes of the block
    std::function<QString(const QString &)> mapId;
    mutable QSet<QString>   foreign;

    bool    mapName(const QString &word, QString &out) const;
    bool    isName(const QString &word) const;
};

#endif // DRAFTBLOCK_DUPLICATOR_H
