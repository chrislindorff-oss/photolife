#pragma once

#include "inat/ObservationMatcher.h"

#include <QWidget>

#include <optional>

class QLabel;
class QListWidget;
class QPushButton;

namespace pl::net {
class PhotoCache;
}
namespace pl::thumb {
class ThumbnailCache;
}

namespace pl {

class ScaledPicture;

// The chosen photo and an observation, large and side by side: their dates
// and times on one line with how far apart they are between them, then the
// pictures, then the observations made around then to swap to.
class MatchPairPanel : public QWidget
{
    Q_OBJECT

public:
    MatchPairPanel(net::PhotoCache &photos, thumb::ThumbnailCache *thumbs, QWidget *parent = nullptr);

    // `current`: the observation to show; `paired`: the photo's own, if any
    // (0). `selected`: how many photos "Yes" would apply to.
    void show(const inat::MatchPhoto &photo, const QList<taxonomy::Observation> &nearby, qint64 current,
              qint64 paired, int selected, const inat::ObservationMatcher::Context &context);
    void clear(const QString &message);

    // The observation on show, and stepping through those nearby.
    std::optional<taxonomy::Observation> observation() const;
    void showObservation(qint64 id);
    void step(int by);
    QListWidget *nearbyList() const { return m_nearby; }

    static QString dateText(const QDate &date);      // "Sat 14 Jun 2025"
    static QString timeText(const QDateTime &time);  // "10:20:14"

signals:
    void useRequested();       // yes: this observation is the photo's
    void noMatchRequested();
    void observationShown();   // another observation is on show

private:
    void refresh();
    void refreshStrip();
    void refreshPictures();

    net::PhotoCache &m_photos;
    thumb::ThumbnailCache *m_thumbs;
    std::optional<inat::MatchPhoto> m_photo;
    QList<taxonomy::Observation> m_observations;   // lines up with m_nearby's rows
    inat::ObservationMatcher::Context m_context;
    qint64 m_paired = 0;
    int m_selected = 1;
    bool m_syncing = false;

    QLabel *m_photoDate = nullptr;
    QLabel *m_photoTime = nullptr;
    QLabel *m_photoNote = nullptr;
    QLabel *m_gap = nullptr;
    QLabel *m_place = nullptr;
    QLabel *m_obsDate = nullptr;
    QLabel *m_obsTime = nullptr;
    QLabel *m_obsNote = nullptr;
    ScaledPicture *m_photoPicture = nullptr;
    ScaledPicture *m_obsPicture = nullptr;
    QLabel *m_photoName = nullptr;
    QLabel *m_obsName = nullptr;
    QLabel *m_nearbyLabel = nullptr;
    QListWidget *m_nearby = nullptr;
    QPushButton *m_use = nullptr;
    QPushButton *m_noMatch = nullptr;
    QLabel *m_link = nullptr;
};

} // namespace pl
