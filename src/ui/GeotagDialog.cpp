#include "ui/GeotagDialog.h"

#include "app/Application.h"
#include "db/Database.h"
#include "geo/GpxTrack.h"
#include "geo/LocalityStore.h"
#include "net/GeocodeClient.h"
#include "settings/Settings.h"
#include "thumb/ThumbnailCache.h"
#include "ui/LocationPickerMap.h"
#include "ui/Theme.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QRegularExpression>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace pl {

namespace {

enum PhotoRole { DetailRole = Qt::UserRole + 1, ChipRole, ChipToneRole };

// A photo: its thumbnail, its name over when it was taken (muted), and a
// chip at the right saying where it is (or will be).
class PhotoRowDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    static constexpr int kThumb = 44;

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        QStyleOptionViewItem opt = option;
        initStyleOption(&opt, index);
        const QString name = opt.text;
        const QIcon icon = opt.icon;
        opt.text.clear();
        opt.icon = QIcon();
        QStyle *style = opt.widget ? opt.widget->style() : QApplication::style();
        style->drawControl(QStyle::CE_ItemViewItem, &opt, painter, opt.widget);

        const ThemeColors &t = currentThemeColors();
        const bool selected = opt.state & QStyle::State_Selected;
        const QRect r = opt.rect.adjusted(6, 4, -8, -4);
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        const QRect thumb(r.left(), r.top() + (r.height() - kThumb) / 2, kThumb, kThumb);
        if (!icon.isNull())
            icon.paint(painter, thumb, Qt::AlignCenter);
        else
            painter->fillRect(thumb, t.borderSubtle);

        const QFontMetrics fm(opt.font);
        const int line = fm.height();
        const int textLeft = thumb.right() + 10;
        const QString chip = index.data(ChipRole).toString();
        const QString toneName = index.data(ChipToneRole).toString();
        const QColor tone = toneName == QLatin1String("ok")       ? t.statusOk
                            : toneName == QLatin1String("accent") ? t.accent
                                                                  : t.textMuted;
        const int chipW = chip.isEmpty() ? 0 : fm.horizontalAdvance(chip) + 14;
        const int top = r.top() + (r.height() - 2 * line - 2) / 2;
        if (chipW) {
            const QRect chipRect(r.right() - chipW + 1, top, chipW, line + 2);
            QColor fill = tone;
            fill.setAlpha(36);
            painter->setPen(QPen(tone, 1));
            painter->setBrush(fill);
            painter->drawRoundedRect(QRectF(chipRect).adjusted(0.5, 0.5, -0.5, -0.5), chipRect.height() / 2.0,
                                     chipRect.height() / 2.0);
            painter->setPen(selected ? opt.palette.color(QPalette::HighlightedText) : tone);
            painter->drawText(chipRect, Qt::AlignCenter, chip);
        }
        const QColor text = selected ? opt.palette.color(QPalette::HighlightedText) : t.textPrimary;
        const QColor muted = selected ? opt.palette.color(QPalette::HighlightedText) : t.textMuted;
        painter->setPen(text);
        const QRect nameRect(textLeft, top, r.right() - textLeft - chipW - 8, line + 2);
        painter->drawText(nameRect, Qt::AlignLeft | Qt::AlignVCenter, fm.elidedText(name, Qt::ElideMiddle, nameRect.width()));
        painter->setPen(muted);
        const QRect second(textLeft, top + line + 2, r.right() - textLeft, line);
        painter->drawText(second, Qt::AlignLeft | Qt::AlignVCenter,
                          fm.elidedText(index.data(DetailRole).toString(), Qt::ElideRight, second.width()));
        painter->restore();
    }

    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &) const override
    {
        return {200, std::max(kThumb + 8, option.fontMetrics.height() * 2 + 12)};
    }
};

QString coordinates(double lat, double lon, int decimals = 2)
{
    return QStringLiteral("%1, %2").arg(lat, 0, 'f', decimals).arg(lon, 0, 'f', decimals);
}

} // namespace

