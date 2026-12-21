/******************************************************************************
 *   @file   macro_dialog.cpp
 **  @brief  The "Macro" window: choose a basic block, its measurements and values, and insert it baked.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#include "macro_dialog.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSettings>
#include <QSignalBlocker>
#include <QSplitter>
#include <QTableWidget>
#include <QVBoxLayout>

#include "../core/application_2d.h"
#include "../vmisc/def.h"
#include "../vmisc/vsettings.h"

namespace
{
const QString settingFolder = QStringLiteral("paths/basicBlocks");
const QString settingRecent = QStringLiteral("macro/recentMeasurements");
const int maxRecent = 8;

enum Column { ColumnName = 0, ColumnDescription = 1, ColumnValue = 2 };
// What a table row stands for: the index of the measurement or variable, and which of the two.
const int RoleIndex = Qt::UserRole;
const int RoleIsVariable = Qt::UserRole + 1;
// Entries of the measurement box: the file, or one of the two special entries.
const int RoleFile = Qt::UserRole;
const int RoleKind = Qt::UserRole + 1;
enum ComboKind { KindLinked = 0, KindFile = 1, KindChoose = 2 };

QStringList measurementSuffixes()
{
    return {smisExt, vitExt, smmsExt, vstExt};
}

QString formatted(qreal value)
{
    QString text = QString::number(value, 'f', 4);
    if (text.contains(QLatin1Char('.')))
    {
        while (text.endsWith(QLatin1Char('0')))
        {
            text.chop(1);
        }
        if (text.endsWith(QLatin1Char('.')))
        {
            text.chop(1);
        }
    }
    return text == QLatin1String("-0") ? QStringLiteral("0") : text;
}

bool isPlainNumber(const QString &text)
{
    bool ok = false;
    text.trimmed().toDouble(&ok);
    return ok;
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
MacroDialog::MacroDialog(QWidget *parent)
    : QDialog(parent)
    , m_request()
    , m_folder(basicBlockFolder())
    , m_folderLabel(new QLabel(this))
    , m_blocks(new QListWidget(this))
    , m_title(new QLabel(this))
    , m_description(new QLabel(this))
    , m_measurementCombo(new QComboBox(this))
    , m_notice(new QLabel(this))
    , m_filter(new QLineEdit(this))
    , m_table(new QTableWidget(this))
    , m_hint(new QLabel(this))
    , m_reset(new QPushButton(tr("Reset Values"), this))
    , m_insert(nullptr)
{
    setWindowTitle(tr("Macro"));
    setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);
    resize(980, 640);

    // --- the folder
    auto *folderRow = new QHBoxLayout();
    m_folderLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_folderLabel->setWordWrap(true);
    auto *chooseFolderButton = new QPushButton(tr("Choose Folder..."), this);
    chooseFolderButton->setAutoDefault(false);
    folderRow->addWidget(m_folderLabel, 1);
    folderRow->addWidget(chooseFolderButton);

    // --- left: the basic blocks
    auto *left = new QWidget(this);
    auto *leftLayout = new QVBoxLayout(left);
    leftLayout->setContentsMargins(0, 0, 0, 0);
    leftLayout->addWidget(new QLabel(tr("Basic blocks"), left));
    leftLayout->addWidget(m_blocks, 1);

    // --- right: what the chosen block is calculated with
    auto *right = new QWidget(this);
    auto *rightLayout = new QVBoxLayout(right);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    QFont titleFont = m_title->font();
    titleFont.setBold(true);
    titleFont.setPointSizeF(titleFont.pointSizeF() * 1.2);
    m_title->setFont(titleFont);
    m_description->setWordWrap(true);
    m_notice->setWordWrap(true);
    m_hint->setWordWrap(true);

    auto *measurementRow = new QHBoxLayout();
    measurementRow->addWidget(new QLabel(tr("Measurements:"), right));
    measurementRow->addWidget(m_measurementCombo, 1);

    m_filter->setPlaceholderText(tr("Search values..."));
    m_filter->setClearButtonEnabled(true);

    m_table->setColumnCount(3);
    m_table->setHorizontalHeaderLabels({tr("Name"), tr("Description"), tr("Value")});
    m_table->verticalHeader()->setVisible(false);
    m_table->verticalHeader()->setDefaultSectionSize(m_table->fontMetrics().height() + 8);
    m_table->horizontalHeader()->setSectionResizeMode(ColumnName, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(ColumnDescription, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(ColumnValue, QHeaderView::ResizeToContents);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setAlternatingRowColors(true);
    m_table->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::SelectedClicked
                             | QAbstractItemView::EditKeyPressed | QAbstractItemView::AnyKeyPressed);

    rightLayout->addWidget(m_title);
    rightLayout->addWidget(m_description);
    rightLayout->addLayout(measurementRow);
    rightLayout->addWidget(m_notice);
    rightLayout->addWidget(m_filter);
    rightLayout->addWidget(m_table, 1);
    rightLayout->addWidget(m_hint);

    auto *splitter = new QSplitter(Qt::Horizontal, this);
    splitter->addWidget(left);
    splitter->addWidget(right);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 3);
    splitter->setChildrenCollapsible(false);

    // --- buttons
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
    m_insert = buttons->addButton(tr("Insert"), QDialogButtonBox::AcceptRole);
    m_insert->setDefault(true);
    m_reset->setAutoDefault(false);
    buttons->addButton(m_reset, QDialogButtonBox::ResetRole);

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(folderRow);
    layout->addWidget(splitter, 1);
    layout->addWidget(buttons);

    connect(chooseFolderButton, &QPushButton::clicked, this, &MacroDialog::chooseFolder);
    connect(m_blocks, &QListWidget::currentRowChanged, this, &MacroDialog::blockChosen);
    connect(m_measurementCombo, QOverload<int>::of(&QComboBox::activated), this, &MacroDialog::measurementsChosen);
    connect(m_table, &QTableWidget::itemChanged, this, &MacroDialog::valueEdited);
    connect(m_filter, &QLineEdit::textChanged, this, &MacroDialog::filterValues);
    connect(m_reset, &QPushButton::clicked, this, &MacroDialog::resetValues);
    connect(buttons, &QDialogButtonBox::accepted, this, &MacroDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &MacroDialog::reject);

    loadFolder();
}

//---------------------------------------------------------------------------------------------------------------------
QString MacroDialog::basicBlockFolder()
{
    return QSettings().value(settingFolder).toString();
}

//---------------------------------------------------------------------------------------------------------------------
void MacroDialog::setBasicBlockFolder(const QString &folder)
{
    QSettings().setValue(settingFolder, folder);
}

//---------------------------------------------------------------------------------------------------------------------
void MacroDialog::chooseFolder()
{
    const QString start = m_folder.isEmpty() || !QDir(m_folder).exists() ? qApp->Seamly2DSettings()->getPatternPath()
                                                                         : m_folder;
    const QString folder = QFileDialog::getExistingDirectory(
        this, tr("Folder with Basic Blocks"), start,
        QFileDialog::ShowDirsOnly | qApp->Seamly2DSettings()->getUseNativeFileDialogs());
    if (folder.isEmpty())
    {
        return;
    }
    m_folder = folder;
    setBasicBlockFolder(folder);
    loadFolder();
}

//---------------------------------------------------------------------------------------------------------------------
void MacroDialog::loadFolder()
{
    const QSignalBlocker blocker(m_blocks);
    m_blocks->clear();

    QStringList files;
    const bool folderExists = !m_folder.isEmpty() && QDir(m_folder).exists();
    if (folderExists)
    {
        files = QDir(m_folder).entryList({QStringLiteral("*.") + sm2dExt, QStringLiteral("*.") + valExt},
                                         QDir::Files | QDir::Readable, QDir::Name | QDir::IgnoreCase);
    }
    for (const QString &file : qAsConst(files))
    {
        auto *item = new QListWidgetItem(QFileInfo(file).completeBaseName(), m_blocks);
        item->setData(Qt::UserRole, QDir(m_folder).absoluteFilePath(file));
        item->setToolTip(QDir::toNativeSeparators(QDir(m_folder).absoluteFilePath(file)));
    }

    if (m_folder.isEmpty())
    {
        m_folderLabel->setText(tr("No folder with basic blocks has been chosen yet."));
    }
    else if (!folderExists)
    {
        m_folderLabel->setText(tr("The folder \"%1\" does not exist.").arg(QDir::toNativeSeparators(m_folder)));
    }
    else
    {
        m_folderLabel->setText(tr("Basic blocks in: %1").arg(QDir::toNativeSeparators(m_folder)));
    }

    if (m_blocks->count() > 0)
    {
        m_blocks->setCurrentRow(0);
    }
    blockChosen();
}

//---------------------------------------------------------------------------------------------------------------------
void MacroDialog::blockChosen()
{
    m_request = MacroRequest();
    const QListWidgetItem *item = m_blocks->currentItem();
    if (item != nullptr)
    {
        m_request.blockFile = item->data(Qt::UserRole).toString();
        m_request.block = MacroValues::readBlock(m_request.blockFile);
    }

    fillMeasurementCombo();
    m_lastMeasurementIndex = 0;
    m_measurementCombo->setCurrentIndex(0);
    // Without a choice the block's own measurement file counts.
    loadMeasurements(m_request.block.measurementFile);
}

//---------------------------------------------------------------------------------------------------------------------
QStringList MacroDialog::measurementFilesNear(const QString &blockFile) const
{
    QStringList filters;
    const QStringList suffixes = measurementSuffixes();
    for (const QString &suffix : suffixes)
    {
        filters.append(QStringLiteral("*.") + suffix);
    }
    QStringList found;
    const QDir folder = QFileInfo(blockFile).absoluteDir();
    QList<QDir> folders{folder};
    const QStringList subFolders = folder.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString &sub : subFolders)
    {
        folders.append(QDir(folder.absoluteFilePath(sub)));
    }
    for (const QDir &dir : qAsConst(folders))
    {
        const QStringList files = dir.entryList(filters, QDir::Files | QDir::Readable, QDir::Name | QDir::IgnoreCase);
        for (const QString &file : files)
        {
            found.append(dir.absoluteFilePath(file));
        }
    }
    return found;
}

//---------------------------------------------------------------------------------------------------------------------
void MacroDialog::fillMeasurementCombo()
{
    const QSignalBlocker blocker(m_measurementCombo);
    m_measurementCombo->clear();
    if (m_request.blockFile.isEmpty() || !m_request.block.error.isEmpty())
    {
        return;
    }

    const QString linked = m_request.block.measurementFile;
    QString linkedText;
    if (linked.isEmpty())
    {
        linkedText = tr("As linked in the block (none)");
    }
    else if (QFileInfo::exists(linked))
    {
        linkedText = tr("As linked in the block (%1)").arg(QFileInfo(linked).fileName());
    }
    else
    {
        linkedText = tr("As linked in the block (%1 - not found)").arg(QFileInfo(linked).fileName());
    }
    m_measurementCombo->addItem(linkedText, linked);
    m_measurementCombo->setItemData(0, KindLinked, RoleKind);
    m_measurementCombo->setItemData(0, QDir::toNativeSeparators(linked), Qt::ToolTipRole);

    QStringList files = measurementFilesNear(m_request.blockFile);
    const QStringList recent = QSettings().value(settingRecent).toStringList();
    for (const QString &file : recent)
    {
        if (!files.contains(file) && QFileInfo::exists(file))
        {
            files.append(file);
        }
    }
    files.removeAll(linked);
    const QDir blockFolder = QFileInfo(m_request.blockFile).absoluteDir();
    for (const QString &file : qAsConst(files))
    {
        // Files near the block are shown by their path from there, others by their name.
        const QString relative = blockFolder.relativeFilePath(file);
        const QString text = relative.startsWith(QLatin1String("..")) ? QFileInfo(file).fileName() : relative;
        m_measurementCombo->addItem(QDir::toNativeSeparators(text), file);
        const int index = m_measurementCombo->count() - 1;
        m_measurementCombo->setItemData(index, KindFile, RoleKind);
        m_measurementCombo->setItemData(index, QDir::toNativeSeparators(file), Qt::ToolTipRole);
    }
    m_measurementCombo->insertSeparator(m_measurementCombo->count());
    m_measurementCombo->addItem(tr("Choose File..."));
    m_measurementCombo->setItemData(m_measurementCombo->count() - 1, KindChoose, RoleKind);
}

//---------------------------------------------------------------------------------------------------------------------
void MacroDialog::measurementsChosen(int index)
{
    if (index < 0)
    {
        return;
    }
    if (m_measurementCombo->itemData(index, RoleKind).toInt() != KindChoose)
    {
        m_lastMeasurementIndex = index;
        loadMeasurements(m_measurementCombo->itemData(index, RoleFile).toString());
        return;
    }

    QStringList patterns;
    const QStringList suffixes = measurementSuffixes();
    for (const QString &suffix : suffixes)
    {
        patterns.append(QStringLiteral("*.") + suffix);
    }
    const QString current = m_request.measurementFile.isEmpty() ? m_request.blockFile : m_request.measurementFile;
    const QString file = QFileDialog::getOpenFileName(
        this, tr("Choose Measurement File"), QFileInfo(current).absolutePath(),
        tr("Measurement files") + QStringLiteral(" (") + patterns.join(QLatin1Char(' ')) + QStringLiteral(")"),
        nullptr, qApp->Seamly2DSettings()->getUseNativeFileDialogs());
    if (file.isEmpty())
    {
        m_measurementCombo->setCurrentIndex(m_lastMeasurementIndex);
        return;
    }

    int entry = m_measurementCombo->findData(file, RoleFile);
    if (entry < 0 || m_measurementCombo->itemData(entry, RoleKind).toInt() == KindChoose)
    {
        // In front of the separator and "Choose File...".
        entry = m_measurementCombo->count() - 2;
        m_measurementCombo->insertItem(entry, QFileInfo(file).fileName(), file);
        m_measurementCombo->setItemData(entry, KindFile, RoleKind);
        m_measurementCombo->setItemData(entry, QDir::toNativeSeparators(file), Qt::ToolTipRole);
    }
    m_measurementCombo->setCurrentIndex(entry);
    m_lastMeasurementIndex = entry;
    loadMeasurements(file);
}

//---------------------------------------------------------------------------------------------------------------------
void MacroDialog::loadMeasurements(const QString &fileName)
{
    m_request.measurementFile = fileName;
    m_request.measurements = MacroValues::Measurements();
    // A new measurement set starts from the block's own variables again.
    if (!m_request.blockFile.isEmpty() && m_request.block.error.isEmpty())
    {
        m_request.block = MacroValues::readBlock(m_request.blockFile);
    }

    if (fileName.isEmpty())
    {
        // A block that is not linked to measurements is calculated without them.
    }
    else if (!QFileInfo::exists(fileName))
    {
        m_request.measurements.error =
            tr("The linked measurement file was not found:\n%1").arg(QDir::toNativeSeparators(fileName));
    }
    else
    {
        m_request.measurements = MacroValues::readMeasurements(fileName);
    }
    MacroValues::calculate(m_request.measurements, m_request.block);
    fillTable();
    updateState();
}

//---------------------------------------------------------------------------------------------------------------------
bool MacroDialog::valuesEditable() const
{
    return m_request.measurements.kind == MacroValues::Kind::Individual;
}

//---------------------------------------------------------------------------------------------------------------------
void MacroDialog::fillTable()
{
    m_filling = true;
    m_table->clearContents();
    m_table->setRowCount(0);

    const auto addSection = [this](const QString &title)
    {
        const int row = m_table->rowCount();
        m_table->insertRow(row);
        auto *item = new QTableWidgetItem(title);
        QFont font = item->font();
        font.setBold(true);
        item->setFont(font);
        item->setFlags(Qt::ItemIsEnabled);
        item->setData(RoleIndex, -1);
        m_table->setItem(row, 0, item);
        m_table->setSpan(row, 0, 1, 3);
    };
    const auto addRows = [this](const QVector<MacroValue> &values, bool isVariable, bool editable)
    {
        for (int i = 0; i < values.size(); ++i)
        {
            const int row = m_table->rowCount();
            m_table->insertRow(row);
            auto *name = new QTableWidgetItem(values.at(i).name);
            name->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
            name->setData(RoleIndex, i);
            name->setData(RoleIsVariable, isVariable);
            auto *description = new QTableWidgetItem(values.at(i).description);
            description->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
            description->setToolTip(values.at(i).description);
            auto *value = new QTableWidgetItem();
            value->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
            value->setFlags(editable ? Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsEditable
                                     : Qt::ItemIsEnabled | Qt::ItemIsSelectable);
            m_table->setItem(row, ColumnName, name);
            m_table->setItem(row, ColumnDescription, description);
            m_table->setItem(row, ColumnValue, value);
        }
    };

    if (!m_request.measurements.values.isEmpty())
    {
        addSection(tr("Measurements (%1)").arg(QFileInfo(m_request.measurementFile).fileName()));
        addRows(m_request.measurements.values, false, valuesEditable());
    }
    if (!m_request.block.variables.isEmpty())
    {
        addSection(tr("Variables of the basic block"));
        addRows(m_request.block.variables, true, true);
    }
    m_filling = false;
    refreshValues();
    filterValues(m_filter->text());
}

//---------------------------------------------------------------------------------------------------------------------
/** Writes the calculated values into the value column; edited values are bold, calculated ones italic. */
void MacroDialog::refreshValues()
{
    m_filling = true;
    for (int row = 0; row < m_table->rowCount(); ++row)
    {
        const QTableWidgetItem *name = m_table->item(row, ColumnName);
        QTableWidgetItem *cell = m_table->item(row, ColumnValue);
        if (name == nullptr || cell == nullptr || name->data(RoleIndex).toInt() < 0)
        {
            continue;
        }
        const bool isVariable = name->data(RoleIsVariable).toBool();
        const QVector<MacroValue> &values = isVariable ? m_request.block.variables : m_request.measurements.values;
        const MacroValue &value = values.at(name->data(RoleIndex).toInt());

        QFont font = m_table->font();
        font.setBold(value.edited);
        const bool calculated = !value.edited && !isPlainNumber(value.formula) && !value.formula.trimmed().isEmpty();
        font.setItalic(calculated);
        cell->setFont(font);
        if (value.ok)
        {
            cell->setText(formatted(value.value));
            cell->setToolTip(calculated ? tr("Calculated: %1").arg(value.formula)
                                        : value.edited ? tr("Changed for this insert only.") : QString());
        }
        else
        {
            cell->setText(QStringLiteral("?"));
            cell->setToolTip(tr("Can not be calculated: %1").arg(value.formula));
        }
    }
    m_filling = false;
    m_reset->setEnabled(!MacroValues::editedNames(m_request.measurements.values).isEmpty()
                        || !MacroValues::editedNames(m_request.block.variables).isEmpty());
}

