#include "ui/RunStrip.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QStyle>

namespace pl {

RunStrip::RunStrip(QWidget *parent) : QWidget(parent)
{
    m_text = new QLabel(this);
    m_text->setWordWrap(true);
    m_text->setMinimumWidth(1);   // wraps, never widens the window
    m_text->setTextFormat(Qt::AutoText);   // a message may carry a link
    m_text->setTextInteractionFlags(Qt::TextBrowserInteraction);
    m_text->setOpenExternalLinks(true);
    m_bar = new QProgressBar(this);
    m_bar->setTextVisible(false);
    m_bar->setFixedWidth(160);
    m_stop = new QPushButton(tr("Stop"), this);
    m_stop->setAutoDefault(false);
    connect(m_stop, &QPushButton::clicked, this, [this] {
        m_stop->setEnabled(false);
        emit stopRequested();
    });

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_text, 1);
    layout->addWidget(m_bar);
    layout->addWidget(m_stop);
    update();
}

void RunStrip::start(const QString &text, int total)
{
    m_running = true;
    m_text->setText(text);
    m_bar->setRange(0, qMax(0, total));
    m_bar->setValue(0);
    m_stop->setEnabled(true);
    update();
    emit runningChanged(true);
}

void RunStrip::progress(int done, int total, const QString &text)
{
    m_bar->setRange(0, qMax(0, total));
    if (total > 0)
        m_bar->setValue(qBound(0, done, total));
    if (!text.isEmpty())
        m_text->setText(text);
}

void RunStrip::setText(const QString &text)
{
    m_text->setText(text);
    update();
}

void RunStrip::finish(const QString &message)
{
    const bool was = m_running;
    m_running = false;
    m_text->setText(message);
    update();
    if (was)
        emit runningChanged(false);
}

QString RunStrip::text() const
{
    return m_text->text();
}

void RunStrip::setStoppable(bool stoppable)
{
    m_stoppable = stoppable;
    update();
}

void RunStrip::update()
{
    m_bar->setVisible(m_running);
    m_stop->setVisible(m_running && m_stoppable);
    // Muted when it's only the last run's message.
    if (m_text->property("keyHint").toBool() == m_running) {
        m_text->setProperty("keyHint", !m_running);
        m_text->style()->unpolish(m_text);
        m_text->style()->polish(m_text);
    }
    setVisible(m_running || !m_text->text().isEmpty());
}

} // namespace pl
