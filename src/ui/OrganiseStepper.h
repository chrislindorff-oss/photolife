#pragma once

#include "organise/OrganiseStages.h"

#include <QAbstractButton>
#include <QDialog>
#include <QList>
#include <QWidget>

class QButtonGroup;
class QHBoxLayout;

namespace pl {

// One key and what it does there: {"N", "name"}.
struct KeyHint
{
    QString key;
    QString what;
};

// The keys worth showing while at `stage` (I only with Advanced features).
QList<KeyHint> keysFor(organise::Stage stage, bool advanced);

// A stage in the strip: its number in a circle (a tick once done), its name,
// and how far it's got.
class StageButton : public QAbstractButton
{
    Q_OBJECT

public:
    StageButton(organise::Stage stage, QWidget *parent = nullptr);
    organise::Stage stage() const { return m_stage; }
    void setStatus(const organise::StageStatus &status);
    bool isDone() const { return m_status.done; }
    QString summary() const { return m_status.summary; }
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    organise::Stage m_stage;
    organise::StageStatus m_status;
    bool m_hover = false;
};

// Organise New Photos' stages across the top: where the job has got to,
// ticked off as it goes. Any stage can be chosen at any time; choosing one
// shows its tools (OrganiseView), it never locks the others.
class OrganiseStepper : public QWidget
{
    Q_OBJECT

public:
    explicit OrganiseStepper(QWidget *parent = nullptr);
    void setReport(const organise::StageReport &report);
    void setStage(organise::Stage stage);   // shown as chosen; no signal
    organise::Stage stage() const { return m_stage; }
    StageButton *buttonFor(organise::Stage stage) const { return m_buttons.value(int(stage)); }

signals:
    void stageChosen(organise::Stage stage);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QList<StageButton *> m_buttons;
    QButtonGroup *m_group = nullptr;
    organise::Stage m_stage = organise::Stage::BringIn;
};

// A row of key caps and their words: "[N] name  [R] reject ...".
class KeyChips : public QWidget
{
    Q_OBJECT

public:
    explicit KeyChips(QWidget *parent = nullptr);
    void setKeys(const QList<KeyHint> &keys);
    const QList<KeyHint> &keys() const { return m_keys; }
    int shownCount() const;   // how many fit

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    void fit();   // as many as fit, in order; the rest hidden (Keys… lists them all)

    QHBoxLayout *m_layout = nullptr;
    QList<KeyHint> m_keys;
    QList<QWidget *> m_chips;
};

// Keys…: every shortcut of Organise New Photos, by stage. Not modal, so it
// can stay open beside the photos.
class OrganiseKeysDialog : public QDialog
{
    Q_OBJECT

public:
    OrganiseKeysDialog(bool advanced, QWidget *parent = nullptr);
    static QList<KeyHint> allKeys(bool advanced);
};

} // namespace pl
