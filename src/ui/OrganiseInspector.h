#pragma once

#include <QDateTime>
#include <QFrame>
#include <QMap>

#include <optional>

class QLabel;
class QPushButton;

namespace pl {

// What the inspector shows about the photo in focus (OrganiseView fills it).
struct InspectorPhoto
{
    bool valid = false;        // false: nothing selected
    int selected = 1;          // how many photos are selected
    QString fileName;          // DSC_1234
    QString kinds;             // "NEF+JPG"
    QDateTime taken;
    bool takenFromExif = true;
    QString runName;           // the run it's in; empty before the first name
    bool namedHere = false;    // the run starts at this photo
    bool unsure = false;
    QString notes;             // the run's notes, summarised
    QString place;             // when Places is on and it's known
    std::optional<double> latitude, longitude;
    bool rejected = false;
    bool best = false;
    bool namingEnd = false;    // the last photo of its taxon
    bool inBurst = false;
    bool sharpest = false;     // ...and the sharpest of it
};

// Beside the photos in Organise New Photos: the photo in focus, and buttons
// for what the keys do (each asks the view, which does just what the key
// does). The buttons never take the keyboard, so the keys keep working.
class OrganiseInspector : public QFrame
{
    Q_OBJECT

public:
    enum class Action { Name, Identify, Reject, Best, EndOfRun, NotSure, SetLocation, Notes, FullSize };
    Q_ENUM(Action)

    explicit OrganiseInspector(QWidget *parent = nullptr);
    void setPhoto(const InspectorPhoto &photo);
    // Basic features: no Identify (it needs an iNaturalist token).
    void setAdvanced(bool advanced);
    QPushButton *button(Action action) const { return m_buttons.value(action); }

signals:
    void actionRequested(pl::OrganiseInspector::Action action);

private:
    void refresh();

    InspectorPhoto m_photo;
    bool m_advanced = true;
    QMap<Action, QPushButton *> m_buttons;
    QWidget *m_details = nullptr;
    QLabel *m_empty = nullptr;
    QLabel *m_title = nullptr;
    QLabel *m_subtitle = nullptr;
    QLabel *m_badges = nullptr;
    QLabel *m_name = nullptr;
    QLabel *m_notes = nullptr;
    QLabel *m_where = nullptr;
};

} // namespace pl
