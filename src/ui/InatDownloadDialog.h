#pragma once

#include "inat/DownloadPlan.h"

#include <QDialog>
#include <QList>
#include <QString>

#include <atomic>
#include <memory>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QRadioButton;
class QTimer;
class QTreeView;

namespace pl {

class DialogMessage;
class DownloadNamesModel;
class Settings;
namespace net {
class PhotoCache;
}

// Download from iNaturalist: which folder the photos go into (one there
// already, or a new one; with a folder for each species inside it, if
// wanted) and what the files are called, with every photo's name shown
// before anything is downloaded. Opens on the last choices.
class InatDownloadDialog : public QDialog
{
    Q_OBJECT

public:
    // `retryFolder`: these photos failed to download into it a moment ago,
    // so it opens on that folder.
    InatDownloadDialog(const QList<inat::ImportItem> &items, Settings &settings, net::PhotoCache *photos,
                       const QString &retryFolder = {}, QWidget *parent = nullptr);
    ~InatDownloadDialog() override;

    // The folder chosen, and the photos with where each is to be saved.
    QString folder() const;
    QList<inat::ImportItem> items() const;

    // Whether `folder` is one of the library's folders, or inside one.
    static bool isInLibrary(const QString &folder, const QStringList &roots);

    void accept() override;

private:
    QStringList roots() const;
    collection::FileNamePattern pattern() const { return m_pattern; }
    void browse(QLineEdit *into, const QString &title);
    void nameChosen(int index);
    void fillNames();
    bool buildName();
    void update();             // the names, the messages and the buttons
    QString problem() const;   // why it can't go ahead, or empty
    void updateSpeciesLine();  // where the species folders will be
    void updateLibraryLine();
    void countPhotos(const QString &folder);

    Settings &m_settings;
    QList<inat::ImportItem> m_items;
    collection::FileNamePattern m_pattern;
    QString m_author;
    inat::DownloadPlan::Folders m_folders;
    QList<inat::DownloadPlan::File> m_files;
    QString m_retryFolder;

    QRadioButton *m_existing = nullptr;
    QRadioButton *m_new = nullptr;
    QLineEdit *m_folder = nullptr;
    QPushButton *m_chooseFolder = nullptr;
    QLineEdit *m_parent = nullptr;
    QPushButton *m_chooseParent = nullptr;
    QLineEdit *m_name = nullptr;
    QCheckBox *m_species = nullptr;
    QComboBox *m_speciesForm = nullptr;
    QLabel *m_speciesWhere = nullptr;
    QPushButton *m_straight = nullptr;   // no new folder in between
    QLabel *m_library = nullptr;
    QComboBox *m_names = nullptr;
    DownloadNamesModel *m_model = nullptr;
    QTreeView *m_view = nullptr;
    QLabel *m_summary = nullptr;
    DialogMessage *m_message = nullptr;
    QPushButton *m_ok = nullptr;

    QTimer *m_countSoon = nullptr;
    QString m_counted;         // the folder m_photosThere is for
    int m_photosThere = -1;    // not known yet
    std::shared_ptr<std::atomic<bool>> m_stopCount;
};

} // namespace pl
