#include "ui/LifeListPage.h"

#include "ui/EmptyCard.h"
#include "ui/TabHeader.h"

#include <QCoreApplication>

#include "app/Application.h"
#include "catalogue/CameraInfoStore.h"
#include "db/Database.h"
#include "model/LifeListModel.h"
#include "raw/RawPreview.h"
#include "collection/ContactSheetWriter.h"
#include "scan/Exif.h"
#include "settings/Settings.h"
#include "geo/SavedPlaces.h"
#include "ui/CaptureDelegate.h"

#include <QCheckBox>
#include <QCompleter>
#include <QLocale>
#include <QSaveFile>
#include <QRegularExpression>
#include <QDir>
#include <QImageReader>
#include <QBuffer>
#include <QStandardPaths>
#include <QProgressDialog>
#include <QPushButton>
#include <QListWidget>
#include <QFileDialog>
#include <QFormLayout>
#include <QDialogButtonBox>
#include <QDateEdit>
#include <QComboBox>
#include <QDesktopServices>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QScrollBar>
#include <QSortFilterProxyModel>
#include <QStackedWidget>
#include <QPushButton>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QToolButton>
#include <QTreeView>
#include <QUrl>
#include <QVBoxLayout>
#include <QtConcurrent>

namespace pl {

LifeListPage::LifeListPage(Application &app, Hooks hooks, QWidget *parent)
    : QWidget(parent), m_app(app), m_hooks(std::move(hooks))
{
    using LL = model::LifeListModel;
    m_header = new TabHeader(tr("Filter by common or scientific name, or place…"), this);
    m_search = m_header->filter();

    // The chips: Only new (with Taken or Where), Subspecies, Thumbnails.
    m_onlyNew = m_header->addToggle(tr("Only new"), tr("Only the species photographed for the first time ever in "
                                                       "these photos."),
                                    false);
    m_onlyNew->hide();
    connect(m_onlyNew, &QAbstractButton::toggled, this, [this] { showEntries(); });
    m_infra = m_header->addToggle(tr("Subspecies"),
                                  tr("Also number subspecies, varieties, forms and hybrids as entries of their own. "
                                     "Off: species only (a photo of a subspecies still counts for its species)."),
                                  m_app.settings().lifeListShowsInfraspecific());
    connect(m_infra, &QAbstractButton::toggled, this, [this](bool on) {
        m_app.settings().setLifeListShowsInfraspecific(on);
        showEntries();
    });
    m_thumbs = m_header->addToggle(tr("Thumbnails"), tr("Show each entry's first photo. Double-click or right-click "
                                                        "one to see it full screen."),
                                   m_app.settings().lifeListThumbnails());

    // Taken and Where above the reference tree narrow the list: say so.
    m_filterNote = new QLabel(this);
    m_filterNote->setObjectName(QStringLiteral("treeFilterBanner"));   // styled in theme.qss
    m_filterNote->setWordWrap(true);
    m_filterNote->setTextFormat(Qt::RichText);
    m_filterNote->hide();
    m_shareButton = new QToolButton(this);
    m_shareButton->setText(tr("Share…"));
    m_shareButton->setPopupMode(QToolButton::InstantPopup);
    auto *shareMenu = new QMenu(m_shareButton);
    shareMenu->addAction(tr("Save as a Web Page…"), this, [this] { share(false); });
    shareMenu->addAction(tr("Save as a PDF…"), this, [this] { share(true); });
    m_shareButton->setMenu(shareMenu);
    m_shareButton->setToolTip(tr("The list as shown -- this year, trip or place, filtered as it is -- with each "
                                 "first photo: a web page to send or put online, or a PDF to print."));

    m_counts = new QLabel(this);
    m_counts->setObjectName(QStringLiteral("muted"));
    m_counts->setWordWrap(true);

    m_model = new LL(m_app.thumbnails(), this);
    m_proxy = new QSortFilterProxyModel(this);
    m_proxy->setSourceModel(m_model);
    m_proxy->setSortRole(LL::SortRole);
    m_proxy->setFilterKeyColumn(-1);
    m_proxy->setFilterCaseSensitivity(Qt::CaseInsensitive);
    connect(m_search, &QLineEdit::textChanged, m_proxy,
            &QSortFilterProxyModel::setFilterFixedString);

    m_view = new QTreeView(this);
    m_view->setModel(m_proxy);
    m_view->setRootIsDecorated(false);
    m_view->setUniformRowHeights(true);
    m_view->setAlternatingRowColors(true);
    m_view->setSelectionMode(QAbstractItemView::SingleSelection);
    m_view->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_view->setSortingEnabled(true);
    m_view->sortByColumn(LL::NumberColumn, Qt::AscendingOrder);
    QHeaderView *header = m_view->header();
    header->setStretchLastSection(false);
    header->setSectionResizeMode(QHeaderView::Interactive);
    header->setSectionResizeMode(LL::PlaceColumn, QHeaderView::Stretch);
    const QFontMetrics fm(m_view->font());
    header->resizeSection(LL::NumberColumn, fm.horizontalAdvance(QStringLiteral("00000")) + 24);
    header->resizeSection(LL::PhotoColumn, 64 + 16);
    header->resizeSection(LL::DateColumn, fm.horizontalAdvance(tr("First photographed")) + 32);
    header->resizeSection(LL::CommonColumn, fm.horizontalAdvance(QStringLiteral("M")) * 16);
    header->resizeSection(LL::ScientificColumn, fm.horizontalAdvance(QStringLiteral("M")) * 17);
    header->resizeSection(LL::PhotosColumn, fm.horizontalAdvance(tr("Photos")) + 32);
    header->resizeSection(LL::CameraColumn, fm.horizontalAdvance(QStringLiteral("Nikon COOLPIX P330")) + 24);
    header->resizeSection(LL::FocalColumn, fm.horizontalAdvance(tr("Focal length")) + 32);

    const auto applyThumbnails = [this](bool on) {
        m_model->setShowThumbnails(on);
        m_view->setIconSize(on ? QSize(64, 64) : QSize(16, 16));
        m_view->header()->setSectionHidden(model::LifeListModel::PhotoColumn, !on);
        // Uniform rows take their height from the first: make it measure again.
        m_view->doItemsLayout();
    };
    applyThumbnails(m_thumbs->isChecked());

    // Columns…: which columns show (# always does). Photo is the Thumbnails
    // tick; Camera and Focal length come from the first photo's EXIF.
    m_columnsButton = new QToolButton(this);
    m_columnsButton->setText(tr("Columns…"));
    m_columnsButton->setToolTip(tr("Choose the columns to show — including the first photo's camera and "
                                           "focal length. Right-clicking the column headings does the same."));
    m_columnsButton->setPopupMode(QToolButton::InstantPopup);
    m_columnsMenu = new QMenu(m_columnsButton);
    m_columnsButton->setMenu(m_columnsMenu);
    QAction *photoAction = m_columnsMenu->addAction(tr("Photo (thumbnails)"));
    photoAction->setCheckable(true);
    photoAction->setChecked(m_thumbs->isChecked());
    connect(photoAction, &QAction::toggled, m_thumbs, &QAbstractButton::setChecked);
    connect(m_thumbs, &QAbstractButton::toggled, this, [this, applyThumbnails, photoAction](bool on) {
        m_app.settings().setLifeListThumbnails(on);
        applyThumbnails(on);
        photoAction->setChecked(on);
    });
    static const QList<QPair<int, const char *>> kOptionalColumns = {
        {LL::DateColumn, "date"},     {LL::CommonColumn, "common"}, {LL::ScientificColumn, "scientific"},
        {LL::PlaceColumn, "place"},   {LL::CameraColumn, "camera"}, {LL::FocalColumn, "focal"},
        {LL::PhotosColumn, "photos"},
    };
    const QStringList hidden = m_app.settings().lifeListHiddenColumns();
    for (const auto &[column, key] : kOptionalColumns) {
        const QString title = m_model->headerData(column, Qt::Horizontal, Qt::DisplayRole).toString();
        QAction *action = m_columnsMenu->addAction(title);
        action->setCheckable(true);
        const bool shown = !hidden.contains(QLatin1String(key));
        action->setChecked(shown);
        header->setSectionHidden(column, !shown);
        connect(action, &QAction::toggled, this, [this, column, key](bool on) {
            m_view->header()->setSectionHidden(column, !on);
            QStringList keys = m_app.settings().lifeListHiddenColumns();
            keys.removeAll(QLatin1String(key));
            if (!on)
                keys << QLatin1String(key);
            m_app.settings().setLifeListHiddenColumns(keys);
            if (on && (column == model::LifeListModel::CameraColumn || column == model::LifeListModel::FocalColumn))
                readCameras();
        });
    }
    header->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(header, &QWidget::customContextMenuRequested, this,
            [this](const QPoint &pos) { m_columnsMenu->exec(m_view->header()->mapToGlobal(pos)); });

    connect(m_view, &QAbstractItemView::activated, this,
            [this](const QModelIndex &idx) { openPhoto(idx); });
    m_view->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_view, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        const QModelIndex idx = m_view->indexAt(pos);
        if (!idx.isValid())
            return;
        m_view->setCurrentIndex(idx);
        const qint64 inatId = idx.data(model::LifeListModel::InatIdRole).toLongLong();
        const QPersistentModelIndex at(idx);
        QMenu menu(this);
        QAction *full = menu.addAction(tr("View Full Screen"), this, [this, at] {
            if (at.isValid())
                openPhoto(at);
        });
        full->setEnabled(!idx.data(model::LifeListModel::PreviewPathRole).toString().isEmpty());
        menu.setDefaultAction(full);
        menu.addAction(tr("Show All Photos of This Taxon"), this, [this, inatId] { emit showTaxonPhotos(inatId); });
        menu.addAction(tr("Open on iNaturalist"), this, [inatId] {
            QDesktopServices::openUrl(QUrl(QStringLiteral("https://www.inaturalist.org/taxa/%1").arg(inatId)));
        });
        menu.exec(m_view->viewport()->mapToGlobal(pos));
    });


    // With nothing to list: why, and the next step.
    m_card = new EmptyCard(this);
    m_clearSearch = m_card->addButton(tr("Clear Filter"));
    connect(m_clearSearch, &QPushButton::clicked, m_search, &QLineEdit::clear);
    m_showAll = m_card->addButton(tr("Show All"));
    connect(m_showAll, &QPushButton::clicked, this, [this] { m_onlyNew->setChecked(false); });
    m_body = new QStackedWidget(this);
    m_body->addWidget(m_view);
    m_body->addWidget(m_card);
    connect(m_search, &QLineEdit::textChanged, this, [this] { updateCard(); });

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(m_filterNote);
    layout->addWidget(m_header);
    // Under it: since when, then Columns… and Share….
    m_details = new QWidget(this);
    auto *details = new QHBoxLayout(m_details);
    details->setContentsMargins(0, 0, 0, 0);
    m_counts->setMinimumWidth(1);   // it wraps: never what makes the window wider
    details->addWidget(m_counts, 1);
    details->addWidget(m_columnsButton);
    details->addWidget(m_shareButton);
    layout->addWidget(m_details);
    layout->addWidget(m_body, 1);
}

