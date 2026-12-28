#pragma once

#include "net/INatClient.h"

#include <QWidget>

#include <optional>

class QAbstractButton;
class QAction;
class QComboBox;
class QStackedWidget;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QStringListModel;
class QTreeWidget;

namespace pl {

class Application;
class TreeEmptyCard;
class TreeTabHeader;

// Targets: what could be photographed at a place in a month. The species of
// the current reference tree that iNaturalist has records of within a radius
// of the place, in that month, that you haven't photographed yet -- the most
// recorded first, with your Seen ticks. Only reads from iNaturalist.
class TargetsPage : public QWidget
{
    Q_OBJECT

public:
    explicit TargetsPage(Application &app, QWidget *parent = nullptr);
    // The tree whose species are looked for.
    void setProject(int projectId);

    TreeTabHeader *header() const { return m_header; }
    QTreeWidget *list() const { return m_tree; }
    static constexpr int kInatIdRole = Qt::UserRole + 1;   // on the Species column
    static constexpr int kNameColumn = 1;
    // The window's actions the empty card offers with no tree chosen.
    void setCardActions(QAction *chooseTree, QAction *newTree);
    bool isCardShown() const;

signals:
    // Show this taxon in the reference tree.
    void showTaxon(qint64 inatId);
    void cardShown(bool shown);   // the empty card, or the list

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void findPlace();
    void find();
    void fill();
    void updateCard();

    Application &m_app;
    int m_projectId = 0;
    QLineEdit *m_where = nullptr;
    QStringListModel *m_savedNames = nullptr;   // saved places, for m_where's completer
    QLabel *m_place = nullptr;
    QSpinBox *m_radius = nullptr;
    QComboBox *m_month = nullptr;
    QAbstractButton *m_hideSeen = nullptr;
    TreeTabHeader *m_header = nullptr;
    QStackedWidget *m_body = nullptr;
    TreeEmptyCard *m_card = nullptr;
    QPushButton *m_choosePlace = nullptr;
    QPushButton *m_showSeen = nullptr;
    QPushButton *m_clearSearch = nullptr;
    QPushButton *m_chooseTree = nullptr;
    QPushButton *m_newTree = nullptr;
    bool m_searched = false;   // iNaturalist answered for this place
    QPushButton *m_find = nullptr;
    QLabel *m_status = nullptr;
    QTreeWidget *m_tree = nullptr;
    std::optional<QPointF> m_at;   // x = latitude, y = longitude
    QList<net::SpeciesCount> m_results;   // the tree's, unphotographed, most recorded first
    int m_generation = 0;
};

} // namespace pl
