#pragma once

#include "taxonomy/TaxonomyTypes.h"

#include <QDate>
#include <QDialog>
#include <QList>
#include <QSet>
#include <QString>

#include <optional>

class QCheckBox;
class QRadioButton;
class QLabel;
class QListWidget;
class QDialogButtonBox;

class QPushButton;
class QToolButton;

namespace pl::net {
class INatClient;
class PhotoCache;
}
namespace pl::thumb {
class ThumbnailCache;
}

namespace pl {

// For "Attempt to Match with iNat Observation to Fetch Data": searches the
// configured account's own observations around the selected photos' dates
// (every species -- the photos may not have one yet) and pairs each photo
// with the observation nearest it in time. The user checks the pairs by eye,
// moves or unpairs photos, and ticks what to take from each photo's own
// observation: its species (and a new file name), its coordinates, and the
// link itself. Nothing is applied here: exec it, then read pairs() and the
// apply*() choices if it returns Accepted.
class InatObservationMatchDialog : public QDialog
{
    Q_OBJECT

public:
    struct Selection
    {
        int photos = 0;                   // photos the data would go to
        int withGps = 0;                  // ...of which already have coordinates
        bool anyNeedsSpecies = true;      // some are unmatched or matched to something else
        qint64 currentTaxonInatId = 0;    // their species, when they share one (listed first)
        QDate from;                       // the photos' dates (inclusive)
        QDate to;
        // When they were taken, to the minute where known (clock time, held
        // as UTC so no zone rules apply) -- and the dates of those whose time
        // isn't known. Only used when `shown` is empty: otherwise each photo
        // says for itself.
        QList<QDateTime> times;
        QList<QDate> untimedDates;
        int window = 0;                   // the Window to start with
        QString photoName;                // the name the photo was filed under, to compare
        // One of the photos, to show what renaming would make of it (when
        // the photos don't say for themselves).
        QString sampleBaseName;           // its file name without extension
        QString sampleNameText;           // ...and the name part of it, as scanned
        QString sampleExtension;          // "JPG"
        bool preferCommonName = true;     // which name renaming offers first
        // The photos, each to be paired with an observation.
        struct Photo
        {
            QString path;          // its preview file
            QString contentHash;   // its thumbnail's key, when catalogued
            QString label;         // its file name
            QDateTime taken;       // when, if known
            int captureId = 0;
            QDate date;            // the day, when the time isn't known
            qint64 taxonInatId = 0;   // its species now; 0 when none
            std::optional<double> latitude;
            std::optional<double> longitude;
            QString baseName;      // its file name without extension, for the rename example
            QString nameText;      // ...and the name part of it
            bool hasGps() const { return latitude && longitude; }
        };
        QList<Photo> shown;
    };

    InatObservationMatchDialog(net::INatClient &inat, net::PhotoCache &photos,
                               const QString &userLogin, const Selection &selection,
                               QWidget *parent = nullptr, thumb::ThumbnailCache *thumbs = nullptr);

    // How close in time an observation must be to one of the photos.
    enum Window { Minutes, Hours, Days };
    static constexpr int kMinutes = 10;
    static constexpr int kHours = 2;
    // Two observations this close in time to a photo are a tie, unless their
    // species or their distance from it tells them apart.
    static constexpr int kTieSeconds = 60;

    // The photos (as Selection::shown, or made from its times when that's
    // empty), each with the observation it's paired with, if any.
    const QList<Selection::Photo> &photos() const { return m_items; }
    QList<std::optional<taxonomy::Observation>> pairs() const;
    int pairedCount() const;
    Window window() const { return m_window; }
    bool applyCoordinates() const;
    bool applySpecies() const;
    bool replaceExistingCoordinates() const;
    bool rememberObservation() const;
    // Renaming the photos' files with their observation's species' name, and which name.
    bool renameFiles() const;
    bool renameWithCommonName() const;
    QString renameName(const taxonomy::Observation &obs) const;

    // Pairs photos with observations by hand: those selected in the photo
    // list with the current observation, or with none.
    void pairSelectedWithCurrent();
    void unpairSelected();
    void pairAutomatically();   // forgets the pairs made by hand

