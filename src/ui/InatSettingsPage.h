#pragma once

#include <QWidget>

class QButtonGroup;
class QCheckBox;
class QComboBox;
class QSpinBox;

namespace pl {

class Application;
class InatAccountBar;

// Settings > iNaturalist (Advanced only): the account (as in the account
// chip's pop-up), how near in time an observation must be to be matched,
// Identify's choices, and how uploads are grouped and with what
// geoprivacy. Each saved at once; read again whenever the page is shown,
// since the tools change them too.
class InatSettingsPage : public QWidget
{
    Q_OBJECT

public:
    explicit InatSettingsPage(Application &app, QWidget *parent = nullptr);

    void sync();

signals:
    // The username or token was saved here: other account bars follow.
    void accountChanged();

protected:
    void showEvent(QShowEvent *event) override;

private:
    Application &m_app;
    InatAccountBar *m_account = nullptr;
    QButtonGroup *m_window = nullptr;
    QCheckBox *m_treesOnly = nullptr;
    QCheckBox *m_identifyCommon = nullptr;
    QCheckBox *m_renameCommon = nullptr;
    QComboBox *m_geoprivacy = nullptr;
    QSpinBox *m_gap = nullptr;
    QCheckBox *m_byDistance = nullptr;
    QSpinBox *m_distance = nullptr;
    bool m_syncing = false;
};

} // namespace pl
