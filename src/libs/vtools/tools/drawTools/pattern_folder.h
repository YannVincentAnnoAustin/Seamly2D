/******************************************************************************
 *   @file   pattern_folder.h
 **  @brief  The pattern folder ("Schnitt-Mappe"): every draft block as one sheet, and the Illustrator script for it.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#ifndef PATTERN_FOLDER_H
#define PATTERN_FOLDER_H

#include <QCoreApplication>
#include <QDomElement>
#include <QHash>
#include <QPainterPath>
#include <QPointF>
#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>

#include "free_block.h"

class VAbstractPattern;

/**
 * One thing drawn on a sheet: a path or a line of text. Coordinates are points (1/72 inch) from the top left corner
 * of the sheet, y grows downwards. Colours are "#RRGGBB"; empty means none.
 */
struct FolderItem
{
    bool           isText{false};

    QPainterPath   path;
    QString        stroke;
    qreal          strokeWidth{1};
    QVector<qreal> dash;
    QString        fill;          // of a path, or the colour of a text
    qreal          opacity{100};  // percent

    QPointF        pos;           // start of the base line of the text
    QString        text;
    qreal          size{12};
    bool           bold{false};
};

/** A layer of the Illustrator document. The same layers are used by all sheets. */
struct FolderLayer
{
    QString             key;   // fixed: area, rotated, oldPosition, pattern, scissors, arrow, pivot, names, title
    QString             name;  // as shown in Illustrator
    QVector<FolderItem> items;
};

/** One step = one draft block = one artboard. */
struct FolderStep
{
    QString              title;  // "Schritt 2"
    QString              name;   // the name of the draft block
    qreal                width{0};
    qreal                height{0};
    QVector<FolderLayer> layers; // from the bottom one to the top one; layers without content are left out

    /** The layer with @p key; an empty layer if the sheet has none. */
    FolderLayer layer(const QString &key) const;
};

struct FolderOptions
{
    qreal margin{-1};        // around the drawing, in pattern units; negative: 2 cm
    bool  pointNames{false}; // a layer with the names of the points
};

/** Where the Illustrator script puts the sheets. */
struct FolderTarget
{
    bool    newDocument{true};
    QString file;        // the .ai file when newDocument is false
    qreal   gap{56.7};   // between artboards, points
};

/** One draft block for the plain export (an SVG per block), as MainWindow::sendToIllustrator collects it. */
struct IllustratorBlock
{
    QString name;
    QString svg;      // path of the SVG file
    qreal   width{0}; // points
    qreal   height{0};
};

/**
 * Answers from the pattern file alone: good for an independent block ("single" points, curves and arcs given by
 * numbers), whatever draft block is active. Objects that hang on formulas or on tools are not found.
 */
class DomBlockGeometry : public BlockGeometry
{
public:
    explicit DomBlockGeometry(const QDomElement &patternRoot);

    virtual bool point(quint32 id, QPointF &posInUnits, QString &name) const override;
    virtual bool curve(quint32 id, FreeCurve &curve) const override;
    virtual bool arc(quint32 id, FreeArc &arc) const override;
    virtual bool evaluate(const QDomElement &element, const QString &formula, QString &number) const override;
    virtual QString newPointName() const override;

private:
    QHash<quint32, QDomElement> m_elements;
};

/**
 * @brief The PatternFolder class describes the sheets of the pattern folder and writes the script that draws them
 * in Adobe Illustrator. No scene, no widgets: it reads the pattern file (DOM) and asks a BlockGeometry where things
 * are.
 *
 * What a sheet shows beside the pattern comes from the groups of the draft block that "Cut and Pivot" writes (see
 * PivotCut::groupRotated() and its neighbours) or that the user fills by hand.
 */
