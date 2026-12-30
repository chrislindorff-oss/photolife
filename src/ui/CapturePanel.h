#pragma once

#include "ui/PhotoPanel.h"

#include <QMap>
#include <QModelIndexList>
#include <QPersistentModelIndex>

class QPushButton;

namespace pl {

class KeyChips;

// Beside a photo grid (All Library Photos and the Reference Tree's photo
// tabs): the photo in focus, or a summary of the photos selected, and
// buttons for what the grid's keys do. It reads the grid model's
// CaptureListModel roles. The buttons never take the keyboard, so the keys
// keep working on the grid.
class CapturePanel : public PhotoPanel
{
    Q_OBJECT

public:
    // LookForIt and RemoveMissing are for photos whose files are missing; their
    // buttons show only then.
    enum class Action { FullSize, BestShot, SetLocation, MatchInat, Upload, Reveal, LookForIt, RemoveMissing, Reject };
    Q_ENUM(Action)

    explicit CapturePanel(QWidget *parent = nullptr);
    // `selected`: every selected photo (any column-0 indexes); `current`: the
    // one in focus, shown when only one is selected.
    void setSelection(const QModelIndexList &selected, const QModelIndex &current);
    // Basic features: no Match or Upload (they need iNaturalist).
    void setAdvanced(bool advanced);
    QPushButton *button(Action action) const { return m_buttons.value(action); }
    // Best Shot adds (true) or removes (false), for the selection now.
    bool bestShotAdds() const { return m_bestAdds; }
    // Reject rejects (true) or keeps them again (false: all are rejects).
    bool rejectAdds() const { return m_rejectAdds; }

signals:
    void actionRequested(pl::CapturePanel::Action action);

private:
    void refresh();
    void showOne(const QModelIndex &index);
    void showMany();
    void updateButtons();

    QList<QPersistentModelIndex> m_selected;
    QPersistentModelIndex m_current;
    bool m_advanced = true;
    bool m_bestAdds = true;
    bool m_rejectAdds = true;
    QMap<Action, QPushButton *> m_buttons;
    QList<KeyChips *> m_chips;
};

} // namespace pl
