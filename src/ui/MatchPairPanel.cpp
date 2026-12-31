#include "ui/MatchPairPanel.h"

#include "geo/Distance.h"
#include "net/PhotoCache.h"
#include "thumb/ThumbnailCache.h"
#include "ui/MatchRowDelegate.h"
#include "ui/Theme.h"

#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QLocale>
#include <QPainter>
#include <QPushButton>
#include <QSignalBlocker>
#include <QVBoxLayout>

namespace pl {

namespace Matcher = inat::ObservationMatcher;

// A picture as large as there's room for.
class ScaledPicture : public QWidget
{
public:
    explicit ScaledPicture(QWidget *parent) : QWidget(parent)
    {
        setMinimumSize(140, 84);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    }
    void set(const QPixmap &picture, const QString &text)
    {
        m_picture = picture;
        m_text = text;
        update();
    }
    QSize sizeHint() const override { return {360, 270}; }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        const ThemeColors &t = currentThemeColors();
        if (m_picture.isNull()) {
            p.setPen(Qt::NoPen);
            p.setBrush(t.placeholder);
            p.drawRoundedRect(rect(), t.radiusSmall, t.radiusSmall);
            p.setPen(t.textMuted);
            p.drawText(rect(), Qt::AlignCenter | Qt::TextWordWrap, m_text);
            return;
        }
        const qreal dpr = devicePixelRatioF();
        QPixmap pm = m_picture.scaled(size() * dpr, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        pm.setDevicePixelRatio(dpr);
        const QSizeF s = pm.deviceIndependentSize();
        p.drawPixmap(QPointF((width() - s.width()) / 2, (height() - s.height()) / 2), pm);
    }

private:
    QPixmap m_picture;
    QString m_text;
};

namespace {

constexpr int kStripPx = 60;
constexpr int kLargeEdge = 900;

QString smallUrl(const taxonomy::Observation &obs)
{
    return obs.photos.isEmpty() ? QString() : obs.photos.first().previewUrl;
}

QString largeUrl(const taxonomy::Observation &obs)
{
    // iNat's photo URLs name their size.
    QString url = smallUrl(obs);
    url.replace(QStringLiteral("/small."), QStringLiteral("/large.")).replace(QStringLiteral("/square."), QStringLiteral("/large."));
    return net::PhotoCache::atEdge(url, kLargeEdge);
}

QString distanceText(double km)
{
    return km < 1.0 ? QObject::tr("%1 m apart").arg(qRound(km * 1000.0)) : QObject::tr("%1 km apart").arg(km, 0, 'f', 1);
}

void colour(QLabel *label, const QColor &c)
{
    QPalette pal = label->palette();
    pal.setColor(QPalette::WindowText, c);
    label->setPalette(pal);
    label->setStyleSheet(QStringLiteral("color: %1;").arg(c.name()));   // over the theme's own
}

} // namespace

QString MatchPairPanel::dateText(const QDate &date)
{
    return date.isValid() ? QLocale().toString(date, QStringLiteral("ddd d MMM yyyy")) : QString();
}

QString MatchPairPanel::timeText(const QDateTime &time)
{
    return time.isValid() ? time.time().toString(QStringLiteral("HH:mm:ss")) : QString();
}

MatchPairPanel::MatchPairPanel(net::PhotoCache &photos, thumb::ThumbnailCache *thumbs, QWidget *parent)
    : QWidget(parent), m_photos(photos), m_thumbs(thumbs)
{
    const auto label = [this](const char *name, Qt::Alignment align) {
        auto *l = new QLabel(this);
        l->setObjectName(QLatin1String(name));
        l->setAlignment(align);
        return l;
    };
    m_photoDate = label("matchPhotoDate", Qt::AlignCenter);
    m_photoTime = label("matchPhotoTime", Qt::AlignCenter);
    m_photoNote = label("matchPhotoNote", Qt::AlignCenter);
    m_gap = label("matchGap", Qt::AlignCenter);
    m_place = label("matchDistance", Qt::AlignCenter);
    m_obsDate = label("matchObservationDate", Qt::AlignCenter);
    m_obsTime = label("matchObservationTime", Qt::AlignCenter);
    m_obsNote = label("matchObservationNote", Qt::AlignCenter);
    m_photoName = label("matchPhotoName", Qt::AlignCenter);
    m_obsName = label("matchObservationName", Qt::AlignCenter);
    m_photoName->setWordWrap(true);
    m_obsName->setWordWrap(true);
    for (QLabel *l : {m_photoDate, m_photoTime, m_obsDate, m_obsTime, m_obsName})
        l->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_photoPicture = new ScaledPicture(this);
    m_obsPicture = new ScaledPicture(this);

    // The times on one line, whatever else is above or below them.
    auto *grid = new QGridLayout;
    grid->setHorizontalSpacing(12);
    grid->setVerticalSpacing(1);
    grid->addWidget(m_photoDate, 0, 0);
    grid->addWidget(m_obsDate, 0, 2);
    grid->addWidget(m_photoTime, 1, 0);
    grid->addWidget(m_gap, 1, 1);
    grid->addWidget(m_obsTime, 1, 2);
    grid->addWidget(m_photoNote, 2, 0);
    grid->addWidget(m_place, 2, 1);
    grid->addWidget(m_obsNote, 2, 2);
    grid->addWidget(m_photoPicture, 3, 0);   // each under its own time
    grid->addWidget(m_obsPicture, 3, 2);
    grid->addWidget(m_photoName, 4, 0);
    grid->addWidget(m_obsName, 4, 2);
    grid->setColumnStretch(0, 1);
    grid->setColumnStretch(2, 1);
    grid->setColumnMinimumWidth(1, 130);   // so the pictures don't move with the words between
    grid->setRowStretch(3, 1);

    m_nearbyLabel = new QLabel(this);
    m_nearby = new QListWidget(this);
    m_nearby->setObjectName(QStringLiteral("matchNearby"));
    m_nearby->setViewMode(QListView::IconMode);
    m_nearby->setFlow(QListView::LeftToRight);
    m_nearby->setWrapping(false);
    m_nearby->setMovement(QListView::Static);
    m_nearby->setIconSize(QSize(kStripPx + 20, kStripPx));
    m_nearby->setUniformItemSizes(true);
    m_nearby->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_nearby->setTextElideMode(Qt::ElideRight);
    connect(m_nearby, &QListWidget::currentRowChanged, this, [this](int row) {
        if (m_syncing || row < 0)
            return;
        refresh();
        emit observationShown();
    });
    connect(m_nearby, &QListWidget::itemDoubleClicked, this, [this] { emit useRequested(); });

    m_use = new QPushButton(this);
    m_use->setObjectName(QStringLiteral("matchUse"));
    m_use->setDefault(true);
    m_use->setToolTip(tr("This observation is of the photo (Enter)"));
    connect(m_use, &QPushButton::clicked, this, &MatchPairPanel::useRequested);
    m_noMatch = new QPushButton(tr("No Match"), this);
    m_noMatch->setObjectName(QStringLiteral("matchNone"));
    m_noMatch->setAutoDefault(false);
    m_noMatch->setToolTip(tr("None of your observations is of the photo: nothing is copied to it (Delete)"));
    connect(m_noMatch, &QPushButton::clicked, this, &MatchPairPanel::noMatchRequested);
    m_link = new QLabel(this);
    m_link->setOpenExternalLinks(true);
    auto *buttons = new QHBoxLayout;
    buttons->addWidget(m_use);
    buttons->addWidget(m_noMatch);
    buttons->addStretch(1);
    buttons->addWidget(m_link);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 6, 0, 0);
    layout->setSpacing(6);
    layout->addLayout(grid, 1);
    layout->addWidget(m_nearbyLabel);
    layout->addWidget(m_nearby);
    layout->addLayout(buttons);