std::optional<coverage::LifeListEntry> LifeListPage::entry(qint64 inatId) const
{
    for (const coverage::LifeListEntry &e : m_all) {
        if (e.inatId == inatId)
            return e;
    }
    return std::nullopt;
}

void LifeListPage::setCardActions(QAction *chooseTree, QAction *newTree, QAction *clearTakenWhere,
                                  QAction *openReview)
{
    m_chooseTree = chooseTree ? m_card->addButton(chooseTree) : nullptr;
    m_newTree = newTree ? m_card->addButton(newTree) : nullptr;
    m_clearTakenWhere = clearTakenWhere ? m_card->addButton(clearTakenWhere) : nullptr;
    m_openReview = openReview ? m_card->addButton(openReview) : nullptr;
    updateCard();
}

bool LifeListPage::isCardShown() const
{
    return m_body->currentWidget() == m_card;
}

void LifeListPage::updateCard()
{
    const QString search = m_search->text().trimmed();
    const auto only = [](QPushButton *b) { return b ? QList<QPushButton *>{b} : QList<QPushButton *>{}; };
    bool card = true;
    if (m_projectId <= 0) {
        QList<QPushButton *> buttons = only(m_chooseTree);
        buttons += only(m_newTree);
        const bool any = m_card->anyTrees(m_chooseTree);
        m_card->setMessage(EmptyCard::noTreeTitle(any),
                           tr("The life list numbers a tree's species by the date of your first photo of each.")
                               + QLatin1Char(' ') + EmptyCard::noTreeEnding(any),
                           buttons);
    } else if (m_shownCount == 0 && !m_filter.isEmpty() && m_onlyNew->isChecked()) {
        m_card->setMessage(tr("Nothing new to your list"),
                           tr("None of the species photographed in %1 were photographed for the first time there.")
                               .arg(m_filter.describe().toHtmlEscaped()),
                           {m_showAll});
    } else if (m_shownCount == 0 && !m_filter.isEmpty()) {
        m_card->setMessage(tr("Nothing photographed in %1").arg(m_filter.describe()),
                           tr("Taken and Where, above the reference tree, leave out every photo of its species."),
                           only(m_clearTakenWhere));
    } else if (m_shownCount == 0) {
        m_card->setMessage(tr("Nothing photographed yet"),
                           tr("None of this tree's species has a photo matched to it yet. Review Unmatched is where "
                              "photos get their species."),
                           only(m_openReview));
    } else if (!search.isEmpty() && m_proxy->rowCount() == 0) {
        m_card->setMessage(tr("No species match \u201C%1\u201D").arg(search), {}, {m_clearSearch});
    } else {
        card = false;
        m_card->clear();
    }
    const bool was = isCardShown();
    m_body->setCurrentWidget(card ? static_cast<QWidget *>(m_card) : m_view);
    m_details->setVisible(!card);
    if (was != card)
        emit cardShown(card);
}

