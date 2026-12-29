#include "ui/CataloguesPage.h"

#include "ui/ConfirmDialog.h"

#include "app/Application.h"
#include "db/Database.h"
#include "libsync/PhotoSyncService.h"
#include "ui/DialogParts.h"

#include "settings/Settings.h"
#include "ui/CatalogueSettingsDialog.h"
#include "ui/RowDelegate.h"
#include "ui/StoragePanel.h"
#include "ui/Theme.h"

#include <QApplication>
#include <QCheckBox>
#include <QDir>
#include <QFileInfo>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QLocale>
#include <QPainter>
#include <QPushButton>
#include <QRadioButton>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QUuid>
#include <QVBoxLayout>

namespace pl {

QString CataloguesPage::describeCatalogueFile(const QString &path)
{
    const QFileInfo info(path);
    if (!info.exists())
        return tr("No copy on this computer yet");
    QString counts;
    const QString name = QStringLiteral("photolife-describe-") + QUuid::createUuid().toString();
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), name);
        db.setDatabaseName(path);
        db.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY"));
        if (db.open()) {
            QSqlQuery q(db);
            if (q.exec(QStringLiteral("SELECT (SELECT COUNT(*) FROM project), (SELECT COUNT(*) FROM capture)"))
                && q.next())
                counts = tr("%n reference tree(s)", nullptr, q.value(0).toInt()) + QStringLiteral(" · ")
                         + tr("%1 photos").arg(QLocale().toString(q.value(1).toInt())) + QStringLiteral(" · ");
            db.close();
        }
    }
    QSqlDatabase::removeDatabase(name);
    return counts + tr("%1 MB").arg(QString::number(info.size() / 1048576.0, 'f', 1));
}

CataloguesPage::CataloguesPage(Settings &settings, Application *app, QWidget *parent)
    : QWidget(parent), m_settings(settings), m_app(app)
{
    setObjectName(QStringLiteral("cataloguesPage"));

    auto *catalogues = new QGroupBox(tr("Catalogues"), this);
    auto *intro = new QLabel(tr("Each catalogue is completely separate: its own reference trees, photos and "
                                "folders. Your Local catalogue is your own library on this computer; a Server "
                                "catalogue is shared with collaborators and synced on demand. Opening another "
                                "catalogue restarts PhotoLife."),
                             catalogues);
    intro->setObjectName(QStringLiteral("settingsNote"));
    intro->setWordWrap(true);

    m_list = new QListWidget(catalogues);
    m_list->setObjectName(QStringLiteral("catalogueList"));
    m_list->setItemDelegate(new RowDelegate(m_list));
    m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_list->setMinimumHeight(fontMetrics().height() * 7);
    connect(m_list, &QListWidget::currentRowChanged, this, &CataloguesPage::updateButtons);
    connect(m_list, &QListWidget::itemDoubleClicked, this, [this] {
        if (m_open->isEnabled())
            m_open->click();
    });

    m_open = new QPushButton(tr("Open"), catalogues);
    m_open->setToolTip(tr("Open this catalogue instead: PhotoLife restarts."));
    auto *add = new QPushButton(tr("Add Server…"), catalogues);
    m_edit = new QPushButton(tr("Edit…"), catalogues);
    m_remove = new QPushButton(tr("Remove…"), catalogues);
    for (QPushButton *b : {m_open, add, m_edit, m_remove})
        b->setAutoDefault(false);
    connect(m_open, &QPushButton::clicked, this, [this] {
        const QString id = selectedId();
        if (!id.isEmpty())
            emit openRequested(id);
    });
    connect(add, &QPushButton::clicked, this, &CataloguesPage::addServer);
    connect(m_edit, &QPushButton::clicked, this, &CataloguesPage::editServer);
    connect(m_remove, &QPushButton::clicked, this, &CataloguesPage::removeServer);
    auto *buttons = new QHBoxLayout;
    buttons->addWidget(m_open);
    buttons->addStretch(1);
    buttons->addWidget(add);
    buttons->addWidget(m_edit);
    buttons->addWidget(m_remove);

    m_message = new QLabel(catalogues);
    m_message->setObjectName(QStringLiteral("dialogMessage"));
    m_message->setWordWrap(true);
    m_message->hide();

    m_cataloguesBox = catalogues;
    auto *box = new QVBoxLayout(catalogues);
    box->addWidget(intro);
    box->addWidget(m_list, 1);
    box->addLayout(buttons);
    box->addWidget(m_message);

    auto *photos = dialogSection(tr("Photos on this computer"), this);
    m_photosBox = photos;
    auto *photosIntro = dialogIntro(
        tr("Keep every photo of this shared catalogue here, or only those of some reference trees. The rest "
           "stay online: you can still browse them by thumbnail, and they download when you open or export "
           "them. Photos not yet matched, matched to taxa in no tree, or downloaded by opening them are always "
           "kept, and nothing is deleted from this computer without asking."),
        photos);
    m_allPhotos = new QRadioButton(tr("Every photo"), photos);
    m_somePhotos = new QRadioButton(tr("Only the photos of these reference trees"), photos);
    m_trees = new QListWidget(photos);
    m_trees->setObjectName(QStringLiteral("photoTrees"));
    useRows(m_trees);
    m_trees->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_trees->setMinimumHeight(fontMetrics().height() * 6);
    m_photosSummary = dialogSummary(photos);
    m_photosSummary->setObjectName(QStringLiteral("photosHereSummary"));
    m_photosSave = new QPushButton(tr("Keep These Photos"), photos);
    m_photosSave->setObjectName(QStringLiteral("photosHereSave"));
    m_photosSave->setAutoDefault(false);
    m_photosMessage = new DialogMessage(photos);
    m_photosMessage->setObjectName(QStringLiteral("photosHereMessage"));
    connect(m_allPhotos, &QRadioButton::toggled, this, &CataloguesPage::updatePhotosHere);
    connect(m_trees, &QListWidget::itemChanged, this, &CataloguesPage::updatePhotosHere);
    connect(m_photosSave, &QPushButton::clicked, this, &CataloguesPage::savePhotosHere);
    auto *photosFoot = new QHBoxLayout;
    photosFoot->addWidget(m_photosSummary, 1);
    photosFoot->addWidget(m_photosSave);
    auto *photosLayout = new QVBoxLayout(photos);
    photosLayout->addWidget(photosIntro);
    photosLayout->addWidget(m_allPhotos);
    photosLayout->addWidget(m_somePhotos);
    photosLayout->addWidget(m_trees, 1);
    photosLayout->addLayout(photosFoot);
    photosLayout->addWidget(m_photosMessage);
    photos->hide();

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(catalogues, 1);
    layout->addWidget(photos, 1);
    if (app) {
        auto *disk = new QGroupBox(tr("On this computer"), this);
        m_storage = new StoragePanel(*app, disk);
        auto *diskBox = new QVBoxLayout(disk);
        diskBox->addWidget(m_storage);
        layout->addWidget(disk);
    }
    reload();
}

