#pragma once

#include "scan/CatalogueMaintenance.h"

#include <QDialog>
#include <QList>

class QLabel;
class QListWidget;
class QPushButton;

namespace pl {

// Library > Missing Photos: the catalogued photos whose files aren't where
// PhotoLife has them any more, each ticked. Look for Them… searches a folder
// for the ticked ones (moved or renamed outside PhotoLife) to point the
// catalogue at them again; Remove drops the ticked ones from the catalogue.
// No file is touched either way.
//
// After a search, the ones still not found come back in the second round:
// remove them, look somewhere else, or keep them as they are.
class MissingPhotosDialog : public QDialog
{
    Q_OBJECT

public:
    enum class Round { First, AfterSearch };
    enum class Choice { Cancel, LookForThem, Remove };

    explicit MissingPhotosDialog(const QList<scan::CatalogueMaintenance::MissingCapture> &missing,
                                 QWidget *parent = nullptr, Round round = Round::First,
                                 const QString &searchedFolder = {});

    // The capture ids still ticked.
    QList<int> ticked() const;
    Choice choice() const { return m_choice; }

private:
    void setAllTicked(bool on);
    void update();
    void finish(Choice choice);

    QListWidget *m_list = nullptr;
    QLabel *m_summary = nullptr;
    QPushButton *m_remove = nullptr;
    QPushButton *m_look = nullptr;
    Choice m_choice = Choice::Cancel;
};

} // namespace pl
