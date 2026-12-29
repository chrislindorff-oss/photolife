#include "ui/PhotoOfTheDayDialog.h"

#include "app/Application.h"
#include "net/INatClient.h"
#include "raw/RawPreview.h"
#include "settings/Settings.h"
#include "thumb/ThumbnailCache.h"
#include "ui/Theme.h"

#include <QCheckBox>
#include <QCursor>
#include <QDesktopServices>
#include <QUrl>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QImageReader>
#include <QKeyEvent>
#include <QLabel>
#include <QLocale>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QScreen>
#include <QSet>
#include <QToolTip>
#include <QVBoxLayout>
#include <QtConcurrent>

namespace pl {

// The photo, scaled to fit whatever room there is, centred.
class PhotoArea : public QWidget
{
public:
    explicit PhotoArea(QWidget *parent) : QWidget(parent)
    {
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);   // never asks for the image's size
    }
    void setImage(const QImage &image)
    {
        m_image = image;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        if (m_image.isNull())
            return;
        QPainter p(this);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        const QSize size = m_image.size().scaled(this->size(), Qt::KeepAspectRatio);
        p.drawImage(QRect(QPoint((width() - size.width()) / 2, (height() - size.height()) / 2), size), m_image);
    }

private:
    QImage m_image;
};

namespace {


// Scientific names are italic from genus down.
bool italic(const QString &rank)
{
    static const QSet<QString> ranks{
        QStringLiteral("genus"),      QStringLiteral("subgenus"),   QStringLiteral("section"),
        QStringLiteral("subsection"), QStringLiteral("complex"),    QStringLiteral("species"),
        QStringLiteral("hybrid"),     QStringLiteral("subspecies"), QStringLiteral("variety"),
        QStringLiteral("form"),       QStringLiteral("infrahybrid")};
    return ranks.contains(rank);
}

QString scientific(const QString &name, const QString &rank)
{
    return italic(rank) ? QStringLiteral("<i>%1</i>").arg(name.toHtmlEscaped()) : name.toHtmlEscaped();
}

QLabel *label(const QString &text, QWidget *parent, int pointSize = 0, bool bold = false, bool muted = false)
{
    auto *l = new QLabel(text, parent);
    QFont font = l->font();
    if (pointSize > 0)
        font.setPointSizeF(pointSize);
    font.setBold(bold);
    l->setFont(font);
    if (muted)
        l->setProperty("viewerMuted", true);
    l->setTextFormat(Qt::RichText);
    l->setWordWrap(true);
    l->setAlignment(Qt::AlignHCenter);
    return l;
}

} // namespace

