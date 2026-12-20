/***************************************************************************
 **  @file   tst_areaoutline.h
 **
 **  @brief  Tests for ordering the border of an Option+clicked shape into a pattern piece path.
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
#ifndef TST_AREAOUTLINE_H
#define TST_AREAOUTLINE_H

#include <QObject>

class TST_AreaOutline : public QObject
{
    Q_OBJECT
public:
    explicit TST_AreaOutline(QObject *parent = nullptr);

private slots:
    void sortsPointsAlongTheOutline() const;
    void curveRunningBackwardsIsReversed() const;
    void curveAcrossTheOutlineStartIsNotReversed() const;
    void pointInsideACurveSpanIsDropped() const;
};

#endif // TST_AREAOUTLINE_H
