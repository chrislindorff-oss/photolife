#pragma once

#include <QDialog>
#include <QList>
#include <QString>

class QLabel;
class QLineEdit;
class QPushButton;
class QTreeWidget;

namespace pl {

// The species behind a number on the Stats page: a list to look through,
// filter and sort, each of which can be shown in the reference tree or
// opened on iNaturalist.
class SpeciesListDialog : public QDialog
{
    Q_OBJECT

public:
    struct Row
    {
        qint64 inatId = 0;
        QString name;
        QString commonName;
        int photos = 0;
        int observations = -1;   // on iNaturalist; -1: not part of this list
        QString firstDay;
    };
    SpeciesListDialog(const QString &title, const QList<Row> &rows, QWidget *parent = nullptr);

    QTreeWidget *list() const { return m_list; }

signals:
    void showTaxon(qint64 inatId);

private:
    void applyFilter();
    qint64 current() const;

    QLineEdit *m_filter = nullptr;
    QLabel *m_summary = nullptr;
    QTreeWidget *m_list = nullptr;
    QPushButton *m_inTree = nullptr;
    QPushButton *m_online = nullptr;
};

} // namespace pl
