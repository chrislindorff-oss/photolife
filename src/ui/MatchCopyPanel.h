#pragma once

#include "inat/ObservationMatcher.h"

#include <QSet>
#include <QWidget>

#include <optional>
#include <utility>

class QCheckBox;
class QGridLayout;
class QLabel;
class QRadioButton;

namespace pl {

// "Copy to your photos": four switches for what the matched photos get from
// their observations, each saying what it does to how many, and the chosen
// photo as it is now and as it will be.
class MatchCopyPanel : public QWidget
{
    Q_OBJECT

public:
    explicit MatchCopyPanel(bool preferCommonName, QWidget *parent = nullptr);

    using Pair = std::pair<inat::MatchPhoto, taxonomy::Observation>;
    // The photos that will be copied to. Each switch the user hasn't touched
    // is on when it would do something.
    void setPairs(const QList<Pair> &pairs);
    // The photo in the row chosen; none: `why` says so.
    void setChosen(const std::optional<Pair> &chosen, const QString &why = {});

    inat::ObservationMatcher::CopyChoices choices() const;   // only what's possible for the pairs
    bool anything() const;      // whether Apply would do anything
    QString summary() const;    // "Species for 18, location for 12, link 19."

signals:
    void changed();

private:
    void refresh();

    QList<Pair> m_pairs;
    std::optional<Pair> m_chosen;
    QString m_why;
    QSet<QCheckBox *> m_touched;
    int m_willName = 0, m_willPlace = 0, m_willRename = 0;

    QCheckBox *m_species = nullptr;
    QCheckBox *m_location = nullptr;
    QCheckBox *m_rename = nullptr;
    QCheckBox *m_link = nullptr;
    QLabel *m_speciesNote = nullptr;
    QLabel *m_locationNote = nullptr;
    QLabel *m_renameNote = nullptr;
    QLabel *m_linkNote = nullptr;
    QWidget *m_locationChoice = nullptr;
    QRadioButton *m_keep = nullptr;
    QRadioButton *m_replace = nullptr;
    QWidget *m_nameChoice = nullptr;
    QRadioButton *m_common = nullptr;
    QRadioButton *m_scientific = nullptr;
    QLabel *m_chosenWhy = nullptr;
    QLabel *m_after[4] = {};
    QLabel *m_what[4] = {};
};

} // namespace pl
