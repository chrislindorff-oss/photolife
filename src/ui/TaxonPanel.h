#pragma once

#include "ui/PhotoPanel.h"

#include <QMap>
#include <QPixmap>

class QLabel;
class QPushButton;

namespace pl {

namespace net {
class PhotoCache;
}
class KeyChips;

// A species' details beside a Reference Tree tab's list (Missing, Life List,
// Targets): its reference photo, names, rank, threatened and introduced
// marks, your photos of it and the first, and buttons to act on it.
class TaxonPanel : public PhotoPanel
{
    Q_OBJECT

public:
    enum class Action { ShowInTree, ShowPhotos, ViewLarger, OpenInat };

    // What it shows, gathered by the window from the tree's coverage and the
    // life list.
    struct Info
    {
        qint64 inatId = 0;
        QString name;         // scientific
        QString commonName;
        QString rank;
        QString status;       // threatened status, if any
        bool introduced = false;
        int photoCount = 0;   // your photos of it (and below it)
        QString firstOn;      // the first photo's date, ISO; empty when none or undated
        QString firstPlace;
        QString photoUrl;     // its iNaturalist reference photo, if known
        QString attribution;
    };

    // `photos` (may be null) downloads the reference photo.
    explicit TaxonPanel(net::PhotoCache *photos, QWidget *parent = nullptr);

    void setInfo(const Info &info);
    void clear();   // "Select a species"
    // What it says with nothing to show ("Select a species").
    void setEmptyText(const QString &text);
    QString emptyText() const { return m_emptyText; }
    // Whether the key chips list "/ filter" (not on the Map: it has none).
    void setFilterKey(bool shown);
    qint64 inatId() const { return m_info.inatId; }

    QPushButton *button(Action action) const { return m_buttons.value(action); }

signals:
    void actionRequested(pl::TaxonPanel::Action action);

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    void refresh();
    void showPhoto();

    net::PhotoCache *m_photos = nullptr;
    Info m_info;
    QLabel *m_photo = nullptr;
    QLabel *m_credit = nullptr;
    QPixmap m_pixmap;
    QMap<Action, QPushButton *> m_buttons;
    QList<KeyChips *> m_chips;
    QString m_emptyText;
};

} // namespace pl