GeotagDialog::GeotagDialog(Application &app, const QList<Photo> &photos, const QList<Clue> &clues,
                           QWidget *parent)
    : QDialog(parent), m_app(app), m_photos(photos)
{
    setWindowTitle(tr("Set Location on Map"));

    // Left: the photo on show, over a row for each photo being placed.
    m_ownPhoto = new QLabel(this);
    m_ownPhoto->setObjectName(QStringLiteral("geotagPreview"));
    m_ownPhoto->setAlignment(Qt::AlignCenter);
    m_ownPhoto->setMinimumSize(280, 190);
    m_ownPhoto->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    m_ownCaption = new QLabel(this);
    m_ownCaption->setObjectName(QStringLiteral("geotagCaption"));
    m_ownCaption->setAlignment(Qt::AlignCenter);
    m_ownCaption->setWordWrap(true);
    m_photoList = new QListWidget(this);
    m_photoList->setObjectName(QStringLiteral("geotagPhotos"));
    m_photoList->setItemDelegate(new PhotoRowDelegate(m_photoList));
    m_photoList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_photoList->setToolTip(tr("The photos getting this location. Click one to see it, and where it is now "
                               "(\u2190 and \u2192 step through them)."));
    for (int i = 0; i < m_photos.size(); ++i)
        new QListWidgetItem(m_photos.at(i).label, m_photoList);
    connect(m_photoList, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row < 0 || row == m_ownIndex)
            return;
        m_ownIndex = row;
        showOwnPhoto();
        showOwnLocation(true);
    });
    connect(&m_app.thumbnails(), &thumb::ThumbnailCache::ready, this, [this] {
        showOwnPhoto();
        fillPhotoRows();
    });
    auto *left = new QVBoxLayout;
    left->addWidget(m_ownPhoto, 1);
    left->addWidget(m_ownCaption);
    left->addWidget(m_photoList, 1);

    // Right: finding the spot.
    m_search = new QLineEdit(this);
    m_search->setObjectName(QStringLiteral("geotagSearch"));
    m_search->setPlaceholderText(tr("Search for a place, or paste coordinates: Poona Lake, Queensland \u00B7 "
                                    "-25.954, 153.105"));
    m_search->setToolTip(tr("Press Enter to search, then pick a place from the list. Coordinates (latitude, "
                            "longitude, as Google Maps and OpenStreetMap copy them) put the pin there."));
    m_search->setClearButtonEnabled(true);
    m_search->installEventFilter(this);
    connect(m_search, &QLineEdit::returnPressed, this, &GeotagDialog::search);
    connect(m_search, &QLineEdit::textEdited, this, [this](const QString &text) {
        m_suggestions->hide();
        if (const std::optional<QPointF> at = parseCoordinates(text))
            showStatus(tr("Press Enter to put the pin at %1.").arg(coordinates(at->x(), at->y(), 5)));
    });
    m_suggestions = new QListWidget(this);
    m_suggestions->setObjectName(QStringLiteral("geotagSuggestions"));
    m_suggestions->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_suggestions->setMaximumHeight(fontMetrics().height() * 6 + 12);
    m_suggestions->installEventFilter(this);
    m_suggestions->hide();
    connect(m_suggestions, &QListWidget::itemClicked, this,
            [this](QListWidgetItem *item) { pickSuggestion(m_suggestions->row(item)); });
    connect(m_suggestions, &QListWidget::itemActivated, this,
            [this](QListWidgetItem *item) { pickSuggestion(m_suggestions->row(item)); });

    m_map = new LocationPickerMap(m_app.tileCache(), m_app.satelliteTileCache(), this);
    m_map->setSatellite(m_app.settings().mapSatellite());
    connect(m_map, &LocationPickerMap::pinMoved, this, &GeotagDialog::pinMoved);
    connect(m_map, &LocationPickerMap::satelliteChanged, this,
            [this](bool on) { m_app.settings().setMapSatellite(on); });

    m_place = new QLabel(this);
    m_place->setObjectName(QStringLiteral("dialogMessage"));
    m_place->setWordWrap(true);
    showStatus(tr("Click the map where the photos were taken; drag to move around, and the wheel zooms."));
    m_placeTimer = new QTimer(this);
    m_placeTimer->setSingleShot(true);
    m_placeTimer->setInterval(800);
    connect(m_placeTimer, &QTimer::timeout, this, &GeotagDialog::lookUpPlace);

    int located = 0;
    bool anyRaw = false;
    for (const Photo &p : m_photos) {
        located += p.latitude && p.longitude ? 1 : 0;
        anyRaw = anyRaw || p.isRaw;
    }
    m_replace = new QCheckBox(tr("Replace the location %n photo(s) already have", nullptr, located), this);
    m_replace->setChecked(true);
    m_replace->setVisible(located > 0);
    connect(m_replace, &QCheckBox::toggled, this, &GeotagDialog::fillPhotoRows);
    using RawMode = geo::GeotagWriter::RawMode;
    m_rawMode = new QComboBox(this);
    m_rawMode->addItem(tr("In an .xmp sidecar file only"), int(RawMode::Sidecar));
    m_rawMode->addItem(tr("In an .xmp sidecar and inside the RAW"), int(RawMode::SidecarAndRaw));
    m_rawMode->addItem(tr("Inside the RAW only (no .xmp file)"), int(RawMode::RawOnly));
    m_rawMode->setToolTip(tr("Where a RAW photo's location is saved. Inside the RAW works for NEF, "
                             "CR2, ARW, DNG, ORF, PEF and RW2 (not CR3 or RAF), through a copy that "
                             "replaces the original only once it reads back intact.\n\n"
                             "Inside the RAW only: no new .xmp file is made. One the photo already "
                             "has is updated only if it already holds a location, so it can't "
                             "contradict the RAW."));
    m_rawMode->setCurrentIndex(m_rawMode->findData(int(
        geo::GeotagWriter::rawMode(m_app.settings().geotagWriteIntoRaw(), m_app.settings().geotagRawSidecar()))));
    m_rawRow = new QWidget(this);
    auto *rawLayout = new QHBoxLayout(m_rawRow);
    rawLayout->setContentsMargins(0, 0, 0, 0);
    rawLayout->addWidget(new QLabel(tr("Save a RAW's location:"), m_rawRow));
    rawLayout->addWidget(m_rawMode, 1);
    m_rawRow->setVisible(anyRaw);

    m_buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    m_buttons->button(QDialogButtonBox::Ok)
        ->setText(tr("Set Location for %n Photo(s)", nullptr, int(m_photos.size())));
    connect(m_buttons, &QDialogButtonBox::accepted, this, &GeotagDialog::accept);
    connect(m_buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *right = new QVBoxLayout;
    right->addWidget(m_search);
    right->addWidget(m_suggestions);
    right->addWidget(m_map, 1);
    right->addWidget(m_place);

    auto *columns = new QHBoxLayout;
    columns->addLayout(left, 2);
    columns->addLayout(right, 5);
    auto *choices = new QVBoxLayout;
    choices->setSpacing(2);
    choices->addWidget(m_replace);
    choices->addWidget(m_rawRow);
    auto *foot = new QHBoxLayout;
    foot->addLayout(choices, 1);
    foot->addWidget(m_buttons, 0, Qt::AlignBottom);
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(columns, 1);
    layout->addLayout(foot);
    resize(1180, 760);
    m_photoList->setCurrentRow(0);
    m_photoList->setVisible(m_photos.size() > 1);

    // The dots: these photos' own locations, and the clues.
    QList<LocationPickerMap::Dot> dots;
    for (const Photo &p : m_photos) {
        if (p.latitude && p.longitude)
            dots << LocationPickerMap::Dot{*p.latitude, *p.longitude, p.label, true};
    }
    for (const Clue &c : clues) {
        const QString when = c.taken.isValid() ? QLocale().toString(c.taken, QLocale::ShortFormat) : QString();
        dots << LocationPickerMap::Dot{c.latitude, c.longitude,
                                       when.isEmpty() ? c.label : c.label + QStringLiteral(" · ") + when, false};
    }
    m_map->setDots(dots);

    // Where to start: the photo's own location; else the clue taken nearest
    // in time to it; else where the map was last left.
    const Photo &first = m_photos.value(0);
    if (first.latitude && first.longitude) {
        m_map->centreOn(*first.latitude, *first.longitude, 15);
        showOwnLocation(false);
    } else if (!clues.isEmpty()) {
        const Clue *nearest = &clues.first();
        if (first.taken.isValid()) {
            for (const Clue &c : clues) {
                if (c.taken.isValid()
                    && (!nearest->taken.isValid()
                        || std::abs(c.taken.secsTo(first.taken)) < std::abs(nearest->taken.secsTo(first.taken))))
                    nearest = &c;
            }
        }
        m_map->centreOn(nearest->latitude, nearest->longitude, 14);
        if (nearest->taken.isValid() && first.taken.isValid())
            showStatus(tr("The grey dots are other photos with a location; the map is on the one "
                          "taken nearest in time (%1). Double-click a dot to use it, or click the map.")
                           .arg(nearest->label));
    } else if (const QPointF last = m_app.settings().geotagLastLocation(); !last.isNull()) {
        m_map->centreOn(last.y(), last.x(), m_app.settings().geotagLastZoom());
    }

    showOwnPhoto();
    fillPhotoRows();
    updateOk();
}

