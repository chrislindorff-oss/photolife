#include "ui/DateRangeDialog.h"

#include "ui/DialogParts.h"

#include <QDateEdit>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QPushButton>
#include <QVBoxLayout>

#include <algorithm>

namespace pl {

DateRangeDialog::DateRangeDialog(const QDate &from, const QDate &to, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Choose Dates"));
    setObjectName(QStringLiteral("dateRangeDialog"));
    const QDate today = QDate::currentDate();

    auto *intro = dialogIntro(tr("Count only the photos taken between these days, both included."), this);
    auto *section = dialogSection(tr("Taken"), this);
    m_from = new QDateEdit(from, section);
    m_from->setObjectName(QStringLiteral("dateFrom"));
    m_to = new QDateEdit(to, section);
    m_to->setObjectName(QStringLiteral("dateTo"));
    for (QDateEdit *d : {m_from, m_to}) {
        d->setCalendarPopup(true);
        d->setDisplayFormat(QStringLiteral("d MMM yyyy"));
        d->setMaximumDate(today);
        connect(d, &QDateEdit::dateChanged, this, &DateRangeDialog::check);
    }
    auto *oneDay = new QPushButton(tr("Just That Day"), section);
    oneDay->setToolTip(tr("Only the photos taken on the From day"));
    auto *month = new QPushButton(tr("Its Month"), section);
    month->setToolTip(tr("The whole month the From day is in"));
    for (QPushButton *b : {oneDay, month})
        b->setAutoDefault(false);
    connect(oneDay, &QPushButton::clicked, this, [this] { m_to->setDate(m_from->date()); });
    connect(month, &QPushButton::clicked, this, [this] {
        const QDate first(m_from->date().year(), m_from->date().month(), 1);
        m_from->setDate(first);
        m_to->setDate(std::min(first.addMonths(1).addDays(-1), QDate::currentDate()));
    });
    auto *form = new QFormLayout;
    form->addRow(tr("From:"), m_from);
    form->addRow(tr("To:"), m_to);
    auto *quick = new QHBoxLayout;
    quick->addWidget(oneDay);
    quick->addWidget(month);
    quick->addStretch(1);
    auto *sectionLayout = new QVBoxLayout(section);
    sectionLayout->addLayout(form);
    sectionLayout->addLayout(quick);

    m_message = new DialogMessage(this);
    m_message->setObjectName(QStringLiteral("dateRangeMessage"));
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    m_ok = buttons->button(QDialogButtonBox::Ok);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->setSpacing(10);
    layout->addWidget(intro);
    layout->addWidget(section);
    layout->addWidget(m_message);
    layout->addWidget(buttons);
    check();
}

QDate DateRangeDialog::from() const
{
    return m_from->date();
}

QDate DateRangeDialog::to() const
{
    return m_to->date();
}

void DateRangeDialog::check()
{
    const bool ok = m_from->date() <= m_to->date();
    m_ok->setEnabled(ok);
    if (ok)
        m_message->clear();
    else
        m_message->show(tr("From is after To: choose a From day on or before %1.")
                            .arg(QLocale().toString(m_to->date(), QLocale::ShortFormat)),
                        QStringLiteral("warn"));
}

} // namespace pl
