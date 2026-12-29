#include "ui/InatObservationMatchDialog.h"
#include "ui/DialogParts.h"

#include "geo/Distance.h"
#include "net/INatClient.h"
#include "net/PhotoCache.h"
#include "scan/CaptureRenamer.h"
#include "thumb/ThumbnailCache.h"
#include "ui/Theme.h"

#include <QAction>
#include <QButtonGroup>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPainter>
#include <QPixmap>
#include <QPointer>
#include <QPushButton>
#include <QRadioButton>
#include <QTimeZone>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <limits>

namespace pl {
namespace {

constexpr int kTilePx = 128;
constexpr int kBandPx = 8;
constexpr int kLargePx = 300;

QPixmap placeholder()
{
    QPixmap pm(kTilePx, kTilePx);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(currentThemeColors().placeholder);
    p.drawRoundedRect(pm.rect().adjusted(12, 12, -12, -12), 8, 8);
    p.end();
    return pm;
}

// A tile: the picture, with its group's colour as a band along the bottom;
// faded when it isn't paired.
QIcon tile(const QPixmap &picture, const QColor &band, bool faded)
{
    QPixmap pm(kTilePx, kTilePx);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    const QRect area(0, 0, kTilePx, kTilePx - kBandPx - 2);
    if (!picture.isNull()) {
        const QSize size = picture.size().scaled(area.size(), Qt::KeepAspectRatio);
        const QRect target(area.x() + (area.width() - size.width()) / 2,
                           area.y() + (area.height() - size.height()) / 2, size.width(), size.height());
        p.setOpacity(faded ? 0.35 : 1.0);
        p.drawPixmap(target, picture);
        p.setOpacity(1.0);
    }
    if (band.isValid()) {
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(band);
        p.drawRoundedRect(QRect(4, kTilePx - kBandPx, kTilePx - 8, kBandPx), 3, 3);
    }
    p.end();
    return QIcon(pm);
}

// Colours for the pairs: neighbours differ, and each reads on a light or a
// dark theme.
const QList<QColor> &groupColours()
{
    static const QList<QColor> colours = {
        QColor(0xe6, 0x19, 0x4b), QColor(0x3c, 0xb4, 0x4b), QColor(0x43, 0x63, 0xd8), QColor(0xf5, 0x82, 0x31),
        QColor(0x91, 0x1e, 0xb4), QColor(0x42, 0xd4, 0xf4), QColor(0xf0, 0x32, 0xe6), QColor(0xbf, 0xef, 0x45),
        QColor(0x46, 0x99, 0x90), QColor(0x9a, 0x63, 0x24), QColor(0xff, 0xe1, 0x19), QColor(0xdc, 0xbe, 0xff)};
    return colours;
}

QString previewUrl(const taxonomy::Observation &obs)
{
    return obs.photos.isEmpty() ? QString() : obs.photos.first().previewUrl;
}

// Seconds between two clock times held as UTC.
qint64 gap(const QDateTime &a, const QDateTime &b)
{
    return std::abs(a.secsTo(b));
}

QDate dayOf(const taxonomy::Observation &o)
{
    return o.timeObserved.isValid() ? o.timeObserved.date() : QDate::fromString(o.observedOn, Qt::ISODate);
}

QString whenText(const taxonomy::Observation &obs)
{
    if (obs.timeObserved.isValid())
        return QLocale().toString(obs.timeObserved.date(), QLocale::ShortFormat) + QLatin1Char(' ')
               + obs.timeObserved.time().toString(QStringLiteral("HH:mm"));
    const QDate d = QDate::fromString(obs.observedOn, Qt::ISODate);
    return d.isValid() ? QLocale().toString(d, QLocale::ShortFormat) : QObject::tr("(no date)");
}

QString nameOf(const taxonomy::Observation &obs)
{
    return !obs.taxonCommonName.isEmpty() ? obs.taxonCommonName
           : !obs.taxonName.isEmpty()     ? obs.taxonName
                                          : QObject::tr("Unknown");
}

bool hasCoordinates(const taxonomy::Observation &obs)
{
    return obs.latitude && obs.longitude;
}

bool hasTaxon(const taxonomy::Observation &obs)
{
    return obs.taxonInatId > 0 && !obs.taxonName.isEmpty();
}

// The days a photo may have been taken on: its own, else the selection's.
QList<QDate> photoDates(const InatObservationMatchDialog::Selection::Photo &p, const QDate &from, const QDate &to)
{
    if (p.taken.isValid())
        return {p.taken.date()};
    if (p.date.isValid())
        return {p.date};
    QList<QDate> out;
    for (QDate d = from; d.isValid() && to.isValid() && d <= to && out.size() < 62; d = d.addDays(1))
        out << d;
    return out;
}

QString distanceText(double km)
{
    return km < 1.0 ? QObject::tr("%1 m").arg(qRound(km * 1000.0)) : QObject::tr("%1 km").arg(km, 0, 'f', 1);
}

} // namespace

InatObservationMatchDialog::InatObservationMatchDialog(net::INatClient &inat, net::PhotoCache &photos,
                                                       const QString &userLogin,
                                                       const Selection &selection, QWidget *parent,
                                                       thumb::ThumbnailCache *thumbs)
    : QDialog(parent), m_inat(inat), m_photos(photos), m_userLogin(userLogin), m_selection(selection),
      m_thumbs(thumbs)
{
    setWindowTitle(tr("Match Photos with iNaturalist Observations"));
    setModal(true);
    resize(1500, 860);

    // The photos: as given, else one for each time or date given.
    m_items = m_selection.shown;
    if (m_items.isEmpty()) {
        for (const QDateTime &t : std::as_const(m_selection.times)) {
            Selection::Photo p;
            p.taken = t;
            m_items << p;
        }
        for (const QDate &d : std::as_const(m_selection.untimedDates)) {
            Selection::Photo p;
            p.date = d;
            m_items << p;
        }
        if (m_items.isEmpty())
            m_items << Selection::Photo{};
    }
    // In the order they were taken.
    std::stable_sort(m_items.begin(), m_items.end(), [](const Selection::Photo &a, const Selection::Photo &b) {
        const QDateTime ta = a.taken.isValid() ? a.taken : QDateTime(a.date, QTime(12, 0), QTimeZone::utc());
        const QDateTime tb = b.taken.isValid() ? b.taken : QDateTime(b.date, QTime(12, 0), QTimeZone::utc());
        if (!ta.isValid() || !tb.isValid())
            return ta.isValid() && !tb.isValid();
        return ta < tb;
    });
    m_pairs = QList<qint64>(m_items.size(), 0);
    const bool anyTimed = std::any_of(m_items.cbegin(), m_items.cend(),
                                      [](const Selection::Photo &p) { return p.taken.isValid(); });

    m_pairSummary = dialogSummary(this);
    m_pairSummary->setObjectName(QStringLiteral("matchSummary"));
    m_pairSummary->setText(tr("%n photo(s)", nullptr, int(m_items.size())));
    m_status = new DialogMessage(this);
    m_status->setObjectName(QStringLiteral("matchMessage"));

    // How near in time: narrow first; the counts say what widening would add.
    m_window = Window(std::clamp(m_selection.window, 0, 2));
    if (!anyTimed)
        m_window = Days;
    auto *windowRow = new QHBoxLayout;
    windowRow->addWidget(new QLabel(tr("<b>Taken within:</b>"), this));
    auto *windowGroup = new QButtonGroup(this);   // apart from the name choice's buttons
    for (int w = Minutes; w <= Days; ++w) {
        auto *b = new QRadioButton(this);
        windowGroup->addButton(b, w);
        m_windowButtons[w] = b;
        b->setChecked(w == m_window);
        if (w != Days && !anyTimed) {
            b->setEnabled(false);
            b->setToolTip(tr("The photos' times aren't known (no EXIF date and time), so only "
                             "their dates can be matched."));
        }
        connect(b, &QRadioButton::toggled, this, [this, w](bool on) {
            if (!on)
                return;
            m_window = Window(w);
            populateCandidates();
        });
        windowRow->addWidget(b);
    }
    windowRow->addStretch(1);

    // Your photos: each paired with an observation, its colour beneath.
    m_photoList = new QListWidget(this);
    m_photoList->setObjectName(QStringLiteral("matchPhotos"));
    m_photoList->setViewMode(QListView::IconMode);
    m_photoList->setIconSize(QSize(kTilePx, kTilePx));
    m_photoList->setGridSize(QSize(150, 190));
    m_photoList->setWordWrap(true);
    m_photoList->setResizeMode(QListView::Adjust);
    m_photoList->setMovement(QListView::Static);
    m_photoList->setSpacing(6);
    m_photoList->setSelectionMode(QAbstractItemView::ExtendedSelection);
    const QPixmap blank = placeholder();
    for (int i = 0; i < m_items.size(); ++i) {
        auto *item = new QListWidgetItem(QIcon(blank), QString(), m_photoList);
        item->setToolTip(m_items.at(i).label);
    }
    connect(m_photoList, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row < 0 || !m_candidates)
            return;
        m_ownIndex = row;
        showOwnPhoto();
        // Its observation alongside, when it has one.
        const qint64 obs = m_pairs.value(row);
        if (obs > 0 && !m_syncing) {
            for (int r = 0; r < m_observations.size(); ++r) {
                if (m_observations.at(r).id == obs) {
                    m_syncing = true;
                    m_candidates->setCurrentRow(r);
                    m_syncing = false;
                    break;
                }
            }
        }
        showDetails();
    });
    connect(m_photoList, &QListWidget::itemSelectionChanged, this, [this] { updateApplyButton(); });
    auto *unpairAction = new QAction(tr("Unpair"), m_photoList);
    unpairAction->setShortcuts({QKeySequence::Delete, QKeySequence(Qt::Key_Backspace)});
    unpairAction->setShortcutContext(Qt::WidgetShortcut);
    connect(unpairAction, &QAction::triggered, this, &InatObservationMatchDialog::unpairSelected);
    m_photoList->addAction(unpairAction);

    m_unpairButton = new QPushButton(tr("Unpair"), this);
    m_unpairButton->setToolTip(tr("Pair the selected photos with no observation, so nothing is applied to "
                                  "them (Delete)"));
    m_unpairButton->setAutoDefault(false);
    connect(m_unpairButton, &QPushButton::clicked, this, &InatObservationMatchDialog::unpairSelected);
    m_autoButton = new QPushButton(tr("Pair Automatically Again"), this);
    m_autoButton->setToolTip(tr("Forget the pairs made by hand: each photo with the observation nearest it "
                                "in time"));
    m_autoButton->setAutoDefault(false);
    connect(m_autoButton, &QPushButton::clicked, this, &InatObservationMatchDialog::pairAutomatically);

    auto *photosColumn = new QVBoxLayout;
    photosColumn->addWidget(new QLabel(tr("<b>Your photos</b>"), this));
    photosColumn->addWidget(m_photoList, 1);
    auto *photoButtons = new QHBoxLayout;
    photoButtons->addWidget(m_unpairButton);
    photoButtons->addWidget(m_autoButton);
    photoButtons->addStretch(1);
    photosColumn->addLayout(photoButtons);

    // Your observations.
    m_candidates = new QListWidget(this);
    m_candidates->setObjectName(QStringLiteral("matchObservations"));
    m_candidates->setViewMode(QListView::IconMode);
    m_candidates->setIconSize(QSize(kTilePx, kTilePx));
    m_candidates->setGridSize(QSize(150, 205));
    m_candidates->setWordWrap(true);
    m_candidates->setResizeMode(QListView::Adjust);
    m_candidates->setMovement(QListView::Static);
    m_candidates->setSpacing(6);
    connect(m_candidates, &QListWidget::currentRowChanged, this, &InatObservationMatchDialog::observationChanged);
    connect(m_candidates, &QListWidget::itemDoubleClicked, this, [this] { pairSelectedWithCurrent(); });
    for (QListWidget *list : {m_candidates, m_photoList}) {
        auto *pairAction = new QAction(tr("Pair"), list);
        pairAction->setShortcuts({QKeySequence(Qt::Key_Return), QKeySequence(Qt::Key_Enter)});
        pairAction->setShortcutContext(Qt::WidgetShortcut);
        connect(pairAction, &QAction::triggered, this, &InatObservationMatchDialog::pairSelectedWithCurrent);
        list->addAction(pairAction);
    }
    m_pairButton = new QPushButton(tr("Pair Selected Photos with This Observation"), this);
    m_pairButton->setToolTip(tr("Select photos on the left, then double-click their observation here, or "
                                "press Enter"));
    m_pairButton->setAutoDefault(false);
    connect(m_pairButton, &QPushButton::clicked, this, &InatObservationMatchDialog::pairSelectedWithCurrent);

    auto *observationsColumn = new QVBoxLayout;
    observationsColumn->addWidget(new QLabel(tr("<b>Your iNaturalist observations</b>"), this));
    observationsColumn->addWidget(m_candidates, 1);
    auto *pairRow = new QHBoxLayout;
    pairRow->addWidget(m_pairButton);
    pairRow->addStretch(1);
    observationsColumn->addLayout(pairRow);

    // The two side by side, to compare: the photo, and the observation.
    m_ownPhoto = new QLabel(this);
    m_ownPhoto->setAlignment(Qt::AlignCenter);
    m_ownPhoto->setMinimumSize(kLargePx, kLargePx);
    m_ownPhoto->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    m_ownPhoto->setFrameShape(QFrame::StyledPanel);
    m_ownCaption = new QLabel(this);
    m_ownCaption->setWordWrap(true);
    m_ownCaption->setAlignment(Qt::AlignHCenter);
    m_ownPrevious = new QToolButton(this);
    m_ownPrevious->setArrowType(Qt::LeftArrow);
    m_ownPrevious->setToolTip(tr("Previous photo"));
    m_ownNext = new QToolButton(this);
    m_ownNext->setArrowType(Qt::RightArrow);
    m_ownNext->setToolTip(tr("Next photo"));
    const auto step = [this](int by) {
        const int n = int(m_items.size());
        m_photoList->setCurrentRow((m_ownIndex + n + by) % n);
    };
    connect(m_ownPrevious, &QToolButton::clicked, this, [step] { step(-1); });
    connect(m_ownNext, &QToolButton::clicked, this, [step] { step(1); });
    const bool several = m_items.size() > 1;
    m_ownPrevious->setVisible(several);
    m_ownNext->setVisible(several);
    auto *nav = new QHBoxLayout;
    nav->addWidget(m_ownPrevious);
    nav->addWidget(m_ownCaption, 1);
    nav->addWidget(m_ownNext);
    if (m_thumbs) {
        connect(m_thumbs, &thumb::ThumbnailCache::ready, this, [this](const QString &key, int) {
            for (int i = 0; i < m_items.size(); ++i) {
                const Selection::Photo &p = m_items.at(i);
                if (key != thumb::ThumbnailCache::keyFor(p.contentHash, p.path))
                    continue;
                refreshPhotoItems();
                if (i == m_ownIndex)
                    showOwnPhoto();
                break;
            }
        });
    }

    m_photo = new QLabel(this);
    m_photo->setAlignment(Qt::AlignCenter);
    m_photo->setFixedSize(kLargePx, kLargePx);
    m_species = new QLabel(this);
    m_species->setWordWrap(true);
    m_species->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_coordinates = new QLabel(this);
    m_coordinates->setWordWrap(true);
    m_coordinates->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_link = new QLabel(this);
    m_link->setOpenExternalLinks(true);

    auto *compare = new QGridLayout;
    compare->addWidget(new QLabel(tr("<b>Photo</b>"), this), 0, 0);
    compare->addWidget(new QLabel(tr("<b>Observation</b>"), this), 0, 1);
    compare->addWidget(m_ownPhoto, 1, 0);
    compare->addWidget(m_photo, 1, 1, Qt::AlignTop | Qt::AlignHCenter);
    compare->addLayout(nav, 2, 0, Qt::AlignTop);
    auto *about = new QVBoxLayout;
    about->addWidget(m_species);
    about->addWidget(m_coordinates);
    about->addWidget(m_link);
    about->addStretch(1);
    compare->addLayout(about, 2, 1);
    compare->setRowStretch(3, 1);
    auto *compareWidget = new QWidget(this);
    compareWidget->setLayout(compare);
    compareWidget->setFixedWidth(2 * kLargePx + 40);

    auto *middle = new QHBoxLayout;
    middle->addLayout(photosColumn, 3);
    middle->addLayout(observationsColumn, 3);
    middle->addWidget(compareWidget);

    // What to take from each photo's observation.
    m_applyHeading = new QLabel(this);
    m_applySpecies = new QCheckBox(tr("Species"), this);
    m_applyCoordinates = new QCheckBox(tr("Coordinates"), this);
    m_replace = new QCheckBox(this);
    m_replace->setToolTip(tr("Left unticked, photos that already have coordinates keep them."));
    m_remember = new QCheckBox(tr("Remember the observation, so Upload won't send these photos again"), this);
    m_remember->setToolTip(tr("Links each photo to its observation: Upload Observations and Already on "
                              "iNaturalist? count it as on iNaturalist."));
    connect(m_applyCoordinates, &QCheckBox::toggled, this, [this] { updateApplyButton(); });
    connect(m_remember, &QCheckBox::toggled, this, [this] { updateApplyButton(); });
    connect(m_replace, &QCheckBox::toggled, this, [this] { updateApplyButton(); });
    connect(m_applySpecies, &QCheckBox::toggled, this, [this] {
        updateRename();
        updateApplyButton();
    });

    // Renaming the files with the species' name: common or scientific.
    m_rename = new QCheckBox(tr("Also rename the photo files with the species' name:"), this);
    m_rename->setToolTip(tr("Puts the name in place of the name part of each file name, keeping "
                            "the rest (place, date, number) and the RAW, JPEG and sidecar files "
                            "together. Nothing is overwritten."));
    m_renameCommon = new QRadioButton(tr("Common name"), this);
    m_renameScientific = new QRadioButton(tr("Scientific name"), this);
    auto *nameGroup = new QButtonGroup(this);
    nameGroup->addButton(m_renameCommon);
    nameGroup->addButton(m_renameScientific);
    (m_selection.preferCommonName ? m_renameCommon : m_renameScientific)->setChecked(true);
    m_renameExample = new QLabel(this);
    m_renameExample->setWordWrap(true);
    m_renameExample->setTextInteractionFlags(Qt::TextSelectableByMouse);
    QPalette muted = m_renameExample->palette();
    muted.setColor(QPalette::WindowText, muted.color(QPalette::PlaceholderText));
    m_renameExample->setPalette(muted);
    connect(m_rename, &QCheckBox::toggled, this, [this] {
        updateRename();
        updateApplyButton();
    });
    connect(m_renameCommon, &QRadioButton::toggled, this, [this] {
        updateRename();
        updateApplyButton();
    });
    // Ticked or unticked by hand: kept so, whatever the pairs.
    for (QCheckBox *box : {m_applySpecies, m_applyCoordinates, m_remember})
        connect(box, &QCheckBox::clicked, this, [this, box] { m_touched.insert(box); });

    m_summary = new QLabel(this);
    m_summary->setObjectName(QStringLiteral("matchApplySummary"));
    m_summary->setWordWrap(true);
    m_applyHeading->setObjectName(QStringLiteral("dialogIntro"));
    m_applyHeading->setProperty("dialogPart", QStringLiteral("intro"));
    m_applyHeading->setWordWrap(true);

    auto *speciesBox = new QVBoxLayout;
    speciesBox->addWidget(m_applySpecies);
    auto *renameBox = new QVBoxLayout;
    renameBox->setContentsMargins(20, 0, 0, 0);
    renameBox->addWidget(m_rename);
    auto *names = new QHBoxLayout;
    names->setContentsMargins(20, 0, 0, 0);
    names->addWidget(m_renameCommon);
    names->addWidget(m_renameScientific);
    names->addStretch(1);
    renameBox->addLayout(names);
    renameBox->addWidget(m_renameExample);
    speciesBox->addLayout(renameBox);
    speciesBox->addStretch(1);
    auto *coordinatesBox = new QVBoxLayout;
    coordinatesBox->addWidget(m_applyCoordinates);
    auto *indent = new QHBoxLayout;
    indent->addSpacing(20);
    indent->addWidget(m_replace);
    coordinatesBox->addLayout(indent);
    coordinatesBox->addStretch(1);
    auto *rememberBox = new QVBoxLayout;
    rememberBox->addWidget(m_remember);
    rememberBox->addStretch(1);
    auto *options = new QHBoxLayout;
    options->addLayout(speciesBox, 3);
    options->addLayout(coordinatesBox, 2);
    options->addLayout(rememberBox, 2);
    auto *applySection = dialogSection(tr("Take from each observation"), this);
    auto *applyBox = new QVBoxLayout(applySection);
    applyBox->addWidget(m_applyHeading);
    applyBox->addLayout(options);
    applyBox->addWidget(m_summary);

    m_buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    m_buttons->button(QDialogButtonBox::Ok)->setText(tr("Apply"));
    connect(m_buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(m_buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->setSpacing(10);
    layout->addWidget(m_pairSummary);
    layout->addLayout(windowRow);
    layout->addWidget(m_status);
    layout->addLayout(middle, 1);
    layout->addWidget(applySection);
    layout->addWidget(m_buttons);

    connect(&m_photos, &net::PhotoCache::ready, this, [this](const QString &url) { onPhotoReady(url); });

    // The days to search, in runs.
    QList<QDate> days;
    for (const Selection::Photo &p : std::as_const(m_items))
        days << photoDates(p, m_selection.from, m_selection.to);
    m_runs = dateRuns(days);

    refreshPhotoItems();
    if (!m_items.isEmpty())
        m_photoList->setCurrentRow(0, QItemSelectionModel::NoUpdate);
    showOwnPhoto();
    m_status->show(tr("Searching your iNaturalist observations\u2026"));
    populateCandidates();
    runSearch(0, 1);
}

// --- results -----------------------------------------------------------------

QList<std::optional<taxonomy::Observation>> InatObservationMatchDialog::pairs() const
{
    QList<std::optional<taxonomy::Observation>> out;
    for (qint64 id : m_pairs) {
        const taxonomy::Observation *obs = id > 0 ? observation(id) : nullptr;
        out << (obs ? std::optional<taxonomy::Observation>(*obs) : std::nullopt);
    }
    return out;
}

int InatObservationMatchDialog::pairedCount() const
{
    return int(std::count_if(m_pairs.cbegin(), m_pairs.cend(), [](qint64 id) { return id > 0; }));
}

bool InatObservationMatchDialog::applyCoordinates() const
{
    return m_applyCoordinates->isEnabled() && m_applyCoordinates->isChecked();
}

bool InatObservationMatchDialog::applySpecies() const
{
    return m_applySpecies->isEnabled() && m_applySpecies->isChecked();
}

bool InatObservationMatchDialog::replaceExistingCoordinates() const
{
    return applyCoordinates() && m_replace->isChecked();
}

bool InatObservationMatchDialog::rememberObservation() const
{
    return m_remember->isEnabled() && m_remember->isChecked();
}

bool InatObservationMatchDialog::renameFiles() const
{
    return applySpecies() && m_rename->isEnabled() && m_rename->isChecked();
}

bool InatObservationMatchDialog::renameWithCommonName() const
{
    return m_renameCommon->isChecked();
}

QString InatObservationMatchDialog::renameName(const taxonomy::Observation &obs) const
{
    return m_renameCommon->isChecked() && !obs.taxonCommonName.isEmpty() ? obs.taxonCommonName : obs.taxonName;
}

const taxonomy::Observation *InatObservationMatchDialog::observation(qint64 id) const
{
    for (const taxonomy::Observation &o : m_found)
        if (o.id == id)
            return &o;
    return nullptr;
}

std::optional<taxonomy::Observation> InatObservationMatchDialog::currentObservation() const
{
    const int row = m_candidates->currentRow();
    if (row < 0 || row >= m_observations.size())
        return std::nullopt;
    return m_observations.at(row);
}

QColor InatObservationMatchDialog::colourOf(qint64 observationId) const
{
    for (int r = 0; r < m_observations.size(); ++r)
        if (m_observations.at(r).id == observationId)
            return groupColours().at(r % groupColours().size());
    return {};
}

QList<QDate> InatObservationMatchDialog::datesOf(const Selection::Photo &photo) const
{
    return photoDates(photo, m_selection.from, m_selection.to);
}

// --- pairing -----------------------------------------------------------------

void InatObservationMatchDialog::pairSelectedWithCurrent()
{
    const std::optional<taxonomy::Observation> obs = currentObservation();
    if (!obs)
        return;
    int last = -1;
    for (QListWidgetItem *item : m_photoList->selectedItems()) {
        const int row = m_photoList->row(item);
        m_pairs[row] = obs->id;
        m_byHand.insert(row);
        last = std::max(last, row);
    }
    if (last < 0)
        return;
    repaired();
    // On to the next photo not paired, if there is one.
    for (int i = 1; i <= m_items.size(); ++i) {
        const int row = (last + i) % int(m_items.size());
        if (m_pairs.at(row) == 0) {
            m_syncing = true;
            m_photoList->setCurrentRow(row, QItemSelectionModel::ClearAndSelect);
            m_syncing = false;
            break;
        }
    }
}

void InatObservationMatchDialog::unpairSelected()
{
    bool any = false;
    for (QListWidgetItem *item : m_photoList->selectedItems()) {
        const int row = m_photoList->row(item);
        m_pairs[row] = 0;
        m_byHand.insert(row);
        any = true;
    }
    if (any)
        repaired();
}

void InatObservationMatchDialog::pairAutomatically()
{
    m_byHand.clear();
    populateCandidates();
}

QList<std::pair<QDate, QDate>> InatObservationMatchDialog::dateRuns(QList<QDate> dates)
{
    dates.erase(std::remove_if(dates.begin(), dates.end(), [](const QDate &d) { return !d.isValid(); }),
                dates.end());
    std::sort(dates.begin(), dates.end());
    dates.erase(std::unique(dates.begin(), dates.end()), dates.end());
    QList<std::pair<QDate, QDate>> runs;
    for (const QDate &d : std::as_const(dates)) {
        if (!runs.isEmpty() && runs.last().second.daysTo(d) <= 2)
            runs.last().second = d;
        else
            runs.append({d, d});
    }
    return runs;
}

QList<qint64> InatObservationMatchDialog::pairPhotos(const QList<Selection::Photo> &photos,
                                                     const QList<taxonomy::Observation> &candidates,
                                                     Window window, const QDate &rangeFrom, const QDate &rangeTo)
{
    struct Scored
    {
        const taxonomy::Observation *obs;
        bool sameSpecies;
        qint64 gap;                 // seconds; by the day when either time isn't known
        std::optional<double> km;   // from the photo, when both have a place
    };
    QList<qint64> out;
    for (const Selection::Photo &p : photos) {
        const bool timed = p.taken.isValid();
        const QList<QDate> dates = photoDates(p, rangeFrom, rangeTo);
        const QList<taxonomy::Observation> near =
            withinWindow(candidates, timed ? QList<QDateTime>{p.taken} : QList<QDateTime>{},
                         timed ? QList<QDate>{} : dates, window);
        QList<Scored> scored;
        for (const taxonomy::Observation &o : near) {
            Scored s{&o, p.taxonInatId > 0 && o.taxonInatId == p.taxonInatId, 0, std::nullopt};
            if (timed && o.timeObserved.isValid()) {
                s.gap = gap(p.taken, o.timeObserved);
            } else {
                qint64 days = std::numeric_limits<int>::max();
                const QDate d = dayOf(o);
                for (const QDate &pd : dates)
                    days = std::min<qint64>(days, d.isValid() ? std::abs(pd.daysTo(d)) : days);
                s.gap = days * 86400 + 43200;
            }
            if (p.hasGps() && hasCoordinates(o))
                s.km = geo::haversineKm(*p.latitude, *p.longitude, *o.latitude, *o.longitude);
            scored << s;
        }
        if (scored.isEmpty()) {
            out << 0;
            continue;
        }
        std::sort(scored.begin(), scored.end(), [](const Scored &a, const Scored &b) {
            if (a.sameSpecies != b.sameSpecies)
                return a.sameSpecies;
            if (a.gap != b.gap)
                return a.gap < b.gap;
            return a.obs->id > b.obs->id;
        });
        // Those as near as the nearest: one is the answer; several, only if
        // one is clearly the nearest place.
        QList<Scored> tied;
        for (const Scored &s : std::as_const(scored))
            if (s.sameSpecies == scored.first().sameSpecies && s.gap - scored.first().gap <= kTieSeconds)
                tied << s;
        if (tied.size() == 1) {
            out << tied.first().obs->id;
            continue;
        }
        const bool allPlaced = std::all_of(tied.cbegin(), tied.cend(), [](const Scored &s) { return s.km.has_value(); });
        if (allPlaced) {
            std::sort(tied.begin(), tied.end(), [](const Scored &a, const Scored &b) { return *a.km < *b.km; });
            if (*tied.at(0).km + 0.05 < *tied.at(1).km) {
                out << tied.first().obs->id;
                continue;
            }
        }
        out << 0;   // no telling: the user picks
    }
    return out;
}

// --- ranking and windows -----------------------------------------------------

QList<taxonomy::Observation> InatObservationMatchDialog::rankCandidates(QList<taxonomy::Observation> candidates,
                                                                       qint64 preferredTaxon,
                                                                       const QDate &centre,
                                                                       const QList<QDateTime> &times)
{
    // In seconds: to the nearest photo's time when both are known; else by
    // date, after the timed ones of the same day.
    const auto distance = [&centre, &times](const taxonomy::Observation &o) -> qint64 {
        if (o.timeObserved.isValid() && !times.isEmpty()) {
            qint64 best = std::numeric_limits<qint64>::max();
            for (const QDateTime &t : times)
                best = std::min(best, gap(o.timeObserved, t));
            return best;
        }
        const QDate d = QDate::fromString(o.observedOn, Qt::ISODate);
        return d.isValid() && centre.isValid() ? std::abs(d.daysTo(centre)) * 86400 + 43200 : 1LL << 40;
    };
    std::stable_sort(candidates.begin(), candidates.end(),
                     [&](const taxonomy::Observation &a, const taxonomy::Observation &b) {
                         const bool pa = preferredTaxon > 0 && a.taxonInatId == preferredTaxon;
                         const bool pb = preferredTaxon > 0 && b.taxonInatId == preferredTaxon;
                         if (pa != pb)
                             return pa;
                         const qint64 da = distance(a), db = distance(b);
                         if (da != db)
                             return da < db;
                         return a.id > b.id;
                     });
    return candidates;
}

QString InatObservationMatchDialog::speciesText(const taxonomy::Observation &obs)
{
    if (obs.taxonName.isEmpty())
        return obs.taxonCommonName;
    QString text = obs.taxonCommonName.isEmpty()
                       ? obs.taxonName
                       : QStringLiteral("%1 (%2)").arg(obs.taxonCommonName, obs.taxonName);
    if (!obs.taxonRank.isEmpty())
        text += QStringLiteral(" · ") + obs.taxonRank;
    return text;
}

QList<taxonomy::Observation> InatObservationMatchDialog::withinWindow(const QList<taxonomy::Observation> &all,
                                                                     const QList<QDateTime> &times,
                                                                     const QList<QDate> &untimedDates,
                                                                     Window window, int *noTime)
{
    QList<QDate> dates = untimedDates;
    for (const QDateTime &t : times)
        dates << t.date();
    const auto nearDay = [&dates](const QDate &d, int days) {
        return d.isValid() && std::any_of(dates.cbegin(), dates.cend(), [&](const QDate &p) {
                   return std::abs(p.daysTo(d)) <= days;
               });
    };
    const qint64 limit = window == Minutes ? kMinutes * 60LL : kHours * 3600LL;
    QList<taxonomy::Observation> out;
    int untimed = 0;
    for (const taxonomy::Observation &o : all) {
        const QDate day = dayOf(o);
        if (window == Days) {
            if (nearDay(day, 1))
                out << o;
            continue;
        }
        // A photo whose time isn't known matches on its date.
        if (day.isValid() && untimedDates.contains(day)) {
            out << o;
            continue;
        }
        if (!o.timeObserved.isValid()) {
            if (nearDay(day, 0))
                ++untimed;
            continue;
        }
        if (std::any_of(times.cbegin(), times.cend(),
                        [&](const QDateTime &t) { return gap(o.timeObserved, t) <= limit; }))
            out << o;
    }
    if (noTime)
        *noTime = untimed;
    return out;
}

// --- searching ---------------------------------------------------------------

void InatObservationMatchDialog::runSearch(int run, int page)
{
    m_buttons->button(QDialogButtonBox::Ok)->setEnabled(false);
    if (run >= m_runs.size()) {
        m_searched = true;
        populateCandidates();
        return;
    }
    // A day either side, the same window InatObservationFetcher::looksLikeDuplicate()
    // uses to decide two records plausibly describe the same sighting.
    const QDate from = m_runs.at(run).first.addDays(-1);
    const QDate to = m_runs.at(run).second.addDays(1);
    QPointer<InatObservationMatchDialog> self(this);
    m_inat.fetchObservations(
        m_userLogin, {}, 0, from, to, page,
        [self, run, page](net::Outcome<net::ObservationPage> out) {
            if (!self)
                return;
            if (!out.ok()) {
                self->m_status->show(tr("Search failed: %1").arg(out.error), QStringLiteral("error"));
                self->populateCandidates();
                return;
            }
            int fetched = 0;
            for (const taxonomy::Observation &o : std::as_const(out.value.results)) {
                ++fetched;
                if (!self->observation(o.id))
                    self->m_found << o;
            }
            if (page < kMaxPages && fetched > 0 && page * 200 < out.value.totalResults) {
                self->runSearch(run, page + 1);
                return;
            }
            self->runSearch(run + 1, 1);
        });
}

void InatObservationMatchDialog::populateCandidates()
{
    // Every photo's time, or date when it has none.
    QList<QDateTime> times;
    QList<QDate> untimed;
    for (const Selection::Photo &p : std::as_const(m_items)) {
        if (p.taken.isValid())
            times << p.taken;
        else
            untimed << datesOf(p);
    }

    // The counts for each window, on its button.
    const auto windowLabel = [](int w) {
        return w == Minutes ? tr("%1 minutes").arg(kMinutes)
               : w == Hours ? tr("%1 hours").arg(kHours)
                            : tr("A day either side");
    };
    int counts[3] = {};
    int noTime = 0;
    for (int w = Minutes; w <= Days; ++w) {
        int n = 0;
        counts[w] = int(withinWindow(m_found, times, untimed, Window(w), &n).size());
        if (w == m_window)
            noTime = n;
        QString label = windowLabel(w);
        if (m_searched)
            label += QStringLiteral(" (%1)").arg(counts[w]);
        m_windowButtons[w]->setText(label);
    }

    const QList<taxonomy::Observation> listed = withinWindow(m_found, times, untimed, m_window);
    QSet<qint64> listedIds;
    for (const taxonomy::Observation &o : listed)
        listedIds.insert(o.id);

    // Each photo's pair: the one made by hand while it's still offered, else
    // the nearest.
    const QList<qint64> automatic = pairPhotos(m_items, m_found, m_window, m_selection.from, m_selection.to);
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_byHand.contains(i) && (m_pairs.at(i) == 0 || listedIds.contains(m_pairs.at(i))))
            continue;
        m_byHand.remove(i);
        m_pairs[i] = automatic.value(i);
    }

    // Those paired first, in the photos' order; then the rest, nearest first.
    const qint64 keep = currentObservation() ? currentObservation()->id : 0;
    QList<taxonomy::Observation> paired, rest;
    QList<qint64> order;
    for (qint64 id : std::as_const(m_pairs))
        if (id > 0 && !order.contains(id))
            order << id;
    for (const taxonomy::Observation &o : listed)
        (order.contains(o.id) ? paired : rest) << o;
    std::sort(paired.begin(), paired.end(), [&order](const taxonomy::Observation &a, const taxonomy::Observation &b) {
        return order.indexOf(a.id) < order.indexOf(b.id);
    });
    const QDate centre = m_selection.from.isValid()
                             ? m_selection.from.addDays(m_selection.from.daysTo(m_selection.to) / 2)
                             : (times.isEmpty() ? QDate() : times.first().date());
    qint64 preferred = 0;   // the photos' species, when they share one
    QSet<qint64> taxa;
    for (const Selection::Photo &p : std::as_const(m_items))
        taxa.insert(p.taxonInatId);
    if (taxa.size() == 1)
        preferred = *taxa.cbegin();
    else if (m_selection.shown.isEmpty())
        preferred = m_selection.currentTaxonInatId;
    m_observations = paired + rankCandidates(rest, preferred, centre, times);

    m_syncing = true;
    m_candidates->clear();
    const QPixmap blank = placeholder();
    for (int i = 0; i < m_observations.size(); ++i)
        new QListWidgetItem(QIcon(blank), QString(), m_candidates);
    int row = -1;
    for (int r = 0; r < m_observations.size(); ++r)
        if (m_observations.at(r).id == keep)
            row = r;
    if (row < 0 && m_ownIndex < m_pairs.size() && m_pairs.at(m_ownIndex) > 0)
        for (int r = 0; r < m_observations.size(); ++r)
            if (m_observations.at(r).id == m_pairs.at(m_ownIndex))
                row = r;
    if (row < 0 && !m_observations.isEmpty())
        row = 0;
    m_candidates->setCurrentRow(row);
    m_syncing = false;

    // What the search found, for the status line.
    if (m_searched) {
        QString text = m_selection.photoName.isEmpty()
                           ? QString()
                           : tr("Filed as “%1”. ").arg(m_selection.photoName);
        const QString within = m_window == Minutes ? tr("within %1 minutes of these photos").arg(kMinutes)
                               : m_window == Hours ? tr("within %1 hours of these photos").arg(kHours)
                                                   : tr("from a day either side of these photos");
        if (m_observations.isEmpty()) {
            text += tr("None of your iNaturalist observations are %1.").arg(within);
            for (int w = m_window + 1; w <= Days; ++w) {
                if (counts[w] > 0) {
                    text += QStringLiteral(" ") + tr("Choose “%1” to see %n.", nullptr, counts[w])
                                                      .arg(windowLabel(w));
                    break;
                }
            }
        } else {
            text += tr("%n observation(s) of yours %1.", nullptr, int(m_observations.size())).arg(within);
        }
        if (noTime > 0)
            text += QStringLiteral(" ")
                    + tr("%n more that day have no time on iNaturalist — choose “A day either "
                         "side” to see them.", nullptr, noTime);
        m_status->setProperty("found", text);
    }
    repaired();
}