//---------------------------------------------------------------------------------------------------------------------
void MacroDialog::valueEdited(QTableWidgetItem *item)
{
    if (m_filling || item == nullptr || item->column() != ColumnValue)
    {
        return;
    }
    const QTableWidgetItem *name = m_table->item(item->row(), ColumnName);
    if (name == nullptr || name->data(RoleIndex).toInt() < 0)
    {
        return;
    }
    QVector<MacroValue> &values = name->data(RoleIsVariable).toBool() ? m_request.block.variables
                                                                       : m_request.measurements.values;
    MacroValue &value = values[name->data(RoleIndex).toInt()];

    QString number;
    if (MacroValues::numberFromInput(item->text(), number))
    {
        // Typing the value that is already there changes nothing.
        if (value.edited || !value.ok || formatted(value.value) != formatted(number.toDouble()))
        {
            value.formula = number;
            value.edited = true;
        }
        m_hint->setText(tr("The basic block and the measurement file are not changed. Changed values only count for "
                           "this insert."));
    }
    else
    {
        m_hint->setText(tr("\"%1\" is not a number. The value of %2 was not changed.").arg(item->text(), value.name));
    }
    MacroValues::calculate(m_request.measurements, m_request.block);
    refreshValues();
}

//---------------------------------------------------------------------------------------------------------------------
void MacroDialog::resetValues()
{
    // Reading both files again brings every formula back.
    const QString file = m_request.measurementFile;
    loadMeasurements(file);
}

