#pragma once

#include "geo/GpxTrack.h"

#include <QDateTime>
#include <QDialog>
#include <QWidget>

#include <functional>

class QComboBox;
class QDialogButtonBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;

namespace pl {

class DialogMessage;

// The camera clock's correction, as "Add / Subtract  h  min  to the photos'
// times": what both GPX dialogs ask when the camera's clock was off.
class ClockOffsetEdit : public QWidget
{
    Q_OBJECT

public:
    explicit ClockOffsetEdit(QWidget *parent = nullptr);

    int offsetSeconds() const;
    void setOffsetSeconds(int seconds);

signals:
    void changed();

private:
    QComboBox *m_sign = nullptr;
    QSpinBox *m_hours = nullptr;
    QSpinBox *m_minutes = nullptr;
};

// Organise > GPX Track...: the track recorded while a folder's photos were
// taken, the camera clock's correction, and the folder PhotoLife looks in
// for tracks. It says live how many of the folder's photos fall on it.
// Nothing is saved here: exec it, then read the choices if it's Accepted.
class GpxTrackDialog : public QDialog
{
    Q_OBJECT

public:
    struct Folder
    {
        QString path;               // the folder being organised: where Choose starts
        int photos = 0;             // read so far
        int pending = 0;            // not read yet
        QDateTime first, last;      // its photos' times
        std::function<int(const geo::GpxTrack &, int offsetSeconds)> onTrack;   // how many fall on it
    };

    GpxTrackDialog(const Folder &folder, const QString &trackPath, const geo::GpxTrack &track, int offsetSeconds,
                   const QString &tracksFolder, QWidget *parent = nullptr);

    QString trackPath() const { return m_path; }
    const geo::GpxTrack &track() const { return m_track; }
    int offsetSeconds() const;
    QString tracksFolder() const;

    // For a test: as if this file had been chosen.
    void useTrack(const QString &path);

private:
    void choose();
    void refresh();

    Folder m_folder;
    QString m_path;
    geo::GpxTrack m_track;
    QString m_loadError;
    QLabel *m_summary = nullptr;
    QLabel *m_file = nullptr;
    QLabel *m_trackInfo = nullptr;
    QPushButton *m_remove = nullptr;
    ClockOffsetEdit *m_clock = nullptr;
    QLineEdit *m_tracksFolder = nullptr;
    DialogMessage *m_message = nullptr;
};

} // namespace pl
