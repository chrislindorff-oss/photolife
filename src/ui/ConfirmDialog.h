#pragma once

#include <QDialog>
#include <QString>
#include <QStringList>

class QCheckBox;

namespace pl {

// The question PhotoLife asks before something that matters: deleting,
// overwriting, something that can't be undone, goes public or takes long.
// Plain words for what happens, the files or photos involved when there's a
// list, and the button that does it named for what it does -- marked red
// when it's risky, with Cancel then the default.
struct Confirm
{
    QString title;         // the window's title ("Delete Reference Tree")
    QString text;          // what happens, in plain words
    QString detail;        // a muted second paragraph, if any
    QStringList items;     // what it applies to: files, photos, folders
    QString accept;        // the button that does it ("Delete", "Replace")
    bool risky = false;    // red accept button, Cancel the default
    QStringList extra;     // more choices, between accept and Cancel
    QString cancel;        // Cancel's own label, if not "Cancel"
    int byDefault = -2;    // Enter's choice (0, 1.. extra, -1 Cancel); -2: Cancel if risky, else accept
    QString option;        // a tick box under the words ("Also delete the working copy"), if any
};

class ConfirmDialog : public QDialog
{
    Q_OBJECT

public:
    ConfirmDialog(const Confirm &confirm, QWidget *parent = nullptr);

    // 0: accept; 1, 2...: the extra choices in order; -1: cancelled.
    // `option`, if given, says whether Confirm::option was ticked.
    static int choose(QWidget *parent, const Confirm &confirm, bool *option = nullptr);
    static bool ask(QWidget *parent, const Confirm &confirm, bool *option = nullptr)
    {
        return choose(parent, confirm, option) == 0;
    }

    int choice() const { return m_choice; }
    bool optionTicked() const;

    // The list shows at most this many; the rest are counted.
    static constexpr int kMaxItems = 200;

private:
    int m_choice = -1;
    QCheckBox *m_option = nullptr;
};

} // namespace pl
