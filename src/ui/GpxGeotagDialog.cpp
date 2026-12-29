#include "ui/GpxGeotagDialog.h"

#include "app/Application.h"
#include "settings/Settings.h"
#include "ui/DialogParts.h"
#include "ui/GpxTrackDialog.h"

#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QVBoxLayout>

namespace pl {

GpxGeotagDialog::GpxGeotagDialog(Application &app, const QList<QDateTime> &taken, QWidget *parent)
    : QDialog(parent), m_app(app), m_taken(taken)
{
    setWindowTitle(tr("Create Geotag from GPX"));
    setObjectName(QStringLiteral("gpxGeotagDialog"));
    auto *intro = dialogIntro(tr("Each photo gets the position the track recorded at the time it was taken, between "
                                 "the points either side. Photos more than 5 minutes from any track point are left "
                                 "as they are."),
                              this);
    m_summary = dialogSummary(this);
    m_summary->setObjectName(QStringLiteral("gpxSummary"));

    auto *trackBox = dialogSection(tr("Track"), this);
    m_file = new QLabel(tr("No track chosen."), trackBox);
    m_file->setObjectName(QStringLiteral("gpxFile"));
    m_file->setWordWrap(true);
    m_file->setTextInteractionFlags(Qt::TextSelectableByMouse);
    auto *chooseButton = new QPushButton(tr("Choose\u2026"), trackBox);
    chooseButton->setAutoDefault(false);
    connect(chooseButton, &QPushButton::clicked, this, &GpxGeotagDialog::choose);
    m_trackInfo = dialogIntro(QString(), trackBox);
    m_trackInfo->setObjectName(QStringLiteral("gpxTrackInfo"));
    auto *fileRow = new QHBoxLayout;
    fileRow->addWidget(m_file, 1);
    fileRow->addWidget(chooseButton);
    auto *trackLayout = new QVBoxLayout(trackBox);
    trackLayout->addLayout(fileRow);
    trackLayout->addWidget(m_trackInfo);

    auto *clockBox = dialogSection(tr("Camera clock"), this);
    m_clock = new ClockOffsetEdit(clockBox);
    connect(m_clock, &ClockOffsetEdit::changed, this, &GpxGeotagDialog::refresh);
    auto *clockLayout = new QVBoxLayout(clockBox);
    clockLayout->addWidget(m_clock);
    clockLayout->addWidget(dialogIntro(tr("Leave at 0 when the camera's clock was right and set to this computer's "
                                          "time zone."),
                                       clockBox));

    m_message = new DialogMessage(this);
    m_message->setObjectName(QStringLiteral("gpxMessage"));
    m_buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(m_buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(m_buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->setSpacing(10);
    layout->addWidget(intro);
    layout->addWidget(m_summary);
    layout->addWidget(trackBox);
    layout->addWidget(clockBox);
    layout->addWidget(m_message);
    layout->addStretch(1);
    layout->addWidget(m_buttons);
    refresh();
    fitToWidth(this, 580);
}

int GpxGeotagDialog::offsetSeconds() const
{
    return m_clock->offsetSeconds();
}

int GpxGeotagDialog::matches() const
{
    int n = 0;
    const int offset = offsetSeconds();
    for (const QDateTime &t : m_taken)
        n += t.isValid() && m_track.positionAt(t.addSecs(offset).toUTC()) ? 1 : 0;
    return n;
}

void GpxGeotagDialog::useTrack(const QString &path)
{
    m_loadError.clear();
    m_track = geo::GpxTrack::load(path, &m_loadError);
    m_path = path;
    refresh();
}

void GpxGeotagDialog::choose()
{
    const QString start = m_path.isEmpty() ? m_app.settings().gpxTracksFolder() : QFileInfo(m_path).absolutePath();
    const QString path = QFileDialog::getOpenFileName(this, tr("Choose a GPX Track"), start,
                                                      tr("GPS tracks (*.gpx *.GPX);;All files (*)"));
    if (!path.isEmpty())
        useTrack(path);
}

void GpxGeotagDialog::refresh()
{
    const int timed = int(std::count_if(m_taken.cbegin(), m_taken.cend(), [](const QDateTime &t) { return t.isValid(); }));
    const int untimed = int(m_taken.size()) - timed;
    m_file->setText(m_path.isEmpty() ? tr("No track chosen.") : QDir::toNativeSeparators(m_path));
    m_trackInfo->hide();
    m_message->clear();
    m_clock->setEnabled(m_track.hasTimes());
    int n = 0;
    if (m_path.isEmpty()) {
        m_summary->setText(tr("Choose the track recorded while these %n photo(s) were taken", nullptr,
                              int(m_taken.size())));
    } else if (m_track.isEmpty()) {
        m_summary->setText(tr("This track can't be used"));
        m_message->show(tr("%1 can't be used: %2.")
                            .arg(QFileInfo(m_path).fileName(),
                                 m_loadError.isEmpty() ? tr("it has no track points") : m_loadError),
                        QStringLiteral("error"));
    } else if (!m_track.hasTimes()) {
        m_summary->setText(tr("No photos can be matched to this track"));
        m_message->show(tr("This track has no times in it, so photos can't be matched to it."), QStringLiteral("warn"));
    } else {
        const QLocale locale;
        m_trackInfo->setText(tr("The track runs from %1 to %2 (this computer's time).")
                                 .arg(locale.toString(m_track.start().toLocalTime(), QStringLiteral("d MMM yyyy HH:mm")),
                                      locale.toString(m_track.end().toLocalTime(), QStringLiteral("d MMM yyyy HH:mm"))));
        m_trackInfo->show();
        n = matches();
        m_summary->setText(tr("%1 of %n photo(s) fall on the track", nullptr, int(m_taken.size())).arg(n));
        if (untimed > 0)
            m_message->show(tr("%n of them have only a date (from the file name), not a time, so they can't be "
                               "matched.",
                               nullptr, untimed),
                            QStringLiteral("warn"));
    }
    QPushButton *ok = m_buttons->button(QDialogButtonBox::Ok);
    ok->setText(n > 0 ? tr("Geotag %n Photo(s)", nullptr, n) : tr("Geotag"));
    ok->setEnabled(n > 0);
}

} // namespace pl
