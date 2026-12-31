#include "ui/LibraryMatchView.h"

#include "inat/LibraryPresence.h"
#include "net/PhotoCache.h"
#include "thumb/ThumbnailCache.h"
#include "ui/MatchPairPanel.h"
#include "ui/PhotoPanel.h"

#include <QEvent>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QResizeEvent>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

namespace pl {

namespace {

constexpr int kLargeEdge = 1000;

// Larger than the grid's preview, which is only thumbnail size.
QString largeUrl(const QString &url)
{
    if (url.isEmpty())
        return {};
    const QStringList sizes = net::PhotoCache::largerVariants(url);
    for (const QString &u : sizes)
        if (u.contains(QLatin1String("/large.")))
            return net::PhotoCache::atEdge(u, kLargeEdge);
    return net::PhotoCache::atEdge(url, kLargeEdge);
}

QString line(const QString &html)
{
    return html.isEmpty() ? QString() : html + QStringLiteral("<br>");
}

} // namespace

LibraryMatchView::LibraryMatchView(net::PhotoCache &photos, thumb::ThumbnailCache &thumbs, const QString &connectionName,
                                   bool large, QWidget *parent)
    : QWidget(parent), m_photos(photos), m_thumbs(thumbs), m_connectionName(connectionName), m_large(large)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);
    auto *grid = new QGridLayout;
    grid->setHorizontalSpacing(8);
    grid->setVerticalSpacing(4);
    const auto label = [this](Qt::Alignment align) {
        auto *l = new QLabel(this);
        l->setAlignment(align);
        l->setWordWrap(true);
        l->setTextFormat(Qt::RichText);
        l->setMinimumWidth(1);   // wraps, never widens the panel
        return l;
    };
    const auto picture = [&] {
        QLabel *l = label(Qt::AlignCenter);
        l->setSizePolicy(QSizePolicy::Ignored, m_large ? QSizePolicy::Ignored : QSizePolicy::Fixed);
        l->setToolTip(m_large ? QString() : tr("Double-click to compare them larger. (Space)"));
        l->installEventFilter(this);
        return l;
    };
    grid->addWidget(PhotoPanel::heading(tr("On iNaturalist"), this), 0, 0);
    grid->addWidget(PhotoPanel::heading(tr("In your library"), this), 0, 1);
    m_theirs = picture();
    m_yours = picture();
    grid->addWidget(m_theirs, 1, 0);
    grid->addWidget(m_yours, 1, 1);
    m_theirsText = label(Qt::AlignTop | Qt::AlignLeft);
    m_theirsText->setObjectName(QStringLiteral("matchTheirs"));
    m_yoursText = label(Qt::AlignTop | Qt::AlignLeft);
    m_yoursText->setObjectName(QStringLiteral("matchYours"));
    grid->addWidget(m_theirsText, 2, 0);
    grid->addWidget(m_yoursText, 2, 1);
    grid->setColumnStretch(0, 1);
    grid->setColumnStretch(1, 1);
    grid->setRowStretch(1, 1);
    layout->addLayout(grid, 1);

    m_reasons = label(Qt::AlignLeft);
    m_reasons->setObjectName(QStringLiteral("matchReasons"));
    m_reasons->setTextFormat(Qt::PlainText);
    layout->addWidget(m_reasons);

    m_steps = new QWidget(this);
    auto *steps = new QHBoxLayout(m_steps);
    steps->setContentsMargins(0, 0, 0, 0);
    const auto arrow = [this](Qt::ArrowType type, const QString &tip, int by) {
        auto *b = new QToolButton(m_steps);
        b->setArrowType(type);
        b->setToolTip(tip);
        b->setAccessibleName(tip);
        b->setFocusPolicy(Qt::NoFocus);   // the keys stay with the photos
        connect(b, &QToolButton::clicked, this, [this, by] { step(by); });
        return b;
    };
    m_previous = arrow(Qt::LeftArrow, tr("The library photo before"), -1);
    m_next = arrow(Qt::RightArrow, tr("The next library photo it may be"), 1);
    m_which = new QLabel(m_steps);
    m_which->setAlignment(Qt::AlignCenter);
    steps->addStretch(1);
    steps->addWidget(m_previous);
    steps->addWidget(m_which);
    steps->addWidget(m_next);
    steps->addStretch(1);
    layout->addWidget(m_steps);

    connect(&m_photos, &net::PhotoCache::ready, this, [this](const QString &url) {
        if (!m_matches.isEmpty() && (url == m_url || url == largeUrl(m_url)))
            showPictures();
    });
    connect(&m_thumbs, &thumb::ThumbnailCache::ready, this, [this](const QString &key, int) {
        if (!m_matches.isEmpty() && !m_path.isEmpty() && thumb::ThumbnailCache::keyFor(m_hash, m_path) == key)
            showPictures();
    });
}