void GeotagDialog::setTrack(const geo::GpxTrack &track, int offsetSeconds)
{
    if (track.isEmpty())
        return;
    QList<QList<LocationPickerMap::TrackVertex>> segments;
    for (const QList<geo::TrackPoint> &s : track.segments()) {
        QList<LocationPickerMap::TrackVertex> line;
        line.reserve(s.size());
        for (const geo::TrackPoint &p : s) {
            // As the camera's clock read it, so it compares with the photos' times.
            const QDateTime time = p.time.isValid() ? p.time.toLocalTime().addSecs(-offsetSeconds) : QDateTime();
            line << LocationPickerMap::TrackVertex{p.latitude, p.longitude, time};
        }
        segments << line;
    }
    m_map->setTrack(segments);

    // A ring where each photo's time falls on the track.
    QList<LocationPickerMap::Dot> dots = m_map->dots();
    std::optional<geo::GpxTrack::Match> firstMatch;
    m_trackSpots.fill(std::nullopt, m_photos.size());
    for (int i = 0; i < m_photos.size(); ++i) {
        const Photo &p = m_photos.at(i);
        if (!p.taken.isValid())
            continue;
        const std::optional<geo::GpxTrack::Match> match = track.positionAt(p.taken.addSecs(offsetSeconds).toUTC());
        if (!match)
            continue;
        if (i == 0)
            firstMatch = match;
        m_trackSpots[i] = QPointF(match->latitude, match->longitude);
        LocationPickerMap::Dot dot;
        dot.latitude = match->latitude;
        dot.longitude = match->longitude;
        dot.label = tr("%1: where the GPS track was when it was taken (%2)")
                        .arg(p.label, QLocale().toString(p.taken.time(), QStringLiteral("HH:mm:ss")));
        dot.selected = true;
        dot.ring = true;
        dots << dot;
    }
    m_map->setDots(dots);

    // A photo that has no location yet starts on the track; the pin still
    // waits for a click.
    if (m_map->hasPin())
        return;
    if (firstMatch) {
        m_map->centreOn(firstMatch->latitude, firstMatch->longitude, 16);
        showStatus(tr("The line is your GPS track; the ring is where this photo's time falls on it. "
                      "Double-click the ring to put the pin there, or click anywhere on the map."));
    } else {
        const QRectF box = track.bounds();
        m_map->fitTo(box.top(), box.left(), box.bottom(), box.right());
        showStatus(tr("The line is your GPS track. None of it was recorded within 5 minutes of this "
                      "photo's time, so click the map where it was taken."));
    }
}

