#pragma once

#include <QDialog>
#include <QHash>
#include <QStringList>

class QButtonGroup;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QStackedWidget;

namespace pl {

class AppearancePage;
class Settings;

// File > Settings: PhotoLife's own settings, a page each --
//   General: Basic or Advanced features, and what opens at start-up;
//   Appearance: the theme, accent, spacing, text size, photo background;
//   Reference Trees: the ranks the trees show by default;
//   Organise & Naming: where card imports and GPS tracks go, how RAW
//     locations are saved, the map layer, the naming patterns;
//   Learned Names, iNaturalist, eBird (all Advanced) and Catalogues (with
//     what's kept on this computer): added by MainWindow (addPage), since
//     they need the Application.
// Every change is saved at once (and shows at once); Close just closes.
// Settings kept elsewhere too (the guide's start-up box, the tree's Ranks
// chip) are read again by sync().
class SettingsDialog : public QDialog
{
    Q_OBJECT

public:
    enum class Page { General, Appearance, ReferenceTrees, OrganiseNaming, LearnedNames, Inaturalist, Ebird, Catalogues };

    explicit SettingsDialog(Settings &settings, bool advancedFeatures, QWidget *parent = nullptr);

    void showPage(Page page);
    Page currentPage() const;
    // A page built elsewhere, listed in Page order. The dialog owns it.
    void addPage(Page page, const QString &title, QWidget *widget);
    bool isPageShown(Page page) const;
    // Scrolls `widget` (on a page) into view.
    void reveal(QWidget *widget);

    // The controls, from the settings (and the feature mode MainWindow has).
    // Learned Names, iNaturalist and eBird are listed only in Advanced.
    void sync(bool advancedFeatures);
    // The reference trees (id, name) to choose the start-up one from.
    void setTrees(const QList<std::pair<int, QString>> &trees);

    // The ranks on the Reference Trees page: a band per main rank, the main
    // one first, then the others of its band from the top down.
    static const QList<QStringList> &rankBands();
    // Hidden by "Main Ranks Only": every rank in rankBands() but the main
    // ones, and the rarer ones not listed.
    static QStringList nonMainRanks();

signals:
    void featureModeRequested(bool advanced);
    void guideAtStartupChanged(bool on);
    // The default ranks were changed here: show them in the tree.
    void defaultRanksChanged();
    // Organise's place names or the maps' layer were changed here.
    void organiseSettingsChanged();

private:
    QWidget *buildGeneralPage();
    QWidget *buildTreesPage();
    QWidget *buildOrganisePage();
    void insertPage(Page page, const QString &title, QWidget *widget);
    void fitPages();
    void syncOrganise();
    void changePattern(bool forExport);
    void setHiddenRanks(const QStringList &hidden);
    void syncRanks();
    void syncStartupTree();

    Settings &m_settings;
    QListWidget *m_pages = nullptr;
    QHash<int, QWidget *> m_pageWidgets;   // Page -> its (scrolling) widget
    QHash<int, QWidget *> m_pageContents;  // Page -> the page itself
    QStackedWidget *m_stack = nullptr;
    QButtonGroup *m_features = nullptr;
    QCheckBox *m_guideAtStartup = nullptr;
    QCheckBox *m_photoAtStartup = nullptr;
    AppearancePage *m_appearance = nullptr;
    QHash<QString, QCheckBox *> m_rankBoxes;
    QComboBox *m_startupTree = nullptr;
    QList<std::pair<int, QString>> m_trees;
    bool m_treesKnown = false;   // setTrees() has given the list
    QLineEdit *m_cardFolder = nullptr;
    QLineEdit *m_gpxFolder = nullptr;
    QCheckBox *m_renameOnOrganise = nullptr;
    QComboBox *m_rejectMode = nullptr;   // library rejects: ask / just hide / hide and rename
    QCheckBox *m_showPlaces = nullptr;
    QButtonGroup *m_rawMode = nullptr;
    QButtonGroup *m_mapLayer = nullptr;
    QLineEdit *m_author = nullptr;
    QLabel *m_exportPattern = nullptr;
    QLabel *m_renamePattern = nullptr;
    bool m_advanced = false;
    int m_fitsHeight = 0;
    bool m_syncing = false;
};

} // namespace pl
