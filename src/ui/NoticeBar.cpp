#include "ui/NoticeBar.h"

#include "ui/NoticeDetailsDialog.h"
#include "ui/Theme.h"

#include <QEnterEvent>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QStyle>
#include <QTimer>
#include <QToolButton>

namespace pl {

namespace {

QString glyphFor(const QString &tone)
{
    if (tone == QLatin1String("ok"))
        return QStringLiteral("\u2713");
    if (tone == QLatin1String("warn"))
        return QStringLiteral("\u26A0");
    if (tone == QLatin1String("error"))
        return QStringLiteral("\u2716");
    return QStringLiteral("\u2139");
}

QColor toneColor(const QString &tone)
{
    const ThemeColors &t = currentThemeColors();
    if (tone == QLatin1String("ok"))
        return t.statusOk;
    if (tone == QLatin1String("warn"))
        return t.statusWarn;
    if (tone == QLatin1String("error"))
        return t.statusErr;
    return t.textMuted;
}

} // namespace

NoticeBar::NoticeBar(QWidget *parent) : QFrame(parent)
{
    setObjectName(QStringLiteral("noticeBar"));
    setFocusPolicy(Qt::ClickFocus);
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);

    m_glyph = new QLabel(this);
    m_glyph->setObjectName(QStringLiteral("noticeGlyph"));
    m_glyph->setAlignment(Qt::AlignCenter);
    m_text = new QLabel(this);
    m_text->setObjectName(QStringLiteral("noticeText"));
    m_text->setWordWrap(true);
    m_text->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_text->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    m_text->setMinimumWidth(120);

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(14, 5, 6, 5);
    layout->setSpacing(8);
    layout->addWidget(m_glyph, 0, Qt::AlignVCenter);
    layout->addWidget(m_text, 1);
    for (int i = 0; i < 2; ++i) {
        auto *b = new QPushButton(this);
        b->setObjectName(QStringLiteral("noticeAction"));
        b->setAutoDefault(false);
        b->setFocusPolicy(Qt::TabFocus);
        connect(b, &QPushButton::clicked, this, [this, i] {
            if (m_stack.isEmpty() || i >= m_stack.first().actions.size())
                return;
            const std::function<void()> run = m_stack.first().actions.at(i).run;
            closeCurrent();   // first: what it runs may post another notice
            if (run)
                run();
        });
        layout->addWidget(b, 0, Qt::AlignVCenter);
        m_actionButtons << b;
    }
    m_details = new QPushButton(tr("Details\u2026"), this);
    m_details->setObjectName(QStringLiteral("noticeAction"));
    m_details->setAutoDefault(false);
    connect(m_details, &QPushButton::clicked, this, &NoticeBar::openDetails);
    layout->addWidget(m_details, 0, Qt::AlignVCenter);
    m_more = new QToolButton(this);
    m_more->setObjectName(QStringLiteral("noticeMore"));
    m_more->setToolTip(tr("More notices: show the next"));
    connect(m_more, &QToolButton::clicked, this, &NoticeBar::showNext);
    layout->addWidget(m_more, 0, Qt::AlignVCenter);
    m_close = new QToolButton(this);
    m_close->setObjectName(QStringLiteral("noticeClose"));
    m_close->setText(QStringLiteral("\u2715"));
    m_close->setToolTip(tr("Close (Esc)"));
    connect(m_close, &QToolButton::clicked, this, &NoticeBar::closeCurrent);
    layout->addWidget(m_close, 0, Qt::AlignVCenter);

    m_timer = new QTimer(this);
    m_timer->setSingleShot(true);
    connect(m_timer, &QTimer::timeout, this, &NoticeBar::closeCurrent);
    setVisible(false);
}

