/***************************************************************************
 **  @file   duplicate_draftblock.h
 **
 **  @brief  Undo command that inserts a copy of a draft block.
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

#ifndef DUPLICATE_DRAFTBLOCK_H
#define DUPLICATE_DRAFTBLOCK_H

#include <QDomElement>
#include <QPointer>
#include <QString>

#include "vundocommand.h"

class QComboBox;

class DuplicateDraftBlock : public VUndoCommand
{
    Q_OBJECT
public:
                  DuplicateDraftBlock(VAbstractPattern *doc, const QDomElement &block, const QString &sourceName,
                                      const QString &insertAfterName, QComboBox *combo,
                                      QUndoCommand *parent = nullptr);
    virtual      ~DuplicateDraftBlock() override = default;
    virtual void  undo() override;
    virtual void  redo() override;

private:
    Q_DISABLE_COPY(DuplicateDraftBlock)
    QDomElement          m_block;
    QString              m_newName;
    QString              m_sourceName;
    QString              m_insertAfterName;
    QPointer<QComboBox>  m_combo;

    void selectBlock(const QString &name);
};

#endif // DUPLICATE_DRAFTBLOCK_H