PhotoOfTheDayDialog::PhotoOfTheDayDialog(Application &app, const catalogue::PhotoOfTheDay::Pick &pick,
                                         QWidget *parent)
    : QDialog(parent), m_app(app), m_pick(pick)
{
    setWindowTitle(tr("Nature Photo of the Day"));
    // On the viewer's canvas whatever the theme, like a gallery wall (views.qss).
    setObjectName(QStringLiteral("photoOfTheDay"));

    m_photo = new PhotoArea(this);
    const QPixmap preview = m_app.thumbnails().thumbnail(pick.contentHash, pick.path, thumb::ThumbnailCache::kPreviewPx);
    if (!preview.isNull())
        m_photo->setImage(preview.toImage());
    connect(&m_app.thumbnails(), &thumb::ThumbnailCache::ready, this, [this](const QString &key, int px) {
        if (m_full || px != thumb::ThumbnailCache::kPreviewPx
            || key != thumb::ThumbnailCache::keyFor(m_pick.contentHash, m_pick.path))
            return;
        const QPixmap p = m_app.thumbnails().thumbnail(m_pick.contentHash, m_pick.path, px);
        if (!p.isNull())
            m_photo->setImage(p.toImage());
    });

    auto *heading = label(tr("Nature Photo of the Day · %1").arg(QLocale().toString(QDate::currentDate(),
                                                                                       QLocale::LongFormat)),
                          this, 0, false, true);
    const QString common = pick.commonName.isEmpty() ? QString() : pick.commonName.toHtmlEscaped();
    auto *name = label(common.isEmpty() ? scientific(pick.name, pick.rank) : common, this, 22, true);
    QStringList second;
    if (!common.isEmpty())
        second << scientific(pick.name, pick.rank);
    if (!pick.rank.isEmpty())
        second << pick.rank;
    auto *nameDetail = label(second.join(QStringLiteral(" · ")), this, 13);
    nameDetail->setVisible(!second.isEmpty());

    m_lineageLabel = label(QString(), this, 0, false, true);
    m_lineageLabel->setTextInteractionFlags(Qt::LinksAccessibleByMouse);
    connect(m_lineageLabel, &QLabel::linkHovered, this, [this](const QString &link) {
        if (link.isEmpty()) {
            QToolTip::hideText();
            return;
        }
        for (const auto &step : std::as_const(m_lineage))
            if (QString::number(step.inatId) == link) {
                QString tip = step.rank.isEmpty() ? step.name : QStringLiteral("%1 (%2)").arg(step.name, step.rank);
                if (!step.commonName.isEmpty())
                    tip += QStringLiteral(" — ") + step.commonName;
                QToolTip::showText(QCursor::pos(), tip, m_lineageLabel);
            }
    });

    // When, where and which file, as chips under the names.
    auto *chips = new QHBoxLayout;
    chips->setSpacing(8);
    chips->addStretch(1);
    auto chip = [&](const QString &text, const QString &tone = QString()) {
        auto *c = new QLabel(text, this);
        c->setObjectName(QStringLiteral("photoOfTheDayChip"));
        c->setProperty("viewerMark", true);
        if (!tone.isEmpty())
            c->setProperty("tone", tone);
        chips->addWidget(c);
    };
    const QDateTime taken = QDateTime::fromString(pick.capturedOn, Qt::ISODate);
    if (pick.capturedOn.size() > 10 && taken.isValid())
        chip(QStringLiteral("%1, %2").arg(QLocale().toString(taken.date(), QLocale::LongFormat),
                                          QLocale().toString(taken.time(), QLocale::ShortFormat)));
    else if (const QDate d = QDate::fromString(pick.capturedOn.left(10), Qt::ISODate); d.isValid())
        chip(QLocale().toString(d, QLocale::LongFormat));
    if (pick.latitude && pick.longitude)
        chip(QStringLiteral("%1, %2").arg(*pick.latitude, 0, 'f', 4).arg(*pick.longitude, 0, 'f', 4));
    else if (!pick.folder.isEmpty())
        chip(QFileInfo(pick.folder).fileName());
    chip(QFileInfo(pick.path).fileName());
    if (pick.bestShot)
        chip(tr("\u2605 Best Shot"), QStringLiteral("gold"));
    chips->addStretch(1);

    auto *atStartup = new QCheckBox(tr("Show a Nature Photo of the Day when PhotoLife opens"), this);
    atStartup->setChecked(m_app.settings().photoOfDayAtStartup());
    atStartup->setToolTip(tr("You can turn it back on from View → Show Photo of the Day at Start-up."));
    connect(atStartup, &QCheckBox::toggled, this, [this](bool on) { m_app.settings().setPhotoOfDayAtStartup(on); });
    auto *library = new QPushButton(tr("Show in Library"), this);
    library->setAutoDefault(false);
    connect(library, &QPushButton::clicked, this, [this] {
        emit showInLibrary(m_pick.captureId);
        accept();
    });
    auto *open = new QPushButton(tr("Open File"), this);
    open->setAutoDefault(false);
    open->setToolTip(tr("Open the photo in the program your computer uses for it"));
    connect(open, &QPushButton::clicked, this,
            [this] { QDesktopServices::openUrl(QUrl::fromLocalFile(m_pick.path)); });
    auto *close = new QPushButton(tr("Close"), this);
    close->setDefault(true);
    connect(close, &QPushButton::clicked, this, &QDialog::accept);
    auto *buttons = new QHBoxLayout;
    buttons->addWidget(atStartup);
    buttons->addStretch(1);
    buttons->addWidget(library);
    buttons->addWidget(open);
    buttons->addWidget(close);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 16, 16, 12);
    layout->addWidget(m_photo, 1);
    layout->addSpacing(8);
    layout->addWidget(heading);
    layout->addWidget(name);
    layout->addWidget(nameDetail);
    layout->addWidget(m_lineageLabel);
    layout->addSpacing(4);
    layout->addLayout(chips);
    layout->addSpacing(6);
    layout->addLayout(buttons);

    // Nearly full screen, on the screen PhotoLife is on.
    QScreen *screen = parent ? parent->screen() : QGuiApplication::primaryScreen();
    if (screen) {
        const QRect area = screen->availableGeometry();
        resize(area.width() * 92 / 100, area.height() * 92 / 100);
        move(area.center() - rect().center());
    }

    m_lineage = catalogue::PhotoOfTheDay::lineage(m_app.database().connectionName(), pick.taxonInatId);
    showLineage();
    fetchMissingSteps();
    loadFullImage();
}

