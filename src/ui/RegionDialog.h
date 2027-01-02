#pragma once

#include <QDialog>
#include <QTimer>

class QLineEdit;
class QListWidget;
class QPushButton;

namespace pl {
class DialogMessage;
namespace net {
class INatClient;
}

// Finds one place on iNaturalist by name: a country, a state, a park.
class RegionDialog : public QDialog
{
    Q_OBJECT

public:
    explicit RegionDialog(net::INatClient &inat, QWidget *parent = nullptr);

signals:
    void chosen(qint64 placeId, const QString &name);

private:
    void look();
    void choose();

    net::INatClient &m_inat;
    QLineEdit *m_search = nullptr;
    QListWidget *m_list = nullptr;
    DialogMessage *m_message = nullptr;
    QPushButton *m_use = nullptr;
    QTimer m_typing;
    int m_seq = 0;   // a late answer to an earlier search is dropped
};

} // namespace pl
