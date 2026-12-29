#include "ui/GpxTrackDialog.h"

#include "ui/DialogParts.h"

#include <QApplication>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

#include <cstdlib>

namespace pl {

ClockOffsetEdit::ClockOffsetEdit(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("clockOffset"));
    m_sign = new QComboBox(this);
    m_sign->addItem(tr("Add"), 1);
    m_sign->addItem(tr("Subtract"), -1);
    m_hours = new QSpinBox(this);
    m_hours->setRange(0, 23);
    m_hours->setSuffix(tr(" h"));
    m_minutes = new QSpinBox(this);
    m_minutes->setRange(0, 59);
    m_minutes->setSuffix(tr(" min"));
    connect(m_sign, &QComboBox::currentIndexChanged, this, &ClockOffsetEdit::changed);
    connect(m_hours, &QSpinBox::valueChanged, this, &ClockOffsetEdit::changed);
    connect(m_minutes, &QSpinBox::valueChanged, this, &ClockOffsetEdit::changed);
    auto *row = new QHBoxLayout(this);
    row->setContentsMargins(0, 0, 0, 0);
    row->addWidget(m_sign);
    row->addWidget(m_hours);
    row->addWidget(m_minutes);
    row->addWidget(new QLabel(tr("to the photos' times"), this));
    row->addStretch(1);
}

int ClockOffsetEdit::offsetSeconds() const
{
    return m_sign->currentData().toInt() * (m_hours->value() * 3600 + m_minutes->value() * 60);
}

void ClockOffsetEdit::setOffsetSeconds(int seconds)
{
    m_sign->setCurrentIndex(seconds < 0 ? 1 : 0);
    m_hours->setValue(std::abs(seconds) / 3600);
    m_minutes->setValue(std::abs(seconds) % 3600 / 60);
}

GpxTrackDialog::GpxTrackDialog(const Folder &folder, const QString &trackPath, const geo::GpxTrack &track,
                               int offsetSeconds, const QString &tracksFolder, QWidget *parent)
    : QDialog(parent), m_folder(folder), m_path(trackPath), m_track(track)
{
    setWindowTitle(tr("GPX Track"));
    setObjectName(QStringLiteral("gpxTrackDialog"));

    auto *intro = dialogIntro(tr("The GPS track recorded while this folder's photos were taken. Each photo's time "
                                 "is looked up in it to find where the photo was taken."),
                              this);
    m_summary = dialogSummary(this);
    m_summary->setObjectName(QStringLiteral("gpxSummary"));

    // The track.
    auto *trackBox = dialogSection(tr("Track"), this);
    m_file = new QLabel(trackBox);
    m_file->setObjectName(QStringLiteral("gpxFile"));
    m_file->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_file->setWordWrap(true);
    auto *chooseButton = new QPushButton(tr("Choose\u2026"), trackBox);
    m_remove = new QPushButton(tr("Remove"), trackBox);
    for (QPushButton *b : {chooseButton, m_remove})
        b->setAutoDefault(false);
    connect(chooseButton, &QPushButton::clicked, this, &GpxTrackDialog::choose);
    connect(m_remove, &QPushButton::clicked, this, [this] {
        m_path.clear();
        m_track = {};
        m_loadError.clear();
        refresh();
    });
    m_trackInfo = dialogIntro(QString(), trackBox);
    m_trackInfo->setObjectName(QStringLiteral("gpxTrackInfo"));
    auto *fileRow = new QHBoxLayout;
    fileRow->addWidget(m_file, 1);
    fileRow->addWidget(chooseButton);
    fileRow->addWidget(m_remove);
    auto *trackLayout = new QVBoxLayout(trackBox);
    trackLayout->addLayout(fileRow);
    trackLayout->addWidget(m_trackInfo);

    // The camera's clock.
    auto *clockBox = dialogSection(tr("Camera clock"), this);
    m_clock = new ClockOffsetEdit(clockBox);
    m_clock->setOffsetSeconds(offsetSeconds);
    connect(m_clock, &ClockOffsetEdit::changed, this, &GpxTrackDialog::refresh);
    auto *clockNote = dialogIntro(tr("Leave at 0 when the camera's clock was right and set to this computer's time "
                                     "zone. Otherwise add hours if the camera was behind the local time here, "
                                     "subtract if it was ahead."),
                                  clockBox);
    auto *clockLayout = new QVBoxLayout(clockBox);
    clockLayout->addWidget(m_clock);
    clockLayout->addWidget(clockNote);

    // Where tracks are kept.
    auto *folderBox = dialogSection(tr("Tracks folder"), this);
    m_tracksFolder = new QLineEdit(QDir::toNativeSeparators(tracksFolder), folderBox);
    m_tracksFolder->setObjectName(QStringLiteral("gpxTracksFolder"));
    m_tracksFolder->setPlaceholderText(tr("optional: where your phone's tracks are saved"));
    auto *chooseTracks = new QPushButton(tr("Choose\u2026"), folderBox);
    chooseTracks->setAutoDefault(false);
    connect(chooseTracks, &QPushButton::clicked, this, [this] {
        const QString dir = QFileDialog::getExistingDirectory(this, tr("Folder of GPS Tracks"),
                                                              QDir::fromNativeSeparators(m_tracksFolder->text()));
        if (!dir.isEmpty())
            m_tracksFolder->setText(QDir::toNativeSeparators(dir));
    });
    auto *tracksRow = new QHBoxLayout;
    tracksRow->addWidget(m_tracksFolder, 1);
    tracksRow->addWidget(chooseTracks);
    auto *folderLayout = new QVBoxLayout(folderBox);
    folderLayout->addLayout(tracksRow);
    folderLayout->addWidget(dialogIntro(tr("When a folder of photos has no .gpx file of its own, PhotoLife looks "
                                           "here for a track recorded while they were taken."),
                                        folderBox));

    m_message = new DialogMessage(this);
    m_message->setObjectName(QStringLiteral("gpxMessage"));
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->setSpacing(10);
    layout->addWidget(intro);
    layout->addWidget(m_summary);
    layout->addWidget(trackBox);
    layout->addWidget(clockBox);
    layout->addWidget(folderBox);
    layout->addWidget(m_message);
    layout->addStretch(1);
    layout->addWidget(buttons);

    if (!m_path.isEmpty() && m_track.isEmpty())
        m_track = geo::GpxTrack::load(m_path, &m_loadError);
    refresh();
    fitToWidth(this, 640);
}

