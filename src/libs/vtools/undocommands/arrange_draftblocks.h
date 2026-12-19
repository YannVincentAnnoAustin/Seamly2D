/***************************************************************************
 **  @file   arrange_draftblocks.h
 **
 **  @brief  Undo command that moves the base points of draft blocks.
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

#ifndef ARRANGE_DRAFTBLOCKS_H
#define ARRANGE_DRAFTBLOCKS_H

#include <QString>
#include <QVector>

#include "vundocommand.h"

/**
 * @brief The ArrangeDraftBlocks class moves base points (and with them their draft blocks) in one undo step.
 * Coordinates are kept as the strings written in the file, so undo restores them exactly.
 */
class ArrangeDraftBlocks : public VUndoCommand
{
    Q_OBJECT
public:
    struct PointMove
    {
        quint32 id = 0;
        QString oldX;
        QString oldY;
        QString newX;
        QString newY;
    };

                  ArrangeDraftBlocks(VAbstractPattern *doc, const QVector<PointMove> &moves, const QString &text,
                                     QUndoCommand *parent = nullptr);
    virtual      ~ArrangeDraftBlocks() override = default;
    virtual void  undo() override;
    virtual void  redo() override;

private:
    Q_DISABLE_COPY(ArrangeDraftBlocks)
    QVector<PointMove> m_moves;

    void apply(bool forward);
};

#endif // ARRANGE_DRAFTBLOCKS_H
