#pragma once

#include <QWidget>

#include <functional>

class QAction;
class QComboBox;
class QHBoxLayout;
class QMenu;
class QPushButton;

namespace pl {

// The top of the Reference Trees panel: the tree on show, as a button whose
// menu lists your trees (the current one ticked), New Reference Tree…, and
// what can be done to the current tree (Rename…, Refresh, Export…, Delete).
// Right-clicking it opens the same menu. The trees themselves live in a
// combo box the panel keeps out of sight (`store`): the header follows it,
// and choosing a tree sets it.
class TreePanelHeader : public QWidget
{
    Q_OBJECT

public:
    explicit TreePanelHeader(QComboBox *store, QWidget *parent = nullptr);

    // After the trees: "New Reference Tree…".
    void setNewTreeAction(QAction *action) { m_newTree = action; }
    // Last: the current tree's own items (called only while there is one).
    void setTreeItems(std::function<void(QMenu *)> fill) { m_fillTreeItems = std::move(fill); }
    // At the right of the row (the Tree / Columns switch).
    void addTrailing(QWidget *widget);

    // Opens the menu under the button (Choose a Reference Tree…).
    void showMenu();
    // The menu as it would open now (tests).
    QMenu *buildMenu();
    QString text() const;   // the button's whole text, without the arrow

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    void refresh();

    QComboBox *m_store;
    QPushButton *m_button = nullptr;
    QHBoxLayout *m_row = nullptr;
    QMenu *m_menu = nullptr;
    QAction *m_newTree = nullptr;
    std::function<void(QMenu *)> m_fillTreeItems;
    QString m_text;
};

} // namespace pl
