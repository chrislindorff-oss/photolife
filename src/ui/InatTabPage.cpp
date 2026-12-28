#include "ui/InatTabPage.h"

#include "ui/EmptyCard.h"
#include "ui/PhotoPanel.h"
#include "ui/RunStrip.h"
#include "ui/TabHeader.h"

#include <QAbstractItemView>
#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QStackedWidget>
#include <QToolButton>
#include <QVBoxLayout>

namespace pl {

InatTabPage::InatTabPage(const QString &filterPlaceholder, QWidget *parent) : QWidget(parent)
{
    m_query = new QFrame(this);
    m_query->setObjectName(QStringLiteral("queryStrip"));   // views.qss
    m_queryLayout = new QVBoxLayout(m_query);
    m_queryLayout->setContentsMargins(8, 6, 8, 6);
    m_queryLayout->setSpacing(6);
    m_query->hide();   // until a row is added

    m_header = new TabHeader(filterPlaceholder, this);
    m_header->setReturnFocus([this] {
        if (m_list && m_list->isVisibleTo(this))
            m_list->setFocus(Qt::ShortcutFocusReason);
    });

    m_card = new EmptyCard(this);
    m_listPage = new QWidget(this);
    m_listColumn = new QVBoxLayout(m_listPage);
    m_listColumn->setContentsMargins(0, 0, 0, 0);
    m_listColumn->setSpacing(4);
    m_body = new QStackedWidget(this);
    m_body->addWidget(m_listPage);
    m_body->addWidget(m_card);

    m_middle = new QHBoxLayout;
    m_middle->setSpacing(6);
    m_middle->addWidget(m_body, 1);

    m_run = new RunStrip(this);
    m_bottom = new QWidget(this);
    m_bottomLayout = new QHBoxLayout(m_bottom);
    m_bottomLayout->setContentsMargins(0, 0, 0, 0);
    m_bottomLayout->addWidget(m_run, 1);
    m_bottomLayout->addStretch(0);   // takes the room while the run strip is hidden
    m_run->installEventFilter(this);   // the bottom row hides with it

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(m_query);
    layout->addWidget(m_header);
    layout->addLayout(m_middle, 1);
    layout->addWidget(m_bottom);
    updateBottom();
}

QHBoxLayout *InatTabPage::addQueryRow()
{
    auto *row = new QHBoxLayout;
    row->setSpacing(6);
    m_queryLayout->addLayout(row);
    m_query->show();
    return row;
}

void InatTabPage::addNote(QWidget *note)
{
    m_listColumn->insertWidget(0, note);
}

void InatTabPage::setList(QWidget *body, QAbstractItemView *keysOn)
{
    m_listColumn->addWidget(body, 1);
    m_list = keysOn;
    if (keysOn)
        addKeyTarget(keysOn);
}

void InatTabPage::addKeyTarget(QWidget *target)
{
    m_keyTargets << target;
    target->installEventFilter(this);
}

void InatTabPage::showCard(const QString &title, const QString &text, const QList<QPushButton *> &buttons)
{
    m_card->setMessage(title, text, buttons);
    m_body->setCurrentWidget(m_card);
    updatePanelVisibility();   // nothing to show details of
}

void InatTabPage::showList()
{
    m_card->clear();   // its buttons hidden: they'd size the window
    m_body->setCurrentWidget(m_listPage);
    updatePanelVisibility();
}

bool InatTabPage::isCardShown() const
{
    return m_body->currentWidget() == m_card;
}

void InatTabPage::setPanel(PhotoPanel *panel)
{
    m_panel = panel;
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
    m_middle->addWidget(m_panelScroll);

    m_panelButton = new QToolButton(this);
    m_panelButton->setText(tr("Panel"));
    m_panelButton->setCheckable(true);
    m_panelButton->setChecked(m_panelShown);
    m_panelButton->setProperty("toggle", true);
    m_panelButton->setFocusPolicy(Qt::NoFocus);
    m_panelButton->setToolTip(tr("Show or hide the details beside the list (P)"));
    connect(m_panelButton, &QToolButton::toggled, this, [this](bool shown) {
        setPanelShown(shown);
        emit panelShownChanged(shown);
    });
    m_header->addWidget(m_panelButton);
}

void InatTabPage::setPanelShown(bool shown)
{
    m_panelShown = shown;
    if (m_panelButton) {
        const QSignalBlocker block(m_panelButton);
        m_panelButton->setChecked(shown);
    }
    updatePanelVisibility();
}

void InatTabPage::updatePanelVisibility()
{
    if (!m_panelScroll)
        return;
    const bool card = isCardShown();
    m_panelScroll->setVisible(m_panelShown && !card);
    m_panelButton->setVisible(!card);
}

void InatTabPage::addBottomWidget(QWidget *widget)
{
    m_bottomLayout->addWidget(widget);
    updateBottom();
}

void InatTabPage::updateBottom()
{
    // Only the run strip, and it idle and silent: no empty row.
    m_bottom->setVisible(m_bottomLayout->count() > 2 || !m_run->isHidden());
}

KeySection InatTabPage::keySection(const QString &title) const
{
    KeySection s{title, {}};
    for (const ListKey &k : m_keys)
        s.keys.append({k.keyText, k.what});
    if (m_header->filter())
        s.keys.append({QStringLiteral("/"), tr("Go to the filter (Esc clears it, then comes back).")});
    if (m_panelButton)
        s.keys.append({QStringLiteral("P"), tr("Show or hide the panel.")});
    return s;
}

bool InatTabPage::listKey(QKeyEvent *event)
{
    if ((event->modifiers() & ~Qt::KeypadModifier) != Qt::NoModifier)
        return false;
    const int key = event->key() == Qt::Key_Enter ? int(Qt::Key_Return) : event->key();
    for (const ListKey &k : std::as_const(m_keys)) {
        if (k.key == key) {
            if (k.run)
                k.run();
            return true;
        }
    }
    if (key == Qt::Key_Slash && m_header->filter()) {
        m_header->focusFilter();
        return true;
    }
    if (key == Qt::Key_P && m_panelButton && !isCardShown()) {
        m_panelButton->toggle();   // and every page follows
        return true;
    }
    return false;
}

bool InatTabPage::eventFilter(QObject *watched, QEvent *event)
{
    if (m_panelScroll
        && ((watched == m_panel && event->type() == QEvent::Resize)
            || (watched == m_panelScroll->verticalScrollBar()
                && (event->type() == QEvent::Show || event->type() == QEvent::Hide)))) {
        QScrollBar *bar = m_panelScroll->verticalScrollBar();
        m_panelScroll->setFixedWidth(m_panel->width() + (bar->isVisibleTo(m_panelScroll) ? bar->width() : 0));
    }
    if (watched == m_run && (event->type() == QEvent::ShowToParent || event->type() == QEvent::HideToParent))
        updateBottom();
    if (event->type() == QEvent::KeyPress && m_keyTargets.contains(qobject_cast<QWidget *>(watched))
        && listKey(static_cast<QKeyEvent *>(event)))
        return true;
    return QWidget::eventFilter(watched, event);
}

} // namespace pl
