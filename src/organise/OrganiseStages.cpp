#include "organise/OrganiseStages.h"

#include "organise/OrganiseSession.h"

#include <QCoreApplication>
#include <QLocale>
#include <QStringList>

namespace pl::organise {

namespace {

QString tr(const char *text, int n = -1)
{
    return QCoreApplication::translate("OrganiseStages", text, nullptr, n);
}

const QString kDot = QStringLiteral(" · ");

} // namespace

QString stageName(Stage stage)
{
    switch (stage) {
    case Stage::BringIn: return tr("Bring in");
    case Stage::NameCull: return tr("Name & cull");
    case Stage::Locate: return tr("Locate");
    case Stage::Organise: return tr("Organise");
    case Stage::Library: return tr("Library");
    }
    return {};
}

bool stageIsOptional(Stage stage)
{
    return stage == Stage::Locate;
}

StageReport stagesFor(const OrganiseSession &session, const StageFacts &facts)
{
    return stagesFor(session, facts, session.plan());
}

StageReport stagesFor(const OrganiseSession &session, const StageFacts &facts, const OrganisePlan &plan)
{
    StageReport r;
    auto &bringIn = r.stages[size_t(Stage::BringIn)];
    auto &nameCull = r.stages[size_t(Stage::NameCull)];
    auto &locate = r.stages[size_t(Stage::Locate)];
    auto &organise = r.stages[size_t(Stage::Organise)];
    auto &library = r.stages[size_t(Stage::Library)];

    const bool open = !session.folder().isEmpty();
    if (!open) {
        bringIn.summary = tr("No folder open");
        r.firstUnfinished = Stage::BringIn;
        return r;
    }
    const int n = session.count();
    const int total = n + session.pendingCount();
    const QLocale locale;

    // 1 Bring in: a folder of photos to sort (or one sorted already).
    bringIn.done = n > 0 || facts.organisedHere;
    if (n == 0)
        bringIn.summary = facts.organisedHere ? tr("All sorted") : tr("No photos in this folder");
    else if (session.pendingCount() > 0)
        bringIn.summary = tr("%1 of %Ln photo(s) read", total).arg(locale.toString(n));
    else
        bringIn.summary = tr("%Ln photo(s)", n);

    const bool toMove = !plan.folders.isEmpty() || !plan.rejects.isEmpty();

    // 2 Name & cull: every photo in a named run or rejected, none in doubt.
    if (n == 0) {
        nameCull.done = facts.organisedHere;
    } else {
        nameCull.done = plan.unnamed == 0 && session.unsureCount() == 0;
        QStringList parts;
        if (plan.photos() > 0)
            parts << tr("%Ln named", plan.photos());
        if (!plan.rejects.isEmpty())
            parts << tr("%Ln reject(s)", int(plan.rejects.size()));
        if (plan.unnamed > 0)
            parts << (parts.isEmpty() ? tr("Nothing named yet") : tr("%Ln unnamed", plan.unnamed));
        if (session.unsureCount() > 0)
            parts << tr("%Ln not sure", session.unsureCount());
        nameCull.summary = parts.join(kDot);
    }

    // 3 Locate (optional): every photo kept has a location.
    int without = 0;
    for (int i = 0; i < n; ++i) {
        if (!session.isRejected(i) && !session.items().at(i).hasGps())
            ++without;
    }
    locate.done = n > 0 ? without == 0 : facts.organisedHere;
    if (n > 0) {
        if (without == 0) {
            locate.summary = tr("All have a location");
        } else {
            locate.summary = tr("%Ln without a location", without);
            if (facts.onTrackWithoutLocation > 0)
                locate.summary += kDot + tr("%Ln on the track", facts.onTrackWithoutLocation);
        }
    }

    // 4 Organise: done here, with nothing named since that's still to move.
    organise.done = facts.organisedHere && !toMove;
    if (toMove) {
        QStringList parts;
        if (!plan.folders.isEmpty())
            parts << tr("%Ln taxa", int(plan.folders.size()));
        if (!plan.rejects.isEmpty())
            parts << tr("%Ln reject(s)", int(plan.rejects.size()));
        organise.summary = tr("Ready: %1").arg(parts.join(QStringLiteral(", ")));
    } else {
        organise.summary = facts.organisedHere ? tr("Organised") : tr("Nothing to organise yet");
    }

    // 5 Library: catalogued (or it will be, once organised).
    library.done = facts.inLibrary && !facts.awaiting;
    library.summary = facts.awaiting    ? tr("Waiting to join the library")
                      : facts.inLibrary ? tr("In the library")
                                        : tr("Outside the library folders");

    r.firstUnfinished = Stage::Library;
    for (int s = 0; s < kStageCount; ++s) {
        const Stage stage = Stage(s);
        if (r.stages[size_t(s)].done)
            continue;
        if (stage == Stage::Locate && facts.onTrackWithoutLocation == 0)
            continue;
        r.firstUnfinished = stage;
        break;
    }
    return r;
}

} // namespace pl::organise
