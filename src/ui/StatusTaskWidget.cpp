#include "ui/StatusTaskWidget.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QProgressBar>
#include <QToolButton>

namespace pl {

StatusTaskWidget::StatusTaskWidget(QWidget *parent) : QWidget(parent)
{
    m_label = new QLabel(this);
    m_bar = new QProgressBar(this);
    m_bar->setTextVisible(false);
    m_bar->setFixedWidth(120);
    m_bar->setMaximumHeight(14);
    m_stop = new QToolButton(this);
    m_stop->setText(tr("Stop"));
    m_stop->setAutoRaise(true);
    m_stop->setToolTip(tr("Stop it. What's done so far is kept."));
    connect(m_stop, &QToolButton::clicked, this, &StatusTaskWidget::stopRequested);
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(4, 0, 4, 0);
    layout->setSpacing(6);
    layout->addWidget(m_label);
    layout->addWidget(m_bar);
    layout->addWidget(m_stop);
    hide();
}

void StatusTaskWidget::start(const QString &text)
{
    m_label->setText(text);
    m_bar->setRange(0, 0);
    m_stop->setEnabled(true);
    show();
}

void StatusTaskWidget::setText(const QString &text)
{
    m_label->setText(text);
}

void StatusTaskWidget::setProgress(int done, int total)
{
    if (total <= 0) {
        m_bar->setRange(0, 0);
        return;
    }
    m_bar->setRange(0, total);
    m_bar->setValue(done);
}

void StatusTaskWidget::setStopping()
{
    m_label->setText(tr("Stopping…"));
    m_stop->setEnabled(false);
}

void StatusTaskWidget::finish()
{
    hide();
}

} // namespace pl
