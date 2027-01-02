#pragma once

#include <QDialog>

namespace pl {

// Help > About PhotoLife: the version, who made it, and the services and
// software it's built on.
class AboutDialog : public QDialog
{
    Q_OBJECT

public:
    explicit AboutDialog(QWidget *parent = nullptr);

private:
    QWidget *section(const QString &title, const QString &html, const char *name);
};

} // namespace pl