void LifeListPage::readCameras()
{
    if (!m_model || !m_app.database().isOpen())
        return;
    const QHeaderView *header = m_view->header();
    if (header->isSectionHidden(model::LifeListModel::CameraColumn)
        && header->isSectionHidden(model::LifeListModel::FocalColumn))
        return;   // nobody's looking: don't touch the disk
    for (const coverage::LifeListEntry &e : std::as_const(m_entries)) {
        if (e.cameraChecked || e.previewPath.isEmpty() || m_cameraRequested.contains(e.captureId))
            continue;
        // Never make a cloud-synced file download itself just for this.
        if (CaptureDelegate::isOnlineOnly(e.previewPath))
            continue;
        m_cameraRequested.insert(e.captureId);
        m_cameraQueue.append({e.captureId, e.previewPath});
        ++m_cameraTotal;
    }
    if (!m_cameraReading)
        readNextCameraChunk();
}

void LifeListPage::readNextCameraChunk()
{
    constexpr int kChunk = 50;
    if (m_cameraQueue.isEmpty()) {
        if (m_cameraReading && m_cameraDone > 0)
            emit statusMessage(tr("Read the camera details of %n photo(s).", nullptr, m_cameraDone), 4000);
        m_cameraReading = false;
        m_cameraDone = m_cameraTotal = 0;
        return;
    }
    m_cameraReading = true;
    const QList<QPair<int, QString>> chunk = m_cameraQueue.mid(0, kChunk);
    m_cameraQueue.remove(0, chunk.size());
    emit statusMessage(tr("Reading camera details from the life list's photos… %1 of %2")
                                 .arg(m_cameraDone)
                                 .arg(m_cameraTotal), 0);
    auto *watcher = new QFutureWatcher<QList<catalogue::CameraInfo>>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, chunk] {
        const QList<catalogue::CameraInfo> infos = watcher->result();
        watcher->deleteLater();
        const int read = int(chunk.size());
        // A file that wasn't there (renamed, moved) is tried again on a later reload.
        QSet<int> found;
        for (const catalogue::CameraInfo &info : infos)
            found.insert(info.captureId);
        for (const auto &item : chunk)
            if (!found.contains(item.first))
                m_cameraRequested.remove(item.first);
        catalogue::CameraInfoStore store(m_app.database().connectionName());
        if (!store.save(infos))
            qWarning() << "Couldn't keep the camera details:" << store.error();
        QHash<int, catalogue::CameraInfo> byCapture;
        for (const catalogue::CameraInfo &info : infos) {
            byCapture.insert(info.captureId, info);
            m_model->setCameraInfo(info.captureId, info.camera, info.focalLength);
        }
        for (QList<coverage::LifeListEntry> *list : {&m_all, &m_entries}) {
            for (coverage::LifeListEntry &e : *list) {
                if (const auto it = byCapture.constFind(e.captureId); it != byCapture.constEnd()) {
                    e.camera = it->camera;
                    e.focalLength = it->focalLength;
                    e.cameraChecked = true;
                }
            }
        }
        m_cameraDone += read;
        readNextCameraChunk();
    });
    watcher->setFuture(QtConcurrent::run([chunk] {
        QList<catalogue::CameraInfo> out;
        for (const auto &[captureId, path] : chunk) {
            if (!QFileInfo::exists(path))
                continue;   // moved or renamed: tried again once the library has caught up
            const scan::ExifData exif = scan::readPhotoExif(path);
            out.append({captureId, scan::prettyCameraName(exif.cameraMake, exif.cameraModel), exif.focalLength});
        }
        return out;
    }));
}

