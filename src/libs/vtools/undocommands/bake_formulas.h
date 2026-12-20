/***************************************************************************
 **  @file   bake_formulas.h
 **
 **  @brief  Undo command that replaces formulas by their values (bake measurements).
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

#ifndef BAKE_FORMULAS_H
#define BAKE_FORMULAS_H

#include <QString>
#include <QVector>

#include "vundocommand.h"

class VContainer;
struct VFormulaField;

/**
 * @brief The BakeFormulas class replaces formulas in the pattern file by their values in one undo step.
 * Elements are found again by their child index path from the document element, so the command still works
 * after other commands removed and restored them.
 */
class BakeFormulas : public VUndoCommand
{
    Q_OBJECT
public:
    struct Change
    {
        QVector<int> path;
        QString      attribute;
        QString      oldValue;
        QString      newValue;
    };

    static QVector<int> pathOf(const QDomElement &element);
    static bool         evaluate(const VContainer *data, const QString &formula, qreal &value);
    static QString      number(qreal value);
    static bool         bake(const VContainer *data, const QDomElement &element, const QString &formula,
                             QString &result);

    /**
     * True if @p formula needs no measurement or variable: a number, an expression of numbers and built-in
     * functions, or one that uses only CurrentLength / CurrentSeamAllowance (baking keeps those). An empty formula
     * counts as baked, one that does not parse does not.
     */
    static bool         isBaked(const QString &formula);

    /** Every formula of the pattern, curve control lengths and angles included. */
    static QVector<VFormulaField> collectFields(const VAbstractPattern *doc);

    /** Name of the draft block @p element is in, empty if none. */
    static QString      blockOf(const QDomElement &element);

    /** True if every formula of the draft block @p blockName is baked. */
    static bool         blockIsBaked(const VAbstractPattern *doc, const QString &blockName);

                  BakeFormulas(VAbstractPattern *doc, const QVector<Change> &changes, const QString &text,
                               QUndoCommand *parent = nullptr);
    virtual      ~BakeFormulas() override = default;
    virtual void  undo() override;
    virtual void  redo() override;

private:
    Q_DISABLE_COPY(BakeFormulas)
    QVector<Change> m_changes;

    QDomElement elementAt(const QVector<int> &path) const;
    void        apply(bool forward);
};

#endif // BAKE_FORMULAS_H
