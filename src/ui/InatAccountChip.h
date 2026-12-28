#pragma once

#include <QToolButton>

class QFrame;

namespace pl {

class InatAccountBar;

// The iNaturalist account, at the right of the iNaturalist tools' tabs: who
// you are and whether you're signed in ("chrisl · signed in"), or "Set Up
// Account" in the accent colour. Click it for the fields (username, token,
// Get Token…) in a pop-up; they're saved when it closes.
class InatAccountChip : public QToolButton
{
    Q_OBJECT

public:
    // Takes `bar` into its pop-up.
    explicit InatAccountChip(InatAccountBar *bar, QWidget *parent = nullptr);

    void showPopup();
    QFrame *popup() const { return m_popup; }
    // "chrisl · signed in", from the fields as they are.
    static QString textFor(const QString &username, const QString &token);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void refresh();

    InatAccountBar *m_bar = nullptr;
    QFrame *m_popup = nullptr;
};

} // namespace pl