std::optional<QPointF> GeotagDialog::parseCoordinates(const QString &text)
{
    // Two numbers, each optionally followed by its hemisphere letter.
    static const QRegularExpression pair(QStringLiteral(
        "^\\s*(-?\\d+(?:\\.\\d+)?)\\s*°?\\s*([NSns])?\\s*[,;\\s]\\s*(-?\\d+(?:\\.\\d+)?)\\s*°?\\s*([EWew])?\\s*$"));
    const QRegularExpressionMatch m = pair.match(text);
    if (!m.hasMatch())
        return std::nullopt;
    double lat = m.captured(1).toDouble();
    double lon = m.captured(3).toDouble();
    if (m.captured(2).compare(QLatin1String("S"), Qt::CaseInsensitive) == 0)
        lat = -std::abs(lat);
    if (m.captured(4).compare(QLatin1String("W"), Qt::CaseInsensitive) == 0)
        lon = -std::abs(lon);
    if (std::abs(lat) > 90 || std::abs(lon) > 180)
        return std::nullopt;
    return QPointF(lat, lon);
}

double GeotagDialog::latitude() const
{
    return m_map->pinLatitude();
}

double GeotagDialog::longitude() const
{
    return m_map->pinLongitude();
}

bool GeotagDialog::replaceExisting() const
{
    // isVisibleTo, not isVisible: these are asked after exec(), once the
    // dialog is hidden and isVisible() is false for everything in it.
    return m_replace->isVisibleTo(this) ? m_replace->isChecked() : true;
}

