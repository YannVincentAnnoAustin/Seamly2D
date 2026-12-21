/***************************************************************************
 **  @file   send_to_illustrator_dialog.h
 **
 **  @brief  Dialog for sending draft blocks to Adobe Illustrator.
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

#ifndef SEND_TO_ILLUSTRATOR_DIALOG_H
#define SEND_TO_ILLUSTRATOR_DIALOG_H

#include <QDialog>
#include <QStringList>
#include <QVector>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QRadioButton;

/**
 * @brief The SendToIllustratorDialog class lets the user pick draft blocks and the Illustrator document they go to.
 */
class SendToIllustratorDialog : public QDialog
{
    Q_OBJECT
public:
    SendToIllustratorDialog(const QStringList &blocks, const QString &activeBlock, const QString &unitName,
                            qreal defaultMargin, QWidget *parent = nullptr);

    /** True: the pattern folder, every draft block as one step. False: the chosen draft blocks as they are. */
    bool        patternFolder() const;
    QStringList selectedBlocks() const;
    bool        newDocument() const;
    QString     illustratorFile() const;
    qreal       margin() const;
    bool        pointNames() const;

protected:
    virtual void accept() override;

private:
    QComboBox      *m_mode;
    QListWidget    *m_blocks;
    QRadioButton   *m_existing;
    QRadioButton   *m_new;
    QLineEdit      *m_file;
    QPushButton    *m_browse;
    QDoubleSpinBox *m_margin;
    QCheckBox      *m_pointNames;
    QLabel         *m_hint;
    QLabel         *m_error;
    QPushButton    *m_all;
    QPushButton    *m_none;
    QVector<int>    m_chosen;  // the ticks of the plain export while the pattern folder shows all blocks ticked
    bool            m_showsAll{false};

    void browse();
    void updateState();
};

#endif // SEND_TO_ILLUSTRATOR_DIALOG_H
