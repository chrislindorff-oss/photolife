#pragma once

#include "coverage/LifeList.h"
#include "ui/ImageViewer.h"

#include <QImage>
#include <QList>
#include <QPair>
#include <QSet>
#include <QWidget>

#include <functional>
#include <optional>

class QAbstractButton;
class QAction;
class QComboBox;
class QPushButton;
class QStackedWidget;
class QLabel;
class QLineEdit;
class QMenu;
class QModelIndex;
class QSortFilterProxyModel;
class QToolButton;
class QTreeView;

namespace pl {

class Application;

namespace model {
class LifeListModel;
}
class TreeEmptyCard;
class TreeTabHeader;

// The Photographic Life List tab: a reference tree's species in the order
// they were first photographed, numbered, with a filter, the subspecies
// toggle, thumbnails and a choice of columns -- Camera and Focal length read
// from the first photos' EXIF in the background while they're shown. A row's
// first photo opens full screen.
class LifeListPage : public QWidget
{
    Q_OBJECT

public:
    // What the page asks of the main window.
    struct Hooks
    {
        std::function<QStringList(const QList<int> &captureIds)> onlineOnlyRenditions;
        std::function<void(const QStringList &paths, std::function<void()> then)> fetchPhotos;
        std::function<void(std::function<void()> afterScan)> requestScan;
        std::function<void(const QVector<ImageViewer::Item> &items, int start)> showInViewer;
    };

    LifeListPage(Application &app, Hooks hooks, QWidget *parent = nullptr);

    // Reads the life list of the tree `projectId` (0: none) from the catalogue
    // again; `treeName` titles what's shared. With a `filter` (the reference
    // tree's Taken and Where), only its photos count: a year's list, a trip's.
    void reload(int projectId, const QString &treeName = QString(), const coverage::PhotoFilter &filter = {});

    TreeTabHeader *header() const { return m_header; }
    QTreeView *view() const { return m_view; }
    // The species' entry (all time), when it's on the list.
    std::optional<coverage::LifeListEntry> entry(qint64 inatId) const;
    // The window's actions the empty card offers: choosing or making a
    // tree, clearing Taken and Where, and Review.
    void setCardActions(QAction *chooseTree, QAction *newTree, QAction *clearTakenWhere, QAction *openReview);
    bool isCardShown() const;

signals:
    void statusMessage(const QString &text, int timeoutMs);   // empty text: clear it
    void showTaxonPhotos(qint64 inatId);                      // Show All Photos of This Taxon
    void countChanged(int shown);                             // entries listed, for the tab's title
    void cardShown(bool shown);                               // the empty card, or the list

private:
    void showEntries();   // numbers what reload() read and lists it (the subspecies toggle)
    void updateCard();
    // Share: the entries listed, as a web page or a PDF.
    void share(bool pdf);
    void openPhoto(const QModelIndex &proxyIndex);
    void readCameras();
    void readNextCameraChunk();

    Application &m_app;
    Hooks m_hooks;
    int m_projectId = 0;
    QList<coverage::LifeListEntry> m_all;       // reload()'s, all time, species and below
    QList<coverage::LifeListEntry> m_entries;   // what's listed: m_all, or the filter's
    QString m_treeName;
    coverage::PhotoFilter m_filter;   // the reference tree's Taken and Where
    QLabel *m_filterNote = nullptr;   // what the filter is, while there is one
    QAbstractButton *m_onlyNew = nullptr;   // with a filter: only species first photographed in it
    QToolButton *m_shareButton = nullptr;
    QLineEdit *m_search = nullptr;
    QAbstractButton *m_infra = nullptr;     // subspecies, varieties and hybrids as entries
    QAbstractButton *m_thumbs = nullptr;    // each entry's first photo
    TreeTabHeader *m_header = nullptr;
    QWidget *m_details = nullptr;       // since when, Columns…, Share…
    QStackedWidget *m_body = nullptr;   // the list, or the card
    TreeEmptyCard *m_card = nullptr;
    QPushButton *m_clearSearch = nullptr;
    QPushButton *m_showAll = nullptr;   // Only new off
    QPushButton *m_chooseTree = nullptr;
    QPushButton *m_newTree = nullptr;
    QPushButton *m_clearTakenWhere = nullptr;
    QPushButton *m_openReview = nullptr;
    int m_shownCount = 0;
    QToolButton *m_columnsButton = nullptr;   // Columns…: which columns show
    QMenu *m_columnsMenu = nullptr;
    // Camera and Focal length: the first photos' EXIF, read a chunk at a time.
    QList<QPair<int, QString>> m_cameraQueue;   // capture id, file
    QSet<int> m_cameraRequested;                // queued this session (read or not)
    bool m_cameraReading = false;
    int m_cameraTotal = 0;
    int m_cameraDone = 0;
    QLabel *m_counts = nullptr;
    QTreeView *m_view = nullptr;
    model::LifeListModel *m_model = nullptr;
    QSortFilterProxyModel *m_proxy = nullptr;
};

// A list as a self-contained web page (photos inside it, as `images`, one per
// entry; a null one is left blank): what Share > Save as a Web Page writes.
QString lifeListWebPage(const QList<coverage::LifeListEntry> &entries, const QList<QImage> &images,
                        const QString &title, const QString &subtitle);

} // namespace pl