void LifeListPage::reload(int projectId, const QString &treeName, const coverage::PhotoFilter &filter)
{
    m_projectId = projectId;
    if (!treeName.isEmpty())
        m_treeName = treeName;
    m_filter = filter;
    const int pid = projectId;
    const bool open = pid > 0 && m_app.database().isOpen();
    m_all = open ? coverage::loadLifeList(m_app.database().connectionName(), pid) : QList<coverage::LifeListEntry>{};
    m_entries = filter.isEmpty() || !open
                    ? m_all
                    : coverage::loadLifeList(m_app.database().connectionName(), pid, QDate::currentDate(), filter);
    m_onlyNew->setVisible(!filter.isEmpty());
    m_filterNote->setVisible(!filter.isEmpty());
    m_filterNote->setText(tr("<b>Only photos from</b> %1 — set with Taken and Where above the reference tree.")
                              .arg(filter.describe().toHtmlEscaped()));
    showEntries();
}

void LifeListPage::showEntries()
{
    const bool showBelow = m_infra->isChecked();
    QList<coverage::LifeListEntry> source = m_entries;
    int newInPeriod = 0;
    const coverage::PhotoFilter &filter = m_filter;
    if (!filter.isEmpty()) {
        // New to the list: first photographed ever among the filter's photos.
        QHash<qint64, QString> firstEver;
        for (const auto &e : std::as_const(m_all))
            firstEver.insert(e.inatId, e.firstOn);
        QList<coverage::LifeListEntry> onlyNew;
        for (const auto &e : std::as_const(source)) {
            if (firstEver.value(e.inatId) == e.firstOn && !e.firstOn.isEmpty()) {
                onlyNew << e;
                newInPeriod += e.belowSpecies && !showBelow ? 0 : 1;
            }
        }
        if (m_onlyNew->isChecked())
            source = onlyNew;
    }
    const QList<coverage::LifeListEntry> shown = coverage::numberedLifeList(source, showBelow);
    // Kept across the reload: the row picked and how far down the list is.
    const qint64 picked = m_view->currentIndex().data(model::LifeListModel::InatIdRole).toLongLong();
    const int scrolled = m_view->verticalScrollBar()->value();
    m_model->setEntries(shown);
    if (picked > 0) {
        const QModelIndexList hit = m_proxy->match(m_proxy->index(0, 0),
                                                           model::LifeListModel::InatIdRole, picked, 1,
                                                           Qt::MatchExactly);
        if (!hit.isEmpty())
            m_view->setCurrentIndex(hit.first());
    }
    m_view->verticalScrollBar()->setValue(scrolled);
    readCameras();

    int species = 0, below = 0, belowTotal = 0, undated = 0;
    QString first, latest;
    for (const auto &e : std::as_const(m_entries))
        belowTotal += e.belowSpecies ? 1 : 0;
    for (const auto &e : shown) {
        ++(e.belowSpecies ? below : species);
        if (e.firstOn.isEmpty()) {
            ++undated;
            continue;
        }
        if (first.isEmpty())
            first = e.firstOn;
        latest = e.firstOn;
    }
    m_infra->setText(belowTotal > 0 ? tr("Subspecies (%1)").arg(belowTotal) : tr("Subspecies"));
    m_infra->setEnabled(belowTotal > 0 || showBelow);

    // The header: how many; the line under it: since when.
    if (shown.isEmpty())
        m_header->setCount(tr("No species"));
    else
        m_header->setCount(tr("%n species photographed", nullptr, species),
                           showBelow && below > 0
                               ? tr("\u00B7 %n below species", nullptr, below)
                               : QString());
    QString text;
    if (!shown.isEmpty()) {
        if (!first.isEmpty())
            text = first == latest ? tr("The first on %1.").arg(model::LifeListModel::dateText(first))
                                   : tr("The first on %1, the latest new one on %2.")
                                         .arg(model::LifeListModel::dateText(first),
                                              model::LifeListModel::dateText(latest));
        if (undated > 0)
            text += (text.isEmpty() ? QString() : QStringLiteral(" "))
                    + (undated == 1 ? tr("1 has no usable date, so comes last.")
                                    : tr("%1 have no usable date, so come last.").arg(undated));
        if (!filter.isEmpty() && !m_onlyNew->isChecked())
            text += (text.isEmpty() ? QString() : QStringLiteral(" "))
                    + tr("%n of them new to your list.", nullptr, newInPeriod);
    }
    m_counts->setText(text);
    m_shownCount = int(shown.size());
    updateCard();

    emit countChanged(int(shown.size()));
}