// --- showing -----------------------------------------------------------------

void InatObservationMatchDialog::repaired()
{
    refreshPhotoItems();
    refreshCandidateItems();
    updateStatus();
    updateOptions();
    m_syncing = true;   // the photo on view stays
    observationChanged();
    m_syncing = false;
}

void InatObservationMatchDialog::refreshPhotoItems()
{
    // The time alone when they're all from one day.
    QSet<QDate> days;
    for (const Selection::Photo &p : std::as_const(m_items))
        days.insert(p.taken.isValid() ? p.taken.date() : p.date);
    const bool oneDay = days.size() == 1;
    const QPixmap blank = placeholder();
    for (int i = 0; i < m_items.size() && i < m_photoList->count(); ++i) {
        const Selection::Photo &p = m_items.at(i);
        QString when;
        if (p.taken.isValid())
            when = oneDay ? p.taken.time().toString(QStringLiteral("HH:mm:ss"))
                          : QLocale().toString(p.taken.date(), QLocale::ShortFormat) + QLatin1Char(' ')
                                + p.taken.time().toString(QStringLiteral("HH:mm"));
        else if (p.date.isValid())
            when = QLocale().toString(p.date, QLocale::ShortFormat);
        else
            when = p.label;
        const taxonomy::Observation *obs = m_pairs.at(i) > 0 ? observation(m_pairs.at(i)) : nullptr;
        QListWidgetItem *item = m_photoList->item(i);
        item->setText(when + QLatin1Char('\n') + (obs ? nameOf(*obs) : tr("Not paired")));
        item->setToolTip(obs ? tr("%1\nPaired with observation %2: %3").arg(p.label).arg(obs->id).arg(speciesText(*obs))
                             : tr("%1\nNot paired").arg(p.label));
        QPixmap picture;
        if (m_thumbs && !p.path.isEmpty())
            picture = m_thumbs->thumbnail(p.contentHash, p.path, thumb::ThumbnailCache::kGridPx);
        item->setIcon(tile(picture.isNull() ? blank : picture, obs ? colourOf(obs->id) : QColor(), !obs));
    }
}