void CataloguesPage::setCataloguesShown(bool shown)
{
    m_cataloguesBox->setVisible(shown);
}

void CataloguesPage::reload()
{
    const QString previous = selectedId();
    const QString active = m_settings.activeProfile().id;
    m_list->clear();
    for (const Settings::CatalogueProfile &p : m_settings.profiles()) {
        auto *item = new QListWidgetItem(p.name, m_list);
        const bool isActive = p.id == active;
        QStringList chips{p.server ? tr("Server") + QStringLiteral("|accent") : tr("Local") + QStringLiteral("|muted")};
        if (isActive)
            chips << tr("Open now") + QStringLiteral("|ok");
        item->setData(ChipsRole, chips);
        item->setData(DetailRole, p.server ? tr("%1 on %2 · photos in %3")
                                                 .arg(p.pg.pgDbName, p.pg.pgHost,
                                                      p.libraryRoot.isEmpty() ? tr("(not set)")
                                                                              : QDir::toNativeSeparators(p.libraryRoot))
                                           : QDir::toNativeSeparators(m_settings.profileDatabasePath(p.id)));
        item->setData(CountRole, describeCatalogueFile(m_settings.profileDatabasePath(p.id)));
        item->setData(IdRole, p.id);
        item->setToolTip(item->data(DetailRole).toString());
        if (p.id == previous || (previous.isEmpty() && isActive))
            m_list->setCurrentItem(item);
    }
    updateButtons();
    if (m_app && m_settings.activeProfile().syncsPhotos())
        setPhotoTrees(libsync::PhotoSelection::treeStats(m_app->database().connectionName()));
}

void CataloguesPage::setPhotoTrees(const QList<libsync::PhotoSelection::TreeStats> &trees)
{
    const Settings::CatalogueProfile profile = m_settings.activeProfile();
    m_photosBox->setVisible(profile.syncsPhotos());
    const QSignalBlocker blockList(m_trees);
    const QSignalBlocker blockAll(m_allPhotos);
    m_trees->clear();
    for (const auto &tree : trees) {
        auto *item = new QListWidgetItem(tree.name, m_trees);
        item->setData(IdRole, tree.id);
        item->setData(CountRole, tr("%Ln photo(s)", nullptr, tree.photos) + QStringLiteral(" \u00b7 ")
                                     + QLocale().formattedDataSize(tree.bytes));
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(profile.photoTrees.contains(tree.id) ? Qt::Checked : Qt::Unchecked);
    }
    m_allPhotos->setChecked(profile.photosAllTrees);
    m_somePhotos->setChecked(!profile.photosAllTrees);
    m_photosMessage->clear();
    updatePhotosHere();
}

QList<int> CataloguesPage::tickedTrees() const
{
    QList<int> out;
    for (int i = 0; i < m_trees->count(); ++i)
        if (m_trees->item(i)->checkState() == Qt::Checked)
            out << m_trees->item(i)->data(IdRole).toInt();
    return out;
}

