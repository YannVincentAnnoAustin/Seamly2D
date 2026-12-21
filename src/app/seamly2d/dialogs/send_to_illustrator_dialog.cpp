/***************************************************************************
 **  @file   send_to_illustrator_dialog.cpp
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

#include "send_to_illustrator_dialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QRadioButton>
#include <QSettings>
#include <QStandardPaths>
#include <QVBoxLayout>

namespace
{
const QString settingFile       = QStringLiteral("illustrator/lastFile");
const QString settingNew        = QStringLiteral("illustrator/newDocument");
const QString settingMargin     = QStringLiteral("illustrator/margin");
const QString settingPointNames = QStringLiteral("illustrator/pointNames");
const QString settingFolder     = QStringLiteral("illustrator/patternFolder");
}

//---------------------------------------------------------------------------------------------------------------------
SendToIllustratorDialog::SendToIllustratorDialog(const QStringList &blocks, const QString &activeBlock,
                                                 const QString &unitName, qreal defaultMargin, QWidget *parent)
    : QDialog(parent)
    , m_mode(new QComboBox(this))
    , m_blocks(new QListWidget(this))
    , m_existing(new QRadioButton(tr("Into this Illustrator file:"), this))
    , m_new(new QRadioButton(tr("Into a new Illustrator document"), this))
    , m_file(new QLineEdit(this))
    , m_browse(new QPushButton(tr("Browse..."), this))
    , m_margin(new QDoubleSpinBox(this))
    , m_pointNames(new QCheckBox(tr("Include point names"), this))
    , m_hint(new QLabel(this))
    , m_error(new QLabel(this))
    , m_all(new QPushButton(tr("All"), this))
    , m_none(new QPushButton(tr("None"), this))
{
    setWindowTitle(tr("Send to Illustrator"));
    setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);

    QSettings settings;

    for (const QString &block : blocks)
    {
        auto *item = new QListWidgetItem(block, m_blocks);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(block == activeBlock ? Qt::Checked : Qt::Unchecked);
    }
    m_blocks->setMinimumHeight(140);

    m_mode->addItem(tr("Draft blocks (one artboard per block)"));
    m_mode->addItem(tr("Pattern folder (one artboard per step)"));
    m_mode->setCurrentIndex(settings.value(settingFolder, false).toBool() ? 1 : 0);

    connect(m_all, &QPushButton::clicked, this, [this]()
    {
        for (int i = 0; i < m_blocks->count(); ++i)
        {
            m_blocks->item(i)->setCheckState(Qt::Checked);
        }
    });
    connect(m_none, &QPushButton::clicked, this, [this]()
    {
        for (int i = 0; i < m_blocks->count(); ++i)
        {
            m_blocks->item(i)->setCheckState(Qt::Unchecked);
        }
    });
    auto *selectRow = new QHBoxLayout;
    selectRow->addWidget(m_all);
    selectRow->addWidget(m_none);
    selectRow->addStretch();

    m_file->setText(settings.value(settingFile).toString());
    m_file->setPlaceholderText(tr("Choose an .ai file"));
    auto *fileRow = new QHBoxLayout;
    fileRow->addWidget(m_file);
    fileRow->addWidget(m_browse);

    const bool newDoc = settings.value(settingNew, false).toBool();
    m_existing->setChecked(!newDoc);
    m_new->setChecked(newDoc);

    m_margin->setRange(0, 1000);
    m_margin->setDecimals(2);
    m_margin->setSuffix(QLatin1Char(' ') + unitName);
    m_margin->setValue(settings.value(settingMargin, defaultMargin).toDouble());

    m_pointNames->setChecked(settings.value(settingPointNames, true).toBool());

    m_hint->setWordWrap(true);
    m_hint->setStyleSheet(QStringLiteral("color: gray;"));

    m_error->setStyleSheet(QStringLiteral("color: #c00;"));
    m_error->setWordWrap(true);
    m_error->hide();

    auto *form = new QFormLayout;
    form->addRow(tr("Send as:"), m_mode);
    form->addRow(tr("Draft blocks:"), m_blocks);
    form->addRow(QString(), selectRow);
    form->addRow(tr("Destination:"), m_existing);
    form->addRow(QString(), fileRow);
    form->addRow(QString(), m_new);
    form->addRow(tr("Margin around the drawing:"), m_margin);
    form->addRow(QString(), m_pointNames);
    form->addRow(QString(), m_hint);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Ok)->setText(tr("Send"));
    connect(buttons, &QDialogButtonBox::accepted, this, &SendToIllustratorDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &SendToIllustratorDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(m_error);
    layout->addWidget(buttons);

    connect(m_browse, &QPushButton::clicked, this, [this]() { browse(); });
    connect(m_existing, &QRadioButton::toggled, this, [this]() { updateState(); });
    connect(m_mode, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this]() { updateState(); });
    connect(m_blocks, &QListWidget::itemChanged, this, [this]() { m_error->hide(); });
    connect(m_file, &QLineEdit::textChanged, this, [this]() { m_error->hide(); });

    updateState();
    setMinimumWidth(560);
}

//---------------------------------------------------------------------------------------------------------------------
bool SendToIllustratorDialog::patternFolder() const
{
    return m_mode->currentIndex() == 1;
}

//---------------------------------------------------------------------------------------------------------------------
QStringList SendToIllustratorDialog::selectedBlocks() const
{
    QStringList blocks;
    for (int i = 0; i < m_blocks->count(); ++i)
    {
        // The pattern folder shows every step.
        if (m_showsAll || m_blocks->item(i)->checkState() == Qt::Checked)
        {
            blocks.append(m_blocks->item(i)->text());
        }
    }
    return blocks;
}

//---------------------------------------------------------------------------------------------------------------------
bool SendToIllustratorDialog::newDocument() const
{
    return m_new->isChecked();
}

//---------------------------------------------------------------------------------------------------------------------
QString SendToIllustratorDialog::illustratorFile() const
{
    return m_file->text().trimmed();
}

//---------------------------------------------------------------------------------------------------------------------
qreal SendToIllustratorDialog::margin() const
{
    return m_margin->value();
}

//---------------------------------------------------------------------------------------------------------------------
bool SendToIllustratorDialog::pointNames() const
{
    return m_pointNames->isChecked();
}

//---------------------------------------------------------------------------------------------------------------------
void SendToIllustratorDialog::accept()
{
    if (selectedBlocks().isEmpty())
    {
        m_error->setText(tr("Select at least one draft block."));
        m_error->show();
        return;
    }
    if (!newDocument() && !QFileInfo(illustratorFile()).isFile())
    {
        m_error->setText(tr("Choose an existing Illustrator file, or send the blocks to a new document."));
        m_error->show();
        return;
    }

    QSettings settings;
    settings.setValue(settingFile, illustratorFile());
    settings.setValue(settingNew, newDocument());
    settings.setValue(settingMargin, margin());
    settings.setValue(settingPointNames, pointNames());
    settings.setValue(settingFolder, patternFolder());
    QDialog::accept();
}

//---------------------------------------------------------------------------------------------------------------------
void SendToIllustratorDialog::browse()
{
    QString dir = QFileInfo(illustratorFile()).absolutePath();
    if (illustratorFile().isEmpty() || !QFileInfo(dir).isDir())
    {
        dir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    }
    const QString file = QFileDialog::getOpenFileName(this, tr("Choose Illustrator File"), dir,
                                                      tr("Illustrator files (*.ai)"));
    if (!file.isEmpty())
    {
        m_file->setText(file);
        m_existing->setChecked(true);
    }
}

//---------------------------------------------------------------------------------------------------------------------
void SendToIllustratorDialog::updateState()
{
    m_file->setEnabled(m_existing->isChecked());
    m_browse->setEnabled(m_existing->isChecked());
    // The pattern folder takes every block: show them all ticked, and bring the user's ticks back afterwards.
    if (patternFolder() != m_showsAll)
    {
        m_showsAll = patternFolder();
        if (m_showsAll)
        {
            m_chosen.clear();
        }
        for (int i = 0; i < m_blocks->count(); ++i)
        {
            if (m_showsAll)
            {
                m_chosen.append(m_blocks->item(i)->checkState());
                m_blocks->item(i)->setCheckState(Qt::Checked);
            }
            else
            {
                m_blocks->item(i)->setCheckState(static_cast<Qt::CheckState>(m_chosen.value(i, Qt::Unchecked)));
            }
        }
    }
    m_blocks->setEnabled(!patternFolder());
    m_all->setEnabled(!patternFolder());
    m_none->setEnabled(!patternFolder());
    m_hint->setText(patternFolder()
                        ? tr("Every draft block is one step and gets its own artboard, in the order of the steps, at "
                             "a scale of 1:1: the pattern in black, the rotated area, the scissors line, the old "
                             "position, the pivot point and the title, each on a layer of its own. The Illustrator "
                             "file stays open and is not saved.")
                        : tr("Every draft block gets its own artboard to the right of the existing ones, at a "
                             "scale of 1:1. The Illustrator file stays open and is not saved."));
    m_error->hide();
}
