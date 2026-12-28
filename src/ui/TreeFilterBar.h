#pragma once

#include <QList>
#include <QWidget>

#include <functional>

class QAction;
class QFrame;
class QMenu;
class QToolButton;

namespace pl {

// The Reference Trees panel's filters (Photographed, Seen, Coverage, Taken,
// Where, Ranks), shown as a row of chips while two rows hold them, and as a
// single "Filters · 2" button with a pop-up of the same filters when the
// panel is narrower than that. A chip is marked while its filter is on.
class TreeFilterBar : public QWidget
{
    Q_OBJECT

public:
    explicit TreeFilterBar(QWidget *parent = nullptr);

    // A checkable action as a chip (a tick box in the pop-up). `counts`:
    // whether, on, it counts as a filter (Seen only adds a column).
    int addToggle(QAction *action, bool counts = true);
    // A chip that opens `menu`; reads "label ▾" until setValue() says otherwise.
    int addMenu(const QString &label, QMenu *menu, const QString &tooltip = {});
    // A chip that calls `clicked` with the widget to open beside.
    int addButton(const QString &label, std::function<void(QWidget *anchor)> clicked, const QString &tooltip = {});
    // What a menu or button chip shows, and whether its filter is on (marked,
    // and counted). An empty `value` shows the label.
    void setValue(int id, const QString &value, bool active);

    int activeCount() const;
    bool isPopupMode() const { return m_popupMode; }
    QToolButton *chip(int id) const;
    QToolButton *filtersButton() const { return m_filtersButton; }
    // Opens the pop-up under the Filters button (built afresh), and returns it.
    QFrame *showPopup();
    // Two rows of chips at most: as many as `width` takes (tests).
    int rowsFor(int width) const;

signals:
    // The pop-up's Clear Filters.
    void clearRequested();

protected:
    void resizeEvent(QResizeEvent *event) override;
    bool event(QEvent *event) override;

private:
    enum class Kind { Toggle, Menu, Button };
    struct Item {
        Kind kind;
        QString label;
        QAction *action = nullptr;
        QMenu *menu = nullptr;
        std::function<void(QWidget *)> clicked;
        QString value;
        bool active = false;
        bool counts = true;
        QToolButton *chip = nullptr;
    };

    QToolButton *newChip(const QString &tooltip);
    void showChip(const Item &item);
    void updateFiltersButton();
    void arrange();

    QList<Item> m_items;
    QToolButton *m_filtersButton = nullptr;
    QFrame *m_popup = nullptr;
    bool m_popupMode = false;
};

} // namespace pl
