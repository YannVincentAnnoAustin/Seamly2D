/******************************************************************************
 *   @file   steps_widget.h
 **  @brief  The list of steps: one row for every draft block, in file order.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 *****************************************************************************/

#ifndef STEPS_WIDGET_H
#define STEPS_WIDGET_H

#include <QString>
#include <QStringList>
#include <QWidget>

class QAction;
class QCheckBox;
class QListWidget;
class QToolButton;

/**
 * Content of the "Steps" dock. It only shows what it is given with setSteps() and reports what the user asks for;
 * the main window does the work and calls setSteps() again. The widget never changes its rows on its own, so it
 * cannot show anything else than the draft blocks of the pattern.
 */
class StepsWidget : public QWidget
{
    Q_OBJECT
public:
    explicit StepsWidget(QWidget *parent = nullptr);
    virtual ~StepsWidget() = default;

    /** Shows @p names as rows "1  name", "2  name", ... and highlights row @p activeRow (-1: none). */
    void        setSteps(const QStringList &names, int activeRow);
    QStringList steps() const;
    int         activeRow() const;
    /** The texts of the rows as shown. */
    QStringList rowTexts() const;

    static QString rowText(int row, const QString &name);
    /** The row a step ends on when it is dragged from row @p from and dropped in front of row @p insertBefore. */
    static int     targetRow(int from, int insertBefore, int count);

    /** Settings key of "Create a new step automatically". Cut and Pivot reads the same key. */
    static const QString settingAutoNewStep;
    /** The switch "Create a new step automatically". Off unless the user turned it on. */
    static bool autoNewStep();
    static void setAutoNewStep(bool on);

signals:
    /** The user picked the step in row @p row. */
    void stepChosen(int row);
    void newStepRequested(int row);
    void renameRequested(int row);
    void deleteRequested(int row);
    /** The user wants the step of row @p from in row @p to. */
    void moveRequested(int from, int to);

protected:
    virtual void showEvent(QShowEvent *event) override;

private:
    Q_DISABLE_COPY(StepsWidget)
    QListWidget *m_list;
    QToolButton *m_newButton;
    QToolButton *m_renameButton;
    QToolButton *m_deleteButton;
    QToolButton *m_upButton;
    QToolButton *m_downButton;
    QAction     *m_newAction;
    QAction     *m_renameAction;
    QAction     *m_deleteAction;
    QAction     *m_upAction;
    QAction     *m_downAction;
    QCheckBox   *m_autoNewStep;
    QStringList  m_names;

    void updateActions();
    void requestMove(int from, int to);
};

#endif // STEPS_WIDGET_H