void PhotoOfTheDayDialog::loadFullImage()
{
    // Read at the screen's resolution (no bigger), off the GUI thread.
    QSize target(3840, 2160);
    if (QScreen *s = screen())
        target = s->size() * s->devicePixelRatio();
    const QString path = m_pick.path;
    auto *watcher = new QFutureWatcher<QImage>(this);
    connect(watcher, &QFutureWatcher<QImage>::finished, this, [this, watcher] {
        const QImage image = watcher->result();
        watcher->deleteLater();
        if (image.isNull())
            return;   // the preview stays
        m_full = true;
        m_photo->setImage(image);
    });
    watcher->setFuture(QtConcurrent::run([path, target] {
        QImageReader reader(path);
        reader.setAutoTransform(true);
        const QSize size = reader.size();
        if (size.isValid() && (size.width() > target.width() || size.height() > target.height()))
            reader.setScaledSize(size.scaled(target, Qt::KeepAspectRatio));
        QImage image = reader.read();
        if (image.isNull() && raw::isAvailable())
            image = raw::extractPreview(path, 0);   // a RAW: its embedded preview, full size
        return image;
    }));
}

void PhotoOfTheDayDialog::showLineage()
{
    QStringList steps;
    for (const auto &step : std::as_const(m_lineage)) {
        const QString text = step.known() ? scientific(step.name, step.rank) : QStringLiteral("…");
        steps << QStringLiteral("<a href=\"%1\" style=\"color:%2; text-decoration:none\">%3</a>")
                     .arg(step.inatId)
                     .arg(currentThemeColors().viewerChromeText.name(), text);
    }
    m_lineageLabel->setText(steps.join(
        QStringLiteral(" <span style=\"color:%1\">\u203A</span> ").arg(currentThemeColors().viewerChromeMuted.name())));
    m_lineageLabel->setVisible(!steps.isEmpty());
}

void PhotoOfTheDayDialog::fetchMissingSteps()
{
    QList<qint64> missing;
    for (const auto &step : std::as_const(m_lineage))
        if (!step.known())
            missing << step.inatId;
    if (missing.isEmpty())
        return;
    QPointer<PhotoOfTheDayDialog> self(this);
    m_app.inat().fetchTaxa(missing.mid(0, 30), [self](net::Outcome<QList<taxonomy::Taxon>> out) {
        if (!self || !out.ok())
            return;
        for (const taxonomy::Taxon &t : out.value)
            for (auto &step : self->m_lineage)
                if (step.inatId == t.inatId) {
                    step.name = t.name;
                    step.rank = t.rank;
                    step.commonName = t.commonName;
                }
        self->showLineage();
    });
}

void PhotoOfTheDayDialog::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_F11) {
        isFullScreen() ? showNormal() : showFullScreen();
        return;
    }
    QDialog::keyPressEvent(event);
}

} // namespace pl
