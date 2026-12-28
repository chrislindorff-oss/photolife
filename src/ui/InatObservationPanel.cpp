#include "ui/InatObservationPanel.h"

#include "net/PhotoCache.h"
#include "thumb/ThumbnailCache.h"

#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QResizeEvent>
#include <QVBoxLayout>

namespace pl {

namespace {
constexpr int kStripMax = 5;
constexpr int kStripPx = 44;
} // namespace

InatObservationPanel::InatObservationPanel(net::PhotoCache *remote, thumb::ThumbnailCache *local, QWidget *parent)
    : PhotoPanel(parent), m_remote(remote), m_local(local)
{
    m_photoBox = new QWidget(this);
    auto *box = new QVBoxLayout(m_photoBox);
    box->setContentsMargins(0, 0, 0, 0);
    box->setSpacing(4);
    m_photo = new QLabel(m_photoBox);
    m_photo->setAlignment(Qt::AlignCenter);
    m_photo->setMinimumHeight(120);
    m_photo->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    box->addWidget(m_photo);
    m_strip = new QHBoxLayout;
    m_strip->setSpacing(4);
    for (int i = 0; i < kStripMax; ++i) {
        auto *l = new QLabel(m_photoBox);
        l->setFixedSize(kStripPx, kStripPx);
        l->setAlignment(Qt::AlignCenter);
        l->hide();
        m_strip->addWidget(l);
        m_stripLabels << l;
    }
    m_strip->addStretch(1);
    box->addLayout(m_strip);
    addSection(m_photoBox);
    m_photoBox->hide();

    if (m_remote) {
        connect(m_remote, &net::PhotoCache::ready, this, [this](const QString &url) {
            for (const Photo &p : std::as_const(m_photos)) {
                if (p.url == url) {
                    showPhotos();
                    return;
                }
            }
        });
    }
    if (m_local) {
        connect(m_local, &thumb::ThumbnailCache::ready, this, [this](const QString &key, int) {
            for (const Photo &p : std::as_const(m_photos)) {
                if (!p.path.isEmpty() && thumb::ThumbnailCache::keyFor(p.hash, p.path) == key) {
                    showPhotos();
                    return;
                }
            }
        });
    }
    setWidthChars(34);
}

void InatObservationPanel::setPhotos(const QList<Photo> &photos)
{
    m_photos = photos;
    showPhotos();
}

void InatObservationPanel::clear(const QString &text)
{
    m_photos.clear();
    showPhotos();
    showEmpty(text);
}

void InatObservationPanel::addActions(const QList<QList<QPushButton *>> &rows, const QList<QList<KeyHint>> &chipRows,
                                      const QString &chipTip)
{
    auto *actions = new QWidget(this);
    auto *grid = new QGridLayout(actions);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(4);
    int r = 0;
    for (const QList<QPushButton *> &row : rows) {
        for (int c = 0; c < row.size(); ++c) {
            QPushButton *b = row.at(c);
            b->setParent(actions);
            b->setFocusPolicy(Qt::NoFocus);   // the keys stay with the list
            b->setAutoDefault(false);
            grid->addWidget(b, r, c, 1, row.size() == 1 ? 2 : 1);
        }
        ++r;
    }
    for (const QList<KeyHint> &keys : chipRows) {
        auto *chips = new KeyChips(actions);
        chips->setKeys(keys);
        chips->setToolTip(chipTip);
        grid->addWidget(chips, r++, 0, 1, 2);
    }
    addSection(actions);
}

QPixmap InatObservationPanel::pixmapFor(const Photo &photo, int px) const
{
    if (!photo.url.isEmpty())
        return m_remote ? m_remote->photo(photo.url, net::PhotoCache::Urgency::Now) : QPixmap();
    if (!photo.path.isEmpty() && m_local)
        return m_local->thumbnail(photo.hash, photo.path, px);
    return {};
}

void InatObservationPanel::showPhotos()
{
    m_photoBox->setVisible(!m_photos.isEmpty());
    for (QLabel *l : std::as_const(m_stripLabels)) {
        l->clear();
        l->hide();
    }
    if (m_photos.isEmpty()) {
        m_photo->clear();
        return;
    }
    const QPixmap big = pixmapFor(m_photos.first(), thumb::ThumbnailCache::kGridPx);
    if (big.isNull()) {
        const Photo &p = m_photos.first();
        const bool failed = !p.url.isEmpty() && m_remote && m_remote->hasFailed(p.url);
        m_photo->setFixedHeight(120);
        m_photo->setText(muted(failed ? tr("Couldn't download the photo") : tr("Loading…")));
    }
    else {
        const qreal dpr = devicePixelRatioF();
        const int w = qMax(80, m_photo->width());
        QPixmap shown = big.scaled(QSize(w, w * 3 / 4) * dpr, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        shown.setDevicePixelRatio(dpr);
        m_photo->setFixedHeight(int(shown.height() / dpr));
        m_photo->setPixmap(shown);
    }
    // The rest of an observation's photos, small.
    for (int i = 1; i < m_photos.size() && i <= kStripMax; ++i) {
        QLabel *l = m_stripLabels.at(i - 1);
        const QPixmap pm = pixmapFor(m_photos.at(i), thumb::ThumbnailCache::kGridPx);
        if (!pm.isNull()) {
            const qreal dpr = devicePixelRatioF();
            QPixmap s = pm.scaled(QSize(kStripPx, kStripPx) * dpr, Qt::KeepAspectRatioByExpanding,
                                  Qt::SmoothTransformation);
            s = s.copy((s.width() - int(kStripPx * dpr)) / 2, (s.height() - int(kStripPx * dpr)) / 2,
                       int(kStripPx * dpr), int(kStripPx * dpr));
            s.setDevicePixelRatio(dpr);
            l->setPixmap(s);
        }
        else
            l->setText(QStringLiteral("…"));
        l->show();
    }
}

void InatObservationPanel::resizeEvent(QResizeEvent *event)
{
    PhotoPanel::resizeEvent(event);
    if (!m_photos.isEmpty() && event->oldSize().width() != event->size().width())
        showPhotos();
}

} // namespace pl
