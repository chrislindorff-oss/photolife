#pragma once

#include "organise/CardImporter.h"

#include <QFuture>
#include <QObject>

#include <atomic>
#include <memory>

namespace pl {

// An Import from Card running in the background: the copying happens on a
// worker while PhotoLife stays usable, and nothing comes to the front when
// it's done. One at a time.
class CardImportJob : public QObject
{
    Q_OBJECT

public:
    struct Request
    {
        QList<organise::CardImporter::Source> files;   // from CardImporter::survey()
        QString source;                                 // the card, for messages
        QString destination;
        QString folderName;                             // "Anakie": after each folder's date
        bool again = false;                             // copy those imported before too
    };

    explicit CardImportJob(QObject *parent = nullptr);
    ~CardImportJob() override;   // stops a running import and waits for it

    bool isRunning() const { return m_running; }
    const Request &request() const { return m_request; }
    int done() const { return m_done; }
    int total() const { return m_total; }

    void start(const Request &request);   // ignored while one runs
    void stop();                          // what's copied so far stays
    void waitForFinished();               // after stop(): the worker has let go of the card

signals:
    void started();
    void progress(int done, int total);
    void finished(const pl::organise::CardImporter::Result &result);

private:
    Request m_request;
    QFuture<organise::CardImporter::Result> m_future;
    std::shared_ptr<std::atomic<bool>> m_cancel;
    bool m_running = false;
    int m_done = 0;
    int m_total = 0;
};

} // namespace pl
