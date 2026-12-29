#pragma once

#include <QHash>
#include <QString>

class QAction;

namespace pl {

// What an action needs before it can work.
enum class Needs {
    Tree,      // a reference tree chosen
    NoScan,    // the library not being scanned
    Library,   // photos in the library, or a folder to scan
};

// The state those needs are checked against.
struct ActionConditions
{
    bool treeChosen = false;
    bool scanRunning = false;
    bool hasLibrary = false;
};

// Why an action can't work now ("Needs a reference tree"), or empty when it can.
QString whyNot(Needs need, const ActionConditions &conditions);

// Greys out actions that can't work, with the reason in their tooltip and
// status tip, instead of a message after they're chosen. Kept apart from
// "busy" (the action's own work is running), which other code sets: an
// action is enabled only when it's neither.
class ActionGate
{
public:
    // Empty `whyNot`: allowed.
    void require(QAction *action, const QString &whyNot);
    void setBusy(QAction *action, bool busy);
    QString reason(QAction *action) const;

private:
    struct State
    {
        bool busy = false;
        QString why;
        QString tip;         // the action's own tooltip (empty: none) and status tip, to put back
        QString statusTip;
    };
    State &stateFor(QAction *action);
    void apply(QAction *action, const State &state);

    QHash<QAction *, State> m_states;
};

} // namespace pl
