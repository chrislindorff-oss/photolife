#pragma once

#include <QDialog>
#include <QList>
#include <QTimer>

#include <optional>

#include "taxonomy/ProjectBuilder.h"

class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;

namespace pl::net {
class INatClient;
}

namespace pl {

// New Reference Tree: one dialog. Type a group and, optionally, a region; the
// matches come from iNaturalist as you type, and picking one settles it
// exactly (its iNaturalist id, so its rank too). The tree's name is filled in
// from them ("Orchids of Victoria") until edited by hand, and how many species
// iNaturalist has recorded there is shown before anything is built.
class NewProjectDialog : public QDialog
{
    Q_OBJECT

public:
    explicit NewProjectDialog(net::INatClient &inat, QWidget *parent = nullptr);

    // The picked taxon and region, confirmed; the rank comes with the taxon.
    taxonomy::ProjectBuilder::Request request() const;

    // "<Common name> of <Region>": the scientific name when there's no common
    // one, "of the World" with no region.
    static QString suggestedName(const taxonomy::Taxon &taxon, const std::optional<taxonomy::Place> &place);

    // For tests: how long typing waits before asking iNaturalist.
    void setLookupDelay(int ms);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void searchTaxa();
    void searchPlaces();
    void pickTaxon(int row);
    void pickPlace(int row);
    void clearTaxon();
    void clearPlace();
    void refreshName();
    void countSpecies();
    void updateBuildState();

    net::INatClient &m_inat;
    QLineEdit *m_taxonSearch = nullptr;
    QListWidget *m_taxa = nullptr;
    QLabel *m_taxonNote = nullptr;
    QLineEdit *m_placeSearch = nullptr;
    QListWidget *m_places = nullptr;
    QLabel *m_placeNote = nullptr;
    QLineEdit *m_name = nullptr;
    QLabel *m_size = nullptr;
    QPushButton *m_build = nullptr;

    QTimer m_taxonTimer;
    QTimer m_placeTimer;
    int m_taxonSeq = 0;
    int m_placeSeq = 0;
    int m_countSeq = 0;
    QList<taxonomy::Taxon> m_taxonResults;
    QList<taxonomy::Place> m_placeResults;
    std::optional<taxonomy::Taxon> m_taxon;
    std::optional<taxonomy::Place> m_place;
    bool m_nameEdited = false;
};

} // namespace pl
