#include "ui/TreeFilterBar.h"

#include <QAction>
#include <QCheckBox>
#include <QEvent>
#include <QFrame>
#include <QGridLayout>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QResizeEvent>
#include <QStyle>
#include <QTimer>
#include <QToolButton>

namespace pl {

namespace {
constexpr int kSpacing = 6;
constexpr int kRowGap = 4;
constexpr int kMaxRows = 2;

const QString kArrow = QStringLiteral(" ▾");

void repolish(QWidget *w)
{
    w->style()->unpolish(w);
    w->style()->polish(w);
    w->update();
}
} // namespace

TreeFilterBar::TreeFilterBar(QWidget *parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("treeFilterBar"));
    // As wide as the panel gives it, never wider: the chips wrap, or fold
    // into the Filters button.
    setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    m_filtersButton = newChip(tr("The tree's filters: Photographed, Seen, Coverage, Taken, Where and Ranks"));
    connect(m_filtersButton, &QToolButton::clicked, this, &TreeFilterBar::showPopup);
    updateFiltersButton();
}

QToolButton *TreeFilterBar::newChip(const QString &tooltip)
{
    auto *chip = new QToolButton(this);
    chip->setProperty("chip", true);   // views.qss
    chip->setToolTip(tooltip);
    chip->setFocusPolicy(Qt::TabFocus);
    chip->setToolButtonStyle(Qt::ToolButtonTextOnly);
    return chip;
}

int TreeFilterBar::addToggle(QAction *action, bool counts)
{
    Item item{Kind::Toggle, action->text()};
    item.action = action;
    item.counts = counts;
    item.chip = newChip(action->toolTip());
    item.chip->setDefaultAction(action);   // its text, tick and tooltip
    connect(action, &QAction::toggled, this, &TreeFilterBar::updateFiltersButton);
    m_items << item;
    arrange();
    return int(m_items.size()) - 1;
}

int TreeFilterBar::addMenu(const QString &label, QMenu *menu, const QString &tooltip)
{
    Item item{Kind::Menu, label};
    item.menu = menu;
    item.chip = newChip(tooltip);
    item.chip->setMenu(menu);
    item.chip->setPopupMode(QToolButton::InstantPopup);
    m_items << item;
    showChip(m_items.last());
    arrange();
    return int(m_items.size()) - 1;
}

int TreeFilterBar::addButton(const QString &label, std::function<void(QWidget *)> clicked, const QString &tooltip)
{
    Item item{Kind::Button, label};
    item.clicked = std::move(clicked);
    item.chip = newChip(tooltip);
    QToolButton *chip = item.chip;
    const int id = int(m_items.size());
    connect(chip, &QToolButton::clicked, this, [this, id, chip] { m_items.at(id).clicked(chip); });
    m_items << item;
    showChip(m_items.last());
    arrange();
    return id;
}

void TreeFilterBar::showChip(const Item &item)
{
    if (item.kind == Kind::Toggle)
        return;
    item.chip->setText((item.active && !item.value.isEmpty() ? item.value : item.label) + kArrow);
    if (item.chip->property("active").toBool() != item.active) {
        item.chip->setProperty("active", item.active);
        repolish(item.chip);
    }
}

void TreeFilterBar::setValue(int id, const QString &value, bool active)
{
    if (id < 0 || id >= m_items.size())
        return;
    Item &item = m_items[id];
    item.value = value;
    item.active = active;
    showChip(item);
    updateFiltersButton();
    // The pop-up, open, says so too.
    if (m_popup) {
        if (auto *button = m_popup->findChild<QToolButton *>(QStringLiteral("value%1").arg(id)))
            button->setText((value.isEmpty() ? item.label : value) + kArrow);
    }
}

int TreeFilterBar::activeCount() const
{
    int n = 0;
    for (const Item &item : m_items) {
        if (!item.counts)
            continue;
        if (item.kind == Kind::Toggle ? item.action->isChecked() : item.active)
            ++n;
    }
    return n;
}

QToolButton *TreeFilterBar::chip(int id) const
{
    return id >= 0 && id < m_items.size() ? m_items.at(id).chip : nullptr;
}

void TreeFilterBar::updateFiltersButton()
{
    const int n = activeCount();
    m_filtersButton->setText(n > 0 ? tr("Filters · %1").arg(n) + kArrow : tr("Filters") + kArrow);
    if (m_filtersButton->property("active").toBool() != (n > 0)) {
        m_filtersButton->setProperty("active", n > 0);
        repolish(m_filtersButton);
    }
    if (m_popup) {
        if (auto *clear = m_popup->findChild<QPushButton *>(QStringLiteral("clearFilters")))
            clear->setEnabled(n > 0);
    }
}

