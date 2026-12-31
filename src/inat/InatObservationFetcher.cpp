#include "inat/InatObservationFetcher.h"

#include "net/INatClient.h"

#include <QPointer>

#include <algorithm>

namespace pl::inat {

InatObservationFetcher::InatObservationFetcher(net::INatClient &inat, QObject *parent)
    : QObject(parent), m_inat(inat)
{
}

void InatObservationFetcher::begin(const QString &userLogin, const net::PlaceFilter &places)
{
    m_running = true;
    m_cancelled = false;
    m_userLogin = userLogin;
    m_places = places;
    m_batchIndex = 0;
    m_candidates.clear();
    m_batches.clear();
}

void InatObservationFetcher::startAll(const QString &userLogin, const net::PlaceFilter &places, qint64 taxonId)
{
    if (m_running)
        return;
    begin(userLogin, places);
    m_allTaxonId = taxonId;
    m_idAbove = 0;
    m_allTotal = 0;
    emit progress(0, 0, 0);
    fetchAllPage();
}

void InatObservationFetcher::fetchAllPage()
{
    if (checkCancelled())
        return;

    m_inat.fetchAllObservations(
        m_userLogin, m_places, m_allTaxonId, m_idAbove, [this, self = QPointer<InatObservationFetcher>(this)](net::Outcome<net::ObservationPage> out) {
            if (!self)
                return;   // gone while the request was out
            if (checkCancelled())
                return;
            if (!out.ok()) {
                fail(out.error);
                return;
            }
            if (m_idAbove == 0)
                m_allTotal = out.value.totalResults;
            if (out.value.results.isEmpty()) {
                succeed();
                return;
            }
            for (const taxonomy::Observation &obs : out.value.results) {
                m_candidates.append({obs, false, {}});
                m_idAbove = std::max(m_idAbove, obs.id);
            }
            emit progress(int(m_candidates.size()), m_allTotal, int(m_candidates.size()));
            fetchAllPage();
        });
}

void InatObservationFetcher::start(const QString &userLogin, const QList<qint64> &taxonIds,
                                   const net::PlaceFilter &places)
{
    if (m_running)
        return;
    begin(userLogin, places);

    for (int i = 0; i < taxonIds.size(); i += kBatchSize)
        m_batches.append(taxonIds.mid(i, kBatchSize));

    emit progress(0, m_batches.size(), 0);
    fetchNextBatch();
}

bool InatObservationFetcher::checkCancelled()
{
    if (!m_running)
        return true;   // already finished: swallow any late callback
    if (m_cancelled) {
        fail(QStringLiteral("cancelled"));
        return true;
    }
    return false;
}

void InatObservationFetcher::fetchNextBatch()
{
    if (checkCancelled())
        return;
    if (m_batchIndex >= m_batches.size()) {
        succeed();
        return;
    }
    m_page = 1;
    m_batchFetchedCount = 0;
    fetchPage();
}

void InatObservationFetcher::fetchPage()
{
    if (checkCancelled())
        return;

    m_inat.fetchObservations(
        m_userLogin, m_batches.at(m_batchIndex), m_places, QDate(), QDate(), m_page,
        [this, self = QPointer<InatObservationFetcher>(this)](net::Outcome<net::ObservationPage> out) {
            if (!self)
                return;   // gone while the request was out
            if (checkCancelled())
                return;
            if (!out.ok()) {
                fail(out.error);
                return;
            }

            for (const taxonomy::Observation &obs : out.value.results)
                m_candidates.append({obs, false, {}});
            m_batchFetchedCount += out.value.results.size();
            emit progress(m_batchIndex, m_batches.size(), m_candidates.size());

            if (m_batchFetchedCount < out.value.totalResults && !out.value.results.isEmpty()) {
                ++m_page;
                fetchPage();
                return;
            }

            ++m_batchIndex;
            fetchNextBatch();
        });
}

void InatObservationFetcher::fail(const QString &error)
{
    m_running = false;
    emit finished(false, error, {});
}

void InatObservationFetcher::succeed()
{
    m_running = false;
    emit finished(true, QString(), m_candidates);
}

} // namespace pl::inat
