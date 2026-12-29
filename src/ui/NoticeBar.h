#pragma once

#include "app/NoticeCenter.h"

#include <QFrame>
#include <QList>

class QHBoxLayout;
class QLabel;
class QPushButton;
class QTimer;
class QToolButton;

namespace pl {

// The strip between the tool bar and the views where results and problems
// show instead of message boxes: the tone's mark, a line or two of text, up
// to two buttons, Details… for a list, and ✕. The newest notice is on top;
// closing it shows the next one still open (up to five), and "+N" steps
// through them. ok and muted notices go by themselves after a few seconds
// (not while the pointer is over the strip); warn and error stay.
class NoticeBar : public QFrame
{
    Q_OBJECT

public:
    explicit NoticeBar(QWidget *parent = nullptr);

    void show(const Notice &notice);
    void closeCurrent();
    void showNext();   // the "+N" chip: the next one waiting, the current to the back

    int count() const { return int(m_stack.size()); }
    const Notice *current() const { return m_stack.isEmpty() ? nullptr : &m_stack.first(); }

    static constexpr int kMaxNotices = 5;

protected:
    void paintEvent(QPaintEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    void present();      // the top of the stack into the widgets
    void fitText();      // two lines at most
    void openDetails();

    QList<Notice> m_stack;
    QLabel *m_glyph;
    QLabel *m_text;
    QList<QPushButton *> m_actionButtons;
    QPushButton *m_details;
    QToolButton *m_more;
    QToolButton *m_close;
    QTimer *m_timer;
    int m_remaining = 0;   // of the timeout, while paused
};

} // namespace pl
