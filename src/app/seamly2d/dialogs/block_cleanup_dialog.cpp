/******************************************************************************
 *   @file   block_cleanup_dialog.cpp
 **  @brief  The small window of "Clean Up Basic Block": what will be removed.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#include "block_cleanup_dialog.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

//---------------------------------------------------------------------------------------------------------------------
BlockCleanupDialog::BlockCleanupDialog(QWidget *parent)
    : QDialog(parent)
    , m_note(new QLabel(this))
    , m_counts(new QLabel(this))
    , m_preview(new QCheckBox(tr("Show in red what will be removed"), this))
    , m_ok(nullptr)
{
    setWindowTitle(tr("Clean Up Basic Block"));
    setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);

    auto *explanation = new QLabel(tr("The outlines and darts stay, construction lines go: what is red will be removed. "
                                      "Click a line in the drawing to keep it or to remove it as well."), this);
    explanation->setWordWrap(true);
    m_note->setWordWrap(true);
    m_note->setVisible(false);
    m_note->setObjectName(QStringLiteral("note"));
    m_counts->setWordWrap(true);
    m_counts->setObjectName(QStringLiteral("counts"));
    m_preview->setObjectName(QStringLiteral("preview"));
    m_preview->setChecked(true);
    connect(m_preview, &QCheckBox::toggled, this, &BlockCleanupDialog::previewToggled);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    m_ok = buttons->button(QDialogButtonBox::Ok);
    m_ok->setDefault(true);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(explanation);
    layout->addWidget(m_note);
    layout->addSpacing(4);
    layout->addWidget(m_counts);
    layout->addWidget(m_preview);
    layout->addSpacing(8);
    layout->addWidget(buttons);
    setMinimumWidth(330);
}

//---------------------------------------------------------------------------------------------------------------------
void BlockCleanupDialog::setNote(const QString &note)
{
    m_note->setText(note);
    m_note->setVisible(!note.isEmpty());
}

//---------------------------------------------------------------------------------------------------------------------
void BlockCleanupDialog::setCounts(int lines, int points, int doubles)
{
    QString text;
    if (lines + points == 0)
    {
        text = tr("There is nothing to remove.");
    }
    else
    {
        //: Followed by "%n point(s) will be removed." The number of lines comes first.
        text = tr("%n line(s) and curve(s),", "", lines) + QLatin1Char(' ')
               + tr("%n point(s) will be removed.", "", points);
        if (doubles > 0)
        {
            text += QLatin1Char('\n') + tr("%n of them lie(s) under a line that stays and is not shown in red.", "",
                                           doubles);
        }
    }
    m_counts->setText(text);
    m_ok->setEnabled(lines + points > 0);
}

//---------------------------------------------------------------------------------------------------------------------
bool BlockCleanupDialog::isPreviewShown() const
{
    return m_preview->isChecked();
}