geo::GeotagWriter::RawMode GeotagDialog::rawMode() const
{
    return geo::GeotagWriter::RawMode(m_rawMode->currentData().toInt());
}

void GeotagDialog::accept()
{
    if (!m_map->hasPin() || !m_userPlaced)
        return;
    m_app.settings().setGeotagLastView(latitude(), longitude(), m_map->zoom());
    if (m_rawRow->isVisibleTo(this)) {
        const auto mode = rawMode();
        m_app.settings().setGeotagWriteIntoRaw(mode != geo::GeotagWriter::RawMode::Sidecar);
        if (mode != geo::GeotagWriter::RawMode::Sidecar)
            m_app.settings().setGeotagRawSidecar(mode == geo::GeotagWriter::RawMode::SidecarAndRaw);
    }
    QDialog::accept();
}

void GeotagDialog::keyPressEvent(QKeyEvent *event)
{
    // The box has already acted on it (returnPressed); don't let the dialog
    // take it as its default button too.
    const bool enter = event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter;
    QWidget *focus = focusWidget();
    if (enter && (focus == m_search || focus == m_suggestions)) {
        event->accept();
        return;
    }
    // Left and Right step through the photos, except while typing.
    if ((event->key() == Qt::Key_Left || event->key() == Qt::Key_Right) && !qobject_cast<QLineEdit *>(focus)
        && event->modifiers() == Qt::NoModifier) {
        step(event->key() == Qt::Key_Left ? -1 : 1);
        event->accept();
        return;
    }
    QDialog::keyPressEvent(event);
}

bool GeotagDialog::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::KeyPress) {
        auto *key = static_cast<QKeyEvent *>(event);
        // Down from the box into the places found; Up from the first back.
        if (watched == m_search && key->key() == Qt::Key_Down && m_suggestions->isVisible()
            && m_suggestions->count() > 0) {
            m_suggestions->setFocus();
            if (m_suggestions->currentRow() < 0)
                m_suggestions->setCurrentRow(0);
            return true;
        }
        if (watched == m_suggestions && key->key() == Qt::Key_Up && m_suggestions->currentRow() <= 0) {
            m_search->setFocus();
            return true;
        }
        if (watched == m_suggestions && (key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter)) {
            pickSuggestion(m_suggestions->currentRow());
            return true;
        }
        if (watched == m_suggestions && key->key() == Qt::Key_Escape) {
            m_suggestions->hide();
            m_search->setFocus();
            return true;
        }
    }
    return QDialog::eventFilter(watched, event);
}

void GeotagDialog::step(int delta)
{
    const int row = std::clamp(m_ownIndex + delta, 0, int(m_photos.size()) - 1);
    if (row != m_ownIndex)
        m_photoList->setCurrentRow(row);   // shows it (currentRowChanged)
}

void GeotagDialog::pickSuggestion(int row)
{
    QListWidgetItem *item = m_suggestions->item(row);
    if (!item)
        return;
    const QPointF at = item->data(Qt::UserRole).toPointF();
    m_suggestions->hide();
    m_search->setText(item->text());
    m_map->centreOn(at.x(), at.y(), 14);
    m_map->setPin(at.x(), at.y());
    pinMoved(at.x(), at.y());
    m_map->setFocus();
}

void GeotagDialog::showStatus(const QString &text, const QString &tone)
{
    m_place->setProperty("tone", tone);
    m_place->style()->unpolish(m_place);
    m_place->style()->polish(m_place);
    m_place->setText(text);
}

