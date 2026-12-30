#pragma once

#include <QDialog>
#include <QList>
#include <QString>

class QCheckBox;
class QLabel;
class QListWidget;
class QPushButton;
class QRadioButton;

namespace pl {

class DialogMessage;
class Settings;

// Organise into Folders: what to do with the download folder's photos, and a
// preview of exactly what that does -- each species folder with an example
// of its new file name, the rejects, and the photos left alone -- that
// follows the choice. The button says what it'll do ("Move 102 Photos").
//
// Three choices: move into species folders (names kept), move and rename,
// or rename only (left in the folder). Rejects go to Rejects when moving and
// stay when renaming only; either way "Rename the rejects" gives them
// "REJECT - " names, to tell them from the rest. The choices are remembered
// in Settings when the dialog is accepted.
class OrganiseConfirmDialog : public QDialog
{
    Q_OBJECT

public:
    struct Group
    {
        QString folderName;    // "Flame Robin", "Pterostylis cf. nana"
        int photos = 0;
        QString exampleFile;   // its first photo's file: "DSC_1234.NEF"
        QString renamedFile;   // ...renamed: "Flame Robin - Anakie, Victoria, 2025-10-18.NEF"
        bool hasBestShot = false;
    };
    struct Input
    {
        QString folder;            // the download folder
        QList<Group> groups;       // the named runs' folders
        int rejects = 0;
        QString rejectExample;     // a reject's file: "DSC_1240.NEF"
        QString rejectRenamed;     // ...renamed: "REJECT - DSC_1240.NEF"
        int unnamed = 0;           // before the first name: left alone
        int bestShots = 0;         // rated 5 stars on the way
        int placesToFind = 0;      // looked up on OpenStreetMap when renaming
    };
    enum class Action { Move, MoveRename, RenameOnly };
    struct Choice
    {
        bool rename = false;
        bool inPlace = false;
        bool renameRejects = false;
    };

    OrganiseConfirmDialog(const Input &input, Settings &settings, QWidget *parent = nullptr);

    Action action() const;
    void setAction(Action action);
    Choice choice() const;
    // What the button would do now, e.g. "Move 102 Photos" (for tests).
    QString goText() const;

    void accept() override;

private:
    void update();
    int photosInGroups() const;

    Input m_in;
    Settings &m_settings;
    QRadioButton *m_move = nullptr;
    QRadioButton *m_moveRename = nullptr;
    QRadioButton *m_renameOnly = nullptr;
    QCheckBox *m_renameRejects = nullptr;
    bool m_rejectsChoice[2] = {false, true};   // moving, in place: as ticked for each
    QLabel *m_summary = nullptr;
    QListWidget *m_preview = nullptr;
    DialogMessage *m_notes = nullptr;
    QPushButton *m_go = nullptr;
    bool m_updating = false;
};

} // namespace pl
