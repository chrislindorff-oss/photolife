#include "ui/NavRail.h"

#include "ui/ThemeManager.h"

#include <QAction>
#include <QPainter>
#include <QStyleOptionToolButton>

namespace pl {

CatalogueTile::CatalogueTile(QWidget *parent) : QToolButton(parent)
{
    setObjectName(QStringLiteral("catalogueTile"));
    setPopupMode(QToolButton::InstantPopup);
    setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    setAutoRaise(true);
    setFocusPolicy(Qt::NoFocus);   // as the rail's other buttons (a tool bar's)
    setIcon(icons::icon(icons::Id::Catalogue));
}

void CatalogueTile::setCatalogue(bool server, const QString &label, const QColor &dot, const QString &tooltip)
{
    m_server = server;
    m_dot = dot;
    setIcon(icons::icon(server ? icons::Id::Server : icons::Id::Catalogue));
    // Short enough for the rail; the whole name is in the tooltip.
    setText(fontMetrics().elidedText(label, Qt::ElideRight, 64));
    setToolTip(tooltip);
    setAccessibleName(tooltip.section(QLatin1Char('\n'), 0, 0));
    update();
}

void CatalogueTile::paintEvent(QPaintEvent *event)
{
    QToolButton::paintEvent(event);
    if (!m_dot.isValid())
        return;
    // The state's dot, at the icon's top right.
    QStyleOptionToolButton option;
    initStyleOption(&option);
    const QSize icon = option.iconSize;
    const QPointF at(width() / 2.0 + icon.width() / 2.0 - 1, 4 + 4);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(ThemeManager::instance().colors().surface, 1.5));
    p.setBrush(m_dot);
    p.drawEllipse(at, 4.5, 4.5);
}

NavRail::NavRail(QWidget *parent) : QToolBar(tr("Views"), parent)
{
    setObjectName(QStringLiteral("navRail"));   // styled in views.qss; saved with the layout
    setOrientation(Qt::Vertical);
    setMovable(false);
    setFloatable(false);
    setAllowedAreas(Qt::LeftToolBarArea);
    setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    setContextMenuPolicy(Qt::PreventContextMenu);   // not one to hide by accident

    // Views at the top; the foot's items pushed to the bottom.
    auto *spacer = new QWidget(this);
    spacer->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);
    m_spacer = addWidget(spacer);
    m_tile = new CatalogueTile(this);
    m_tileAction = addWidget(m_tile);

    applyDensity();
}

void NavRail::prepare(QAction *action, icons::Id icon, const QString &shortLabel)
{
    // The tooltip stays the full name (unset, QAction would derive it from
    // the short label about to be given).
    action->setToolTip(action->toolTip());
    action->setIcon(icons::icon(icon));
    action->setIconText(shortLabel);
    action->setIconVisibleInMenu(false);   // the menus look as they did
}

void NavRail::addView(QAction *action, icons::Id icon, const QString &shortLabel)
{
    prepare(action, icon, shortLabel);
    insertAction(m_spacer, action);
}

void NavRail::addFootToggle(QAction *action, icons::Id icon, const QString &shortLabel)
{
    prepare(action, icon, shortLabel);
    insertAction(m_tileAction, action);
}

void NavRail::setCatalogueVisible(bool visible)
{
    m_tileAction->setVisible(visible);
}

QToolButton *NavRail::buttonFor(QAction *action) const
{
    return qobject_cast<QToolButton *>(widgetForAction(action));
}

void NavRail::applyDensity()
{
    // Smaller when compact: again whenever the appearance changes.
    followTheme(this, [this] {
        const int side = ThemeManager::instance().colors().iconRail;
        setIconSize(QSize(side, side));
    });
}

} // namespace pl