QString lifeListWebPage(const QList<coverage::LifeListEntry> &entries, const QList<QImage> &images,
                        const QString &title, const QString &subtitle)
{
    auto tr = [](const char *text, const char *, int n = -1) {
        return QCoreApplication::translate("pl::LifeListPage", text, nullptr, n);
    };
    QString html;
    html += QStringLiteral("<!doctype html>\n<html lang=\"en\"><head><meta charset=\"utf-8\">"
                           "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">"
                           "<title>%1</title><style>"
                           "body{font-family:system-ui,sans-serif;margin:0 auto;max-width:1100px;padding:16px;"
                           "color:#1d2433;background:#fafaf7}"
                           "h1{margin:0}p.sub{color:#5b6475;margin:4px 0 20px}"
                           ".grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(200px,1fr));gap:14px}"
                           ".card{background:#fff;border:1px solid #e2e4e8;border-radius:8px;overflow:hidden}"
                           ".card img{width:100%;aspect-ratio:4/3;object-fit:cover;display:block;background:#eee}"
                           ".card .t{padding:8px 10px;font-size:14px}.n{color:#5b6475}.s{font-style:italic}"
                           ".m{color:#5b6475;font-size:12px;margin-top:4px}"
                           "@media (prefers-color-scheme:dark){body{background:#16181d;color:#e6e8ec}"
                           ".card{background:#20232a;border-color:#2e323b}p.sub,.n,.m{color:#9aa3b2}}"
                           "</style></head><body>")
                .arg(title.toHtmlEscaped());
    html += QStringLiteral("<h1>%1</h1><p class=\"sub\">%2 · %3</p><div class=\"grid\">")
                .arg(title.toHtmlEscaped(), subtitle.toHtmlEscaped(),
                     tr("%n species", nullptr, int(entries.size())).toHtmlEscaped());
    for (int i = 0; i < entries.size(); ++i) {
        const coverage::LifeListEntry &e = entries.at(i);
        QString img;
        if (!images.at(i).isNull()) {
            QByteArray jpeg;
            QBuffer buffer(&jpeg);
            buffer.open(QIODevice::WriteOnly);
            images.at(i).save(&buffer, "JPG", 80);
            img = QStringLiteral("<img alt=\"%1\" src=\"data:image/jpeg;base64,%2\">")
                      .arg(e.name.toHtmlEscaped(), QString::fromLatin1(jpeg.toBase64()));
        } else {
            img = QStringLiteral("<img alt=\"\">");
        }
        const bool hasCommon = !e.commonName.isEmpty() && e.commonName != e.name;
        html += QStringLiteral("<div class=\"card\">%1<div class=\"t\"><span class=\"n\">%2.</span> %3"
                               "<div class=\"s\">%4</div><div class=\"m\">%5%6</div></div></div>")
                    .arg(img, e.number > 0 ? QString::number(e.number) : QStringLiteral("—"),
                         (hasCommon ? e.commonName : e.name).toHtmlEscaped(),
                         hasCommon ? e.name.toHtmlEscaped() : QString(),
                         (e.firstOn.isEmpty() ? tr("undated", nullptr) : model::LifeListModel::dateText(e.firstOn)).toHtmlEscaped(),
                         e.locality.isEmpty() ? QString() : QStringLiteral(" · ") + e.locality.toHtmlEscaped());
    }
    html += QStringLiteral("</div><p class=\"sub\">%1</p></body></html>\n")
                .arg(tr("Made with PhotoLife on %1", nullptr).arg(QLocale().toString(QDate::currentDate(), QLocale::LongFormat))
                         .toHtmlEscaped());
    return html;
}

