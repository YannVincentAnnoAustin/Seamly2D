/***************************************************************************
 **  @file   duplicate_draftblock_dialog.h
 **
 **  @brief  Dialog for duplicating the active draft block.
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

#ifndef DUPLICATE_DRAFTBLOCK_DIALOG_H
#define DUPLICATE_DRAFTBLOCK_DIALOG_H

#include <QDialog>
#include <QDomDocument>

#include "../ifc/xml/draftblock_duplicator.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QRadioButton;

class DuplicateDraftBlockDialog : public QDialog
{
    Q_OBJECT
public:
    DuplicateDraftBlockDialog(const QDomDocument &doc, const QString &activeBlock, quint32 minFreeId,
                              QWidget *parent = nullptr);

    DraftBlockDuplicator::Result result() const { return m_result; }
    QString sourceBlock() const;
    bool    insertAtEnd() const;
    bool    placeBeside() const;

protected:
    virtual void accept() override;

private:
    QDomDocument                  m_doc;
    quint32                       m_minFreeId;
    DraftBlockDuplicator::Result  m_result;

    QComboBox    *m_source;
    QLineEdit    *m_name;
    QLineEdit    *m_affix;
    QRadioButton *m_affixEnd;
    QRadioButton *m_affixFront;
    QLabel       *m_preview;
    QCheckBox    *m_pieces;
    QCheckBox    *m_groups;
    QLineEdit    *m_pieceSuffix;
    QRadioButton *m_afterSource;
    QRadioButton *m_atEnd;
    QCheckBox    *m_placeBeside;
    QLabel       *m_error;

    void sourceChanged();
    void updateAffix();
    void updatePreview();
};

#endif // DUPLICATE_DRAFTBLOCK_DIALOG_H