void GeotagDialog::fillPhotoRows()
{
    thumb::ThumbnailCache &thumbs = m_app.thumbnails();
    const bool replace = replaceExisting();
    for (int i = 0; i < m_photos.size() && i < m_photoList->count(); ++i) {
        const Photo &p = m_photos.at(i);
        QListWidgetItem *item = m_photoList->item(i);
        const bool located = p.latitude && p.longitude;
        QString chip, tone;
        if (m_userPlaced && (!located || replace)) {
            chip = tr("Will be set");
            tone = QStringLiteral("ok");
        } else if (located) {
            chip = coordinates(*p.latitude, *p.longitude);
            tone = QStringLiteral("accent");
        } else {
            chip = tr("No location");
            tone = QStringLiteral("muted");
        }
        item->setData(ChipRole, chip);
        item->setData(ChipToneRole, tone);
        item->setData(DetailRole, p.taken.isValid() ? QLocale().toString(p.taken, QLocale::ShortFormat)
                                                    : tr("No date"));
        item->setToolTip(located ? tr("%1\nNow at %2").arg(p.label, coordinates(*p.latitude, *p.longitude, 5))
                                 : tr("%1\nNo location yet").arg(p.label));
        if (item->icon().isNull() && !(p.path.isEmpty() && p.contentHash.isEmpty())) {
            const QPixmap pm = thumbs.thumbnail(p.contentHash, p.path, thumb::ThumbnailCache::kGridPx);
            if (!pm.isNull())
                item->setIcon(QIcon(pm));
        }
    }
}

void GeotagDialog::resizeEvent(QResizeEvent *event)
{
    QDialog::resizeEvent(event);
    showOwnPhoto();
}