void LibraryMatchView::show(const inat::Candidate &candidate, qint64 photoId, int index)
{
    m_observation = candidate.observation;
    m_url.clear();
    for (const taxonomy::ObservationPhoto &p : candidate.observation.photos)
        if (p.id == photoId)
            m_url = p.previewUrl;
    m_matches = candidate.matches.value(photoId);
    m_index = std::clamp(index, 0, std::max(0, int(m_matches.size()) - 1));
    refresh();
}

void LibraryMatchView::clear()
{
    m_matches.clear();
    m_index = 0;
}

int LibraryMatchView::captureId() const
{
    return m_index < m_matches.size() ? m_matches.at(m_index).captureId : 0;
}

QString LibraryMatchView::reasons() const
{
    return m_reasons->text();
}

void LibraryMatchView::step(int by)
{
    const int to = std::clamp(m_index + by, 0, std::max(0, int(m_matches.size()) - 1));
    if (to == m_index)
        return;
    m_index = to;
    refresh();
    emit stepped(m_index);
}

void LibraryMatchView::refresh()
{
    if (m_matches.isEmpty())
        return;
    const inat::LibraryMatch &m = m_matches.at(m_index);
    const inat::LibraryPresence::File file = inat::LibraryPresence::fileOf(m_connectionName, m.captureId);
    m_path = file.path;
    m_hash = file.hash;

    const auto when = [](const QDate &date, const QDateTime &time) {
        QString out = line(date.isValid() ? MatchPairPanel::dateText(date) : PhotoPanel::muted(tr("No date")));
        return out + line(time.isValid() ? QStringLiteral("<b>%1</b>").arg(MatchPairPanel::timeText(time))
                                         : PhotoPanel::muted(tr("No time")));
    };
    const QString theirName = m_observation.taxonName;
    m_theirsText->setText(line(theirName.isEmpty() ? tr("Unidentified")
                                                   : QStringLiteral("<i>%1</i>").arg(theirName.toHtmlEscaped()))
                          + when(m.observed.isValid() ? m.observed.date()
                                                      : QDate::fromString(m_observation.observedOn.left(10), Qt::ISODate),
                                 m.observed));
    m_yoursText->setText(line(m.name.isEmpty() ? PhotoPanel::muted(tr("No name yet"))
                                               : QStringLiteral("<i>%1</i>").arg(m.name.toHtmlEscaped()))
                         + when(m.date, m.taken) + PhotoPanel::muted(m.fileName.toHtmlEscaped()));
    m_yoursText->setToolTip(m_path);
    QString why = m.reasons;
    if (!why.isEmpty())
        why[0] = why.at(0).toUpper();
    m_reasons->setText(why);
    m_steps->setVisible(m_matches.size() > 1);
    m_which->setText(tr("%1 of %2").arg(m_index + 1).arg(m_matches.size()));
    m_previous->setEnabled(m_index > 0);
    m_next->setEnabled(m_index + 1 < m_matches.size());
    showPictures();
}

void LibraryMatchView::showPictures()
{
    if (m_matches.isEmpty())
        return;
    QPixmap theirs = m_large ? m_photos.photo(largeUrl(m_url), net::PhotoCache::Urgency::Now) : QPixmap();
    if (theirs.isNull())
        theirs = m_photos.photo(m_url, net::PhotoCache::Urgency::Now);
    QPixmap yours = m_large ? m_thumbs.thumbnail(m_hash, m_path, thumb::ThumbnailCache::kPreviewPx) : QPixmap();
    if (yours.isNull())
        yours = m_thumbs.thumbnail(m_hash, m_path, thumb::ThumbnailCache::kGridPx);

    const qreal dpr = devicePixelRatioF();
    const int width = std::max(60, (this->width() - 8) / 2);
    if (!m_large)
        for (QLabel *l : {m_theirs, m_yours})
            l->setFixedHeight(width);
    const auto put = [&](QLabel *label, const QPixmap &picture) {
        if (picture.isNull()) {
            label->setText(PhotoPanel::muted(tr("Loading…")));
            return;
        }
        const QSize box(width, m_large ? std::max(60, label->height()) : width);
        QPixmap shown = picture.scaled(box * dpr, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        shown.setDevicePixelRatio(dpr);
        label->setPixmap(shown);
    };
    put(m_theirs, theirs);
    put(m_yours, yours);
}

bool LibraryMatchView::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::MouseButtonDblClick)
        emit enlargeRequested();
    if (m_large && event->type() == QEvent::Resize && watched == m_theirs)
        showPictures();
    return QWidget::eventFilter(watched, event);
}

void LibraryMatchView::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    if (event->oldSize().width() != event->size().width())
        showPictures();
}

} // namespace pl
