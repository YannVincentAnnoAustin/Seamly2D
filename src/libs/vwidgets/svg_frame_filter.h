/***************************************************************************
 **  @file   svg_frame_filter.h
 **
 **  @brief  Drops SVG elements that lie completely outside the export frame.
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

#ifndef SVG_FRAME_FILTER_H
#define SVG_FRAME_FILTER_H

#include <QDomElement>
#include <QRectF>

/**
 * Removes the drawing elements below @p root whose geometry lies completely outside @p frame (with 1 unit of
 * tolerance), following the transform matrices of their groups. Groups that become empty go as well. Returns the
 * number of drawing elements removed. Illustrator would otherwise grow the import by such stray elements.
 */
int removeOutsideFrame(QDomElement root, const QRectF &frame);

#endif // SVG_FRAME_FILTER_H
