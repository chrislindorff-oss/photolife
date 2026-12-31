#pragma once

#include "inat/ObservationMatcher.h"
#include "taxonomy/TaxonomyTypes.h"

#include <QDate>
#include <QDialog>
#include <QList>
#include <QSet>
#include <QString>

#include <optional>

class QComboBox;
class QDialogButtonBox;
class QLabel;
class QPushButton;
class QTimeEdit;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;

namespace pl::net {
class INatClient;
class PhotoCache;
}
namespace pl::thumb {
class ThumbnailCache;
}

namespace pl {

class DialogMessage;
class MatchCopyPanel;
class MatchPairPanel;

// "Attempt to Match with iNat Observation to Fetch Data": searches the
// configured account's own observations around the photos' dates (every
// species -- the photos may not have one yet) and pairs each photo with the
// observation nearest it in time (inat::ObservationMatcher).
//
// One row per photo, the photo and its observation facing each other with
// their dates and times alike and how far apart they are between them; the
// row chosen is shown large below, with the other observations made around
// then. Pairs that are clear start ticked; doubtful ones say why, and wait.
// "Copy to your photos" says what the ticked ones get. Nothing is applied
// here: exec it, then read pairs() and the apply*() choices if it returns
// Accepted.
class InatObservationMatchDialog : public QDialog
{
    Q_OBJECT

public:
    struct Selection
    {
        using Photo = inat::MatchPhoto;
        QList<Photo> shown;               // the photos, each to be paired with an observation
        QDate from;                       // their dates (inclusive), for those with none of their own
        QDate to;
        int window = 0;                   // the Window to start with
        QString photoName;                // the name the photos were filed under, to compare
        bool preferCommonName = true;     // which name renaming offers first
        bool fromReview = false;          // their names are in question: another species is no surprise
    };

    using Window = inat::MatchWindow;
    using State = inat::ObservationMatcher::State;

    InatObservationMatchDialog(net::INatClient &inat, net::PhotoCache &photos,
                               const QString &userLogin, const Selection &selection,
                               QWidget *parent = nullptr, thumb::ThumbnailCache *thumbs = nullptr);

    // The photos, in time order, each with the observation to copy from: only
    // those ticked have one.
    const QList<Selection::Photo> &photos() const { return m_items; }
    QList<std::optional<taxonomy::Observation>> pairs() const;
    int pairedCount() const;   // how many are ticked
    State state(int photo) const { return m_rows.at(photo).verdict.state; }

    Window window() const { return m_window; }
    bool windowChosen() const { return m_anyTimed; }   // false: only dates to go by, so no choice
    bool applyCoordinates() const;
    bool applySpecies() const;
    bool replaceExistingCoordinates() const;
    bool rememberObservation() const;
    // Renaming the photos' files with their observation's species' name, and which name.
    bool renameFiles() const;
    bool renameWithCommonName() const;
    QString renameName(const taxonomy::Observation &obs) const;

    // The rows selected, with the observation on show, or with none; then on
    // to the next that needs a decision.
    void useShownForSelected();
    void unmatchSelected();
    void tickSelected();        // ticks them, or unticks them when all are
    void matchAutomatically();  // forgets what was done by hand

    // Seconds the camera's clock was behind (added to the photos' times, for
    // matching only).
    void setClockOffset(qint64 seconds);
    qint64 clockOffset() const { return m_context.clockOffset; }
    std::optional<qint64> suggestedOffset() const { return m_suggested; }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    static constexpr int kMaxPages = 3;   // of 200 for each run of days: more than a day's observations
    enum Column { PhotoColumn, ApartColumn, ObservationColumn };
    enum Filter { All, Attention, Without, Matched };

    struct Row
    {
        qint64 observation = 0;   // 0: not paired
        bool byHand = false;      // paired, accepted or unmatched by the user
        bool ticked = false;
        bool unticked = false;    // by the user: stays so while its observation does
        inat::ObservationMatcher::Verdict verdict;
    };

    void search(QList<QDate> days);
    void runSearch(int run, int page);
    void rematch();             // the pairs again, from what's been found
    void setObservation(int row, qint64 id);   // by hand
    void refreshRows();
    void refreshRow(int row);
    void refreshCounts();       // the summary, chips, copy panel and Apply
    void applyFilter();
    void showCurrent();         // the pair panel, for the current row
    void updateChosen();        // "This photo, after Apply"
    void goToNext(int from);    // the next row that needs a decision
    int currentRow() const;
    QList<int> selectedRows() const;
    void contextMenu(const QPoint &pos);
    const taxonomy::Observation *observation(qint64 id) const;

    net::INatClient &m_inat;
    net::PhotoCache &m_photos;
    thumb::ThumbnailCache *m_thumbs = nullptr;
    QString m_userLogin;
    Selection m_selection;
    QList<Selection::Photo> m_items;   // the photos, in time order
    QList<Row> m_rows;                 // one for each
    inat::ObservationMatcher::Context m_context;
    std::optional<qint64> m_suggested;
    bool m_suggestionDone = false;     // taken, or the clock set by hand
    bool m_anyTimed = false;
    QList<std::pair<QDate, QDate>> m_runs;   // the days being searched
    QSet<QDate> m_searchedDays;
    QList<taxonomy::Observation> m_found;
    QString m_failure;
    Window m_window = Window::Minutes;
    bool m_searched = false;
    bool m_syncing = false;
    bool m_focused = false;            // one photo: the keyboard has gone to its observations
    Filter m_filter = All;

    QLabel *m_summary = nullptr;
    DialogMessage *m_status = nullptr;
    QWidget *m_clockRow = nullptr;
    DialogMessage *m_clockMessage = nullptr;
    QPushButton *m_allow = nullptr;
    QToolButton *m_chips[4] = {};
    QComboBox *m_windowBox = nullptr;
    QComboBox *m_clock = nullptr;
    QTimeEdit *m_clockBy = nullptr;
    QTreeWidget *m_tree = nullptr;
    MatchPairPanel *m_pair = nullptr;
    MatchCopyPanel *m_copy = nullptr;
    QLabel *m_applySummary = nullptr;
    QDialogButtonBox *m_buttons = nullptr;
};

} // namespace pl
