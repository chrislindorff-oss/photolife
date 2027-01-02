#pragma once

#include <QDialog>
#include <QWidget>

class QLabel;
class QLineEdit;
class QPushButton;

namespace pl {

class Application;
class DialogMessage;

// "Data from eBird.org", linked: shown wherever its data is, as its terms ask.
QString ebirdCredit();

// The user's own eBird key: where to get one, a box to paste it in, and
// Check and Save, which asks eBird about it first. Kept in the system
// keychain. In Settings > eBird, and in the window below.
class EbirdKeyBox : public QWidget
{
    Q_OBJECT

public:
    explicit EbirdKeyBox(Application &app, QWidget *parent = nullptr);

    // Whether there's a key, again (it may have been changed elsewhere).
    void sync();

signals:
    void saved();   // eBird took the key, and it's kept

private:
    void check();
    void updateButtons();

    Application &m_app;
    QLineEdit *m_key = nullptr;
    QPushButton *m_check = nullptr;
    QPushButton *m_remove = nullptr;
    DialogMessage *m_message = nullptr;
    int m_checking = 0;   // the check running (0: none)
    int m_checks = 0;
};

// Connect eBird: the box above, closed once a key is saved.
class EbirdConnectDialog : public QDialog
{
    Q_OBJECT

public:
    explicit EbirdConnectDialog(Application &app, QWidget *parent = nullptr);
};

} // namespace pl
