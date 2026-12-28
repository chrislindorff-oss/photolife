#pragma once

#include "ui/KeysDialog.h"
#include "ui/PhotoPanel.h"

#include <QList>
#include <QPixmap>

class QHBoxLayout;
class QLabel;
class QPushButton;

namespace pl {

namespace net {
class PhotoCache;
}
namespace thumb {
class ThumbnailCache;
}

// Beside an iNaturalist tool's list (Download, Upload, Check IDs, Already
// There?): the observation or photo selected -- its photo (and the rest of
// an observation's photos, small), the names and marks and rows the tab
// gives it, and the tab's buttons with their keys under them. The buttons
// never take the keyboard, so the keys keep working on the list.
class InatObservationPanel : public PhotoPanel
{
    Q_OBJECT

public:
    // A photo on iNaturalist (`url`), or one of yours (`hash`, `path`).
    struct Photo
    {
        QString url;
        QString hash;
        QString path;
    };

    // Either cache may be null (no photos of that kind).
    InatObservationPanel(net::PhotoCache *remote, thumb::ThumbnailCache *local, QWidget *parent = nullptr);

    // The first large, up to five more small beside each other under it.
    void setPhotos(const QList<Photo> &photos);
    // Nothing selected: `text` in place of the details, and no photo.
    void clear(const QString &text);
    // The tab's buttons, in rows (a row of one spans the panel), then rows
    // of key chips. Call once.
    void addActions(const QList<QList<QPushButton *>> &rows, const QList<QList<KeyHint>> &chipRows,
                    const QString &chipTip);

    int photoCount() const { return m_photos.size(); }

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    QPixmap pixmapFor(const Photo &photo, int px) const;
    void showPhotos();

    net::PhotoCache *m_remote = nullptr;
    thumb::ThumbnailCache *m_local = nullptr;
    QWidget *m_photoBox = nullptr;
    QLabel *m_photo = nullptr;
    QHBoxLayout *m_strip = nullptr;
    QList<QLabel *> m_stripLabels;
    QList<Photo> m_photos;
};

} // namespace pl
