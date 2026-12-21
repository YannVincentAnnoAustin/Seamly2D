/******************************************************************************
 *   @file   macro_dialog.h
 **  @brief  The "Macro" window: choose a basic block, its measurements and values, and insert it baked.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#ifndef MACRO_DIALOG_H
#define MACRO_DIALOG_H

#include <QDialog>
#include <QString>
#include <QStringList>

#include "../vformat/macro_values.h"

class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QTableWidget;
class QTableWidgetItem;

/** What the macro window asks the main window to insert. */
struct MacroRequest
{
    QString                   blockFile;        // the basic block; never written to
    QString                   measurementFile;  // the measurement file in use; never written to
    MacroValues::Measurements measurements;     // its values, the edited ones marked
    MacroValues::Block        block;            // the block's variables, the edited ones marked
};

/**
 * @brief The MacroDialog class lists the basic blocks of a folder. For the chosen block it shows the measurements
 * and variables it is calculated with; the values can be changed before inserting. The dialog only collects the
 * request: neither the basic block nor the measurement file is changed, here or later.
 */
class MacroDialog : public QDialog
{
    Q_OBJECT
public:
    explicit MacroDialog(QWidget *parent = nullptr);

    MacroRequest request() const { return m_request; }

    /** The folder with the basic blocks (setting paths/basicBlocks); empty until the user chose one. */
    static QString basicBlockFolder();
    static void    setBasicBlockFolder(const QString &folder);

protected:
    virtual void accept() override;

private slots:
    void chooseFolder();
    void blockChosen();
    void measurementsChosen(int index);
    void valueEdited(QTableWidgetItem *item);
    void resetValues();
    void filterValues(const QString &text);

private:
    Q_DISABLE_COPY(MacroDialog)
    MacroRequest  m_request;
    QString       m_folder;
    int           m_lastMeasurementIndex{0};
    bool          m_filling{false};

    QLabel       *m_folderLabel;
    QListWidget  *m_blocks;
    QLabel       *m_title;
    QLabel       *m_description;
    QComboBox    *m_measurementCombo;
    QLabel       *m_notice;
    QLineEdit    *m_filter;
    QTableWidget *m_table;
    QLabel       *m_hint;
    QPushButton  *m_reset;
    QPushButton  *m_insert;

    void        loadFolder();
    void        fillMeasurementCombo();
    void        loadMeasurements(const QString &fileName);
    void        fillTable();
    void        refreshValues();
    void        updateState();
    void        rememberMeasurementFile(const QString &fileName) const;
    QStringList measurementFilesNear(const QString &blockFile) const;
    bool        valuesEditable() const;
};

#endif // MACRO_DIALOG_H
