#include "ui/ActionGate.h"

#include <QAction>
#include <QCoreApplication>

namespace pl {

QString whyNot(Needs need, const ActionConditions &c)
{
    const auto tr = [](const char *text) { return QCoreApplication::translate("pl::ActionGate", text); };
    switch (need) {
    case Needs::Tree:
        return c.treeChosen ? QString() : tr("Needs a reference tree: choose or make one in the Reference Trees panel");
    case Needs::NoScan:
        return c.scanRunning ? tr("Not while the library is being scanned") : QString();
    case Needs::Library:
        return c.hasLibrary ? QString() : tr("Needs photos: add a folder with Library \u2192 Add Folder to Library\u2026");
    }
    return {};
}

ActionGate::State &ActionGate::stateFor(QAction *action)
{
    auto it = m_states.find(action);
    if (it == m_states.end()) {
        State s;
        // No tooltip of its own (Qt shows the action's text): the reason alone
        // then, rather than the name again before it.
        const QAction plain(action->text());
        s.tip = action->toolTip() == plain.toolTip() ? QString() : action->toolTip();
        s.statusTip = action->statusTip();
        it = m_states.insert(action, s);
    }
    return *it;
}

void ActionGate::require(QAction *action, const QString &why)
{
    if (!action)
        return;
    State &s = stateFor(action);
    s.why = why;
    apply(action, s);
}

void ActionGate::setBusy(QAction *action, bool busy)
{
    if (!action)
        return;
    State &s = stateFor(action);
    s.busy = busy;
    apply(action, s);
}

QString ActionGate::reason(QAction *action) const
{
    return m_states.value(action).why;
}

void ActionGate::apply(QAction *action, const State &s)
{
    action->setEnabled(!s.busy && s.why.isEmpty());
    if (s.why.isEmpty()) {
        action->setToolTip(s.tip);
        action->setStatusTip(s.statusTip);
    } else {
        action->setToolTip(s.tip.isEmpty() ? s.why : s.tip + QStringLiteral(" \u2014 ") + s.why);
        action->setStatusTip(s.why);
    }
}

} // namespace pl
