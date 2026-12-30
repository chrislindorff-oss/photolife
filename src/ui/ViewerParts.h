#pragma once

#include "ui/Icons.h"

#include <QImage>
#include <QListWidget>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QVector>

class QToolButton;

namespace pl {

namespace thumb {
class ThumbnailCache;
}

// The pieces of the full-size viewer's frame, shared with Compare.

// A flat button for the viewer's bars: an icon (light on the dark frame) and
// a label beside it, or the icon alone. Never takes the keyboard, so the
// viewer's single keys keep working.
QToolButton *viewerButton(icons::Id id, const QString &text, const QString &tooltip, QWidget *parent,
                          bool iconOnly = false);

// Makes a viewer (a QDialog) an ordinary window to the window manager, with
// maximise and close buttons. As a dialog, mutter-family window managers
// (Cinnamon's Muffin, GNOME's) ignore a request to go full screen once it's
// on screen, so F11 and the full-screen button did nothing.
void makeViewerWindow(QWidget *viewer);

// Full screen (F11 and the frame's button), or back to a window. Going in
// keeps the window's place in `windowed`; if the window manager doesn't take
// it, the window is shown again full screen from the start, which every one
// honours. Coming out puts it back there -- or, if there's none, a window
// most of the screen's size -- since some window managers (Cinnamon's, for
// one) bring a window that opened full screen back the size of the screen,
// which looks as if nothing happened.
void toggleViewerFullScreen(QWidget *window, QRect &windowed);

// A strip of thumbnails along the bottom: the photo on show outlined and
// kept in view, rejected ones dimmed, best shots starred. Thumbnails are
// asked for only as they scroll into view (a grid can hold thousands).
class ViewerFilmstrip : public QListWidget
{
    Q_OBJECT

public:
    struct Entry
    {
        QString path;
        QString hash;        // empty for a file outside the catalogue
        bool rejected = false;
        bool bestShot = false;
    };

    explicit ViewerFilmstrip(QWidget *parent = nullptr);

    void setThumbnails(thumb::ThumbnailCache *thumbnails);
    void setEntries(const QVector<Entry> &entries);
    void updateEntry(int index, const Entry &entry);
    void setCurrent(int index);

signals:
    void picked(int index);

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    void loadVisible();
    void setIcon(int row, bool force);

    thumb::ThumbnailCache *m_thumbnails = nullptr;
    QVector<Entry> m_entries;
    QVector<bool> m_loaded;
};

// A small copy of the photo in a corner of the canvas while it's zoomed in
// past the window, with a box round the part on screen. Dragging the box
// (or clicking) moves the view there.
class ViewerNavigator : public QWidget
{
    Q_OBJECT

public:
    explicit ViewerNavigator(QWidget *parent = nullptr);

    void setImage(const QImage &image);
    // The part on screen, as a fraction of the photo (0..1).
    void setVisiblePart(const QRectF &part);
    QRectF visiblePart() const { return m_part; }

signals:
    // Centre the view on this point of the photo (0..1).
    void centreRequested(QPointF at);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;

private:
    QRectF pictureRect() const;
    void centreAt(const QPointF &pos);

    QImage m_small;
    QRectF m_part{0, 0, 1, 1};
};

} // namespace pl
