#pragma once

#include <QWidget>

class QLabel;
class QProgressBar;
class QToolButton;

namespace pl {

// A task running in the background, in the status bar: what it's doing, a
// small progress bar and Stop. Never a window, so it never takes the focus
// from what you're doing -- here or in another program.
class StatusTaskWidget : public QWidget
{
    Q_OBJECT

public:
    explicit StatusTaskWidget(QWidget *parent = nullptr);

    // Shows it: `text` says what's running; busy until setProgress().
    void start(const QString &text);
    void setText(const QString &text);
    // `total` <= 0: busy (no end known yet).
    void setProgress(int done, int total);
    // Stop was pressed: says so until finish().
    void setStopping();
    void finish();   // hides it

signals:
    void stopRequested();

private:
    QLabel *m_label = nullptr;
    QProgressBar *m_bar = nullptr;
    QToolButton *m_stop = nullptr;
};

} // namespace pl
