/***************************************************************************
 **  @file   line_style_presets.h
 **
 **  @brief  Ready-made line styles for the right-click menu of lines and curves.
 **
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

#ifndef LINE_STYLE_PRESETS_H
#define LINE_STYLE_PRESETS_H

#include <QCoreApplication>
#include <QDomElement>
#include <QIcon>
#include <QList>
#include <QString>
#include <QVector>

class QAction;
class QGraphicsItem;
class QMenu;
class QWidget;
class VAbstractPattern;

/** A named combination of line type, line weight and color. */
struct LineStylePreset
{
    QString name;
    QString lineType;
    QString lineWeight;
    QString color;
};

class LineStylePresets
{
    Q_DECLARE_TR_FUNCTIONS(LineStylePresets)

public:
    static QVector<LineStylePreset> defaults();
    static QVector<LineStylePreset> presets();
    static void                     setPresets(const QVector<LineStylePreset> &presets);

    static bool  hasLineStyle(const QDomElement &element);
    static QIcon icon(const LineStylePreset &preset);

    static QMenu *addMenu(QMenu *menu, const QDomElement &element);
    static bool   handle(QAction *action, VAbstractPattern *doc, quint32 toolId, QGraphicsItem *item);
    static void   apply(VAbstractPattern *doc, const QList<quint32> &toolIds, const LineStylePreset &preset);
    static bool   edit(QWidget *parent);
};

#endif // LINE_STYLE_PRESETS_H
