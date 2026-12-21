/******************************************************************************
 *   @file   tst_insertbakedblock.h
 **  @brief  Tests for taking a baked, independent draft block into another pattern.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#ifndef TST_INSERTBAKEDBLOCK_H
#define TST_INSERTBAKEDBLOCK_H

#include <QObject>

class TST_InsertBakedBlock : public QObject
{
    Q_OBJECT
public:
    explicit TST_InsertBakedBlock(QObject *parent = nullptr);

private slots:
    void idsAreRemapped() const;
    void referencesFollow() const;
    void namesMadeUnique() const;
    void insertTwiceStaysValid() const;
    void undoRemovesBlock() const;
    void otherBlocksUntouched() const;
    void sourceIsNotChanged() const;
    void notIndependentIsRefused() const;
    void leftFormulaIsRefused() const;
    void danglingReferenceIsRefused() const;
    void blockIsPlaced() const;
    void lengthsFollowTheUnit() const;
    void imagesStayBehind() const;
    void unionChildrenAreObjects() const;
    void duplicatorStillRemaps() const;
    void realFreedFiles() const;
};

#endif // TST_INSERTBAKEDBLOCK_H