void InatObservationMatchDialog::refreshCandidateItems()
{
    const QPixmap blank = placeholder();
    for (int r = 0; r < m_observations.size() && r < m_candidates->count(); ++r) {
        const taxonomy::Observation &obs = m_observations.at(r);
        const int n = int(std::count(m_pairs.cbegin(), m_pairs.cend(), obs.id));
        QString text = whenText(obs) + QLatin1Char('\n') + nameOf(obs);
        if (n > 0)
            text += QLatin1Char('\n') + tr("%n photo(s)", nullptr, n);
        QListWidgetItem *item = m_candidates->item(r);
        item->setText(text);
        item->setToolTip(speciesText(obs));
        const QPixmap pm = m_photos.photo(previewUrl(obs));
        item->setIcon(tile(pm.isNull() ? blank : pm, n > 0 ? colourOf(obs.id) : QColor(), false));
    }
}

void InatObservationMatchDialog::updateStatus()
{
    if (!m_searched)
        return;
    QString text = m_status->property("found").toString();
    if (!m_observations.isEmpty()) {
        const int paired = pairedCount();
        QSet<qint64> used;
        for (qint64 id : std::as_const(m_pairs))
            if (id > 0)
                used.insert(id);
        text += QStringLiteral(" ")
                + tr("%1 of %n photo(s) paired with %2.", nullptr, int(m_items.size()))
                      .arg(paired)
                      .arg(tr("%n observation(s)", nullptr, int(used.size())));
        const int left = int(m_items.size()) - paired;
        if (left > 0)
            text += QStringLiteral(" ")
                    + tr("%n not paired: select them, then double-click their observation (or press Enter).",
                         nullptr, left);
    }
    m_status->show(text, !m_observations.isEmpty() && pairedCount() < m_items.size() ? QStringLiteral("warn")
                                                                                      : QStringLiteral("muted"));
    const int paired = pairedCount();
    const int left = int(m_items.size()) - paired;
    QStringList parts{tr("%n photo(s)", nullptr, int(m_items.size())), tr("%1 paired").arg(paired)};
    if (left > 0)
        parts << tr("%1 without an observation").arg(left);
    m_pairSummary->setText(parts.join(QStringLiteral(" \u00B7 ")));
}

