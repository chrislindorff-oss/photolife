#pragma once

#include "inat/InatObservationFetcher.h"

#include <QWidget>

class QLabel;
class QToolButton;

namespace pl::net {
class PhotoCache;
}
namespace pl::thumb {
class ThumbnailCache;
}

namespace pl {

// A photo on iNaturalist beside the library photo it may be: the two
// pictures the same size, each one's name, date and time under it, and why
// they may be the same; with arrows when several library photos fit. In
// Download My Observations' panel, and larger in a window.
class LibraryMatchView : public QWidget
{
    Q_OBJECT

public:
    // `large`: with larger copies of the pictures, which take the height there is.
    LibraryMatchView(net::PhotoCache &photos, thumb::ThumbnailCache &thumbs, const QString &connectionName,
                     bool large, QWidget *parent = nullptr);

    // Photo `photoId` of `candidate` and its matches, from match `index`.
    void show(const inat::Candidate &candidate, qint64 photoId, int index = 0);
    void clear();

    int index() const { return m_index; }
    int captureId() const;   // of the library photo on show; 0 when none
    QString reasons() const;
    void step(int by);

signals:
    void stepped(int index);
    void enlargeRequested();   // a picture was double-clicked

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    void refresh();
    void showPictures();

    net::PhotoCache &m_photos;
    thumb::ThumbnailCache &m_thumbs;
    QString m_connectionName;
    bool m_large = false;

    taxonomy::Observation m_observation;
    QString m_url;
    QList<inat::LibraryMatch> m_matches;
    int m_index = 0;
    QString m_path;   // the library photo's preview file, and its thumbnail's key
    QString m_hash;

    QLabel *m_theirs = nullptr;
    QLabel *m_yours = nullptr;
    QLabel *m_theirsText = nullptr;
    QLabel *m_yoursText = nullptr;
    QLabel *m_reasons = nullptr;
    QWidget *m_steps = nullptr;
    QLabel *m_which = nullptr;
    QToolButton *m_previous = nullptr;
    QToolButton *m_next = nullptr;
};

} // namespace pl
