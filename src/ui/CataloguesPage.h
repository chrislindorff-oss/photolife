#pragma once

#include "libsync/PhotoSelection.h"
#include "settings/Settings.h"

#include "ui/RowDelegate.h"

#include <QWidget>

class QLabel;
class QListWidget;
class QPushButton;
class QRadioButton;

namespace pl {

class Application;
class DialogMessage;
class StoragePanel;

// Settings > Catalogues (was Manage Catalogues): the Local catalogue and
// every Server catalogue as rows -- the name with Local / Server and Open
// now chips, where it is, what it holds -- with Open, Add Server, Edit and
// Remove; then, for a server catalogue whose photos PhotoLife syncs, which
// photos it keeps here (every one, or only some reference trees'; was Photos
// on This Computer); then what PhotoLife keeps on this computer (StoragePanel).
// Results are shown on the page; only Remove asks first. Opening another
// catalogue is MainWindow's job (it restarts PhotoLife): openRequested().
class CataloguesPage : public QWidget
{
    Q_OBJECT

public:
    // `app` may be null (no storage panel: tests).
    CataloguesPage(Settings &settings, Application *app, QWidget *parent = nullptr);

    // "23 reference trees · 12,513 photos · 48 MB", or that there's no copy yet.
    static QString describeCatalogueFile(const QString &path);

    void reload();
    QString selectedId() const;
    void selectId(const QString &id);
    StoragePanel *storage() const { return m_storage; }
    // The "Photos on this computer" group: shown only for the open server
    // catalogue when PhotoLife syncs its photos.
    QWidget *photosHere() const { return m_photosBox; }
    // Fills the group from the open catalogue's trees (reload() does this
    // itself when it has the Application).
    void setPhotoTrees(const QList<pl::libsync::PhotoSelection::TreeStats> &trees);
    // Basic features, on the Local catalogue: only what's on this computer
    // (the catalogues and Add Server are Advanced).
    void setCataloguesShown(bool shown);

    // The rows are drawn by RowDelegate.
    enum Role { IdRole = Qt::UserRole + 1, ChipsRole = RowDelegate::ChipsRole, DetailRole = RowDelegate::DetailRole,
                CountRole = RowDelegate::CountRole };

signals:
    void openRequested(const QString &profileId);
    // The open catalogue's server settings were changed and saved; `before`
    // is how they were. MainWindow puts them to use straight away.
    void activeServerEdited(const pl::Settings::CatalogueProfile &before);
    // Which photos the open server catalogue keeps here was changed and
    // saved: MainWindow checks what that means (photos to fetch, copies here
    // that can go).
    void photosHereChanged();

private:
    void addServer();
    void editServer();
    void removeServer();
    void updateButtons();
    void showMessage(const QString &text, const QString &tone);
    void updatePhotosHere();
    void savePhotosHere();
    QList<int> tickedTrees() const;

    Settings &m_settings;
    QListWidget *m_list = nullptr;
    QPushButton *m_open = nullptr;
    QPushButton *m_edit = nullptr;
    QPushButton *m_remove = nullptr;
    QLabel *m_message = nullptr;
    QWidget *m_cataloguesBox = nullptr;
    StoragePanel *m_storage = nullptr;
    Application *m_app = nullptr;

    QWidget *m_photosBox = nullptr;
    QRadioButton *m_allPhotos = nullptr;
    QRadioButton *m_somePhotos = nullptr;
    QListWidget *m_trees = nullptr;
    QLabel *m_photosSummary = nullptr;
    QPushButton *m_photosSave = nullptr;
    DialogMessage *m_photosMessage = nullptr;
};

} // namespace pl
