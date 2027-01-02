#pragma once

#include <QList>
#include <QSet>
#include <QString>
#include <QWidget>

class QLabel;
class QListView;
class QToolButton;

namespace pl::thumb {
class ThumbnailCache;
}

namespace pl {

class RunStripModel;

// The photos one decision in Review covers, in a strip under the photo on
// show: each with a tick, all ticked to start with. Untick one to leave it
// out; click one to see it large. Hidden for a single photo.
class ReviewRunStrip : public QWidget
{
    Q_OBJECT

public:
    struct Photo
    {
        qint64 id = 0;
        QString path;
        QString hash;
        QString name;
    };

    explicit ReviewRunStrip(pl::thumb::ThumbnailCache &thumbs, QWidget *parent = nullptr);

    // The same photos again keep their ticks; others start ticked.
    void setPhotos(const QList<Photo> &photos);
    void setShown(qint64 id);
    int count() const;
    // The ticked ones, in order.
    QList<qint64> chosen() const;
    void setChosen(qint64 id, bool chosen);
    void toggle(qint64 id);
    QListView *view() const { return m_view; }

signals:
    void chosenChanged();
    void photoPicked(qint64 id);

private:
    void updateCount();

    RunStripModel *m_model;
    QListView *m_view;
    QLabel *m_count;
    QToolButton *m_all;
};

} // namespace pl
