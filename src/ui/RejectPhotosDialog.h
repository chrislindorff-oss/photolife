#pragma once

#include <QDialog>
#include <QString>

class QCheckBox;
class QLabel;
class QPushButton;

namespace pl {

class DialogMessage;
class Settings;

// R in the library: "Reject 3 photos?" They're hidden everywhere photos are
// shown, nothing is deleted, and the Rejected filter brings them back. A tick
// renames their files "REJECT - ..." too, so they stand out in the folders;
// "Don't ask again" makes that tick the answer from then on (File > Settings
// puts the question back). Says when any are on iNaturalist or best shots.
class RejectPhotosDialog : public QDialog
{
    Q_OBJECT

public:
    struct Input
    {
        int photos = 0;
        QString exampleFile;   // one of them: "DSC_1240.NEF"
        int onInat = 0;        // linked to an iNaturalist observation
        int bestShots = 0;
    };

    RejectPhotosDialog(const Input &input, Settings &settings, QWidget *parent = nullptr);

    bool renameFiles() const;

    // Remembers the tick (the next time's default) and "Don't ask again".
    void accept() override;

private:
    void update();

    Input m_in;
    Settings &m_settings;
    QCheckBox *m_rename = nullptr;
    QLabel *m_example = nullptr;
    QCheckBox *m_dontAsk = nullptr;
    DialogMessage *m_warnings = nullptr;
    QPushButton *m_go = nullptr;
};

} // namespace pl
