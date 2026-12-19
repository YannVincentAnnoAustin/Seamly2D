/***************************************************************************
 **  @file   duplicate_draftblock_dialog.cpp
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

#include "duplicate_draftblock_dialog.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QVBoxLayout>

//---------------------------------------------------------------------------------------------------------------------
DuplicateDraftBlockDialog::DuplicateDraftBlockDialog(const QDomDocument &doc, const QString &activeBlock,
                                                     quint32 minFreeId, QWidget *parent)
    : QDialog(parent)
    , m_doc(doc)
    , m_minFreeId(minFreeId)
    , m_result()
    , m_source(new QComboBox(this))
    , m_name(new QLineEdit(this))
    , m_affix(new QLineEdit(this))
    , m_affixEnd(new QRadioButton(tr("Append (A1 \u2192 A1k)"), this))
    , m_affixFront(new QRadioButton(tr("Prepend (A1 \u2192 KA1)"), this))
    , m_preview(new QLabel(this))
    , m_pieces(new QCheckBox(tr("Copy pattern pieces (internal paths, notches, grainline)"), this))
    , m_groups(new QCheckBox(tr("Copy groups"), this))
    , m_pieceSuffix(new QLineEdit(this))
    , m_afterSource(new QRadioButton(tr("Directly after the original"), this))
    , m_atEnd(new QRadioButton(tr("At the end"), this))
    , m_placeBeside(new QCheckBox(tr("Place the copy to the right of the other draft blocks"), this))
    , m_error(new QLabel(this))
{
    setWindowTitle(tr("Duplicate Draft Block"));
    setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);

    for (QDomElement b = doc.documentElement().firstChildElement(QStringLiteral("draftBlock")); !b.isNull();
         b = b.nextSiblingElement(QStringLiteral("draftBlock")))
    {
        m_source->addItem(b.attribute(QStringLiteral("name")));
    }
    const int index = m_source->findText(activeBlock);
    m_source->setCurrentIndex(index != -1 ? index : 0);

    m_affixEnd->setChecked(true);
    auto *affixGroup = new QButtonGroup(this);
    affixGroup->addButton(m_affixEnd);
    affixGroup->addButton(m_affixFront);
    auto *posGroup = new QButtonGroup(this);
    posGroup->addButton(m_afterSource);
    posGroup->addButton(m_atEnd);
    m_afterSource->setChecked(true);
    m_pieces->setChecked(true);
    m_groups->setChecked(true);
    m_pieceSuffix->setText(tr(" copy"));

    QPalette pal = m_preview->palette();
    pal.setColor(QPalette::WindowText, pal.color(QPalette::Disabled, QPalette::WindowText));
    m_preview->setPalette(pal);
    m_error->setWordWrap(true);
    m_error->setStyleSheet(QStringLiteral("color: #c0392b;"));
    m_error->hide();

    auto *affixRow = new QHBoxLayout;
    affixRow->addWidget(m_affixEnd);
    affixRow->addWidget(m_affixFront);
    affixRow->addStretch();
    auto *posRow = new QHBoxLayout;
    posRow->addWidget(m_afterSource);
    posRow->addWidget(m_atEnd);
    posRow->addStretch();

    auto *hint = new QLabel(tr("Point names must be unique in the whole pattern, so every point of the copy gets "
                               "this affix. Formulas are adjusted automatically."), this);
    hint->setWordWrap(true);
    hint->setPalette(pal);

    auto *form = new QFormLayout;
    form->addRow(tr("Draft block to copy:"), m_source);
    form->addRow(tr("Name of the new draft block:"), m_name);
    form->addRow(tr("Point name affix:"), m_affix);
    form->addRow(QString(), affixRow);
    form->addRow(QString(), m_preview);
    form->addRow(QString(), hint);
    form->addRow(QString(), m_pieces);
    form->addRow(tr("Piece name suffix:"), m_pieceSuffix);
    form->addRow(QString(), m_groups);
    form->addRow(tr("Position:"), posRow);
    form->addRow(QString(), m_placeBeside);
    m_placeBeside->setChecked(true);
    m_placeBeside->setToolTip(tr("Moves the base points of the copy so it does not lie on top of the original."));

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Ok)->setText(tr("Duplicate"));
    connect(buttons, &QDialogButtonBox::accepted, this, &DuplicateDraftBlockDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &DuplicateDraftBlockDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(m_error);
    layout->addWidget(buttons);

    connect(m_source, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this]() { sourceChanged(); });
    connect(m_affixEnd, &QRadioButton::toggled, this, [this]() { updateAffix(); });
    connect(m_affix, &QLineEdit::textChanged, this, [this]() { updatePreview(); m_error->hide(); });
    connect(m_name, &QLineEdit::textChanged, this, [this]() { m_error->hide(); });
    connect(m_pieces, &QCheckBox::toggled, m_pieceSuffix, &QLineEdit::setEnabled);

    sourceChanged();
    setMinimumWidth(520);
}

//---------------------------------------------------------------------------------------------------------------------
QString DuplicateDraftBlockDialog::sourceBlock() const
{
    return m_source->currentText();
}

//---------------------------------------------------------------------------------------------------------------------
bool DuplicateDraftBlockDialog::insertAtEnd() const
{
    return m_atEnd->isChecked();
}

//---------------------------------------------------------------------------------------------------------------------
bool DuplicateDraftBlockDialog::placeBeside() const
{
    return m_placeBeside->isChecked();
}

//---------------------------------------------------------------------------------------------------------------------
void DuplicateDraftBlockDialog::sourceChanged()
{
    m_name->setText(DraftBlockDuplicator::suggestBlockName(m_doc, m_source->currentText()));
    updateAffix();
}

//---------------------------------------------------------------------------------------------------------------------
void DuplicateDraftBlockDialog::updateAffix()
{
    m_affix->setText(DraftBlockDuplicator::suggestAffix(m_doc, m_source->currentText(), m_affixFront->isChecked()));
    updatePreview();
}

//---------------------------------------------------------------------------------------------------------------------
void DuplicateDraftBlockDialog::updatePreview()
{
    const QString a = m_affix->text().trimmed();
    if (a.isEmpty())
    {
        m_preview->clear();
        return;
    }
    const bool front = m_affixFront->isChecked();
    auto ex = [&](const QString &n) { return n + QString::fromUtf8(" \u2192 ") + (front ? a + n : n + a); };
    m_preview->setText(tr("Example: %1, %2").arg(ex(QStringLiteral("A1")), ex(QStringLiteral("P2"))));
}

//---------------------------------------------------------------------------------------------------------------------
void DuplicateDraftBlockDialog::accept()
{
    DraftBlockDuplicator::Options o;
    o.sourceBlock  = m_source->currentText();
    o.newBlock     = m_name->text();
    o.affix        = m_affix->text();
    o.affixAtFront = m_affixFront->isChecked();
    o.copyPieces   = m_pieces->isChecked();
    o.copyGroups   = m_groups->isChecked();
    o.pieceSuffix  = m_pieceSuffix->text();

    m_result = DraftBlockDuplicator::duplicate(m_doc, o, m_minFreeId);
    if (!m_result.error.isEmpty())
    {
        m_error->setText(m_result.error);
        m_error->show();
        return;
    }
    QDialog::accept();
}
