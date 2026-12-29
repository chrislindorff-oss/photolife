#pragma once

#include <QDate>
#include <QDialog>

class QDateEdit;
class QPushButton;

namespace pl {

class DialogMessage;

// Taken > Choose Dates…: a From and To day (both included), with Just That
// Day and Its Month to fill them quickly. OK stays off while From is after To,
// and the dialog says why.
class DateRangeDialog : public QDialog
{
    Q_OBJECT

public:
    DateRangeDialog(const QDate &from, const QDate &to, QWidget *parent = nullptr);

    QDate from() const;
    QDate to() const;

private:
    void check();

    QDateEdit *m_from = nullptr;
    QDateEdit *m_to = nullptr;
    DialogMessage *m_message = nullptr;
    QPushButton *m_ok = nullptr;
};

} // namespace pl