void NoticeBar::show(const Notice &notice)
{
    if (!notice.key.isEmpty()) {
        m_stack.erase(std::remove_if(m_stack.begin(), m_stack.end(),
                                     [&](const Notice &n) { return n.key == notice.key; }),
                      m_stack.end());
    }
    m_stack.prepend(notice);
    while (m_stack.size() > kMaxNotices)
        m_stack.removeLast();
    present();
}

void NoticeBar::closeCurrent()
{
    if (!m_stack.isEmpty())
        m_stack.removeFirst();
    present();
}

void NoticeBar::showNext()
{
    if (m_stack.size() < 2)
        return;
    m_stack.append(m_stack.takeFirst());
    present();
}

void NoticeBar::present()
{
    m_timer->stop();
    m_remaining = 0;
    if (m_stack.isEmpty()) {
        setVisible(false);
        return;
    }
    const Notice &n = m_stack.first();
    setProperty("tone", n.tone);
    style()->unpolish(this);
    style()->polish(this);
    for (QWidget *w : {static_cast<QWidget *>(m_glyph), static_cast<QWidget *>(m_text)}) {
        w->style()->unpolish(w);
        w->style()->polish(w);
    }
    m_glyph->setText(glyphFor(n.tone));
    m_text->setToolTip(n.text);
    for (int i = 0; i < m_actionButtons.size(); ++i) {
        QPushButton *b = m_actionButtons.at(i);
        b->setVisible(i < n.actions.size());
        if (i < n.actions.size())
            b->setText(n.actions.at(i).label);
    }
    m_details->setVisible(!n.details.isEmpty());
    m_more->setVisible(m_stack.size() > 1);
    m_more->setText(QStringLiteral("+%1").arg(m_stack.size() - 1));
    setVisible(true);
    fitText();
    update();
    if (const int ms = n.effectiveTimeout(); ms > 0) {
        if (underMouse())
            m_remaining = ms;   // starts once the pointer leaves
        else
            m_timer->start(ms);
    }
}

void NoticeBar::fitText()
{
    if (m_stack.isEmpty())
        return;
    const QString &text = m_stack.first().text;
    const QFontMetrics fm(m_text->font());
    const int width = std::max(60, m_text->width());
    // Two lines' worth, roughly: a long list belongs in Details.
    m_text->setText(fm.elidedText(text, Qt::ElideRight, width * 2 - fm.averageCharWidth() * 4));
}

void NoticeBar::openDetails()
{
    if (m_stack.isEmpty())
        return;
    const Notice &n = m_stack.first();
    auto *dialog = new NoticeDetailsDialog(n.detailsTitle.isEmpty() ? tr("Details") : n.detailsTitle, n.text,
                                           n.details, n.detailsFolder, window());
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->open();
}

void NoticeBar::paintEvent(QPaintEvent *event)
{
    if (!m_stack.isEmpty()) {
        QPainter p(this);
        const QColor tone = toneColor(m_stack.first().tone);
        QColor fill = tone;
        fill.setAlpha(28);
        p.fillRect(rect(), fill);
        p.fillRect(QRect(0, 0, 4, height()), tone);
        QColor line = tone;
        line.setAlpha(90);
        p.fillRect(QRect(0, height() - 1, width(), 1), line);
    }
    QFrame::paintEvent(event);
}

void NoticeBar::enterEvent(QEnterEvent *event)
{
    if (m_timer->isActive()) {
        m_remaining = m_timer->remainingTime();
        m_timer->stop();
    }
    QFrame::enterEvent(event);
}

void NoticeBar::leaveEvent(QEvent *event)
{
    if (m_remaining > 0) {
        m_timer->start(m_remaining);
        m_remaining = 0;
    }
    QFrame::leaveEvent(event);
}

void NoticeBar::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape && !m_stack.isEmpty()) {
        closeCurrent();
        event->accept();
        return;
    }
    QFrame::keyPressEvent(event);
}

void NoticeBar::resizeEvent(QResizeEvent *event)
{
    QFrame::resizeEvent(event);
    fitText();
}

} // namespace pl
