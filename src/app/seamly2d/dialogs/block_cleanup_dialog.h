/******************************************************************************
 *   @file   block_cleanup_dialog.h
 **  @brief  The small window of "Clean Up Basic Block": what will be removed.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#ifndef BLOCK_CLEANUP_DIALOG_H
#define BLOCK_CLEANUP_DIALOG_H

#include <QDialog>

class QCheckBox;
class QLabel;
class QPushButton;

/**
 * @brief The BlockCleanupDialog class tells what "Clean Up Basic Block" is about to remove and asks for OK. It is not
 * modal: lines are switched by clicks in the drawing while it is open.
 */
class BlockCleanupDialog : public QDialog
{
    Q_OBJECT
public:
    explicit BlockCleanupDialog(QWidget *parent = nullptr);
    virtual ~BlockCleanupDialog() override = default;

    /** A remark about how the drawing was read; empty hides it. */
    void setNote(const QString &note);
    /** @p doubles: how many of the @p lines lie under a line that stays. */
    void setCounts(int lines, int points, int doubles);
    bool isPreviewShown() const;

signals:
    void previewToggled(bool on);

private:
    Q_DISABLE_COPY(BlockCleanupDialog)
    QLabel      *m_note;
    QLabel      *m_counts;
    QCheckBox   *m_preview;
    QPushButton *m_ok;
};

#endif // BLOCK_CLEANUP_DIALOG_H
