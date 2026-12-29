#pragma once

#include "geo/GpxTrack.h"

#include <QDateTime>
#include <QDialog>
#include <QList>

class QDialogButtonBox;
class QLabel;

namespace pl {

class Application;
class ClockOffsetEdit;
class DialogMessage;

// Create Geotag from GPX for library photos: choose a track, and the camera
// clock's correction if it was off; it says live how many of the photos fall
// on the track. Nothing is written here: exec it, then read track() and
// offsetSeconds() if it returns Accepted.
class GpxGeotagDialog : public QDialog
{
    Q_OBJECT

public:
    // `taken`: each photo's time (local, as the camera said); invalid when
    // only its date is known.
    GpxGeotagDialog(Application &app, const QList<QDateTime> &taken, QWidget *parent = nullptr);

    const geo::GpxTrack &track() const { return m_track; }
    int offsetSeconds() const;
    // How many photos fall on the track with the current choices.
    int matches() const;

    // For a test: as if this file had been chosen.
    void useTrack(const QString &path);

private:
    void choose();
    void refresh();

    Application &m_app;
    QList<QDateTime> m_taken;
    geo::GpxTrack m_track;
    QString m_path;
    QString m_loadError;
    QLabel *m_file = nullptr;
    QLabel *m_trackInfo = nullptr;
    QLabel *m_summary = nullptr;
    ClockOffsetEdit *m_clock = nullptr;
    DialogMessage *m_message = nullptr;
    QDialogButtonBox *m_buttons = nullptr;
};

} // namespace pl
