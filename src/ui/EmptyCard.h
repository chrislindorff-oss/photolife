#pragma once

#include <QHash>
#include <QList>
#include <QWidget>

class QAction;
class QHBoxLayout;
class QLabel;
class QPushButton;

namespace pl {

// What a list tab (the Reference Tree's, the iNaturalist tools') shows when
// it has nothing to list: a card, in the middle, saying why, with the buttons
// for the next step (Choose a Reference Tree…, Clear Filter…). Its buttons
// start hidden -- shown ones would widen the window even while the card isn't
// on show.
class EmptyCard : public QWidget
{
    Q_OBJECT

public:
    explicit EmptyCard(QWidget *parent = nullptr);

    QPushButton *addButton(const QString &text);
    // A button that is `action`: its text, its enabled state, and triggering
    // it. A hidden action hides the button, even when the message lists it.
    QPushButton *addButton(QAction *action);
    // The message, with only `buttons` (of those added) showing.
    void setMessage(const QString &title, const QString &text, const QList<QPushButton *> &buttons = {});
    // Not on show: its buttons hidden, so they don't size the window (a
    // stack counts every page).
    void clear() { setMessage({}, {}, {}); }

    QString title() const;
    QString text() const;

private:
    QWidget *m_frame = nullptr;
    QLabel *m_title = nullptr;
    QLabel *m_text = nullptr;
    QHBoxLayout *m_buttons = nullptr;
    QList<QPushButton *> m_all;
    QList<QPushButton *> m_listed;              // the last message's buttons
    QHash<QPushButton *, QAction *> m_actions;  // the buttons that are an action
    void showButtons();
};

} // namespace pl
