#include "ui/InatAccountChip.h"

#include "inat/InatToken.h"
#include "ui/InatTokenGetter.h"
#include "ui/InatToolsView.h"

#include <QDateTime>
#include <QEvent>
#include <QFrame>
#include <QScreen>
#include <QStyle>
#include <QVBoxLayout>

namespace pl {

InatAccountChip::InatAccountChip(InatAccountBar *bar, QWidget *parent) : QToolButton(parent), m_bar(bar)
{
    setObjectName(QStringLiteral("inatAccountChip"));   // views.qss
    setProperty("toggle", true);
    setAutoRaise(true);
    setFocusPolicy(Qt::TabFocus);

    m_popup = new QFrame(this, Qt::Popup);
    m_popup->setObjectName(QStringLiteral("photoPanel"));   // the panel's surface and border
    m_popup->setFrameShape(QFrame::StyledPanel);
    auto *layout = new QVBoxLayout(m_popup);
    layout->setContentsMargins(12, 12, 12, 12);
    m_bar->setParent(m_popup);
    layout->addWidget(m_bar);
    m_popup->setFixedWidth(fontMetrics().averageCharWidth() * 52);
    m_popup->installEventFilter(this);

    connect(this, &QToolButton::clicked, this, &InatAccountChip::showPopup);
    connect(m_bar, &InatAccountBar::fieldsChanged, this, &InatAccountChip::refresh);
    connect(m_bar, &InatAccountBar::usernameCommitted, this, &InatAccountChip::refresh);
    connect(m_bar, &InatAccountBar::focusRequested, this, &InatAccountChip::showPopup);
    refresh();
}

QString InatAccountChip::textFor(const QString &username, const QString &token)
{
    if (username.isEmpty())
        return tr("Set Up Account");
    if (token.isEmpty())
        return tr("%1 \u00B7 no token").arg(username);
    const std::optional<QDateTime> expiry = inat::apiTokenExpiry(token);
    if (expiry && *expiry <= QDateTime::currentDateTimeUtc())
        return tr("%1 \u00B7 token expired").arg(username);
    return tr("%1 \u00B7 signed in").arg(username);
}

void InatAccountChip::refresh()
{
    const QString user = m_bar->username();
    const QString token = m_bar->token();
    setText(textFor(user, token));
    const QString status = InatTokenGetter::status(token);
    setToolTip(user.isEmpty() ? tr("Your iNaturalist username and token: the tools need them.")
                              : tr("iNaturalist: %1. %2").arg(user, status.isEmpty() ? tr("No token") : status));
    const bool setup = user.isEmpty();
    if (property("needsSetup").toBool() != setup) {
        setProperty("needsSetup", setup);
        style()->unpolish(this);
        style()->polish(this);
    }
}

void InatAccountChip::showPopup()
{
    if (m_popup->isVisible())
        return;
    m_popup->adjustSize();
    // Under the chip, its right edge with the chip's, kept on the screen.
    QPoint at = mapToGlobal(QPoint(width() - m_popup->width(), height() + 2));
    if (const QScreen *screen = this->screen()) {
        const QRect r = screen->availableGeometry();
        at.setX(qBound(r.left(), at.x(), r.right() - m_popup->width()));
        at.setY(qBound(r.top(), at.y(), r.bottom() - m_popup->height()));
    }
    m_popup->move(at);
    m_popup->show();
}

bool InatAccountChip::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_popup && event->type() == QEvent::Hide) {
        m_bar->commit();   // closed: what's typed is saved
        refresh();
    }
    return QToolButton::eventFilter(watched, event);
}

} // namespace pl
