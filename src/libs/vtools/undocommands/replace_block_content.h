/***************************************************************************
 **  @file   replace_block_content.h
 **
 **  @brief  Undo command that swaps whole draft blocks, for changes that touch many elements.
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

#ifndef REPLACE_BLOCK_CONTENT_H
#define REPLACE_BLOCK_CONTENT_H

#include <QDomElement>
#include <QString>
#include <QVector>

#include "vundocommand.h"

/** One draft block before and after a change. The block is found by its name when the command runs. */
struct DraftBlockSwap
{
    QString     name;
    QDomElement before;
    QDomElement after;
};

class ReplaceBlockContent : public VUndoCommand
{
    Q_OBJECT
public:
    ReplaceBlockContent(VAbstractPattern *doc, const QVector<DraftBlockSwap> &swaps, const QString &text,
                        QUndoCommand *parent = nullptr);
    virtual ~ReplaceBlockContent() = default;

    virtual void undo() override;
    virtual void redo() override;

private:
    Q_DISABLE_COPY(ReplaceBlockContent)
    QVector<DraftBlockSwap> m_swaps;

    void apply(bool forward);
};

#endif // REPLACE_BLOCK_CONTENT_H
