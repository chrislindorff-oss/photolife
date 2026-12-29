#pragma once

#include <QDialog>
#include <QHash>
#include <QStringList>

class QButtonGroup;
class QCheckBox;
class QListWidget;
class QStackedWidget;

namespace pl {

class AppearancePage;
class Settings;

// File > Settings: PhotoLife's own settings, a page each --
//   General: Basic or Advanced features, and what opens at start-up;
//   Appearance: the theme, accent, spacing, text size, photo background;
//   Reference Trees: the ranks the trees show by default.
// Every change is saved at once (and shows at once); Close just closes.
// Settings kept elsewhere too (the guide's start-up box, the tree's Ranks
// chip) are read again by sync().
class SettingsDialog : public QDialog
{
    Q_OBJECT

public:
    enum class Page { General, Appearance, ReferenceTrees };

    explicit SettingsDialog(Settings &settings, bool advancedFeatures, QWidget *parent = nullptr);

    void showPage(Page page);
    Page currentPage() const;

    // The controls, from the settings (and the feature mode MainWindow has).
    void sync(bool advancedFeatures);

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

private:
    QWidget *buildGeneralPage();
    QWidget *buildTreesPage();
    void setHiddenRanks(const QStringList &hidden);
    void syncRanks();

    Settings &m_settings;
    QListWidget *m_pages = nullptr;
    QStackedWidget *m_stack = nullptr;
    QButtonGroup *m_features = nullptr;
    QCheckBox *m_guideAtStartup = nullptr;
    QCheckBox *m_photoAtStartup = nullptr;
    AppearancePage *m_appearance = nullptr;
    QHash<QString, QCheckBox *> m_rankBoxes;
    int m_fitsHeight = 0;
    bool m_syncing = false;
};

} // namespace pl