void CataloguesPage::updatePhotosHere()
{
    const bool some = m_somePhotos->isChecked();
    m_trees->setEnabled(some);
    const QList<int> ticked = tickedTrees();
    if (!some) {
        m_photosSummary->setText(tr("Every photo is kept here"));
    } else {
        m_photosSummary->setText(ticked.isEmpty()
                                     ? tr("No tree ticked: only unmatched photos are kept here")
                                     : tr("%n of %1 tree(s) ticked", nullptr, int(ticked.size())).arg(m_trees->count()));
    }
    const Settings::CatalogueProfile profile = m_settings.activeProfile();
    QList<int> saved = profile.photoTrees;
    QList<int> now = ticked;
    std::sort(saved.begin(), saved.end());
    std::sort(now.begin(), now.end());
    const bool changed = profile.photosAllTrees != !some || (some && saved != now);
    m_photosSave->setEnabled(changed);
}

void CataloguesPage::savePhotosHere()
{
    if (m_app && m_app->photoSync().isRunning()) {
        m_photosMessage->show(tr("Wait for the photo sync under way to finish, then try again."),
                              QStringLiteral("warn"));
        return;
    }
    Settings::CatalogueProfile profile = m_settings.activeProfile();
    if (!profile.syncsPhotos())
        return;
    profile.photosAllTrees = m_allPhotos->isChecked();
    profile.photoTrees = tickedTrees();
    m_settings.saveServerProfile(profile);
    updatePhotosHere();
    m_photosMessage->show(tr("Saved. PhotoLife is checking which photos to download, and which copies here "
                             "can go."),
                          QStringLiteral("ok"));
    emit photosHereChanged();
}

QString CataloguesPage::selectedId() const
{
    const QListWidgetItem *item = m_list->currentItem();
    return item ? item->data(IdRole).toString() : QString();
}

void CataloguesPage::selectId(const QString &id)
{
    for (int i = 0; i < m_list->count(); ++i)
        if (m_list->item(i)->data(IdRole).toString() == id)
            m_list->setCurrentRow(i);
}

void CataloguesPage::updateButtons()
{
    const QString id = selectedId();
    const bool server = !id.isEmpty() && id != QLatin1String(Settings::kLocalProfileId);
    const bool active = id == m_settings.activeProfile().id;
    m_open->setEnabled(!id.isEmpty() && !active);
    m_edit->setEnabled(server);
    m_remove->setEnabled(server && !active);
    m_remove->setToolTip(active ? tr("Open another catalogue first.") : QString());
}

void CataloguesPage::showMessage(const QString &text, const QString &tone)
{
    m_message->setProperty("tone", tone);
    m_message->style()->unpolish(m_message);
    m_message->style()->polish(m_message);
    m_message->setText(text);
    m_message->setVisible(!text.isEmpty());
}

void CataloguesPage::addServer()
{
    CatalogueSettingsDialog dialog(Settings::CatalogueProfile{}, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    const QString id = m_settings.saveServerProfile(dialog.profile());
    reload();
    selectId(id);
    showMessage(tr("Added \u201c%1\u201d. Open it to download its catalogue, or to start one: PhotoLife "
                   "restarts.")
                    .arg(dialog.profile().name),
                QStringLiteral("ok"));
}

void CataloguesPage::editServer()
{
    const auto p = m_settings.profile(selectedId());
    if (!p || !p->server)
        return;
    const bool active = p->id == m_settings.activeProfile().id;
    CatalogueSettingsDialog dialog(*p, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    const Settings::CatalogueProfile edited = dialog.profile();
    if (active && m_settings.syncEditing()
        && (edited.pg.pgHost != p->pg.pgHost || edited.pg.pgDbName != p->pg.pgDbName)) {
        showMessage(tr("Nothing was changed: finish Editing before pointing this catalogue at another server."),
                    QStringLiteral("error"));
        return;
    }
    m_settings.saveServerProfile(edited);
    reload();
    showMessage(tr("Saved \u201c%1\u201d.").arg(edited.name), QStringLiteral("ok"));
    if (active)
        emit activeServerEdited(*p);
}

void CataloguesPage::removeServer()
{
    const auto p = m_settings.profile(selectedId());
    if (!p || !p->server || p->id == m_settings.activeProfile().id)
        return;
    Confirm c;
    c.title = tr("Remove Server Catalogue");
    c.text = tr("Remove \"%1\" from this computer?").arg(p->name);
    c.detail = tr("The shared catalogue on the server isn't affected, and you can add it again later.");
    c.option = tr("Also delete this computer's working copy and its backups");
    c.accept = tr("Remove");
    c.risky = true;
    bool deleteCopy = false;
    if (!ConfirmDialog::ask(this, c, &deleteCopy))
        return;
    const QString folder = QFileInfo(m_settings.profileDatabasePath(p->id)).absolutePath();
    m_settings.removeServerProfile(p->id);
    // Only ever a server's own folder (data/servers/<id>), never the Local one.
    bool deleted = false;
    if (deleteCopy && QFileInfo(folder).dir().dirName() == QLatin1String("servers"))
        deleted = QDir(folder).removeRecursively();
    reload();
    showMessage(deleted ? tr("Removed \u201c%1\u201d and this computer's working copy.").arg(p->name)
                        : tr("Removed \u201c%1\u201d. The server's catalogue is as it was.").arg(p->name),
                QStringLiteral("ok"));
}

} // namespace pl