    connect(&m_photos, &net::PhotoCache::ready, this, [this](const QString &url) {
        for (int i = 0; i < m_observations.size(); ++i)
            if (smallUrl(m_observations.at(i)) == url) {
                refreshStrip();
                break;
            }
        if (const auto obs = observation(); obs && (url == largeUrl(*obs) || url == smallUrl(*obs)))
            refreshPictures();
    });
    if (m_thumbs)
        connect(m_thumbs, &thumb::ThumbnailCache::ready, this, [this](const QString &key, int) {
            if (m_photo && key == thumb::ThumbnailCache::keyFor(m_photo->contentHash, m_photo->path))
                refreshPictures();
        });
    setFocusProxy(m_nearby);
    clear({});
}

std::optional<taxonomy::Observation> MatchPairPanel::observation() const
{
    const int row = m_nearby->currentRow();
    return row >= 0 && row < m_observations.size() ? std::optional(m_observations.at(row)) : std::nullopt;
}

void MatchPairPanel::show(const inat::MatchPhoto &photo, const QList<taxonomy::Observation> &nearby, qint64 current,
                          qint64 paired, int selected, const Matcher::Context &context)
{
    m_photo = photo;
    m_observations = nearby;
    m_paired = paired;
    m_selected = selected;
    m_context = context;
    m_syncing = true;
    m_nearby->clear();
    int row = m_observations.isEmpty() ? -1 : 0;
    for (int i = 0; i < m_observations.size(); ++i) {
        new QListWidgetItem(m_nearby);
        if (m_observations.at(i).id == current)
            row = i;
    }
    refreshStrip();
    m_nearby->setCurrentRow(row);
    if (row >= 0)
        m_nearby->scrollToItem(m_nearby->item(row));
    m_syncing = false;
    refresh();
}

