#include "ui/CoverageFooter.h"

#include "ui/CoveragePanel.h"

#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QProgressBar>
#include <QResizeEvent>
#include <QScrollArea>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

namespace pl {

namespace {

// Keeps the opened summary as tall as its lines need at the panel's width
// (its lines wrap), up to a cap, scrolling beyond it.
class HeightKeeper : public QObject
{
public:
    HeightKeeper(QScrollArea *area, QWidget *content) : QObject(area), m_area(area), m_content(content) {}

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::Resize || event->type() == QEvent::LayoutRequest) {
            const int width = m_area->viewport()->width();
            const int needed = m_content->hasHeightForWidth() ? m_content->heightForWidth(width)
                                                              : m_content->sizeHint().height();
            const int wanted = std::min(needed, kMaxHeight);
            if (needed > 0 && m_area->minimumHeight() != wanted)
                m_area->setFixedHeight(wanted);   // no taller: the tree has the rest
        }
        return QObject::eventFilter(watched, event);
    }

private:
    static constexpr int kMaxHeight = 320;
    QScrollArea *m_area;
    QWidget *m_content;
};

} // namespace

CoverageFooter::CoverageFooter(QWidget *parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("coverageFooter"));
    m_panel = new CoveragePanel(this);
    m_panel->setSummaryShown(false);   // the line below says it
    m_scroll = new QScrollArea(this);
    m_scroll->setWidget(m_panel);
    m_scroll->setWidgetResizable(true);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scroll->viewport()->installEventFilter(new HeightKeeper(m_scroll, m_panel));
    m_scroll->hide();

    m_line = new QWidget(this);
    m_line->setObjectName(QStringLiteral("coverageFooterLine"));   // views.qss
    m_line->setAttribute(Qt::WA_StyledBackground);
    m_line->setCursor(Qt::PointingHandCursor);
    m_line->installEventFilter(this);
    m_toggle = new QToolButton(m_line);
    m_toggle->setAutoRaise(true);
    m_toggle->setFocusPolicy(Qt::TabFocus);
    connect(m_toggle, &QToolButton::clicked, this, [this] {
        setOpen(!m_open);
        emit openToggled(m_open);
    });
    m_summary = new QLabel(m_line);
    m_summary->setObjectName(QStringLiteral("coverageFooterSummary"));   // bold (views.qss)
    m_summary->setMinimumWidth(1);
    m_bar = new QProgressBar(m_line);
    m_bar->setObjectName(QStringLiteral("coverageFooterBar"));
    m_bar->setRange(0, 100);
    m_bar->setTextVisible(false);
    m_bar->setFixedSize(56, 6);
    m_percent = new QLabel(m_line);
    m_percent->setProperty("keyHint", true);   // muted
    auto *row = new QHBoxLayout(m_line);
    row->setContentsMargins(2, 4, 6, 4);
    row->setSpacing(6);
    row->addWidget(m_toggle);
    row->addWidget(m_summary, 1);
    row->addWidget(m_bar, 0, Qt::AlignVCenter);
    row->addWidget(m_percent);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(m_scroll);
    layout->addWidget(m_line);

    connect(m_panel, &CoveragePanel::summaryChanged, this, &CoverageFooter::refresh);
    refresh();
}

void CoverageFooter::setOpen(bool open)
{
    m_open = open;
    refresh();
}

bool CoverageFooter::isOpenedOut() const
{
    return !m_scroll->isHidden();
}

QString CoverageFooter::summaryText() const
{
    return m_percent->isHidden() ? m_fullSummary : m_fullSummary + QLatin1Char(' ') + m_percent->text();
}

void CoverageFooter::refresh()
{
    const bool any = m_panel->hasSpecies();
    QString headline = m_panel->headline();
    if (headline.endsWith(QLatin1Char('.')))
        headline.chop(1);
    m_fullSummary = headline;
    m_line->setToolTip(any ? headline + QLatin1Char('\n')
                                 + tr("Click for the rest: threatened and introduced species, the most recent "
                                      "photo, the reference photos downloaded")
                           : headline);
    m_summary->setToolTip(m_line->toolTip());
    m_bar->setValue(m_panel->percent());
    m_bar->setVisible(any);
    m_percent->setText(QStringLiteral("%1%").arg(m_panel->percent()));
    m_percent->setVisible(any);
    m_toggle->setEnabled(any);
    m_toggle->setVisible(any);
    m_line->setCursor(any ? Qt::PointingHandCursor : Qt::ArrowCursor);
    const bool shown = any && m_open;
    m_toggle->setArrowType(shown ? Qt::DownArrow : Qt::RightArrow);
    m_toggle->setToolTip(shown ? tr("Hide the coverage summary") : tr("Show the whole coverage summary"));
    m_scroll->setVisible(shown);
    elide();
}

void CoverageFooter::elide()
{
    const int room = m_summary->width();
    m_summary->setText(room > 20 ? m_summary->fontMetrics().elidedText(m_fullSummary, Qt::ElideRight, room)
                                 : m_fullSummary);
}

void CoverageFooter::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    // The label has its new width once the layout has run.
    QTimer::singleShot(0, this, &CoverageFooter::elide);
}

bool CoverageFooter::eventFilter(QObject *watched, QEvent *event)
{
    // A click anywhere on the line opens or closes it.
    if (watched == m_line && event->type() == QEvent::MouseButtonRelease
        && static_cast<QMouseEvent *>(event)->button() == Qt::LeftButton && m_toggle->isEnabled()) {
        m_toggle->click();
        return true;
    }
    return QWidget::eventFilter(watched, event);
}

} // namespace pl
