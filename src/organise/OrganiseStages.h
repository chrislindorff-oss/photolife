#pragma once

#include <QString>

#include <array>

namespace pl::organise {

class OrganiseSession;
struct OrganisePlan;

// The stages of sorting a download folder, in the order they're usually
// done. None is locked: they're a guide to where the job is, and Organise
// New Photos shows them as a strip with each one's tools under it.
enum class Stage { BringIn, NameCull, Locate, Organise, Library };
constexpr int kStageCount = 5;

// What the session itself can't know about its folder.
struct StageFacts
{
    bool organisedHere = false;      // an Organise into Folders done here can be undone
    bool awaiting = false;           // imported from a card, not catalogued until organised
    bool inLibrary = false;          // under one of the library's folders
    int onTrackWithoutLocation = 0;  // photos without a location the GPS track covers
};

struct StageStatus
{
    bool done = false;
    QString summary;   // one line: "212 named · 41 rejects · 3 unnamed"
};

struct StageReport
{
    std::array<StageStatus, kStageCount> stages;
    // Where to start when a folder is opened: the first stage not done.
    // Locate is optional, so it's skipped unless the track can place photos.
    Stage firstUnfinished = Stage::BringIn;
    const StageStatus &at(Stage s) const { return stages[size_t(s)]; }
};

// The photos read so far count; while more are still to be read the
// summaries say so.
StageReport stagesFor(const OrganiseSession &session, const StageFacts &facts);
// ...with session.plan() already worked out (it's not quick in a big folder).
StageReport stagesFor(const OrganiseSession &session, const StageFacts &facts, const OrganisePlan &plan);

QString stageName(Stage stage);   // "Name & cull"
bool stageIsOptional(Stage stage);

} // namespace pl::organise