void LifeListPage::share(bool pdf)
{
    // What's listed, in the order shown.
    QList<coverage::LifeListEntry> entries;
    for (int r = 0; r < m_proxy->rowCount(); ++r)
        entries << m_model->entry(m_proxy->mapToSource(m_proxy->index(r, 0)).row());
    if (entries.isEmpty())
        return;
    const QString period = m_filter.describe();
    const QString title = m_treeName.isEmpty() ? tr("Photographic Life List") : m_treeName;
    const QString subtitle = period.isEmpty() ? tr("Photographic Life List") : tr("Photographed in %1").arg(period);
    const QString docs = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    QString base = QStringLiteral("%1 - %2").arg(title, period.isEmpty() ? tr("life list") : period);
    base.replace(QRegularExpression(QStringLiteral("[/\\\\:*?\"<>|]")), QStringLiteral("-"));
    const QString path = QFileDialog::getSaveFileName(
        this, pdf ? tr("Save the List as a PDF") : tr("Save the List as a Web Page"),
        QDir(docs).filePath(base + (pdf ? QStringLiteral(".pdf") : QStringLiteral(".html"))),
        pdf ? tr("PDF (*.pdf)") : tr("Web page (*.html)"));
    if (path.isEmpty())
        return;

    // The first photos, small: only those on this computer (never a download).
    QProgressDialog progress(tr("Gathering the photos…"), tr("Cancel"), 0, int(entries.size()), this);
    progress.setWindowModality(Qt::WindowModal);
    progress.setMinimumDuration(300);
    QList<QImage> images;
    for (int i = 0; i < entries.size(); ++i) {
        progress.setValue(i);
        if (progress.wasCanceled())
            return;
        const QString preview = entries.at(i).previewPath;
        QImage image;
        if (!preview.isEmpty() && !CaptureDelegate::isOnlineOnly(preview) && QFileInfo::exists(preview)) {
            QImageReader reader(preview);
            reader.setAutoTransform(true);
            const QSize full = reader.size();
            if (full.isValid())
                reader.setScaledSize(full.scaled(480, 480, Qt::KeepAspectRatio));
            image = reader.read();
            if (image.isNull() && raw::isAvailable())
                image = raw::extractPreview(preview, 480).scaled(480, 480, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        }
        images << image;
    }
    progress.setValue(int(entries.size()));

    QString error;
    bool ok = false;
    if (pdf) {
        collection::ContactSheetOptions options = m_app.settings().contactSheetOptions();
        options.title = title;
        options.subtitle = subtitle;
        QList<collection::ContactSheetEntry> sheet;
        for (int i = 0; i < entries.size(); ++i) {
            const coverage::LifeListEntry &e = entries.at(i);
            collection::ContactSheetEntry c;
            c.name = e.name;
            c.commonName = e.commonName;
            c.attribution = QStringLiteral("%1 · %2%3")
                                .arg(e.number > 0 ? QString::number(e.number) : QStringLiteral("—"),
                                     e.firstOn.isEmpty() ? tr("undated") : model::LifeListModel::dateText(e.firstOn),
                                     e.locality.isEmpty() ? QString() : QStringLiteral(" · ") + e.locality);
            c.photo = images.at(i);
            sheet << c;
        }
        ok = collection::writeContactSheet(path, sheet, options, &error);
    } else {
        const QString html = lifeListWebPage(entries, images, title, subtitle);
        QSaveFile file(path);
        ok = file.open(QIODevice::WriteOnly) && file.write(html.toUtf8()) >= 0 && file.commit();
        if (!ok)
            error = file.errorString();
    }
    if (!ok) {
        QMessageBox::warning(this, tr("Share"), tr("It couldn't be saved: %1").arg(error));
        return;
    }
    emit statusMessage(tr("Saved %n species to %1.", nullptr, int(entries.size())).arg(QDir::toNativeSeparators(path)), 8000);
    QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

void LifeListPage::openPhoto(const QModelIndex &proxyIndex)
{
    using LL = model::LifeListModel;
    if (!proxyIndex.isValid())
        return;
    const QString clickedPath = proxyIndex.data(LL::PreviewPathRole).toString();
    if (clickedPath.isEmpty())
        return;

    // A photo only online comes down first.
    if (CaptureDelegate::isOnlineOnly(clickedPath)) {
        const QStringList files = m_hooks.onlineOnlyRenditions({proxyIndex.data(LL::CaptureIdRole).toInt()});
        if (QMessageBox::question(this, tr("Photo Only Online"),
                                  tr("This photo is kept online, not on this computer. Download "
                                     "it now?\n\nIt then stays on this computer."))
            != QMessageBox::Yes)
            return;
        const QPersistentModelIndex index(proxyIndex);
        m_hooks.fetchPhotos(files, [this, index, clickedPath] {
            if (index.isValid() && QFileInfo::exists(clickedPath))
                openPhoto(index);
        });
        return;
    }
    // Renamed or moved outside PhotoLife: look, then open it under its new name.
    if (!QFileInfo::exists(clickedPath)) {
        if (!m_app.catalogueEditable()) {
            emit statusMessage(tr("This photo's file isn't at %1 any more.").arg(clickedPath), 8000);
            return;
        }
        const qint64 inatId = proxyIndex.data(LL::InatIdRole).toLongLong();
        emit statusMessage(tr("This photo's file has been renamed or moved — finding it…"), 0);
        m_hooks.requestScan([this, inatId, clickedPath] {
            reload(m_projectId);   // the scan's own refresh may not have run (nothing found)
            const QModelIndexList hit = m_proxy->match(m_proxy->index(0, 0), LL::InatIdRole,
                                                               inatId, 1, Qt::MatchExactly);
            if (!hit.isEmpty() && QFileInfo::exists(hit.first().data(LL::PreviewPathRole).toString())) {
                emit statusMessage(QString(), 0);
                openPhoto(hit.first());
                return;
            }
            emit statusMessage(tr("Couldn't find this photo's file: it isn't at %1 any more, and no "
                                        "file with the same contents turned up in your library folders.")
                                         .arg(clickedPath),
                                     10000);
        });
        return;
    }

    // Which are starred, in one go.
    QSet<int> starred;
    {
        QSqlQuery q(QSqlDatabase::database(m_app.database().connectionName(), false));
        if (q.exec(QStringLiteral("SELECT capture_id FROM best_shot"))) {
            while (q.next())
                starred.insert(q.value(0).toInt());
        }
    }
    // Every shown row's first photo, in the list's order, so the arrow keys step through it.
    QVector<ImageViewer::Item> items;
    int start = 0;
    for (int r = 0; r < m_proxy->rowCount(); ++r) {
        const QModelIndex at = m_proxy->index(r, 0);
        const coverage::LifeListEntry &e = m_model->entry(m_proxy->mapToSource(at).row());
        if (e.previewPath.isEmpty())
            continue;
        const bool hasCommon = !e.commonName.isEmpty() && e.commonName != e.name;
        const QString name = hasCommon ? QStringLiteral("%1 (%2)").arg(e.commonName, e.name) : e.name;
        const QString number = e.number > 0 ? QString::number(e.number) : QStringLiteral("—");
        ImageViewer::Item item;
        item.path = e.previewPath;
        item.title = QStringLiteral("%1 · %2").arg(number, hasCommon ? e.commonName : e.name);
        item.caption = QStringLiteral("%1. %2\n").arg(number, name)
                       + (e.firstOn.isEmpty()
                              ? tr("First photographed: no usable date")
                              : tr("First photographed %1").arg(model::LifeListModel::dateText(e.firstOn)))
                       + (e.locality.isEmpty() ? QString() : QStringLiteral(" · ") + e.locality);
        item.captureId = e.captureId;
        item.canBestShot = true;
        item.bestShot = starred.contains(e.captureId);
        item.canIdentify = true;
        item.taken = QDate::fromString(e.firstOn.left(10), Qt::ISODate);
        if (r == proxyIndex.row())
            start = items.size();
        items.append(item);
    }
    m_hooks.showInViewer(items, start);
}

} // namespace pl