int TreeFilterBar::rowsFor(int width) const
{
    int rows = 1;
    int x = 0;
    for (const Item &item : m_items) {
        const int w = item.chip->sizeHint().width();
        if (x > 0 && x + w > width) {
            ++rows;
            x = 0;
        }
        x += w + kSpacing;
    }
    return rows;
}

void TreeFilterBar::arrange()
{
    const int available = width();
    m_popupMode = available > 0 && rowsFor(available) > kMaxRows;
    setMinimumWidth(m_filtersButton->sizeHint().width());
    m_filtersButton->setVisible(m_popupMode);
    if (m_popupMode) {
        for (const Item &item : std::as_const(m_items))
            item.chip->hide();
        const QSize size = m_filtersButton->sizeHint();
        m_filtersButton->setGeometry(0, 0, size.width(), size.height());
        setFixedHeight(size.height());
        return;
    }
    int x = 0;
    int y = 0;
    int rowHeight = 0;
    for (const Item &item : std::as_const(m_items)) {
        const QSize size = item.chip->sizeHint();
        if (x > 0 && x + size.width() > available) {
            x = 0;
            y += rowHeight + kRowGap;
            rowHeight = 0;
        }
        item.chip->setGeometry(x, y, size.width(), size.height());
        item.chip->show();
        x += size.width() + kSpacing;
        rowHeight = std::max(rowHeight, size.height());
    }
    setFixedHeight(std::max(y + rowHeight, m_filtersButton->sizeHint().height()));
}

QFrame *TreeFilterBar::showPopup()
{
    delete m_popup;
    m_popup = new QFrame(this, Qt::Popup);
    m_popup->setObjectName(QStringLiteral("treeFilterPopup"));   // views.qss
    m_popup->setAttribute(Qt::WA_DeleteOnClose, false);
    auto *grid = new QGridLayout(m_popup);
    grid->setContentsMargins(12, 10, 12, 10);
    grid->setHorizontalSpacing(10);
    grid->setVerticalSpacing(6);
    int row = 0;
    for (int id = 0; id < m_items.size(); ++id) {
        const Item &item = m_items.at(id);
        if (item.kind == Kind::Toggle) {
            auto *box = new QCheckBox(item.action->text(), m_popup);
            box->setToolTip(item.action->toolTip());
            box->setChecked(item.action->isChecked());
            connect(box, &QCheckBox::toggled, item.action, &QAction::setChecked);
            connect(item.action, &QAction::toggled, box, &QCheckBox::setChecked);
            grid->addWidget(box, row++, 0, 1, 2);
            continue;
        }
        auto *label = new QLabel(item.label, m_popup);
        auto *value = new QToolButton(m_popup);
        value->setObjectName(QStringLiteral("value%1").arg(id));
        value->setText((item.value.isEmpty() ? item.label : item.value) + kArrow);
        value->setToolTip(item.chip->toolTip());
        value->setProperty("chip", true);
        value->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        if (item.kind == Kind::Menu) {
            value->setMenu(item.menu);
            value->setPopupMode(QToolButton::InstantPopup);
        } else {
            // A picker of its own (Where's places): from the Filters button,
            // once this pop-up has closed.
            connect(value, &QToolButton::clicked, this, [this, id] {
                m_popup->close();
                m_items.at(id).clicked(m_filtersButton->isVisible() ? static_cast<QWidget *>(m_filtersButton)
                                                                     : static_cast<QWidget *>(this));
            });
        }
        grid->addWidget(label, row, 0);
        grid->addWidget(value, row++, 1);
    }
    auto *clear = new QPushButton(tr("Clear Filters"), m_popup);
    clear->setObjectName(QStringLiteral("clearFilters"));
    clear->setAutoDefault(false);
    clear->setEnabled(activeCount() > 0);
    connect(clear, &QPushButton::clicked, this, [this] {
        m_popup->close();
        emit clearRequested();
    });
    grid->addWidget(clear, row, 0, 1, 2, Qt::AlignRight);

    QWidget *anchor = m_filtersButton->isVisible() ? static_cast<QWidget *>(m_filtersButton) : this;
    m_popup->adjustSize();
    m_popup->move(anchor->mapToGlobal(QPoint(0, anchor->height() + 2)));
    m_popup->show();
    return m_popup;
}

void TreeFilterBar::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    if (event->size().width() != event->oldSize().width())
        arrange();
}

bool TreeFilterBar::event(QEvent *event)
{
    // A chip renamed ("Not fully covered ▾") asks for a new layout.
    if (event->type() == QEvent::LayoutRequest)
        QTimer::singleShot(0, this, &TreeFilterBar::arrange);
    return QWidget::event(event);
}

} // namespace pl
