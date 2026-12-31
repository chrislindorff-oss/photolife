#pragma once

#include <QHash>
#include <QList>
#include <QMargins>
#include <QWidget>

class QAction;
class QHBoxLayout;
class QVBoxLayout;
class QLabel;
class QProgressBar;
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

    // For a narrow place (the Reference Trees panel): the card fills the
    // width, with less padding, and its buttons one above the other.
    void setCompact(bool compact);

    QPushButton *addButton(const QString &text);
    // A button that is `action`: its text, its enabled state, and triggering
    // it. A hidden action hides the button, even when the message lists it.
    QPushButton *addButton(QAction *action);
    // The message, with only `buttons` (of those added) showing.
    void setMessage(const QString &title, const QString &text, const QList<QPushButton *> &buttons = {});
    // A progress bar under the message, until the next setMessage(): what the
    // list is waiting for is under way. `total` 0: busy, how much unknown.
    void showProgress(int done, int total);
    // Not on show: its buttons hidden, so they don't size the window (a
    // stack counts every page).
    void clear() { setMessage({}, {}, {}); }

    QString title() const;
    QString text() const;
    // The action a button is (addButton(QAction *)), or null.
    QAction *actionOf(QPushButton *button) const { return m_actions.value(button); }

    // The Tree tabs' cards with no tree chosen: "Choose a reference tree",
    // or, with none to choose, "Make a reference tree"; and how the card's
    // text ends, saying which.
    static QString noTreeTitle(bool anyTrees);
    static QString noTreeEnding(bool anyTrees);
    // Whether there are trees to choose, by the card's Choose a Reference
    // Tree… button (its action is hidden when there are none).
    bool anyTrees(QPushButton *chooseTree) const;

private:
    QWidget *m_frame = nullptr;
    QLabel *m_title = nullptr;
    QLabel *m_text = nullptr;
    QProgressBar *m_progress = nullptr;
    QHBoxLayout *m_buttons = nullptr;
    QVBoxLayout *m_inner = nullptr;
    QHBoxLayout *m_row = nullptr;
    QVBoxLayout *m_outer = nullptr;
    QMargins m_outerMargins;   // the usual, for setCompact(false)
    QList<QPushButton *> m_all;
    QList<QPushButton *> m_listed;              // the last message's buttons
    QHash<QPushButton *, QAction *> m_actions;  // the buttons that are an action
    void showButtons();
};

} // namespace pl
