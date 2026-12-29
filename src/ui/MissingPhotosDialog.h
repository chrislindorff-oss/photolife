#pragma once

#include "scan/CatalogueMaintenance.h"

#include <QDialog>
#include <QList>

class QLabel;
class QListWidget;
class QPushButton;

namespace pl {

// Library > Remove Photos With Missing Files: the catalogued photos whose
// files aren't on the drive any more, each ticked, so you can untick the ones
// to keep before they're dropped from the catalogue. No file is touched.
class MissingPhotosDialog : public QDialog
{
    Q_OBJECT

public:
    explicit MissingPhotosDialog(const QList<scan::CatalogueMaintenance::MissingCapture> &missing,
                                 QWidget *parent = nullptr);

    // The capture ids still ticked.
    QList<int> ticked() const;

private:
    void setAllTicked(bool on);
    void update();

    QListWidget *m_list = nullptr;
    QLabel *m_summary = nullptr;
    QPushButton *m_remove = nullptr;
};

} // namespace pl
