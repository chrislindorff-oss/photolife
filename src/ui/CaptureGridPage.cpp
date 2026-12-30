#include "ui/CaptureGridPage.h"

#include <QActionGroup>
#include <QEvent>
#include <QMenu>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QItemSelectionModel>
#include <QLabel>
#include <QListView>
#include <QScrollArea>
#include <QScrollBar>
#include <QShortcut>
#include <QSlider>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>

namespace pl {

CaptureGridPage::CaptureGridPage(QListView *grid, QWidget *gridArea, QWidget *parent)
    : QWidget(parent)
    , m_grid(grid)
{
    m_panel = new CapturePanel(this);
    connect(m_panel, &CapturePanel::actionRequested, this, &CaptureGridPage::actionRequested);

    // ---- The strip: the page's controls, then the size and the Panel button.
    auto *strip = new QHBoxLayout;
    strip->setContentsMargins(0, 0, 0, 0);
    m_stripLeft = new QHBoxLayout;
    m_stripLeft->setContentsMargins(0, 0, 0, 0);
    strip->addLayout(m_stripLeft, 1);
    auto *sizeLabel = new QLabel(tr("Size"), this);
    sizeLabel->setProperty("keyHint", true);   // muted
    m_slider = new QSlider(Qt::Horizontal, this);
    m_slider->setRange(kMinThumb, kMaxThumb);
    m_slider->setSingleStep(kThumbStep);
    m_slider->setPageStep(kThumbStep * 2);
    m_slider->setValue(m_thumb);
    m_slider->setFixedWidth(120);
    m_slider->setFocusPolicy(Qt::NoFocus);   // the keys stay with the photos
    m_slider->setToolTip(tr("Thumbnail size (Ctrl+wheel over the photos, or Ctrl+= and Ctrl+\u2212)"));
    sizeLabel->setToolTip(m_slider->toolTip());
    connect(m_slider, &QSlider::valueChanged, this, [this](int value) {
        const int snapped = qBound(kMinThumb, (value + kThumbStep / 2) / kThumbStep * kThumbStep, kMaxThumb);
        if (snapped == m_thumb)
            return;
        setThumbSize(snapped);
        emit thumbSizeChanged(m_thumb);
    });
    m_panelButton = new QToolButton(this);
    m_panelButton->setText(tr("Panel"));
    m_panelButton->setCheckable(true);
    m_panelButton->setChecked(true);
    m_panelButton->setProperty("toggle", true);
    m_panelButton->setFocusPolicy(Qt::NoFocus);
    m_panelButton->setToolTip(tr("Show or hide the photo's details beside the photos (P)"));
    connect(m_panelButton, &QToolButton::toggled, this, [this](bool shown) {
        setPanelShown(shown);
        emit panelShownChanged(shown);
    });
    // ---- Sort: by date either way, or by species.
    m_sortButton = new QToolButton(this);
    m_sortButton->setObjectName(QStringLiteral("gridSort"));
    m_sortButton->setProperty("chip", true);
    m_sortButton->setFocusPolicy(Qt::NoFocus);
    m_sortButton->setPopupMode(QToolButton::InstantPopup);
    m_sortButton->setToolTip(tr("Sort the photos"));
    auto *sortMenu = new QMenu(m_sortButton);
    m_sortGroup = new QActionGroup(sortMenu);
    const QStringList sorts{tr("Newest first"), tr("Oldest first"), tr("Species A\u2013Z"), tr("Common name A\u2013Z")};
    const QStringList sortTips{tr("Latest photos first; photos with no date last"),
                               tr("Earliest photos first; photos with no date last"),
                               tr("By scientific name, newest first within a species; photos with no species last"),
                               tr("By common name (or the scientific name when there's none), newest first within a "
                                  "species; photos with no species last")};
    for (int i = 0; i < sorts.size(); ++i) {
        QAction *a = sortMenu->addAction(sorts.at(i));
        a->setCheckable(true);
        a->setData(i);
        a->setToolTip(sortTips.at(i));
        m_sortGroup->addAction(a);
    }
    sortMenu->setToolTipsVisible(true);
    m_sortButton->setMenu(sortMenu);
    connect(m_sortGroup, &QActionGroup::triggered, this, [this](QAction *a) {
        const int sort = a->data().toInt();
        if (sort == m_sort)
            return;
        setSort(sort);
        emit sortChanged(sort);
    });
    setSort(0);

    strip->addSpacing(12);
    strip->addWidget(m_sortButton);
    strip->addSpacing(12);
    strip->addWidget(sizeLabel);
    strip->addWidget(m_slider);
    strip->addSpacing(8);
    strip->addWidget(m_panelButton);

    // ---- The panel scrolls when the window is short.
    m_panelScroll = new QScrollArea(this);
    m_panelScroll->setWidget(m_panel);
    m_panelScroll->setWidgetResizable(true);
    m_panelScroll->setFrameShape(QFrame::NoFrame);
    m_panelScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_panelScroll->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
    m_panel->installEventFilter(this);   // its width (the text size) sets the column's
    m_panelScroll->verticalScrollBar()->installEventFilter(this);
    m_panelScroll->setFixedWidth(m_panel->width());

    auto *body = new QHBoxLayout;
    body->setContentsMargins(0, 0, 0, 0);
    body->addWidget(gridArea ? gridArea : m_grid, 1);
    body->addWidget(m_panelScroll);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addLayout(strip);
    layout->addLayout(body, 1);

    // ---- Ctrl+wheel and Ctrl+= / Ctrl+- size the thumbnails.
    m_grid->viewport()->installEventFilter(this);
    m_grid->installEventFilter(this);   // single keys (gridKey)
    const auto shortcut = [this](const QKeySequence &seq, int steps) {
        auto *sc = new QShortcut(seq, this);
        sc->setContext(Qt::WidgetWithChildrenShortcut);
        connect(sc, &QShortcut::activated, this, [this, steps] { stepThumb(steps); });
    };
    shortcut(QKeySequence(Qt::CTRL | Qt::Key_Equal), 1);
    shortcut(QKeySequence(Qt::CTRL | Qt::Key_Plus), 1);
    shortcut(QKeySequence(Qt::CTRL | Qt::Key_Minus), -1);

    // ---- The panel follows the selection, and the photos' changes.
    connect(m_grid->selectionModel(), &QItemSelectionModel::selectionChanged, this, &CaptureGridPage::refreshPanel);
    connect(m_grid->selectionModel(), &QItemSelectionModel::currentChanged, this, &CaptureGridPage::refreshPanel);
    if (QAbstractItemModel *model = m_grid->model()) {
        // After a reload the selection is gone: wait for the model to settle.
        const auto later = [this] { QTimer::singleShot(0, this, &CaptureGridPage::refreshPanel); };
        connect(model, &QAbstractItemModel::modelReset, this, later);
        connect(model, &QAbstractItemModel::rowsRemoved, this, later);
        connect(model, &QAbstractItemModel::dataChanged, this, later);
    }
    applyGridSize();
    refreshPanel();
}

void CaptureGridPage::addToStrip(QWidget *widget, int stretch)
{
    m_stripLeft->addWidget(widget, stretch);
}

void CaptureGridPage::setSort(int sort)
{
    const QList<QAction *> actions = m_sortGroup->actions();
    m_sort = qBound(0, sort, int(actions.size()) - 1);
    actions.at(m_sort)->setChecked(true);
    m_sortButton->setText(actions.at(m_sort)->text() + QStringLiteral(" \u25BE"));
}

void CaptureGridPage::setThumbSize(int px)
{
    m_thumb = qBound(kMinThumb, px, kMaxThumb);
    {
        const QSignalBlocker block(m_slider);
        m_slider->setValue(m_thumb);
    }
    applyGridSize();
}

void CaptureGridPage::setCaptionLines(int lines)
{
    m_captionLines = std::max(1, lines);
    applyGridSize();
}

void CaptureGridPage::applyGridSize()
{
    // As the grids always were: the thumbnail, a margin, and 16 px a caption line.
    m_grid->setIconSize(QSize(m_thumb, m_thumb));
    m_grid->setGridSize(QSize(m_thumb + 20, m_thumb + 20 + m_captionLines * 16));
}

void CaptureGridPage::stepThumb(int steps)
{
    const int next = qBound(kMinThumb, m_thumb + steps * kThumbStep, kMaxThumb);
    if (next == m_thumb)
        return;
    setThumbSize(next);
    emit thumbSizeChanged(m_thumb);
}

void CaptureGridPage::setPanelShown(bool shown)
{
    m_panelShown = shown;
    {
        const QSignalBlocker block(m_panelButton);
        m_panelButton->setChecked(shown);
    }
    updatePanelVisibility();
}

bool CaptureGridPage::panelShown() const
{
    return m_panelShown;
}

void CaptureGridPage::setPanelSuppressed(bool suppressed)
{
    m_suppressed = suppressed;
    updatePanelVisibility();
}

void CaptureGridPage::updatePanelVisibility()
{
    const bool visible = m_panelShown && !m_suppressed;
    m_panelScroll->setVisible(visible);
    if (visible)
        refreshPanel();
}

void CaptureGridPage::setAdvanced(bool advanced)
{
    m_advanced = advanced;
    m_panel->setAdvanced(advanced);
}

KeySection CaptureGridPage::keySection(bool advanced)
{
    QList<KeyHint> keys{
        {tr("V or Space"), tr("Full size (a double-click too).")},
        {QStringLiteral("B"), tr("Star the selected photos as best shots, or take the star off.")},
        {QStringLiteral("L"), tr("Set their location on a map.")},
        {QStringLiteral("R"), tr("Reject the selected photos (hidden, nothing deleted), or keep rejects again.")},
    };
    if (advanced)
        keys.append({QStringLiteral("M"), tr("Match them with your iNaturalist observation.")});
    keys.append({{QStringLiteral("O"), tr("Open the photo in the file manager.")},
                 {QStringLiteral("P"), tr("Show or hide the photo panel.")},
                 {tr("Ctrl+wheel"), tr("Bigger or smaller thumbnails (Ctrl+= and Ctrl+\u2212 too).")},
                 {tr("Shift or Ctrl-click"), tr("Select several: the panel sums them up, and acts on all.")},
                 {tr("Right-click"), tr("Every action for the selected photos.")}});
    return {tr("In the photo grids"), keys};
}

bool CaptureGridPage::gridKey(QKeyEvent *event)
{
    if ((event->modifiers() & ~Qt::KeypadModifier) != Qt::NoModifier)
        return false;
    switch (event->key()) {
    case Qt::Key_V:
    case Qt::Key_Space:
        emit actionRequested(CapturePanel::Action::FullSize);
        return true;
    case Qt::Key_B:
        emit actionRequested(CapturePanel::Action::BestShot);
        return true;
    case Qt::Key_L:
        emit actionRequested(CapturePanel::Action::SetLocation);
        return true;
    case Qt::Key_R:
        emit actionRequested(CapturePanel::Action::Reject);
        return true;
    case Qt::Key_M:
        if (!m_advanced)
            return false;
        emit actionRequested(CapturePanel::Action::MatchInat);
        return true;
    case Qt::Key_O:
        emit actionRequested(CapturePanel::Action::Reveal);
        return true;
    case Qt::Key_P:
        m_panelButton->toggle();   // and every grid follows
        return true;
    default:
        return false;
    }
}

void CaptureGridPage::refreshPanel()
{
    if (m_panelScroll->isHidden())
        return;   // brought up to date when shown
    m_panel->setSelection(m_grid->selectionModel()->selectedIndexes(), m_grid->currentIndex());
}

bool CaptureGridPage::eventFilter(QObject *watched, QEvent *event)
{
    // The panel's column: its width, and the scroll bar's when it shows.
    if (m_panelScroll
        && ((watched == m_panel && event->type() == QEvent::Resize)
            || (watched == m_panelScroll->verticalScrollBar()
                && (event->type() == QEvent::Show || event->type() == QEvent::Hide)))) {
        QScrollBar *bar = m_panelScroll->verticalScrollBar();
        m_panelScroll->setFixedWidth(m_panel->width() + (bar->isVisibleTo(m_panelScroll) ? bar->width() : 0));
    }
    // Single keys on the photos (they take over the grid's type-ahead).
    if (watched == m_grid && event->type() == QEvent::KeyPress && gridKey(static_cast<QKeyEvent *>(event)))
        return true;
    if (watched == m_grid->viewport() && event->type() == QEvent::Wheel) {
        auto *wheel = static_cast<QWheelEvent *>(event);
        if (wheel->modifiers() & Qt::ControlModifier) {
            if (const int dy = wheel->angleDelta().y(); dy != 0)
                stepThumb(dy > 0 ? 1 : -1);
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

} // namespace pl