void MatchPairPanel::clear(const QString &message)
{
    m_photo.reset();
    m_observations.clear();
    m_syncing = true;
    m_nearby->clear();
    m_syncing = false;
    refresh();
    m_photoPicture->set({}, message);
}

void MatchPairPanel::showObservation(qint64 id)
{
    for (int i = 0; i < m_observations.size(); ++i)
        if (m_observations.at(i).id == id)
            m_nearby->setCurrentRow(i);
}

void MatchPairPanel::step(int by)
{
    const int row = m_nearby->currentRow() + by;
    if (row >= 0 && row < m_nearby->count())
        m_nearby->setCurrentRow(row);
}

void MatchPairPanel::refreshStrip()
{
    const QFontMetrics fm(m_nearby->font());
    m_nearby->setGridSize(QSize(std::max(118, fm.horizontalAdvance(QStringLiteral("\u2212 00 h 00 min ")) + 12),
                                kStripPx + fm.lineSpacing() * 3 + 8));
    m_nearby->setFixedHeight(m_nearby->gridSize().height() + 12);
    if (!m_photo)
        return;
    QPixmap blank(m_nearby->iconSize());
    blank.fill(currentThemeColors().placeholder);
    const QDate taken = Matcher::photoDates(*m_photo, m_context).value(0);
    for (int i = 0; i < m_observations.size() && i < m_nearby->count(); ++i) {
        const taxonomy::Observation &o = m_observations.at(i);
        const Matcher::TimeGap gap = Matcher::gapBetween(*m_photo, o, m_context);
        const QPixmap pm = m_photos.photo(smallUrl(o));
        QListWidgetItem *item = m_nearby->item(i);
        item->setIcon(QIcon(pm.isNull() ? blank : pm));
        const QDate day = gap.observed.isValid() ? gap.observed.date() : Matcher::observedDate(o);
        // The day too when it isn't the photo's.
        QString when = gap.observed.isValid() ? gap.observed.time().toString(QStringLiteral("HH:mm")) : tr("no time");
        if (day != taken)
            when.prepend(QLocale().toString(day, QStringLiteral("d MMM")) + QLatin1Char(' '));
        const int width = m_nearby->gridSize().width() - 12;
        const QString name = (o.id == m_paired ? QStringLiteral("\u2713 ") : QString()) + Matcher::nameOf(o);
        item->setText(QStringList{when, Matcher::shortGapText(gap), fm.elidedText(name, Qt::ElideRight, width)}
                          .join(QLatin1Char('\n')));
        item->setToolTip(QStringLiteral("%1\n%2 %3\n%4")
                             .arg(Matcher::nameOf(o), dateText(day), timeText(gap.observed), Matcher::gapText(gap)));
    }
}