class PatternFolder
{
    Q_DECLARE_TR_FUNCTIONS(PatternFolder)
public:
    static const QString colorRotated;   // #F6C445
    static const qreal   opacityRotated; // 55
    static const QString colorArea;      // #9FD3C7
    static const QString colorScissors;  // #E94F37
    static const QString colorOld;       // #999999
    static const qreal   scissorsAt;     // 0.45

    static QString stepWord();   // "Schritt": content of the sheet, not translated
    static QString pivotWord();  // "Drehpunkt"

    /** The draft blocks of the pattern in file order. */
    static QVector<QDomElement> blocks(const QDomElement &patternRoot);

    /** The sheet of @p draftBlock, the @p number -th step (from 1). */
    static FolderStep step(const QDomElement &draftBlock, int number, const BlockGeometry &geometry,
                           const FolderOptions &options = FolderOptions());

    /** All sheets, every block read from the file alone (see DomBlockGeometry). */
    static QVector<FolderStep> steps(const QDomElement &patternRoot, const FolderOptions &options = FolderOptions());

    /** The Illustrator script (ExtendScript) that draws @p steps, one artboard each, in this order. */
    static QString jsx(const QVector<FolderStep> &steps, const FolderTarget &target);

    /**
     * The script of the plain export: @p scriptTemplate (seamly_to_illustrator.jsx) with its configuration filled
     * in. @p gap in points.
     */
    static QString blocksJsx(const QString &scriptTemplate, bool newDocument, const QString &file, qreal gap,
                             const QVector<IllustratorBlock> &blocks);

    // ---- geometry, public for the tests ----

    /**
     * Joins lines and curves and returns the outer border of every closed figure they make. Ends closer than
     * @p tolerance count as joined, also the end of one on the middle of another; straight lines that cross are
     * joined at the crossing. Loose ends are left out. Empty when nothing closes.
     */
    static QVector<QPainterPath> closedOutlines(const QVector<QPainterPath> &edges, qreal tolerance);

    /**
     * The angle (degrees, counter-clockwise on screen like QLineF) that turns points of @p before around @p pivot
     * onto points of @p after. At least two points have to agree. @p from is set to the point of @p before
     * farthest from the pivot that takes part.
     */
    static bool rotation(const QPointF &pivot, const QVector<QPointF> &before, const QVector<QPointF> &after,
                         qreal tolerance, qreal *angle, QPointF *from);

    // ---- marking by hand ----

    /** The object ids in the group @p groupName of @p draftBlock. */
    static QVector<quint32> members(const QDomElement &draftBlock, const QString &groupName);

    /** Puts @p ids into the group (creating it). False if nothing changed. */
    static bool addToGroup(QDomElement &draftBlock, const QString &groupName, const QVector<quint32> &ids,
                           const std::function<quint32()> &nextId);

    /**
     * What to put into "Mappe: Fläche" for an area whose border runs through @p outline (points and curves, as
     * AreaSelection::outline() gives them): these, plus every line of the block that two of these places lie on.
     * A line inside the area may come along; the sheet fills the outer border of what the group holds.
     */
    static QVector<quint32> borderObjects(const QDomElement &calculation, const QVector<quint32> &outline,
                                          const BlockGeometry &geometry);

    /** addToGroup on the open pattern, as one undo step named @p undoText. False if nothing changed. */
    static bool mark(VAbstractPattern *doc, const QString &blockName, const QString &groupName,
                     const QVector<quint32> &ids, const QString &undoText);

    /** The line @p lineId goes into "Mappe: Schere". One undo step. False if it was there already. */
    static bool markScissors(VAbstractPattern *doc, const QString &blockName, quint32 lineId);
    /** @p borderIds (see borderObjects) go into "Mappe: Fläche". One undo step. False if nothing changed. */
    static bool colourArea(VAbstractPattern *doc, const QString &blockName, const QVector<quint32> &borderIds);

    static QString markScissorsText(); // "Mark as scissors line"
    static QString colourAreaText();   // "Colour for the pattern folder"
};

#endif // PATTERN_FOLDER_H
