#pragma once

#include <QWidget>

class QLabel;
class QProgressBar;
class QPushButton;

namespace pl {

// What a tab is doing while it asks iNaturalist something (searching,
// comparing, checking, uploading), the same on every iNaturalist tool: a line
// saying what, a progress bar (busy when how much is unknown) and Stop. Hidden
// when idle with nothing to say; after a run it keeps its last message,
// muted, until the next.
class RunStrip : public QWidget
{
    Q_OBJECT

public:
    explicit RunStrip(QWidget *parent = nullptr);

    // `total` 0: busy, how much unknown.
    void start(const QString &text, int total = 0);
    void progress(int done, int total, const QString &text = {});
    void setText(const QString &text);   // while running, or the idle message
    // Done: `message` stays, muted (none: the strip hides).
    void finish(const QString &message = {});
    // Idle, with something to say ("Stopping…" is a setText while running).
    void say(const QString &message) { finish(message); }

    bool isRunning() const { return m_running; }
    QString text() const;
    QPushButton *stopButton() const { return m_stop; }
    // The tab's own Stop logic decides; Stop only asks.
    void setStoppable(bool stoppable);

signals:
    void stopRequested();
    void runningChanged(bool running);

private:
    void update();

    QLabel *m_text = nullptr;
    QProgressBar *m_bar = nullptr;
    QPushButton *m_stop = nullptr;
    bool m_running = false;
    bool m_stoppable = true;
};

} // namespace pl