void InatObservationMatchDialog::updateOptions()
{
    // The paired photos and their observations.
    int paired = 0, needSpecies = 0, lacking = 0, having = 0;
    QSet<qint64> speciesOf, observationsWithPlace;
    std::optional<taxonomy::Observation> only;   // when all go to one
    QSet<qint64> used;
    for (int i = 0; i < m_items.size(); ++i) {
        const taxonomy::Observation *obs = m_pairs.at(i) > 0 ? observation(m_pairs.at(i)) : nullptr;
        if (!obs)
            continue;
        ++paired;
        used.insert(obs->id);
        only = *obs;
        if (hasTaxon(*obs)) {
            speciesOf.insert(obs->taxonInatId);
            if (m_items.at(i).taxonInatId != obs->taxonInatId)
                ++needSpecies;
        }
        if (hasCoordinates(*obs)) {
            observationsWithPlace.insert(obs->id);
            (m_items.at(i).hasGps() ? having : lacking) += 1;
        }
    }
    if (used.size() != 1)
        only.reset();

    m_applyHeading->setText(paired == 0 ? tr("For the paired photos: none paired yet.")
                                        : tr("For the %n paired photo(s), each from its own observation.", nullptr,
                                             paired));
    const auto setDefault = [this](QCheckBox *box, bool on) {
        if (!m_touched.contains(box))
            box->setChecked(on);
    };
    m_applySpecies->setEnabled(!speciesOf.isEmpty());
    m_applySpecies->setText(only && hasTaxon(*only) ? tr("Species: %1").arg(nameOf(*only))
                                                    : tr("Species, from each photo's observation"));
    setDefault(m_applySpecies, needSpecies > 0);
    m_applyCoordinates->setEnabled(!observationsWithPlace.isEmpty());
    m_applyCoordinates->setText(only && hasCoordinates(*only)
                                    ? tr("Coordinates: %1, %2").arg(*only->latitude, 0, 'f', 5).arg(*only->longitude, 0, 'f', 5)
                                    : tr("Coordinates, from each photo's observation"));
    setDefault(m_applyCoordinates, lacking > 0);
    m_replace->setText(tr("Also replace those already on %n photo(s)", nullptr, having));
    m_replace->setVisible(having > 0);
    m_remember->setEnabled(paired > 0);
    setDefault(m_remember, true);
    m_replace->setProperty("having", having);
    m_replace->setProperty("lacking", lacking);
    m_summary->setProperty("species", needSpecies);
    updateRename();
    updateApplyButton();
}

