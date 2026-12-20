/***************************************************************************
 **  @file   tst_curvefit.h
 **
 **  @brief  Tests for fitting one cubic curve to the points of a spline path.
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

#ifndef TST_CURVEFIT_H
#define TST_CURVEFIT_H

#include <QObject>

class TST_CurveFit : public QObject
{
    Q_OBJECT
public:
    explicit TST_CurveFit(QObject *parent = nullptr);

private slots:
    void exactCubicIsFound() const;
    void straightLineFitsExactly() const;
    void sCurveDeviates() const;
};

#endif // TST_CURVEFIT_H
