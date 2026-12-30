#include "ui/TaxonPanel.h"

#include "model/LifeListModel.h"
#include "net/PhotoCache.h"
#include "ui/KeysDialog.h"
#include "ui/ThemeManager.h"
#include "util/TaxonNames.h"

#include <QGridLayout>
#include <QLabel>
#include <QPushButton>
#include <QResizeEvent>
#include <QVBoxLayout>

namespace pl {

TaxonPanel::TaxonPanel(net::PhotoCache *photos, QWidget *parent) : PhotoPanel(parent), m_photos(photos)
{
    // The reference photo, the width of the panel.
    auto *photoBox = new QWidget(this);
    auto *photoLayout = new QVBoxLayout(photoBox);
    photoLayout->setContentsMargins(0, 0, 0, 0);
    photoLayout->setSpacing(2);
    m_photo = new QLabel(photoBox);
    m_photo->setAlignment(Qt::AlignCenter);
    m_photo->setMinimumHeight(120);
    m_photo->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    m_credit = new QLabel(photoBox);
    m_credit->setProperty("keyHint", true);   // muted
    m_credit->setWordWrap(true);
    photoLayout->addWidget(m_photo);
    photoLayout->addWidget(m_credit);
    addSection(photoBox, tr("Reference photo"));

    const auto add = [this](Action action, const QString &text, const QString &tip) {
        auto *b = new QPushButton(text, this);
        b->setToolTip(tip);
        b->setFocusPolicy(Qt::NoFocus);   // the keys stay with the list
        b->setAutoDefault(false);
        connect(b, &QPushButton::clicked, this, [this, action] { emit actionRequested(action); });
        m_buttons.insert(action, b);
    };
    add(Action::ShowInTree, tr("Show in Tree"), tr("Select it in the reference tree. (Enter)"));
    add(Action::ShowPhotos, tr("Show Photos"), tr("Your photos of it, on the Photos tab. (S)"));
    add(Action::ViewLarger, tr("View Larger"), tr("Its iNaturalist reference photo, larger. (Space)"));
    add(Action::OpenInat, tr("Open on iNaturalist"), tr("Its page on iNaturalist, in your browser. (O)"));

    auto *actions = new QWidget(this);
    auto *grid = new QGridLayout(actions);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(4);
    grid->addWidget(m_buttons.value(Action::ShowInTree), 0, 0);
    grid->addWidget(m_buttons.value(Action::ShowPhotos), 0, 1);
    grid->addWidget(m_buttons.value(Action::ViewLarger), 1, 0, 1, 2);
    grid->addWidget(m_buttons.value(Action::OpenInat), 2, 0, 1, 2);
    // Two to a row: the panel is narrow, and none is left off.
    const QList<QList<KeyHint>> chipRows{
        {{tr("Enter"), tr("tree")}, {QStringLiteral("S"), tr("photos")}},
        {{tr("Space"), tr("larger")}, {QStringLiteral("O"), tr("iNaturalist")}},
        {{QStringLiteral("/"), tr("filter")}, {QStringLiteral("P"), tr("panel")}},
    };
    for (int r = 0; r < chipRows.size(); ++r) {
        auto *chips = new KeyChips(actions);
        chips->setKeys(chipRows.at(r));
        chips->setToolTip(tr("Single keys work while the list has the keyboard. ? lists them all."));
        grid->addWidget(chips, 3 + r, 0, 1, 2);
        m_chips << chips;
    }
    addSection(actions);
    setWidthChars(34);

    if (m_photos) {
        connect(m_photos, &net::PhotoCache::ready, this, [this](const QString &url) {
            if (!m_info.photoUrl.isEmpty() && url == m_info.photoUrl)
                showPhoto();
        });
    }
    followTheme(this, [this] { refresh(); });   // the muted "none yet"
    m_emptyText = tr("Select a species");
    clear();
}

void TaxonPanel::setEmptyText(const QString &text)
{
    m_emptyText = text;
    refresh();
}

void TaxonPanel::setFilterKey(bool shown)
{
    if (m_chips.isEmpty())
        return;
    QList<KeyHint> keys;
    if (shown)
        keys << KeyHint{QStringLiteral("/"), tr("filter")};
    keys << KeyHint{QStringLiteral("P"), tr("panel")};
    m_chips.last()->setKeys(keys);
}

void TaxonPanel::setInfo(const Info &info)
{
    const bool samePhoto = info.photoUrl == m_info.photoUrl;
    m_info = info;
    if (!samePhoto || m_pixmap.isNull())
        showPhoto();
    refresh();
}

void TaxonPanel::clear()
{
    m_info = {};
    m_pixmap = {};
    m_photo->clear();
    m_credit->clear();
    refresh();
}

void TaxonPanel::refresh()
{
    const bool any = m_info.inatId > 0;
    for (QPushButton *b : std::as_const(m_buttons))
        b->setEnabled(any);
    if (!any) {
        showEmpty(m_emptyText);
        return;
    }
    m_buttons.value(Action::ShowPhotos)->setEnabled(m_info.photoCount > 0);
    m_buttons.value(Action::ViewLarger)->setEnabled(!m_info.photoUrl.isEmpty());

    // Both names, in the order chosen in View > Display..., the scientific in italics.
    const names::Ordered o = names::ordered(m_info.name, m_info.commonName);
    const QString title = o.first;
    const QString subtitle = o.second.isEmpty() ? muted(tr("No common name"))
                             : o.firstIsScientific ? o.second.toHtmlEscaped()
                                                   : QStringLiteral("<i>%1</i>").arg(o.second.toHtmlEscaped());
    QList<Badge> badges;
    if (!m_info.rank.isEmpty())
        badges.append({Tone::Muted, m_info.rank});
    if (!m_info.status.isEmpty()) {
        const QString s = m_info.status.toLower();
        const bool grave = s.contains(QLatin1String("critical")) || s.contains(QLatin1String("endangered"))
                           || s.contains(QLatin1String("extinct"));
        badges.append({grave ? Tone::Error : Tone::Warn, m_info.status});
    }
    if (m_info.introduced)
        badges.append({Tone::Muted, tr("Introduced")});
    badges.append(m_info.photoCount > 0 ? Badge{Tone::Ok, tr("Photographed")} : Badge{Tone::Muted, tr("Not photographed")});
    setHeader(title, subtitle, badges);
    setTitleItalic(o.firstIsScientific && !o.first.isEmpty());

    QList<Row> rows;
    rows.append({tr("Your photos"),
                 m_info.photoCount > 0 ? tr("%n photo(s)", nullptr, m_info.photoCount).toHtmlEscaped() : muted(tr("None yet")),
                 {}});
    if (m_info.photoCount > 0) {
        QString first = m_info.firstOn.isEmpty() ? muted(tr("Undated"))
                                                 : model::LifeListModel::dateText(m_info.firstOn).toHtmlEscaped();
        if (!m_info.firstPlace.isEmpty())
            first += QStringLiteral(" \u00B7 ") + m_info.firstPlace.toHtmlEscaped();
        rows.append({tr("First photo"), first, m_info.firstPlace});
    }
    setRows(rows);
}

void TaxonPanel::showPhoto()
{
    m_pixmap = {};
    m_credit->setText(m_info.attribution);
    m_credit->setVisible(!m_info.attribution.isEmpty());
    if (m_info.photoUrl.isEmpty()) {
        m_photo->setText(m_info.inatId > 0 ? muted(tr("No reference photo yet")) : QString());
        return;
    }
    if (m_photos)
        m_pixmap = m_photos->photo(m_info.photoUrl, net::PhotoCache::Urgency::Now);
    if (m_pixmap.isNull()) {
        m_photo->setText(m_photos && m_photos->hasFailed(m_info.photoUrl) ? muted(tr("Couldn't download the photo"))
                                                                          : muted(tr("Downloading…")));
        return;
    }
    const int w = qMax(80, m_photo->width());
    const QPixmap scaled = m_pixmap.scaled(QSize(w, w * 3 / 4) * devicePixelRatioF(), Qt::KeepAspectRatio,
                                           Qt::SmoothTransformation);
    QPixmap shown = scaled;
    shown.setDevicePixelRatio(devicePixelRatioF());
    m_photo->setFixedHeight(int(shown.height() / devicePixelRatioF()));
    m_photo->setPixmap(shown);
}

void TaxonPanel::resizeEvent(QResizeEvent *event)
{
    PhotoPanel::resizeEvent(event);
    if (!m_pixmap.isNull() && event->oldSize().width() != event->size().width())
        showPhoto();
}

} // namespace pl
