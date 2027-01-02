#include "ui/SettingsDialog.h"

#include "settings/Settings.h"
#include "collection/FileNamePattern.h"
#include "geo/GeotagWriter.h"
#include "ui/AppearancePage.h"
#include "ui/FileNamingDialog.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QLineEdit>
#include <QScreen>
#include <QFont>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QSet>
#include <QStackedWidget>
#include <QStyle>
#include <QVBoxLayout>

namespace pl {

namespace {

QLabel *note(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    label->setObjectName(QStringLiteral("settingsNote"));
    label->setWordWrap(true);
    return label;
}

// A page's widget, scrolling if the window is short.
QWidget *scrolling(QWidget *page)
{
    auto *scroll = new QScrollArea;
    scroll->setObjectName(QStringLiteral("settingsPage"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidget(page);
    return scroll;
}

// "subspecies" -> "Subspecies".
QString rankLabel(const QString &rank)
{
    return rank.isEmpty() ? rank : rank.at(0).toUpper() + rank.mid(1);
}

// A folder field: the path (read-only, chosen with Choose…) and, if
// `clearable`, a button to have none.
QHBoxLayout *folderRow(QLineEdit *field, QPushButton *choose, QPushButton *clear)
{
    field->setReadOnly(true);
    auto *row = new QHBoxLayout;
    row->addWidget(field, 1);
    row->addWidget(choose);
    if (clear)
        row->addWidget(clear);
    for (QPushButton *b : {choose, clear})
        if (b)
            b->setAutoDefault(false);
    return row;
}

// Two made-up photos for the naming preview (Settings has no catalogue).
QList<FileNamingDialog::Sample> namingSamples(const QString &author)
{
    collection::NameFields a;
    a.scientificName = QStringLiteral("Caladenia carnea");
    a.commonName = QStringLiteral("Pink Fingers");
    a.captured = QDateTime(QDate(2025, 9, 14), QTime(10, 32));
    a.town = QStringLiteral("Anglesea");
    a.state = QStringLiteral("Victoria");
    a.country = QStringLiteral("Australia");
    a.author = author;
    a.originalStem = QStringLiteral("DSC_4127");
    a.sequence = 1;
    collection::NameFields b = a;
    b.scientificName = QStringLiteral("Diuris orientis");
    b.commonName = QStringLiteral("Wallflower Orchid");
    b.captured = QDateTime(QDate(2025, 10, 2), QTime(14, 5));
    b.town = QStringLiteral("Bacchus Marsh");
    b.originalStem = QStringLiteral("DSC_4302");
    b.sequence = 2;
    return {{a, QStringLiteral(".jpg")}, {b, QStringLiteral(".nef")}};
}

} // namespace

const QList<QStringList> &SettingsDialog::rankBands()
{
    static const QList<QStringList> bands = {
        {QStringLiteral("kingdom")},
        {QStringLiteral("phylum"), QStringLiteral("subphylum")},
        {QStringLiteral("class"), QStringLiteral("superclass"), QStringLiteral("subclass"), QStringLiteral("infraclass")},
        {QStringLiteral("order"), QStringLiteral("superorder"), QStringLiteral("suborder"), QStringLiteral("infraorder")},
        {QStringLiteral("family"), QStringLiteral("superfamily"), QStringLiteral("subfamily"), QStringLiteral("tribe"),
         QStringLiteral("subtribe")},
        {QStringLiteral("genus"), QStringLiteral("subgenus"), QStringLiteral("section"), QStringLiteral("subsection"),
         QStringLiteral("complex")},
        {QStringLiteral("species"), QStringLiteral("subspecies"), QStringLiteral("variety"), QStringLiteral("form")},
    };
    return bands;
}

QStringList SettingsDialog::nonMainRanks()
{
    QStringList ranks;
    for (const QStringList &band : rankBands())
        ranks << band.mid(1);
    // Rarer in-between ranks iNaturalist uses (hybrids stay: they're the
    // species themselves).
    ranks << QStringLiteral("subterclass") << QStringLiteral("parvorder") << QStringLiteral("zoosection")
          << QStringLiteral("zoosubsection") << QStringLiteral("epifamily") << QStringLiteral("supertribe");
    return ranks;
}

SettingsDialog::SettingsDialog(Settings &settings, bool advancedFeatures, QWidget *parent)
    : QDialog(parent), m_settings(settings)
{
    setObjectName(QStringLiteral("settingsDialog"));
    setWindowTitle(tr("Settings"));
    setModal(false);

    m_pages = new QListWidget(this);
    m_pages->setObjectName(QStringLiteral("settingsPages"));
    m_pages->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_stack = new QStackedWidget(this);
    connect(m_pages, &QListWidget::currentItemChanged, this, [this](QListWidgetItem *item) {
        if (item)
            m_stack->setCurrentWidget(m_pageWidgets.value(item->data(Qt::UserRole).toInt()));
    });

    m_appearance = new AppearancePage(settings);
    insertPage(Page::General, tr("General"), buildGeneralPage());
    insertPage(Page::Appearance, tr("Appearance"), m_appearance);
    insertPage(Page::ReferenceTrees, tr("Reference Trees"), buildTreesPage());
    insertPage(Page::OrganiseNaming, tr("Organise & Naming"), buildOrganisePage());
    m_pages->setCurrentRow(0);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::close);

    auto *body = new QHBoxLayout;
    body->addWidget(m_pages);
    body->addWidget(m_stack, 1);
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(body, 1);
    layout->addWidget(buttons);

    sync(advancedFeatures);
    fitPages();
}

void SettingsDialog::insertPage(Page page, const QString &title, QWidget *widget)
{
    // In Page order, whenever it's added.
    int row = 0;
    while (row < m_pages->count() && m_pages->item(row)->data(Qt::UserRole).toInt() < int(page))
        ++row;
    auto *item = new QListWidgetItem(title);
    item->setData(Qt::UserRole, int(page));
    m_pages->insertItem(row, item);
    QWidget *scroll = scrolling(widget);
    m_pageWidgets.insert(int(page), scroll);
    m_pageContents.insert(int(page), widget);
    m_stack->addWidget(scroll);
}

void SettingsDialog::addPage(Page page, const QString &title, QWidget *widget)
{
    insertPage(page, title, widget);
    sync(m_advanced);
    fitPages();
}

void SettingsDialog::fitPages()
{
    m_pages->setFixedWidth(m_pages->sizeHintForColumn(0) + fontMetrics().averageCharWidth() * 6);
    QSize fits;   // the widest page's width, the tallest's height
    for (QWidget *page : std::as_const(m_pageContents))
        fits = fits.expandedTo(page->sizeHint());
    // Wide enough for every page (they only scroll down, on a short screen).
    m_stack->setMinimumWidth(fits.width() + style()->pixelMetric(QStyle::PM_ScrollBarExtent) + 4);
    m_fitsHeight = fits.height();
    // Tall enough for the tallest page too, if the screen has room.
    const QSize hint = sizeHint();
    const int screenHeight = screen() ? screen()->availableGeometry().height() * 9 / 10 : 900;
    resize(qMax(width(), hint.width()),
           qMin(screenHeight, qMax(height(), hint.height() + qMax(0, m_fitsHeight - m_stack->sizeHint().height()))));
}

void SettingsDialog::reveal(QWidget *widget)
{
    for (QWidget *w = widget; w; w = w->parentWidget())
        if (auto *scroll = qobject_cast<QScrollArea *>(w)) {
            scroll->ensureWidgetVisible(widget, 0, 0);
            return;
        }
}

bool SettingsDialog::isPageShown(Page page) const
{
    for (int row = 0; row < m_pages->count(); ++row)
        if (m_pages->item(row)->data(Qt::UserRole).toInt() == int(page))
            return !m_pages->item(row)->isHidden();
    return false;
}

QWidget *SettingsDialog::buildGeneralPage()
{
    auto *page = new QWidget;

    auto *features = new QGroupBox(tr("Features"), page);
    m_features = new QButtonGroup(this);
    auto *basic = new QRadioButton(tr("Basic"), features);
    auto *advanced = new QRadioButton(tr("Advanced"), features);
    m_features->addButton(basic, 0);
    m_features->addButton(advanced, 1);
    auto *featureRow = new QHBoxLayout;
    featureRow->addWidget(basic);
    featureRow->addWidget(advanced);
    featureRow->addStretch(1);
    auto *featureBox = new QVBoxLayout(features);
    featureBox->addLayout(featureRow);
    featureBox->addWidget(note(tr("Basic hides the advanced menu items, tabs and buttons; nothing else "
                                  "changes. Also under View \u2192 Advanced Features."),
                               features));
    connect(m_features, &QButtonGroup::idToggled, this, [this](int id, bool on) {
        if (on && !m_syncing)
            emit featureModeRequested(id == 1);
    });

    auto *startup = new QGroupBox(tr("When PhotoLife opens"), page);
    m_guideAtStartup = new QCheckBox(tr("Open the Getting Started guide while the basics aren't done"), startup);
    m_photoAtStartup = new QCheckBox(tr("Show the Nature Photo of the Day"), startup);
    auto *startupBox = new QVBoxLayout(startup);
    startupBox->addWidget(m_guideAtStartup);
    startupBox->addWidget(m_photoAtStartup);
    connect(m_guideAtStartup, &QCheckBox::toggled, this, [this](bool on) {
        if (m_syncing)
            return;
        m_settings.setGuideShowAtStartup(on);
        emit guideAtStartupChanged(on);
    });
    connect(m_photoAtStartup, &QCheckBox::toggled, this, [this](bool on) {
        if (!m_syncing)
            m_settings.setPhotoOfDayAtStartup(on);
    });

    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(features);
    layout->addWidget(startup);
    layout->addStretch(1);
    return page;
}

QWidget *SettingsDialog::buildTreesPage()
{
    auto *page = new QWidget;

    auto *opens = new QGroupBox(tr("When PhotoLife opens"), page);
    m_startupTree = new QComboBox(opens);
    m_startupTree->setObjectName(QStringLiteral("startupTree"));
    m_startupTree->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    auto *opensRow = new QHBoxLayout;
    opensRow->addWidget(new QLabel(tr("Show the tree:"), opens));
    opensRow->addWidget(m_startupTree);
    opensRow->addStretch(1);
    auto *opensBox = new QVBoxLayout(opens);
    opensBox->addLayout(opensRow);
    opensBox->addWidget(note(tr("The one you last used, or always the same one. The tree menu above the "
                                "tree still switches between them."),
                             opens));
    connect(m_startupTree, &QComboBox::currentIndexChanged, this, [this](int index) {
        if (!m_syncing && index >= 0)
            m_settings.setStartupTree(m_startupTree->itemData(index).toInt());
    });

    auto *ranks = new QGroupBox(tr("Ranks shown in the tree"), page);
    auto *grid = new QGridLayout;
    grid->setHorizontalSpacing(fontMetrics().averageCharWidth() * 2);
    int row = 0;
    for (const QStringList &band : rankBands()) {
        for (int col = 0; col < band.size(); ++col) {
            const QString &rank = band.at(col);
            auto *box = new QCheckBox(rankLabel(rank), ranks);
            box->setObjectName(QStringLiteral("rank_") + rank);
            if (col == 0) {   // the main rank of the band
                QFont f = box->font();
                f.setBold(true);
                box->setFont(f);
            }
            grid->addWidget(box, row, col);
            m_rankBoxes.insert(rank, box);
            connect(box, &QCheckBox::toggled, this, [this, rank](bool on) {
                if (m_syncing)
                    return;
                QStringList hidden = m_settings.treeHiddenRanks();
                if (on)
                    hidden.removeAll(rank);
                else
                    hidden << rank;
                setHiddenRanks(hidden);
            });
        }
        ++row;
    }
    grid->setColumnStretch(grid->columnCount(), 1);

    auto *showAll = new QPushButton(tr("Show All"), ranks);
    showAll->setObjectName(QStringLiteral("ranksShowAll"));
    auto *mainOnly = new QPushButton(tr("Main Ranks Only"), ranks);
    mainOnly->setObjectName(QStringLiteral("ranksMainOnly"));
    mainOnly->setToolTip(tr("Kingdom, phylum, class, order, family, genus and species"));
    for (QPushButton *b : {showAll, mainOnly})
        b->setAutoDefault(false);
    connect(showAll, &QPushButton::clicked, this, [this] { setHiddenRanks({}); });
    connect(mainOnly, &QPushButton::clicked, this, [this] { setHiddenRanks(nonMainRanks()); });
    auto *buttonRow = new QHBoxLayout;
    buttonRow->addWidget(showAll);
    buttonRow->addWidget(mainOnly);
    buttonRow->addStretch(1);

    auto *box = new QVBoxLayout(ranks);
    box->addLayout(grid);
    box->addLayout(buttonRow);
    box->addWidget(note(tr("Every tree starts with these each time PhotoLife opens; the Ranks chip above "
                           "the tree changes them for now, and Clear goes back to them. A hidden rank's "
                           "groups are left out, and what's in them moves up a level: hide Genus and "
                           "the species sit straight under their family. Ranks a tree doesn't use "
                           "make no difference to it."),
                        ranks));

    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(opens);
    layout->addWidget(ranks);
    layout->addStretch(1);
    syncStartupTree();
    return page;
}

QWidget *SettingsDialog::buildOrganisePage()
{
    auto *page = new QWidget;
    using RawMode = geo::GeotagWriter::RawMode;

    // Import from Card.
    auto *card = new QGroupBox(tr("Import from Card"), page);
    m_cardFolder = new QLineEdit(card);
    m_cardFolder->setObjectName(QStringLiteral("settingsCardFolder"));
    m_cardFolder->setPlaceholderText(QDir::toNativeSeparators(QDir::homePath() + QStringLiteral("/Pictures")));
    auto *chooseCard = new QPushButton(tr("Choose…"), card);
    connect(chooseCard, &QPushButton::clicked, this, [this] {
        const QString start = m_cardFolder->text().isEmpty() ? m_cardFolder->placeholderText() : m_cardFolder->text();
        const QString dir = QFileDialog::getExistingDirectory(this, tr("Import Photos Into"), start);
        if (!dir.isEmpty()) {
            m_settings.setCardImportFolder(dir);
            syncOrganise();
        }
    });
    auto *cardForm = new QFormLayout(card);
    cardForm->addRow(tr("Day folders go in:"), folderRow(m_cardFolder, chooseCard, nullptr));
    cardForm->addRow(QString(), note(tr("Each day on the card gets its own folder there, e.g. \u201c2026-11-13 "
                                        "Anakie\u201d. Import from Card can choose another folder each time."),
                                     card));

    // Organise.
    auto *organise = new QGroupBox(tr("Organise New Photos"), page);
    m_gpxFolder = new QLineEdit(organise);
    m_gpxFolder->setObjectName(QStringLiteral("settingsGpxFolder"));
    m_gpxFolder->setPlaceholderText(tr("None: only .gpx files beside the photos"));
    auto *chooseGpx = new QPushButton(tr("Choose…"), organise);
    auto *clearGpx = new QPushButton(tr("None"), organise);
    clearGpx->setToolTip(tr("Look for GPS tracks only beside the photos"));
    connect(chooseGpx, &QPushButton::clicked, this, [this] {
        const QString dir = QFileDialog::getExistingDirectory(this, tr("Folder of GPS Tracks"),
                                                              m_gpxFolder->text().isEmpty() ? QDir::homePath()
                                                                                            : m_gpxFolder->text());
        if (!dir.isEmpty()) {
            m_settings.setGpxTracksFolder(dir);
            syncOrganise();
        }
    });
    connect(clearGpx, &QPushButton::clicked, this, [this] {
        m_settings.setGpxTracksFolder(QString());
        syncOrganise();
    });
    m_renameOnOrganise = new QCheckBox(tr("Organise into Folders also renames the photos"), organise);
    m_renameOnOrganise->setToolTip(tr("Named for their taxon, where they were taken and the date. Organise "
                                      "into Folders asks each time, starting from this."));
    m_showPlaces = new QCheckBox(tr("Show each photo's place (looked up from its GPS)"), organise);
    connect(m_renameOnOrganise, &QCheckBox::toggled, this, [this](bool on) {
        if (!m_syncing)
            m_settings.setOrganiseRenameOnOrganise(on);
    });
    connect(m_showPlaces, &QCheckBox::toggled, this, [this](bool on) {
        if (m_syncing)
            return;
        m_settings.setOrganiseShowPlaces(on);
        emit organiseSettingsChanged();
    });
    auto *organiseForm = new QFormLayout(organise);
    organiseForm->addRow(tr("GPS tracks folder:"), folderRow(m_gpxFolder, chooseGpx, clearGpx));
    organiseForm->addRow(QString(), note(tr("Organise also looks here for a track that covers a folder's "
                                            "photos, to place the ones without GPS."),
                                         organise));
    organiseForm->addRow(QString(), m_renameOnOrganise);
    organiseForm->addRow(QString(), m_showPlaces);
    // R in the library's photo grids.
    m_rejectMode = new QComboBox(organise);
    m_rejectMode->setObjectName(QStringLiteral("rejectMode"));
    m_rejectMode->addItem(tr("Ask each time"));
    m_rejectMode->addItem(tr("Just hide them"));
    m_rejectMode->addItem(tr("Hide them and rename the files “REJECT - …”"));
    m_rejectMode->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    m_rejectMode->setToolTip(tr("R rejects the selected photos in the photo grids: hidden everywhere, nothing "
                                "deleted. The Rejected filter shows them, and R there brings them back."));
    connect(m_rejectMode, &QComboBox::currentIndexChanged, this, [this](int index) {
        if (m_syncing)
            return;
        m_settings.setRejectAsk(index == 0);
        if (index > 0)
            m_settings.setRejectRename(index == 2);
    });
    organiseForm->addRow(tr("Rejecting library photos:"), m_rejectMode);

    // Location and maps.
    auto *location = new QGroupBox(tr("Location and maps"), page);
    m_rawMode = new QButtonGroup(this);
    auto *rawBox = new QVBoxLayout;
    for (const auto &[mode, text] : {std::pair{RawMode::Sidecar, tr("In an .xmp sidecar file only")},
                                     std::pair{RawMode::SidecarAndRaw, tr("In an .xmp sidecar and inside the RAW")},
                                     std::pair{RawMode::RawOnly, tr("Inside the RAW only (no .xmp file)")}}) {
        auto *b = new QRadioButton(text, location);
        m_rawMode->addButton(b, int(mode));
        rawBox->addWidget(b);
    }
    rawBox->addWidget(note(tr("Where Set Location, Organise and the GPS track save a RAW photo's location. "
                              "Inside the RAW works for NEF, CR2, ARW, DNG and the like; a JPEG always has it "
                              "inside."),
                           location));
    connect(m_rawMode, &QButtonGroup::idToggled, this, [this](int id, bool on) {
        if (!on || m_syncing)
            return;
        const auto mode = RawMode(id);
        m_settings.setGeotagWriteIntoRaw(mode != RawMode::Sidecar);
        m_settings.setGeotagRawSidecar(mode == RawMode::SidecarAndRaw);
    });
    m_mapLayer = new QButtonGroup(this);
    auto *street = new QRadioButton(tr("Street map"), location);
    auto *aerial = new QRadioButton(tr("Aerial photos"), location);
    m_mapLayer->addButton(street, 0);
    m_mapLayer->addButton(aerial, 1);
    auto *layerRow = new QHBoxLayout;
    layerRow->addWidget(street);
    layerRow->addWidget(aerial);
    layerRow->addStretch(1);
    connect(m_mapLayer, &QButtonGroup::idToggled, this, [this](int id, bool on) {
        if (!on || m_syncing)
            return;
        m_settings.setMapSatellite(id == 1);
        emit organiseSettingsChanged();
    });
    auto *locationForm = new QFormLayout(location);
    locationForm->addRow(tr("Save a RAW's location:"), rawBox);
    locationForm->addRow(tr("Maps show:"), layerRow);

    // File names.
    auto *names = new QGroupBox(tr("File names"), page);
    m_author = new QLineEdit(names);
    m_author->setObjectName(QStringLiteral("settingsAuthor"));
    m_author->setPlaceholderText(tr("Your name, for the Author part of a name"));
    connect(m_author, &QLineEdit::editingFinished, this, [this] {
        if (!m_syncing)
            m_settings.setExportAuthorName(m_author->text().trimmed());
    });
    m_exportPattern = new QLabel(names);
    m_exportPattern->setObjectName(QStringLiteral("settingsExportPattern"));
    m_exportPattern->setWordWrap(true);
    m_renamePattern = new QLabel(names);
    m_renamePattern->setObjectName(QStringLiteral("settingsRenamePattern"));
    m_renamePattern->setWordWrap(true);
    auto *changeExport = new QPushButton(tr("Change…"), names);
    changeExport->setObjectName(QStringLiteral("settingsChangeExportPattern"));
    auto *changeRename = new QPushButton(tr("Change…"), names);
    changeRename->setObjectName(QStringLiteral("settingsChangeRenamePattern"));
    for (QPushButton *b : {changeExport, changeRename})
        b->setAutoDefault(false);
    connect(changeExport, &QPushButton::clicked, this, [this] { changePattern(true); });
    connect(changeRename, &QPushButton::clicked, this, [this] { changePattern(false); });
    const auto patternRow = [](QLabel *label, QPushButton *change) {
        auto *row = new QHBoxLayout;
        row->addWidget(label, 1);
        row->addWidget(change, 0, Qt::AlignTop);
        return row;
    };
    auto *namesForm = new QFormLayout(names);
    namesForm->addRow(tr("Author:"), m_author);
    namesForm->addRow(tr("Exported copies:"), patternRow(m_exportPattern, changeExport));
    namesForm->addRow(tr("Rename Files on Drive:"), patternRow(m_renamePattern, changeRename));
    namesForm->addRow(QString(), note(tr("Export uses its pattern when \u201cRename the copied files\u201d is "
                                         "ticked; Rename Files on Drive when building the whole name from parts."),
                                      names));

    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    for (QGroupBox *g : {card, organise, location, names})
        layout->addWidget(g);
    layout->addStretch(1);
    return page;
}

void SettingsDialog::changePattern(bool forExport)
{
    collection::FileNamePattern pattern =
        forExport ? m_settings.exportFileNamePattern() : m_settings.libraryRenamePattern();
    if (pattern.isEmpty())
        pattern = FileNamingDialog::defaultPattern();
    FileNamingDialog dialog(namingSamples(m_settings.exportAuthorName()), pattern, m_settings.exportAuthorName(),
                            forExport ? tr("Build the name each exported copy gets. Parts a photo has no value "
                                           "for are left out of its name.")
                                      : tr("Build each photo's new name for Rename Files on Drive. Parts a photo "
                                           "has no value for are left out of its name."),
                            this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    if (forExport)
        m_settings.setExportFileNamePattern(dialog.pattern());
    else
        m_settings.setLibraryRenamePattern(dialog.pattern());
    m_settings.setExportAuthorName(dialog.authorName());
    syncOrganise();
}

void SettingsDialog::syncOrganise()
{
    using RawMode = geo::GeotagWriter::RawMode;
    m_syncing = true;
    m_cardFolder->setText(QDir::toNativeSeparators(m_settings.cardImportFolder()));
    m_gpxFolder->setText(QDir::toNativeSeparators(m_settings.gpxTracksFolder()));
    m_renameOnOrganise->setChecked(m_settings.organiseRenameOnOrganise());
    m_showPlaces->setChecked(m_settings.organiseShowPlaces());
    m_rejectMode->setCurrentIndex(m_settings.rejectAsk() ? 0 : m_settings.rejectRename() ? 2 : 1);
    const RawMode raw = geo::GeotagWriter::rawMode(m_settings.geotagWriteIntoRaw(), m_settings.geotagRawSidecar());
    if (QAbstractButton *b = m_rawMode->button(int(raw)))
        b->setChecked(true);
    if (QAbstractButton *b = m_mapLayer->button(m_settings.mapSatellite() ? 1 : 0))
        b->setChecked(true);
    if (!m_author->hasFocus())
        m_author->setText(m_settings.exportAuthorName());
    const auto describe = [](const collection::FileNamePattern &p) {
        return (p.isEmpty() ? FileNamingDialog::defaultPattern() : p).describe();
    };
    m_exportPattern->setText(describe(m_settings.exportFileNamePattern()));
    m_renamePattern->setText(describe(m_settings.libraryRenamePattern()));
    m_syncing = false;
}

void SettingsDialog::setHiddenRanks(const QStringList &hidden)
{
    const QStringList before = m_settings.treeHiddenRanks();
    m_settings.setTreeHiddenRanks(hidden);
    syncRanks();
    if (m_settings.treeHiddenRanks() != before)
        emit defaultRanksChanged();
}

void SettingsDialog::showPage(Page page)
{
    for (int row = 0; row < m_pages->count(); ++row) {
        QListWidgetItem *item = m_pages->item(row);
        if (item->data(Qt::UserRole).toInt() == int(page) && !item->isHidden())
            m_pages->setCurrentItem(item);
    }
}

SettingsDialog::Page SettingsDialog::currentPage() const
{
    QListWidgetItem *item = m_pages->currentItem();
    return item ? Page(item->data(Qt::UserRole).toInt()) : Page::General;
}

void SettingsDialog::sync(bool advancedFeatures)
{
    m_advanced = advancedFeatures;
    // The pages that apply: Learned Names and iNaturalist only in Advanced.
    for (int row = 0; row < m_pages->count(); ++row) {
        QListWidgetItem *item = m_pages->item(row);
        const auto page = Page(item->data(Qt::UserRole).toInt());
        const bool shown = (page != Page::Inaturalist && page != Page::Ebird && page != Page::LearnedNames) || advancedFeatures;
        item->setHidden(!shown);
        if (!shown && item == m_pages->currentItem())
            m_pages->setCurrentRow(0);
    }
    m_syncing = true;
    if (QAbstractButton *b = m_features->button(advancedFeatures ? 1 : 0))
        b->setChecked(true);
    m_guideAtStartup->setChecked(m_settings.guideShowAtStartup());
    m_photoAtStartup->setChecked(m_settings.photoOfDayAtStartup());
    m_syncing = false;
    syncRanks();
    syncOrganise();
    syncStartupTree();
}

void SettingsDialog::setTrees(const QList<std::pair<int, QString>> &trees)
{
    m_trees = trees;
    m_treesKnown = true;
    syncStartupTree();
}

void SettingsDialog::syncStartupTree()
{
    m_syncing = true;
    m_startupTree->clear();
    m_startupTree->addItem(tr("The one last used"), 0);
    for (const auto &[id, name] : std::as_const(m_trees))
        m_startupTree->addItem(name, id);
    const int at = m_startupTree->findData(m_settings.startupTree());
    // A tree since deleted: back to the one last used (so a new tree that
    // gets its id doesn't become the start-up one).
    if (at < 0 && m_treesKnown && m_settings.startupTree() != 0)
        m_settings.setStartupTree(0);
    m_startupTree->setCurrentIndex(at >= 0 ? at : 0);
    m_startupTree->setEnabled(!m_trees.isEmpty());
    m_syncing = false;
}

void SettingsDialog::syncRanks()
{
    m_syncing = true;
    const QStringList hiddenList = m_settings.treeHiddenRanks();
    const QSet<QString> hidden(hiddenList.cbegin(), hiddenList.cend());
    for (auto it = m_rankBoxes.cbegin(); it != m_rankBoxes.cend(); ++it)
        it.value()->setChecked(!hidden.contains(it.key()));
    m_syncing = false;
}

} // namespace pl