void InatObservationMatchDialog::updateRename()
{
    // The names there are among the paired photos' observations.
    bool anyCommon = false, anyName = false;
    std::optional<taxonomy::Observation> only;
    int firstPaired = -1;
    QSet<qint64> taxa;
    for (int i = 0; i < m_items.size(); ++i) {
        const taxonomy::Observation *obs = m_pairs.at(i) > 0 ? observation(m_pairs.at(i)) : nullptr;
        if (!obs || !hasTaxon(*obs))
            continue;
        anyName = true;
        anyCommon = anyCommon || !obs->taxonCommonName.isEmpty();
        taxa.insert(obs->taxonInatId);
        only = *obs;
        if (firstPaired < 0)
            firstPaired = i;
    }
    if (taxa.size() != 1)
        only.reset();
    const bool can = applySpecies() && anyName;
    m_rename->setEnabled(can);
    m_renameCommon->setEnabled(can && m_rename->isChecked() && anyCommon);
    m_renameScientific->setEnabled(can && m_rename->isChecked());
    m_renameCommon->setText(only && !only->taxonCommonName.isEmpty()
                                ? tr("Common name (%1)").arg(only->taxonCommonName)
                                : tr("Common name"));
    m_renameScientific->setText(only ? tr("Scientific name (%1)").arg(only->taxonName) : tr("Scientific name"));
    if (!can || !m_rename->isChecked() || firstPaired < 0) {
        m_renameExample->clear();
        return;
    }
    // The first paired photo, as it would be named.
    const Selection::Photo &p = m_items.at(firstPaired);
    const taxonomy::Observation *obs = observation(m_pairs.at(firstPaired));
    const QString base = !p.baseName.isEmpty() ? p.baseName : m_selection.sampleBaseName;
    const QString nameText = !p.baseName.isEmpty() ? p.nameText : m_selection.sampleNameText;
    if (base.isEmpty() || !obs) {
        m_renameExample->clear();
        return;
    }
    const QString suffix = !p.baseName.isEmpty() ? QFileInfo(p.path).suffix() : m_selection.sampleExtension;
    const QString ext = suffix.isEmpty() ? QString() : QLatin1Char('.') + suffix;
    const QString stem = scan::CaptureRenamer::renamedStem(base, nameText, renameName(*obs));
    m_renameExample->setText(pairedCount() > 1 ? tr("e.g. %1%2 → %3%2").arg(base, ext, stem)
                                               : tr("%1%2 → %3%2").arg(base, ext, stem));
}

