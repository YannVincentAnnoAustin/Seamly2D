/******************************************************************************
 *   @file   pivot_cut_dialog.cpp
 **  @brief  How far "Cut and Pivot" rotates: close the dart, percent, opening or angle.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#include "pivot_cut_dialog.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QGridLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPushButton>
#include <QRadioButton>
#include <QSignalBlocker>
#include <QVBoxLayout>

//---------------------------------------------------------------------------------------------------------------------
PivotCutDialog::PivotCutDialog(const QString &unitSuffix, int unitDecimals, QWidget *parent)
    : QDialog(parent)
    , m_chooseLines(new QCheckBox(tr("Choose the lines yourself"), this))
    , m_hint(new QLabel(this))
    , m_rotation(new QWidget(this))
    , m_close(new QRadioButton(tr("Close the dart completely"), this))
    , m_percentChoice(new QRadioButton(tr("Percent of the dart"), this))
    , m_openingChoice(new QRadioButton(tr("Opening"), this))
    , m_angleChoice(new QRadioButton(tr("Angle"), this))
    , m_percent(new QDoubleSpinBox(this))
    , m_opening(new QDoubleSpinBox(this))
    , m_angle(new QDoubleSpinBox(this))
    , m_keepOld(new QCheckBox(tr("Keep the old position for the pattern folder"), this))
    , m_newStep(new QCheckBox(tr("Create a new step automatically"), this))
{
    setWindowTitle(tr("Cut and Pivot"));
    setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);

    m_chooseLines->setToolTip(tr("Click the lines and curves of the part that rotates one after the other, instead of "
                                 "letting the program find the part. A line that sticks out is cut off where it meets "
                                 "the line before."));
    m_chooseLines->setObjectName(QStringLiteral("chooseLines"));
    m_newStep->setObjectName(QStringLiteral("newStep"));
    m_percent->setObjectName(QStringLiteral("percent"));
    m_opening->setObjectName(QStringLiteral("opening"));
    m_angle->setObjectName(QStringLiteral("angle"));
    m_hint->setWordWrap(true);
    m_hint->setVisible(false);

    m_percent->setRange(0, 300);
    m_percent->setDecimals(1);
    m_percent->setSingleStep(5);
    m_percent->setValue(100);
    m_percent->setSuffix(QStringLiteral(" %"));

    m_opening->setRange(-9999, 9999);
    m_opening->setDecimals(unitDecimals);
    m_opening->setSingleStep(unitDecimals > 1 ? 0.5 : 5);
    m_opening->setSuffix(unitSuffix);
    m_opening->setToolTip(tr("How far the two sides of the cut move apart at the edge. A negative value lets them "
                             "overlap."));

    m_angle->setRange(-360, 360);
    m_angle->setDecimals(2);
    m_angle->setSingleStep(1);
    m_angle->setSuffix(QString::fromUtf8(" \xC2\xB0"));
    m_angle->setToolTip(tr("Degrees, counter-clockwise."));

    m_keepOld->setChecked(true);
    m_keepOld->setToolTip(tr("Hidden copies of the lines before the rotation, for the sheet of this step."));
    m_newStep->setToolTip(tr("Copy the draft block first and cut the copy, so this draft block stays as it is."));

    auto *grid = new QGridLayout(m_rotation);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->addWidget(m_close, 0, 0, 1, 2);
    grid->addWidget(m_percentChoice, 1, 0);
    grid->addWidget(m_percent, 1, 1);
    grid->addWidget(m_openingChoice, 2, 0);
    grid->addWidget(m_opening, 2, 1);
    grid->addWidget(m_angleChoice, 3, 0);
    grid->addWidget(m_angle, 3, 1);
    grid->setColumnStretch(0, 1);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    m_ok = buttons->button(QDialogButtonBox::Ok);
    m_ok->setDefault(true);
    connect(buttons, &QDialogButtonBox::accepted, this, &PivotCutDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(m_chooseLines);
    layout->addWidget(m_hint);
    layout->addSpacing(8);
    layout->addWidget(m_rotation);
    layout->addSpacing(8);
    layout->addWidget(m_keepOld);
    layout->addWidget(m_newStep);
    layout->addSpacing(8);
    layout->addWidget(buttons);

    for (QRadioButton *choice : {m_close, m_percentChoice, m_openingChoice, m_angleChoice})
    {
        // toggled comes for the button that loses the choice too: one changed() per choice is enough.
        connect(choice, &QRadioButton::toggled, this, [this](bool on)
        {
            if (on)
            {
                emit changed();
            }
        });
    }
    connect(m_chooseLines, &QCheckBox::toggled, this, &PivotCutDialog::chooseLinesToggled);
    // Typing a value makes its line the choice.
    const auto bind = [this](QDoubleSpinBox *box, QRadioButton *choice)
    {
        connect(box, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this, choice]()
        {
            if (choice->isChecked())
            {
                emit changed();
            }
            else
            {
                choice->setChecked(true); // emits changed()
            }
        });
    };
    bind(m_percent, m_percentChoice);
    bind(m_opening, m_openingChoice);
    bind(m_angle, m_angleChoice);

    setDart(false);
}

//---------------------------------------------------------------------------------------------------------------------
void PivotCutDialog::setPhase(Phase phase)
{
    m_phase = phase;
    m_rotation->setEnabled(phase == Phase::Adjust);
    m_ok->setEnabled(phase != Phase::Side);
}

//---------------------------------------------------------------------------------------------------------------------
void PivotCutDialog::setChooseLines(bool on)
{
    const QSignalBlocker block(m_chooseLines);
    m_chooseLines->setChecked(on);
}

//---------------------------------------------------------------------------------------------------------------------
void PivotCutDialog::setHint(const QString &text)
{
    m_hint->setText(text);
    m_hint->setVisible(!text.isEmpty());
    adjustSize(); // the text pushes the window longer, it must not squeeze the fields
}

//---------------------------------------------------------------------------------------------------------------------
QString PivotCutDialog::hint() const
{
    return m_hint->text();
}

//---------------------------------------------------------------------------------------------------------------------
void PivotCutDialog::accept()
{
    if (m_phase == Phase::Choose)
    {
        emit choiceFinished();
    }
    else if (m_phase == Phase::Adjust)
    {
        QDialog::accept();
    }
}

//---------------------------------------------------------------------------------------------------------------------
void PivotCutDialog::keyPressEvent(QKeyEvent *event)
{
    const bool enter = event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter;
    if (enter && event->isAutoRepeat())
    {
        event->accept(); // the Enter that finished the choice, still held down, must not make the cut
        return;
    }
    if (event->key() == Qt::Key_Backspace)
    {
        event->accept();
        emit backPressed();
        return;
    }
    QDialog::keyPressEvent(event);
}

//---------------------------------------------------------------------------------------------------------------------
void PivotCutDialog::setDart(bool canClose)
{
    const QSignalBlocker blockClose(m_close);
    const QSignalBlocker blockPercent(m_percentChoice);
    const QSignalBlocker blockOpening(m_openingChoice);
    m_close->setEnabled(canClose);
    m_percentChoice->setEnabled(canClose);
    m_percent->setEnabled(canClose);
    if (canClose)
    {
        m_close->setChecked(true);
    }
    else
    {
        m_openingChoice->setChecked(true);
    }
}

//---------------------------------------------------------------------------------------------------------------------
PivotCutDialog::Mode PivotCutDialog::mode() const
{
    if (m_close->isChecked())
    {
        return Mode::Close;
    }
    if (m_percentChoice->isChecked())
    {
        return Mode::Percent;
    }
    return m_openingChoice->isChecked() ? Mode::Opening : Mode::Angle;
}

//---------------------------------------------------------------------------------------------------------------------
void PivotCutDialog::setMode(Mode mode)
{
    QRadioButton *choice = m_angleChoice;
    if (mode == Mode::Close)
    {
        choice = m_close;
    }
    else if (mode == Mode::Percent)
    {
        choice = m_percentChoice;
    }
    else if (mode == Mode::Opening)
    {
        choice = m_openingChoice;
    }
    if (choice->isEnabled())
    {
        choice->setChecked(true);
    }
}

//---------------------------------------------------------------------------------------------------------------------
qreal PivotCutDialog::percent() const
{
    return m_percent->value();
}

//---------------------------------------------------------------------------------------------------------------------
qreal PivotCutDialog::opening() const
{
    return m_opening->value();
}

//---------------------------------------------------------------------------------------------------------------------
qreal PivotCutDialog::angle() const
{
    return m_angle->value();
}

//---------------------------------------------------------------------------------------------------------------------
void PivotCutDialog::setAngleFromDrag(qreal angle)
{
    {
        const QSignalBlocker blockAngle(m_angle);
        const QSignalBlocker blockChoice(m_angleChoice);
        m_angle->setValue(angle);
        m_angleChoice->setChecked(true);
    }
    emit changed();
}

//---------------------------------------------------------------------------------------------------------------------
void PivotCutDialog::showRotation(qreal angle, qreal opening, qreal percent)
{
    const QSignalBlocker blockPercent(m_percent);
    const QSignalBlocker blockOpening(m_opening);
    const QSignalBlocker blockAngle(m_angle);
    const Mode chosen = mode();
    if (chosen != Mode::Percent && m_percentChoice->isEnabled())
    {
        m_percent->setValue(percent);
    }
    if (chosen != Mode::Opening)
    {
        m_opening->setValue(opening);
    }
    if (chosen != Mode::Angle)
    {
        m_angle->setValue(angle);
    }
}

//---------------------------------------------------------------------------------------------------------------------
bool PivotCutDialog::keepOldPosition() const
{
    return m_keepOld->isChecked();
}

//---------------------------------------------------------------------------------------------------------------------
bool PivotCutDialog::newStep() const
{
    return m_newStep->isChecked();
}

//---------------------------------------------------------------------------------------------------------------------
void PivotCutDialog::setNewStep(bool on)
{
    m_newStep->setChecked(on);
}