void MatchPairPanel::refresh()
{
    const ThemeColors &t = currentThemeColors();
    for (QLabel *l : {m_photoTime, m_obsTime})
        l->setFont(MatchRowDelegate::timeFont(font(), 1.8));
    m_gap->setFont(MatchRowDelegate::timeFont(font(), 1.15));
    colour(m_photoNote, t.textMuted);
    colour(m_obsNote, t.textMuted);
    colour(m_place, t.textMuted);
    for (QLabel *l : {m_photoDate, m_photoTime, m_photoNote, m_gap, m_place, m_obsDate, m_obsTime, m_obsNote, m_photoName,
                      m_obsName, m_link}) {
        l->clear();
        l->setToolTip({});
    }
    const std::optional<taxonomy::Observation> obs = observation();
    m_nearbyLabel->setText(m_observations.isEmpty() ? QString() : tr("<b>Your observations around then</b>"));
    m_nearby->setVisible(!m_observations.isEmpty());
    m_use->setEnabled(m_photo && obs);
    m_noMatch->setEnabled(m_photo.has_value());
    m_use->setText(m_selected > 1 ? tr("Use for %n Photos", nullptr, m_selected) : tr("Yes, a Match"));
    if (!m_photo) {
        refreshPictures();
        return;
    }

    const QDateTime taken = Matcher::takenAt(*m_photo, m_context);
    const QDate takenDay = Matcher::photoDates(*m_photo, m_context).value(0);
    m_photoDate->setText(dateText(taken.isValid() || m_photo->date.isValid() ? takenDay : QDate()));
    m_photoTime->setText(taken.isValid() ? timeText(taken) : takenDay.isValid() ? tr("no time") : tr("no date"));
    m_photoNote->setText(m_context.clockOffset != 0 && taken.isValid() ? tr("camera %1").arg(timeText(m_photo->taken))
                                                                       : tr("your photo"));
    m_photoName->setText(m_photo->speciesName.isEmpty()
                             ? m_photo->label
                             : QStringLiteral("%1\n%2").arg(m_photo->label, m_photo->speciesName));
    m_photoName->setToolTip(m_photo->path);
    if (obs) {
        const Matcher::TimeGap gap = Matcher::gapBetween(*m_photo, *obs, m_context);
        const QDate day = gap.observed.isValid() ? gap.observed.date() : Matcher::observedDate(*obs);
        m_obsDate->setText(dateText(day));
        colour(m_obsDate, gap.known && gap.days != 0 ? t.statusWarn : t.textPrimary);
        m_obsTime->setText(gap.observed.isValid() ? timeText(gap.observed) : day.isValid() ? tr("no time") : tr("no date"));
        m_obsNote->setText(gap.entered ? tr("iNaturalist, as entered") : tr("iNaturalist"));
        if (gap.entered)
            m_obsTime->setToolTip(tr("The time as it was entered. iNaturalist shows it as %1 %2, in the "
                                     "observation's time zone.")
                                      .arg(dateText(obs->timeObserved.date()), timeText(obs->timeObserved)));
        m_gap->setText(Matcher::gapText(gap));
        const QString tone = Matcher::gapTone(gap);
        colour(m_gap, tone == QLatin1String("muted") ? t.textPrimary : MatchRowDelegate::toneColour(tone, t));
        if (m_photo->hasGps() && Matcher::hasCoordinates(*obs))
            m_place->setText(distanceText(geo::haversineKm(*m_photo->latitude, *m_photo->longitude, *obs->latitude,
                                                           *obs->longitude)));
        QString name = Matcher::nameOf(*obs);
        if (!obs->taxonCommonName.isEmpty() && !obs->taxonName.isEmpty())
            name += QStringLiteral(" (%1)").arg(obs->taxonName);
        if (!obs->placeGuess.isEmpty())
            name += QLatin1Char('\n') + obs->placeGuess;
        m_obsName->setText(name);
        m_link->setText(QStringLiteral("<a href=\"https://www.inaturalist.org/observations/%1\">%2</a>")
                            .arg(obs->id)
                            .arg(tr("Open on iNaturalist")));
    }
    refreshPictures();
}

void MatchPairPanel::refreshPictures()
{
    QPixmap own;
    if (m_photo && m_thumbs && !m_photo->path.isEmpty()) {
        // The large one when it's made; the grid's meanwhile.
        own = m_thumbs->thumbnail(m_photo->contentHash, m_photo->path, thumb::ThumbnailCache::kPreviewPx);
        if (own.isNull())
            own = m_thumbs->thumbnail(m_photo->contentHash, m_photo->path, thumb::ThumbnailCache::kGridPx);
    }
    m_photoPicture->set(own, m_photo && m_thumbs && !m_photo->path.isEmpty() ? tr("loading\u2026") : QString());

    const std::optional<taxonomy::Observation> obs = observation();
    if (!obs) {
        m_obsPicture->set({}, m_photo ? tr("No observations of yours around then") : QString());
        return;
    }
    QPixmap theirs = m_photos.photo(largeUrl(*obs), net::PhotoCache::Urgency::Now);
    if (theirs.isNull())
        theirs = m_photos.photo(smallUrl(*obs), net::PhotoCache::Urgency::Now);
    m_obsPicture->set(theirs, smallUrl(*obs).isEmpty()                ? tr("(no photo)")
                              : m_photos.hasFailed(smallUrl(*obs)) ? tr("(couldn't load it)")
                                                                   : tr("loading\u2026"));
}

} // namespace pl