QString InatObservationMatchDialog::largeUrl(const taxonomy::Observation &obs) const
{
    // iNat's photo URLs name their size: the medium one is sharper here.
    QString url = previewUrl(obs);
    return url.replace(QStringLiteral("/small."), QStringLiteral("/medium."));
}

void InatObservationMatchDialog::showDetails()
{
    const std::optional<taxonomy::Observation> chosen = currentObservation();
    m_pairButton->setEnabled(chosen.has_value());
    if (!chosen) {
        m_photo->clear();
        m_species->setText(QString());
        m_coordinates->setText(QString());
        m_link->clear();
        updateApplyButton();
        return;
    }
    const taxonomy::Observation &obs = *chosen;
    showPhoto();
    m_species->setText(hasTaxon(obs) ? tr("<b>Species:</b> %1").arg(speciesText(obs).toHtmlEscaped())
                                     : tr("<b>Species:</b> not identified"));
    m_species->setToolTip(tr("Observed %1").arg(whenText(obs)));
    QString coordinates = tr("<b>Coordinates:</b> none on this observation");
    if (hasCoordinates(obs)) {
        coordinates = tr("<b>Coordinates:</b> %1, %2").arg(*obs.latitude, 0, 'f', 5).arg(*obs.longitude, 0, 'f', 5);
        if (!obs.placeGuess.isEmpty())
            coordinates += QStringLiteral("<br>") + obs.placeGuess.toHtmlEscaped();
        // How far from the photo on view, when it has a place too.
        if (m_ownIndex < m_items.size() && m_items.at(m_ownIndex).hasGps()) {
            const Selection::Photo &p = m_items.at(m_ownIndex);
            coordinates += QStringLiteral("<br>")
                           + tr("%1 from this photo")
                                 .arg(distanceText(geo::haversineKm(*p.latitude, *p.longitude, *obs.latitude,
                                                                    *obs.longitude)));
        }
    }
    m_coordinates->setText(coordinates);
    m_link->setText(QStringLiteral("<a href=\"https://www.inaturalist.org/observations/%1\">%2</a>")
                        .arg(obs.id)
                        .arg(tr("Open observation %1 on iNaturalist").arg(obs.id)));
    updateApplyButton();
}