int GpxTrackDialog::offsetSeconds() const
{
    return m_track.hasTimes() ? m_clock->offsetSeconds() : 0;
}

QString GpxTrackDialog::tracksFolder() const
{
    return QDir::fromNativeSeparators(m_tracksFolder->text().trimmed());
}

void GpxTrackDialog::useTrack(const QString &path)
{
    m_path = path;
    m_loadError.clear();
    QApplication::setOverrideCursor(Qt::WaitCursor);
    m_track = geo::GpxTrack::load(path, &m_loadError);
    QApplication::restoreOverrideCursor();
    refresh();
}

void GpxTrackDialog::choose()
{
    const QString start = m_path.isEmpty() ? m_folder.path : QFileInfo(m_path).absolutePath();
    const QString picked = QFileDialog::getOpenFileName(this, tr("Choose a GPX Track"), start,
                                                        tr("GPS tracks (*.gpx *.GPX);;All files (*)"));
    if (!picked.isEmpty())
        useTrack(picked);
}

void GpxTrackDialog::refresh()
{
    const QLocale locale;
    m_file->setText(m_path.isEmpty() ? tr("No track chosen.") : QDir::toNativeSeparators(m_path));
    m_remove->setEnabled(!m_path.isEmpty());
    m_clock->setEnabled(m_track.hasTimes());
    m_message->clear();
    m_trackInfo->clear();
    m_trackInfo->hide();
    if (m_path.isEmpty()) {
        m_summary->setText(tr("No track for this folder"));
        return;
    }
    if (m_track.isEmpty()) {
        m_summary->setText(tr("This track can't be used"));
        m_message->show(tr("%1 can't be used: %2.")
                            .arg(QFileInfo(m_path).fileName(),
                                 m_loadError.isEmpty() ? tr("it has no track points") : m_loadError),
                        QStringLiteral("error"));
        return;
    }
    if (!m_track.hasTimes()) {
        m_summary->setText(tr("No photos can be matched to this track"));
        m_message->show(tr("It has %n point(s), but none has a time. It can still be seen in Set Location on Map.",
                           nullptr, m_track.pointCount()),
                        QStringLiteral("warn"));
        return;
    }
    const QDateTime start = m_track.start().toLocalTime(), end = m_track.end().toLocalTime();
    m_trackInfo->setText(tr("%n point(s), from %1 to %2 (this computer's time).", nullptr, m_track.pointCount())
                             .arg(locale.toString(start, QStringLiteral("d MMM yyyy HH:mm:ss")),
                                  locale.toString(end, start.date() == end.date() ? QStringLiteral("HH:mm:ss")
                                                                                   : QStringLiteral("d MMM yyyy HH:mm:ss"))));
    m_trackInfo->show();
    const int on = m_folder.onTrack ? m_folder.onTrack(m_track, m_clock->offsetSeconds()) : 0;
    m_summary->setText(tr("%1 of %n photo(s) fall on the track", nullptr, m_folder.photos).arg(on));
    if (on == 0 && m_folder.photos > 0 && m_folder.first.isValid())
        m_message->show(tr("The photos read %1 to %2: if that's the same outing, the camera's clock or time zone was "
                           "different, so set the correction.")
                            .arg(locale.toString(m_folder.first, QStringLiteral("d MMM yyyy HH:mm")),
                                 locale.toString(m_folder.last, QStringLiteral("d MMM yyyy HH:mm"))),
                        QStringLiteral("warn"));
    else if (m_folder.pending > 0)
        m_message->show(tr("%n more in the folder haven't been read yet.", nullptr, m_folder.pending));
}

} // namespace pl
