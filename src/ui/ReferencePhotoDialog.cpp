#include "ui/ReferencePhotoDialog.h"

#include "net/PhotoCache.h"

#include <QDesktopServices>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QToolButton>
#include <QResizeEvent>
#include <QScreen>
#include <QUrl>
#include <QVBoxLayout>

namespace pl {

ReferencePhotoDialog::ReferencePhotoDialog(net::PhotoCache &photos, QWidget *parent)
    : QDialog(parent), m_photos(photos)
{
    setModal(false);
    setObjectName(QStringLiteral("referencePhoto"));

    m_image = new QLabel(this);
    m_image->setObjectName(QStringLiteral("referencePhotoImage"));
    m_image->setAlignment(Qt::AlignCenter);
    m_image->setMinimumSize(200, 200);
    m_image->setWordWrap(true);
    m_image->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);

    auto *bar = new QFrame(this);
    bar->setObjectName(QStringLiteral("viewerBar"));
    m_title = new QLabel(bar);
    m_title->setObjectName(QStringLiteral("viewerTitle"));
    m_common = new QLabel(bar);
    m_common->setProperty("viewerMuted", true);
    m_rights = new QLabel(bar);
    m_rights->setObjectName(QStringLiteral("referencePhotoRights"));
    m_rights->setProperty("viewerMark", true);
    m_rights->setProperty("viewerMuted", true);

    m_openInat = new QToolButton(bar);
    m_openInat->setText(tr("Open on iNaturalist"));
    m_openInat->setProperty("viewerButton", true);
    connect(m_openInat, &QToolButton::clicked, this, [this] {
        if (m_inatId > 0)
            QDesktopServices::openUrl(
                QUrl(QStringLiteral("https://www.inaturalist.org/taxa/%1").arg(m_inatId)));
    });

    auto *barLayout = new QHBoxLayout(bar);
    barLayout->setContentsMargins(12, 8, 12, 8);
    barLayout->setSpacing(10);
    barLayout->addWidget(m_title);
    barLayout->addWidget(m_common);
    barLayout->addWidget(m_rights);
    barLayout->addStretch(1);
    barLayout->addWidget(m_openInat);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(m_image, 1);
    layout->addWidget(bar);

    connect(&m_photos, &net::PhotoCache::ready, this, [this](const QString &url) {
        if (url == m_url)
            applyPhoto(m_photos.photo(url));
    });

    if (QScreen *screen = QGuiApplication::primaryScreen()) {
        const QSize s = screen->availableSize();
        resize(s.width() / 2, s.height() * 2 / 3);
    } else {
        resize(700, 600);
    }
}

void ReferencePhotoDialog::showTaxon(qint64 inatId, const QString &name, const QString &commonName,
                                     const QString &photoUrl, const QString &attribution)
{
    m_inatId = inatId;
    m_url = photoUrl;
    m_openInat->setEnabled(inatId > 0);
    setWindowTitle(name.isEmpty() ? tr("Reference Photo") : name);

    m_title->setText(name);
    m_common->setText(commonName != name ? commonName : QString());
    m_common->setVisible(!m_common->text().isEmpty());
    m_rights->setText(attribution);
    m_rights->setVisible(!attribution.isEmpty());

    if (photoUrl.isEmpty()) {
        applyPhoto({});
        m_image->setText(tr("No reference photo cached for this species yet. Fetch Reference Photos "
                            "downloads one."));
    } else {
        const QPixmap pm = m_photos.photo(photoUrl);
        if (pm.isNull())
            m_image->setText(tr("Loading\u2026"));
        applyPhoto(pm);
    }
}

void ReferencePhotoDialog::applyPhoto(const QPixmap &pixmap)
{
    m_current = pixmap;
    rescale();
}

void ReferencePhotoDialog::rescale()
{
    if (m_current.isNull())
        return;
    m_image->setPixmap(
        m_current.scaled(m_image->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
    m_image->setText(QString());
}

void ReferencePhotoDialog::resizeEvent(QResizeEvent *event)
{
    QDialog::resizeEvent(event);
    rescale();
}

} // namespace pl