void InatObservationMatchDialog::showOwnPhoto()
{
    if (!m_ownPhoto || m_items.isEmpty())
        return;
    m_ownIndex = std::clamp(m_ownIndex, 0, int(m_items.size()) - 1);
    const Selection::Photo &p = m_items.at(m_ownIndex);
    QString caption = m_items.size() > 1 ? tr("%1 of %2: %3").arg(m_ownIndex + 1).arg(m_items.size()).arg(p.label)
                                         : p.label;
    if (p.taken.isValid())
        caption += QStringLiteral("\n") + QLocale().toString(p.taken.date(), QLocale::ShortFormat)
                   + QLatin1Char(' ') + p.taken.time().toString(QStringLiteral("HH:mm:ss"));
    m_ownCaption->setText(caption);
    m_ownCaption->setToolTip(p.path);
    if (!m_thumbs || p.path.isEmpty()) {
        m_ownPhoto->setText(p.path.isEmpty() ? QString() : tr("(no picture)"));
        return;
    }
    // The large one when it's made; the grid's meanwhile.
    QPixmap pm = m_thumbs->thumbnail(p.contentHash, p.path, thumb::ThumbnailCache::kPreviewPx);
    if (pm.isNull())
        pm = m_thumbs->thumbnail(p.contentHash, p.path, thumb::ThumbnailCache::kGridPx);
    if (pm.isNull()) {
        m_ownPhoto->setText(tr("loading…"));
        return;
    }
    const qreal dpr = devicePixelRatioF();
    QPixmap scaled = pm.scaled(m_ownPhoto->contentsRect().size() * dpr, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    scaled.setDevicePixelRatio(dpr);
    m_ownPhoto->setPixmap(scaled);
}

void InatObservationMatchDialog::resizeEvent(QResizeEvent *event)
{
    QDialog::resizeEvent(event);
    showOwnPhoto();
}

void InatObservationMatchDialog::showPhoto()
{
    const std::optional<taxonomy::Observation> chosen = currentObservation();
    if (!chosen)
        return;
    // The medium size when it's here, the small one meanwhile.
    QPixmap pm = m_photos.photo(largeUrl(*chosen));
    if (pm.isNull())
        pm = m_photos.photo(previewUrl(*chosen));
    if (pm.isNull())
        m_photo->setText(previewUrl(*chosen).isEmpty() ? tr("(no photo)") : tr("loading…"));
    else
        m_photo->setPixmap(pm.scaled(m_photo->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
}

void InatObservationMatchDialog::updateApplyButton()
{
    m_replace->setEnabled(applyCoordinates());
    m_unpairButton->setEnabled(!m_photoList->selectedItems().isEmpty());
    m_autoButton->setEnabled(!m_byHand.isEmpty());

    // What Apply will do.
    const int paired = pairedCount();
    QStringList parts;
    if (applySpecies()) {
        const int n = m_summary->property("species").toInt();
        if (n > 0)
            parts << tr("set the species of %n", nullptr, n);
    }
    if (renameFiles())
        parts << tr("rename the files");
    if (applyCoordinates()) {
        const int n = m_replace->property("lacking").toInt()
                      + (m_replace->isChecked() ? m_replace->property("having").toInt() : 0);
        if (n > 0)
            parts << tr("add coordinates to %n", nullptr, n);
    }
    if (rememberObservation() && paired > 0)
        parts << tr("link %n to their observation", nullptr, paired);
    m_summary->setText(parts.isEmpty() ? QString() : tr("Apply will %1.").arg(parts.join(QStringLiteral(", "))));
    m_buttons->button(QDialogButtonBox::Ok)->setEnabled(
        m_searched && paired > 0 && (applyCoordinates() || applySpecies() || rememberObservation()));
}

void InatObservationMatchDialog::onPhotoReady(const QString &url)
{
    for (int i = 0; i < m_observations.size(); ++i) {
        if (previewUrl(m_observations.at(i)) == url) {
            refreshCandidateItems();
            break;
        }
    }
    if (const auto chosen = currentObservation(); chosen && (url == largeUrl(*chosen) || url == previewUrl(*chosen)))
        showPhoto();
}

void InatObservationMatchDialog::observationChanged()
{
    showDetails();
    // Its photos stand out, without changing which are selected.
    const std::optional<taxonomy::Observation> current = currentObservation();
    for (int i = 0; i < m_photoList->count(); ++i) {
        QColor shade;
        if (current && m_pairs.value(i) == current->id) {
            shade = colourOf(current->id);
            shade.setAlpha(60);
        }
        m_photoList->item(i)->setBackground(shade.isValid() ? QBrush(shade) : QBrush());
    }
    if (!m_syncing && current) {
        // The first of its photos on view, to compare.
        for (int i = 0; i < m_pairs.size(); ++i) {
            if (m_pairs.at(i) == current->id) {
                m_ownIndex = i;
                showOwnPhoto();
                break;
            }
        }
    }
}

} // namespace pl