//---------------------------------------------------------------------------------------------------------------------
void MacroDialog::filterValues(const QString &text)
{
    const QString needle = text.trimmed();
    for (int row = 0; row < m_table->rowCount(); ++row)
    {
        const QTableWidgetItem *name = m_table->item(row, ColumnName);
        if (name == nullptr || name->data(RoleIndex).toInt() < 0)
        {
            continue; // section titles stay
        }
        const QTableWidgetItem *description = m_table->item(row, ColumnDescription);
        const bool match = needle.isEmpty() || name->text().contains(needle, Qt::CaseInsensitive)
                           || (description != nullptr && description->text().contains(needle, Qt::CaseInsensitive));
        m_table->setRowHidden(row, !match);
    }
}

//---------------------------------------------------------------------------------------------------------------------
void MacroDialog::updateState()
{
    const bool haveBlock = !m_request.blockFile.isEmpty();
    m_title->setVisible(haveBlock);
    m_description->setVisible(haveBlock);
    m_measurementCombo->setEnabled(haveBlock && m_request.block.error.isEmpty());
    m_filter->setEnabled(haveBlock);

    QString notice;
    bool problem = false;
    QString hint = tr("The basic block and the measurement file are not changed. Changed values only count for this "
                      "insert.");
    if (!haveBlock)
    {
        problem = true;
        if (m_folder.isEmpty() || !QDir(m_folder).exists())
        {
            notice = tr("Choose the folder that holds your basic blocks with \"Choose Folder...\". The folder is "
                        "remembered.");
        }
        else
        {
            notice = tr("This folder contains no pattern files (*.sm2d). Choose another folder with \"Choose "
                        "Folder...\".");
        }
        hint.clear();
    }
    else if (!m_request.block.error.isEmpty())
    {
        problem = true;
        notice = m_request.block.error;
        m_title->setText(QFileInfo(m_request.blockFile).completeBaseName());
        m_description->clear();
    }
    else
    {
        m_title->setText(m_request.block.patternName.isEmpty() ? QFileInfo(m_request.blockFile).completeBaseName()
                                                               : m_request.block.patternName);
        m_description->setText(m_request.block.description);
        m_description->setVisible(!m_request.block.description.isEmpty());
        if (!m_request.measurements.error.isEmpty())
        {
            problem = true;
            notice = m_request.measurements.error + QLatin1Char('\n')
                     + tr("Choose a measurement file under \"Measurements\".");
        }
        else if (m_request.measurementFile.isEmpty())
        {
            notice = tr("This basic block is not linked to a measurement file and is calculated without one. If it "
                        "needs measurements, choose a file under \"Measurements\".");
        }
        else if (m_request.measurements.kind == MacroValues::Kind::Multisize)
        {
            notice = tr("Multisize measurements: the block is calculated with the base size (%1) and base height "
                        "(%2) of the file. These values can not be changed here.")
                         .arg(m_request.measurements.baseSize).arg(m_request.measurements.baseHeight);
        }
    }
    m_notice->setText(notice);
    m_notice->setVisible(!notice.isEmpty());
    m_notice->setStyleSheet(problem ? QStringLiteral("QLabel { color: #b00020; }") : QString());
    m_hint->setText(hint);
    m_insert->setEnabled(haveBlock && !problem);
}

//---------------------------------------------------------------------------------------------------------------------
void MacroDialog::rememberMeasurementFile(const QString &fileName) const
{
    QSettings settings;
    QStringList recent = settings.value(settingRecent).toStringList();
    recent.removeAll(fileName);
    recent.prepend(fileName);
    while (recent.size() > maxRecent)
    {
        recent.removeLast();
    }
    settings.setValue(settingRecent, recent);
}

//---------------------------------------------------------------------------------------------------------------------
void MacroDialog::accept()
{
    if (!m_insert->isEnabled())
    {
        return;
    }
    // An edit that is still open in a cell is finished first.
    m_table->setCurrentItem(nullptr);
    if (m_measurementCombo->currentData(RoleKind).toInt() == KindFile)
    {
        rememberMeasurementFile(m_request.measurementFile);
    }
    QDialog::accept();
}
