#include "ui/TreeTabHeader.h"

#include <QEvent>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QResizeEvent>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

namespace pl {

namespace {
constexpr int kSpacing = 6;
constexpr int kFilterChars = 16;      // what one row leaves the filter, at least
constexpr int kFilterMinChars = 10;   // ...and two rows
} // namespace

TreeTabHeader::TreeTabHeader(const QString &filterPlaceholder, QWidget *parent) : QWidget(parent)
{
    m_strong = new QLabel(this);
    m_strong->setObjectName(QStringLiteral("treeTabCount"));   // bold (views.qss)
    m_muted = new QLabel(this);
    m_muted->setProperty("keyHint", true);   // muted
    m_muted->setMinimumWidth(1);   // gives way first (whole in the tooltip)
    m_muted->hide();

    auto *rows = new QVBoxLayout(this);
    rows->setContentsMargins(0, 0, 0, 0);
    rows->setSpacing(4);
    m_row1 = new QHBoxLayout;
    m_row1->setSpacing(kSpacing);
    m_row1->addWidget(m_strong);
    m_row1->addWidget(m_muted);
    m_row1->addSpacing(8);
    if (!filterPlaceholder.isEmpty()) {
        m_filter = new QLineEdit(this);
        m_filter->setPlaceholderText(filterPlaceholder);
        m_filter->setClearButtonEnabled(true);
        m_filter->installEventFilter(this);
        m_filter->setMinimumWidth(m_filter->fontMetrics().averageCharWidth() * kFilterMinChars);
        m_row1->addWidget(m_filter, 1);
    } else {
        m_row1->addStretch(1);
    }
    m_row2 = new QHBoxLayout;
    m_row2->setSpacing(kSpacing);
    m_row2->addStretch(1);
    rows->addLayout(m_row1);
    rows->addLayout(m_row2);
}

void TreeTabHeader::setCount(const QString &strong, const QString &muted)
{
    m_strong->setText(strong);
    m_strong->setToolTip(muted.isEmpty() ? strong : strong + QLatin1Char(' ') + muted);
    m_muted->setText(muted);
    m_muted->setToolTip(m_strong->toolTip());
    m_muted->setVisible(!muted.isEmpty());
    fit();
}

QString TreeTabHeader::countText() const
{
    return m_muted->text().isEmpty() ? m_strong->text() : m_strong->text() + QLatin1Char(' ') + m_muted->text();
}

void TreeTabHeader::focusFilter()
{
    if (!m_filter)
        return;
    m_filter->setFocus(Qt::ShortcutFocusReason);
    m_filter->selectAll();
}

QToolButton *TreeTabHeader::addToggle(const QString &text, const QString &tooltip, bool checked)
{
    auto *chip = new QToolButton(this);
    chip->setText(text);
    chip->setToolTip(tooltip);
    chip->setCheckable(true);
    chip->setChecked(checked);
    chip->setProperty("toggle", true);   // marked when on (views.qss)
    chip->setFocusPolicy(Qt::TabFocus);  // a click leaves the keys with the list
    addTrailing(chip);
    return chip;
}

void TreeTabHeader::addWidget(QWidget *widget)
{
    widget->setParent(this);
    addTrailing(widget);
}

void TreeTabHeader::addTrailing(QWidget *widget)
{
    m_trailing << widget;
    // Shown, hidden or renamed ("Subspecies (3)"): one row may fit, or not.
    widget->installEventFilter(this);
    (m_twoRows ? m_row2 : m_row1)->addWidget(widget);
    fit();
}

int TreeTabHeader::oneRowWidth() const
{
    int w = m_strong->sizeHint().width() + 8;
    if (!m_muted->isHidden())
        w += m_muted->sizeHint().width() + kSpacing;
    if (m_filter)
        w += m_filter->fontMetrics().averageCharWidth() * kFilterChars + kSpacing;
    for (QWidget *t : m_trailing) {
        if (!t->isHidden())
            w += t->sizeHint().width() + kSpacing;
    }
    return w;
}

int TreeTabHeader::twoRowMinimum() const
{
    const int row1 = m_strong->sizeHint().width() + 8 + (!m_muted->isHidden() ? 1 + kSpacing : 0)
                     + (m_filter ? m_filter->minimumWidth() + kSpacing : 0);
    int row2 = 0;
    for (QWidget *t : m_trailing) {
        if (!t->isHidden())
            row2 += t->sizeHint().width() + kSpacing;
    }
    return std::max(row1, row2);
}

void TreeTabHeader::arrange(bool twoRows)
{
    m_twoRows = twoRows;
    for (QWidget *t : std::as_const(m_trailing)) {
        m_row1->removeWidget(t);
        m_row2->removeWidget(t);
        (twoRows ? m_row2 : m_row1)->addWidget(t);
    }
}

void TreeTabHeader::fit()
{
    // Never wider than two rows need: the window isn't held wide for one.
    setMinimumWidth(twoRowMinimum());
    const bool two = width() < oneRowWidth();
    if (two != m_twoRows)
        arrange(two);
}

bool TreeTabHeader::event(QEvent *event)
{
    // A chip renamed ("Subspecies (3)") asks its parent to lay out again.
    if (event->type() == QEvent::LayoutRequest)
        QTimer::singleShot(0, this, &TreeTabHeader::fit);
    return QWidget::event(event);
}

void TreeTabHeader::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    if (event->size().width() != event->oldSize().width())
        fit();
}

bool TreeTabHeader::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_filter && event->type() == QEvent::KeyPress
        && static_cast<QKeyEvent *>(event)->key() == Qt::Key_Escape) {
        if (!m_filter->text().isEmpty())
            m_filter->clear();
        else if (m_back)
            m_back();
        return true;
    }
    if (event->type() == QEvent::ShowToParent || event->type() == QEvent::HideToParent) {
        if (m_trailing.contains(static_cast<QWidget *>(watched)))
            QTimer::singleShot(0, this, &TreeTabHeader::fit);
    }
    return QWidget::eventFilter(watched, event);
}

} // namespace pl
