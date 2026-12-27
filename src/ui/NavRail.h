#pragma once

#include "ui/Icons.h"

#include <QColor>
#include <QToolBar>
#include <QToolButton>

class QMenu;

namespace pl {

// The catalogue at the foot of the rail: which one is open (an icon and a
// short name), a dot in the colour of its state, details in the tooltip,
// and a menu to switch.
class CatalogueTile : public QToolButton
{
    Q_OBJECT

public:
    explicit CatalogueTile(QWidget *parent = nullptr);

    void setCatalogue(bool server, const QString &label, const QColor &dot, const QString &tooltip);
    QColor dot() const { return m_dot; }
    bool isServer() const { return m_server; }

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QColor m_dot;
    bool m_server = false;
};

// The strip down the window's left edge for moving between PhotoLife's
// views: a button for each view, with an icon and a short name, and at its
// foot the panels it can show and the catalogue that's open. A tool bar, so
// it sits outside the docked panels, always at the very edge.
//
// The buttons are the views' own actions: the View menu, their shortcuts
// and the rail all move together, and a hidden action (an advanced view in
// Basic mode) hides its button.
class NavRail : public QToolBar
{
    Q_OBJECT

public:
    explicit NavRail(QWidget *parent = nullptr);

    // A view: `action` (checkable, in an exclusive group) gets `icon` and
    // `shortLabel` for the rail; the menu keeps its full text, without icon.
    void addView(QAction *action, icons::Id icon, const QString &shortLabel);
    // At the foot, above the catalogue: e.g. a dock's toggleViewAction().
    void addFootToggle(QAction *action, icons::Id icon, const QString &shortLabel);

    CatalogueTile *catalogueTile() const { return m_tile; }
    void setCatalogueVisible(bool visible);

    // The button for an action on the rail (for tests and focus).
    QToolButton *buttonFor(QAction *action) const;

private:
    void prepare(QAction *action, icons::Id icon, const QString &shortLabel);
    void applyDensity();

    QAction *m_spacer = nullptr;
    QAction *m_tileAction = nullptr;
    CatalogueTile *m_tile = nullptr;
};

} // namespace pl
