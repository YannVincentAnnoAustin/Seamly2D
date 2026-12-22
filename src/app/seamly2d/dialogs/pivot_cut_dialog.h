/******************************************************************************
 *   @file   pivot_cut_dialog.h
 **  @brief  How far "Cut and Pivot" rotates: close the dart, percent, opening or angle.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#ifndef PIVOT_CUT_DIALOG_H
#define PIVOT_CUT_DIALOG_H

#include <QDialog>

class QCheckBox;
class QDoubleSpinBox;
class QLabel;
class QPushButton;
class QRadioButton;

/**
 * @brief The PivotCutDialog class asks how far the cut part rotates. It stays open beside the drawing (not modal)
 * while the preview follows it. It only holds the values; what they mean for the pattern is worked out by the tool.
 */
class PivotCutDialog : public QDialog
{
    Q_OBJECT
public:
    enum class Mode { Close, Percent, Opening, Angle };
    /** What the user is doing: clicking the part, choosing its lines one by one, or setting the rotation. */
    enum class Phase { Side, Choose, Adjust };

    /** @p unitSuffix is the pattern's unit as shown behind the opening, e.g. " cm". */
    explicit PivotCutDialog(const QString &unitSuffix, int unitDecimals, QWidget *parent = nullptr);

    /** The rotation can be set in Phase::Adjust only; in Phase::Choose OK finishes the choice. */
    void  setPhase(Phase phase);
    void  setChooseLines(bool on);
    /** What the user should know about the choice; hidden when empty. */
    void  setHint(const QString &text);
    QString hint() const;

    /** With a dart that can be closed the first two choices are offered and "close" is chosen. */
    void  setDart(bool canClose);
    Mode  mode() const;
    void  setMode(Mode mode);

    qreal percent() const;
    qreal opening() const;
    qreal angle() const;

    /** A rotation made by dragging in the drawing: "Angle" becomes the choice. */
    void  setAngleFromDrag(qreal angle);
    /** Shows what the current rotation is in the fields that are not the choice. Does not emit changed(). */
    void  showRotation(qreal angle, qreal opening, qreal percent);

    bool  keepOldPosition() const;
    bool  newStep() const;
    void  setNewStep(bool on);

signals:
    /** A choice or a value was changed by the user. */
    void  changed();
    /** "Choose the lines yourself" was switched. */
    void  chooseLinesToggled(bool on);
    /** OK or Enter in Phase::Choose. */
    void  choiceFinished();
    /** Backspace, when no field takes it. */
    void  backPressed();

public slots:
    virtual void accept() override;

protected:
    virtual void keyPressEvent(QKeyEvent *event) override;

private:
    Q_DISABLE_COPY(PivotCutDialog)
    Phase           m_phase{Phase::Adjust};
    QCheckBox      *m_chooseLines;
    QLabel         *m_hint;
    QWidget        *m_rotation;
    QPushButton    *m_ok{nullptr};
    QRadioButton   *m_close;
    QRadioButton   *m_percentChoice;
    QRadioButton   *m_openingChoice;
    QRadioButton   *m_angleChoice;
    QDoubleSpinBox *m_percent;
    QDoubleSpinBox *m_opening;
    QDoubleSpinBox *m_angle;
    QCheckBox      *m_keepOld;
    QCheckBox      *m_newStep;
};

#endif // PIVOT_CUT_DIALOG_H
