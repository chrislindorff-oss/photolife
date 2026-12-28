#pragma once

#include "inat/SpeciesComparison.h"
#include "ui/InatTabPage.h"

#include <QList>
#include <QString>
#include <QWidget>

#include <utility>

class QAbstractButton;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QStandardItemModel;
class QToolButton;
class QTreeView;

namespace pl {

class Application;
class ComparisonFilterProxy;
class InatAccountBar;
class InatObservationPanel;
class ReferencePhotoDialog;
class ReferenceTreeCombo;
class TaxonLimitRow;

namespace inat {
class InatSpeciesListFetcher;
}

// "Compare Species": an iNaturalist observer's taxa at one rank (optionally
// within one group) side by side with the reference trees' taxa and the
// photo library -- above all, what's on iNaturalist but missing from a tree
// or the library. The taxon selected is in the panel beside the table.
class InatComparePage : public InatTabPage
{
    Q_OBJECT

public:
    InatComparePage(Application &app, InatAccountBar &account, QWidget *parent = nullptr);

    void setTrees(const QList<std::pair<int, QString>> &trees, int activeProjectId);
    void followActiveTree(int projectId);
    void setTreeSelection(qint64 inatId, const QString &name);

signals:
    void statusMessage(const QString &text, int timeoutMs);
    void addToTreeRequested(int projectId, qint64 inatId, const QString &name);
    void showInTreeRequested(int projectId, qint64 inatId);
    void downloadTaxonRequested(qint64 inatId, const QString &label);

private:
    void updateLocalityEnabled();
    void compare();
    void onFetchFinished(bool ok, const QString &error, QList<net::SpeciesCount> inatLeaves,
                         QHash<qint64, taxonomy::Taxon> known);
    void showResult();
    void showContextMenu(const QPoint &pos);
    void exportCsv();
    QString subsetLabel(int subset) const;
    void updateCount();
    void updateCard();
    void updatePanel();
    // The row selected: its taxon id, name, common name and flags.
    struct Row
    {
        qint64 id = 0;
        QString name;
        QString common;
        int flags = 0;
        int observations = 0;
    };
    Row currentRow() const;
    void showInTree();
    void addToTree();
    void downloadMine();
    void viewObservations();
    void openTaxon();
    void viewLarger();

    Application &m_app;
    InatAccountBar &m_account;
    inat::InatSpeciesListFetcher *m_fetcher = nullptr;

    // The settings the results in the table were produced with.
    QList<qint64> m_pendingTreeLeaves;
    QString m_resultRank;
    QString m_resultObserver;
    int m_resultProjectId = -1;
    QString m_resultGroupLabel;   // empty = every taxon
    inat::ComparisonResult m_result;

    QLineEdit *m_observerEdit = nullptr;
    bool m_observerEdited = false;
    ReferenceTreeCombo *m_treeCombo = nullptr;
    QComboBox *m_rankCombo = nullptr;
    QComboBox *m_qualityCombo = nullptr;
    QAbstractButton *m_restrictToLocality = nullptr;
    QPushButton *m_compareButton = nullptr;
    TaxonLimitRow *m_taxonLimit = nullptr;
    QLabel *m_note = nullptr;   // taxa that couldn't be placed at the rank
    bool m_compared = false;
    QLineEdit *m_filterEdit = nullptr;
    QComboBox *m_showCombo = nullptr;
    QPushButton *m_exportButton = nullptr;
    QStandardItemModel *m_model = nullptr;
    ComparisonFilterProxy *m_proxy = nullptr;
    QTreeView *m_table = nullptr;

    InatObservationPanel *m_panel = nullptr;
    QPushButton *m_showButton = nullptr;
    QPushButton *m_addButton = nullptr;
    QPushButton *m_downloadButton = nullptr;
    QPushButton *m_observationsButton = nullptr;
    QPushButton *m_openButton = nullptr;
    QPushButton *m_largerButton = nullptr;
    ReferencePhotoDialog *m_photoDialog = nullptr;
    QPushButton *m_cardAccount = nullptr;
    QPushButton *m_cardCompare = nullptr;
    QPushButton *m_cardShowAll = nullptr;
};

} // namespace pl
