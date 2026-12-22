#include "ui/CardImportJob.h"

#include <QFutureWatcher>
#include <QPromise>
#include <QtConcurrent>

namespace pl {

using organise::CardImporter;

CardImportJob::CardImportJob(QObject *parent) : QObject(parent) {}

CardImportJob::~CardImportJob()
{
    stop();
    waitForFinished();
}

void CardImportJob::start(const Request &request)
{
    if (m_running)
        return;
    m_running = true;
    m_request = request;
    m_done = 0;
    m_total = 0;
    m_cancel = std::make_shared<std::atomic<bool>>(false);
    auto cancel = m_cancel;
    auto *watcher = new QFutureWatcher<CardImporter::Result>(this);
    connect(watcher, &QFutureWatcher<CardImporter::Result>::progressValueChanged, this, [this, watcher](int done) {
        m_done = done;
        m_total = watcher->progressMaximum();
        emit progress(m_done, m_total);
    });
    connect(watcher, &QFutureWatcher<CardImporter::Result>::finished, this, [this, watcher] {
        watcher->deleteLater();
        m_running = false;
        emit finished(watcher->result());
    });
    const Request r = request;
    m_future = QtConcurrent::run([r, cancel](QPromise<CardImporter::Result> &promise) {
        promise.setProgressRange(0, 0);
        promise.addResult(CardImporter::import(r.files, r.destination, r.folderName, r.again,
                                               [&promise](int done, int total) {
                                                   promise.setProgressRange(0, total);
                                                   promise.setProgressValue(done);
                                               },
                                               cancel.get()));
    });
    watcher->setFuture(m_future);
    emit started();
}

void CardImportJob::stop()
{
    if (m_cancel)
        *m_cancel = true;
}

void CardImportJob::waitForFinished()
{
    if (m_future.isValid())
        m_future.waitForFinished();
}

} // namespace pl