void GeotagDialog::showOwnPhoto()
{
    if (m_photos.isEmpty())
        return;
    const Photo &p = m_photos.at(m_ownIndex);
    QString caption = m_photos.size() > 1
                          ? tr("%1 of %2: %3").arg(m_ownIndex + 1).arg(m_photos.size()).arg(p.label)
                          : p.label;
    if (m_photos.size() == 1) {   // no rows to say it
        if (p.taken.isValid())
            caption += QStringLiteral("\n") + QLocale().toString(p.taken, QLocale::ShortFormat);
        caption += QStringLiteral("\n")
                   + (p.latitude && p.longitude ? tr("Now at %1").arg(coordinates(*p.latitude, *p.longitude, 5))
                                                : tr("No location yet"));
    }
    m_ownCaption->setText(caption);
    thumb::ThumbnailCache &thumbs = m_app.thumbnails();
    QPixmap pm = thumbs.thumbnail(p.contentHash, p.path, thumb::ThumbnailCache::kPreviewPx);
    if (pm.isNull())
        pm = thumbs.thumbnail(p.contentHash, p.path, thumb::ThumbnailCache::kGridPx);
    if (pm.isNull()) {
        m_ownPhoto->setText(tr("loading…"));
        return;
    }
    const qreal dpr = devicePixelRatioF();
    QPixmap scaled = pm.scaled(m_ownPhoto->contentsRect().size() * dpr, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    scaled.setDevicePixelRatio(dpr);
    m_ownPhoto->setPixmap(scaled);
}

void GeotagDialog::showOwnLocation(bool stepped)
{
    if (m_userPlaced || m_photos.isEmpty())
        return;   // the pin is the user's choice now
    const Photo &p = m_photos.at(m_ownIndex);
    if (p.latitude && p.longitude) {
        m_map->setPin(*p.latitude, *p.longitude);
        m_map->centreOn(*p.latitude, *p.longitude);
        showStatus(tr("Finding the place…"));
        m_placeTimer->start();
    } else if (stepped) {
        m_map->clearPin();
        m_placeTimer->stop();
        ++m_placeRequest;   // an answer still on its way is for another photo
        const std::optional<QPointF> spot = m_trackSpots.value(m_ownIndex);
        if (spot)
            m_map->centreOn(spot->x(), spot->y());
        showStatus(spot ? tr("This photo has no location yet. The ring is where its time falls on your GPS "
                             "track: double-click it to put the pin there, or click anywhere on the map.")
                        : tr("This photo has no location yet. Click the map where it was taken."));
    }
    updateOk();
}

void GeotagDialog::pinMoved(double latitude, double longitude)
{
    m_userPlaced = true;
    showStatus(tr("Pin at %1. Finding the place…").arg(coordinates(latitude, longitude, 5)));
    m_placeTimer->start();   // once the pin settles: OpenStreetMap allows one lookup a second
    fillPhotoRows();
    updateOk();
}

void GeotagDialog::lookUpPlace()
{
    if (!m_map->hasPin())
        return;
    const double lat = latitude(), lon = longitude();
    const int request = ++m_placeRequest;
    const QString at = coordinates(lat, lon, 5);
    auto show = [this, at](const QString &place) {
        if (place.isEmpty())
            showStatus(tr("%1: no place name here \u2014 the photos will be named with just the date.").arg(at),
                       QStringLiteral("warn"));
        else
            showStatus(tr("Place: %1 (%2)").arg(place, at), QStringLiteral("ok"));
    };
    geo::LocalityStore store(m_app.database().connectionName());
    if (const std::optional<QString> cached = store.lookup(lat, lon)) {
        show(*cached);
        return;
    }
    QPointer<GeotagDialog> self(this);
    m_app.geocoder().reverseGeocode(lat, lon, [self, request, lat, lon, show](net::Outcome<QString> out) {
        if (!self || request != self->m_placeRequest)
            return;
        if (!out.ok()) {
            self->showStatus(tr("The place couldn't be looked up (%1).").arg(out.error), QStringLiteral("error"));
            return;
        }
        geo::LocalityStore(self->m_app.database().connectionName()).upsertLocality(lat, lon, out.value);
        show(out.value);
    });
}

void GeotagDialog::search()
{
    const QString query = m_search->text().trimmed();
    if (query.isEmpty())
        return;
    // Coordinates: the pin goes there.
    if (const std::optional<QPointF> at = parseCoordinates(query)) {
        m_suggestions->hide();
        m_map->centreOn(at->x(), at->y(), std::max(m_map->zoom(), 14));
        m_map->setPin(at->x(), at->y());
        pinMoved(at->x(), at->y());
        return;
    }
    // Two numbers that aren't a place on Earth.
    static const QRegularExpression numbers(QStringLiteral("^\\s*-?\\d+(\\.\\d+)?\\s*[,;\\s]\\s*-?\\d+(\\.\\d+)?\\s*$"));
    if (numbers.match(query).hasMatch()) {
        showStatus(tr("That isn't a latitude, longitude pair: latitude goes from -90 to 90, longitude from "
                      "-180 to 180."),
                   QStringLiteral("error"));
        return;
    }
    showStatus(tr("Searching for \u201c%1\u201d…").arg(query));
    QPointer<GeotagDialog> self(this);
    m_app.geocoder().search(query, [self, query](net::Outcome<QList<net::geocode::Place>> out) {
        if (!self || self->m_search->text().trimmed() != query)
            return;   // typed on since
        self->m_suggestions->clear();
        if (!out.ok()) {
            self->m_suggestions->hide();
            self->showStatus(tr("The search failed (%1).").arg(out.error), QStringLiteral("error"));
            return;
        }
        if (out.value.isEmpty()) {
            self->m_suggestions->hide();
            self->showStatus(tr("Nothing found for \u201c%1\u201d. Try a nearby town, or add the state.").arg(query),
                             QStringLiteral("warn"));
            return;
        }
        for (const net::geocode::Place &p : out.value) {
            auto *item = new QListWidgetItem(p.name, self->m_suggestions);
            item->setData(Qt::UserRole, QPointF(p.latitude, p.longitude));
            item->setToolTip(p.name);
        }
        self->m_suggestions->setCurrentRow(0);
        self->m_suggestions->show();
        self->showStatus(tr("%n place(s) found: pick one (Down, then Enter), or click it.", nullptr,
                            int(out.value.size())));
    });
}

void GeotagDialog::updateOk()
{
    // Only a pin the user placed is written: one that's just showing where the
    // photo in view already is would otherwise go onto every photo selected.
    QPushButton *ok = m_buttons->button(QDialogButtonBox::Ok);
    ok->setEnabled(m_map->hasPin() && m_userPlaced && !m_photos.isEmpty());
    ok->setToolTip(ok->isEnabled() ? QString()
                                   : tr("Put the pin where the photos were taken first: click the map, or "
                                        "double-click a dot or ring."));
}

} // namespace pl
