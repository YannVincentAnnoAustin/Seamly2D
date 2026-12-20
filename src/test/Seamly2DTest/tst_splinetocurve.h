/***************************************************************************
 **  @file   tst_splinetocurve.h
 **
 **  @brief  Tests for replacing a spline path by one curve in the pattern file.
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

#ifndef TST_SPLINETOCURVE_H
#define TST_SPLINETOCURVE_H

#include <QObject>

class TST_SplineToCurve : public QObject
{
    Q_OBJECT
public:
    explicit TST_SplineToCurve(QObject *parent = nullptr);

private slots:
    void renamesCurveVariables() const;
    void leavesOtherNamesAlone() const;
    void singleSegmentMapsToCurve() const;
    void multiSegmentUseIsReported() const;
    void rewritesPatternElements() const;
    void refusesOperationSource() const;
};

#endif // TST_SPLINETOCURVE_H