    // The observation each photo is nearest to in time within `window`
    // (its own species first, then the nearest in time, then the nearest
    // place when both have GPS): an id per photo, 0 for none within the
    // window or no clear winner.
    static QList<qint64> pairPhotos(const QList<Selection::Photo> &photos,
                                    const QList<taxonomy::Observation> &candidates, Window window,
                                    const QDate &rangeFrom = {}, const QDate &rangeTo = {});
    // The days to search: the photos' dates in runs, each date within two
    // days of the next, as [first, last] pairs.
    static QList<std::pair<QDate, QDate>> dateRuns(QList<QDate> dates);

    // The order candidates are offered in: observations of `preferredTaxon`
    // first, then the nearest in time to one of `times` (else in date to
    // `centre`), newest id breaking ties.
    static QList<taxonomy::Observation> rankCandidates(QList<taxonomy::Observation> candidates,
                                                       qint64 preferredTaxon, const QDate &centre,
                                                       const QList<QDateTime> &times = {});
    // The observations within `window` of the photos: of a photo's time (to
    // the minute or hour), or of its date when its time isn't known; a day
    // either side for Days. `noTime` counts those left out of a narrow window
    // only because iNaturalist has just their date.
    static QList<taxonomy::Observation> withinWindow(const QList<taxonomy::Observation> &all,
                                                     const QList<QDateTime> &times,
                                                     const QList<QDate> &untimedDates, Window window,
                                                     int *noTime = nullptr);
    // "Common name (Scientific) · rank", or what there is of it.
    static QString speciesText(const taxonomy::Observation &obs);

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    static constexpr int kMaxPages = 3;   // of 200 for each run of days: more than a day's observations

    void runSearch(int run, int page);
    void populateCandidates();
    void repaired();   // after the pairs change
    void refreshPhotoItems();
    void refreshCandidateItems();
    void updateStatus();
    void updateOptions();
    void showDetails();
    void showPhoto();
    void updateApplyButton();
    void updateRename();
    void onPhotoReady(const QString &url);
    void showOwnPhoto();
    void observationChanged();
    QString largeUrl(const taxonomy::Observation &obs) const;
    std::optional<taxonomy::Observation> currentObservation() const;
    const taxonomy::Observation *observation(qint64 id) const;
    QColor colourOf(qint64 observationId) const;
    QList<QDate> datesOf(const Selection::Photo &photo) const;

    net::INatClient &m_inat;
    net::PhotoCache &m_photos;
    QString m_userLogin;
    Selection m_selection;
    QList<Selection::Photo> m_items;   // the photos, in time order
    QList<qint64> m_pairs;             // an observation id per photo; 0: not paired
    QSet<int> m_byHand;                // photos paired (or unpaired) by hand
    QList<std::pair<QDate, QDate>> m_runs;   // the days searched

    thumb::ThumbnailCache *m_thumbs = nullptr;
    int m_ownIndex = 0;                // which photo is on view
    QListWidget *m_photoList = nullptr;
    QLabel *m_ownPhoto = nullptr;
    QLabel *m_ownCaption = nullptr;
    QToolButton *m_ownPrevious = nullptr;
    QToolButton *m_ownNext = nullptr;
    class DialogMessage *m_status = nullptr;
    QLabel *m_pairSummary = nullptr;
    QListWidget *m_candidates = nullptr;
    QPushButton *m_pairButton = nullptr;
    QPushButton *m_unpairButton = nullptr;
    QPushButton *m_autoButton = nullptr;
    QLabel *m_photo = nullptr;
    QLabel *m_species = nullptr;
    QLabel *m_coordinates = nullptr;
    QLabel *m_link = nullptr;
    QLabel *m_applyHeading = nullptr;
    QLabel *m_summary = nullptr;
    QCheckBox *m_applyCoordinates = nullptr;
    QCheckBox *m_applySpecies = nullptr;
    QCheckBox *m_replace = nullptr;
    QCheckBox *m_remember = nullptr;
    QSet<QCheckBox *> m_touched;       // ticked or unticked by the user: left as they are
    Window m_window = Minutes;
    QRadioButton *m_windowButtons[3] = {};
    bool m_searched = false;
    bool m_syncing = false;
    QCheckBox *m_rename = nullptr;
    QRadioButton *m_renameCommon = nullptr;
    QRadioButton *m_renameScientific = nullptr;
    QLabel *m_renameExample = nullptr;
    QDialogButtonBox *m_buttons = nullptr;
    QList<taxonomy::Observation> m_found;          // as the pages arrive
    QList<taxonomy::Observation> m_observations;   // indices line up with m_candidates rows
};

} // namespace pl
