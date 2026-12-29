#include "ui/TaxonListPage.h"

#include "ui/TabHeader.h"

#include <QAbstractItemView>
#include <QEvent>
#include <QHBoxLayout>
#include <QItemSelectionModel>
#include <QKeyEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QTimer>
#include <QToolButton>

namespace pl {

TaxonListPage::TaxonListPage(QWidget *content, TabHeader *header, TaxonPanel *panel, QWidget *parent)
    : QWidget(parent), m_header(header), m_panel(panel)
{
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(content, 1);
    if (!m_panel)
        return;

    connect(m_panel, &TaxonPanel::actionRequested, this,
            [this](TaxonPanel::Action action) { emit actionRequested(action, m_panel->inatId()); });
    // As the photo grids' panel: it scrolls when the window is short.
    m_panelScroll = new QScrollArea(this);
    m_panelScroll->setWidget(m_panel);
    m_panelScroll->setWidgetResizable(true);
    m_panelScroll->setFrameShape(QFrame::NoFrame);
    m_panelScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_panelScroll->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
    m_panel->installEventFilter(this);
    m_panelScroll->verticalScrollBar()->installEventFilter(this);
    m_panelScroll->setFixedWidth(m_panel->width());
    layout->addWidget(m_panelScroll);

    m_panelButton = new QToolButton(this);
    m_panelButton->setText(tr("Panel"));
    m_panelButton->setCheckable(true);
    m_panelButton->setChecked(true);
    m_panelButton->setProperty("toggle", true);
    m_panelButton->setFocusPolicy(Qt::NoFocus);
    m_panelButton->setToolTip(tr("Show or hide the species' details beside the list (P)"));
    connect(m_panelButton, &QToolButton::toggled, this, [this](bool shown) {
        setPanelShown(shown);
        emit panelShownChanged(shown);
    });
    if (m_header)
        m_header->addWidget(m_panelButton);
}

void TaxonListPage::addList(QAbstractItemView *view, int role, int column)
{
    m_lists.append({view, view, role, column, {}});
    view->installEventFilter(this);
    if (m_header) {
        m_header->setReturnFocus([this] {
            for (const List &l : std::as_const(m_lists)) {
                if (l.widget->isVisibleTo(this)) {
                    l.widget->setFocus(Qt::ShortcutFocusReason);
                    return;
                }
            }
        });
    }
    const auto later = [this] { QTimer::singleShot(0, this, &TaxonListPage::refreshPanel); };
    if (view->selectionModel())
        connect(view->selectionModel(), &QItemSelectionModel::currentChanged, this, &TaxonListPage::refreshPanel);
    if (QAbstractItemModel *model = view->model()) {
        connect(model, &QAbstractItemModel::modelReset, this, later);
        connect(model, &QAbstractItemModel::layoutChanged, this, later);
        connect(model, &QAbstractItemModel::rowsRemoved, this, later);
    }
}

void TaxonListPage::addSource(QWidget *keysOn, std::function<qint64()> current)
{
    m_lists.append({keysOn, nullptr, 0, 0, std::move(current)});
    keysOn->installEventFilter(this);
}

qint64 TaxonListPage::currentTaxon() const
{
    for (const List &l : m_lists) {
        if (!l.widget->isVisibleTo(this) && m_lists.size() > 1)
            continue;   // Missing: the list or the grid, whichever is on show
        if (l.current)
            return l.current();
        const QModelIndex i = l.view->currentIndex();
        if (!i.isValid())
            return 0;
        return i.siblingAtColumn(l.column).data(l.role).toLongLong();
    }
    return 0;
}

void TaxonListPage::refreshPanel()
{
    if (!m_panel || !m_panelScroll || m_panelScroll->isHidden())
        return;   // brought up to date when shown
    const qint64 id = currentTaxon();
    if (id <= 0 || !m_infoFor) {
        m_panel->clear();
        return;
    }
    TaxonPanel::Info info = m_infoFor(id);
    info.inatId = id;
    m_panel->setInfo(info);
}

void TaxonListPage::setPanelShown(bool shown)
{
    m_panelShown = shown;
    if (m_panelButton) {
        const QSignalBlocker block(m_panelButton);
        m_panelButton->setChecked(shown);
    }
    updatePanelVisibility();
}

void TaxonListPage::setPanelSuppressed(bool suppressed)
{
    m_suppressed = suppressed;
    updatePanelVisibility();
}

void TaxonListPage::updatePanelVisibility()
{
    if (!m_panelScroll)
        return;
    const bool visible = m_panelShown && !m_suppressed;
    m_panelScroll->setVisible(visible);
    if (m_panelButton)
        m_panelButton->setVisible(!m_suppressed);
    if (visible)
        refreshPanel();
}

KeySection TaxonListPage::keySection()
{
    return {tr("In the species lists"),
            {
                {tr("Enter"), tr("Show the species in the reference tree (Not in Any Tree: add it to the tree).")},
                {QStringLiteral("S"), tr("Show your photos of it.")},
                {tr("Space"), tr("Its iNaturalist reference photo, larger.")},
                {QStringLiteral("O"), tr("Open its page on iNaturalist.")},
                {QStringLiteral("/"), tr("Go to the filter (Esc clears it, then comes back).")},
                {QStringLiteral("P"), tr("Show or hide the species panel.")},
            }};
}

bool TaxonListPage::listKey(QKeyEvent *event)
{
    if ((event->modifiers() & ~Qt::KeypadModifier) != Qt::NoModifier)
        return false;
    const qint64 id = currentTaxon();
    const auto act = [this, id](TaxonPanel::Action action) {
        if (id > 0)
            emit actionRequested(action, id);
        return true;
    };
    switch (event->key()) {
    case Qt::Key_Return:
    case Qt::Key_Enter:
        return act(TaxonPanel::Action::ShowInTree);
    case Qt::Key_S:
        return act(TaxonPanel::Action::ShowPhotos);
    case Qt::Key_Space:
        return act(TaxonPanel::Action::ViewLarger);
    case Qt::Key_O:
        return act(TaxonPanel::Action::OpenInat);
    case Qt::Key_Slash:
        if (!m_header || !m_header->filter())
            return false;
        m_header->focusFilter();
        return true;
    case Qt::Key_P:
        if (!m_panelButton || m_suppressed)
            return false;
        m_panelButton->toggle();   // and every page follows
        return true;
    default:
        return false;
    }
}

bool TaxonListPage::eventFilter(QObject *watched, QEvent *event)
{
    if (m_panelScroll
        && ((watched == m_panel && event->type() == QEvent::Resize)
            || (watched == m_panelScroll->verticalScrollBar()
                && (event->type() == QEvent::Show || event->type() == QEvent::Hide)))) {
        QScrollBar *bar = m_panelScroll->verticalScrollBar();
        m_panelScroll->setFixedWidth(m_panel->width() + (bar->isVisibleTo(m_panelScroll) ? bar->width() : 0));
    }
    if (event->type() == QEvent::KeyPress) {
        for (const List &l : std::as_const(m_lists)) {
            if (watched == l.widget && listKey(static_cast<QKeyEvent *>(event)))
                return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

} // namespace pl
