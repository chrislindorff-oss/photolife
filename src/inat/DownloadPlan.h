#pragma once

#include "collection/FileNamePattern.h"
#include "inat/InatImportService.h"
#include "scan/LibraryRenamer.h"

#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

namespace pl::inat {

// Where downloaded photos go and what they're called, as last chosen.
struct DownloadChoices
{
    bool newFolder = true;      // a new one inside `parent`, else `folder` as it is
    QString folder;
    QString parent;
    bool speciesFolders = false;
    scan::LibraryRenamer::NameForm folderForm = scan::LibraryRenamer::NameForm::Common;
    collection::FileNamePattern pattern;   // empty: never chosen

    QJsonObject toJson() const;
    static DownloadChoices fromJson(const QJsonObject &json);
    bool operator==(const DownloadChoices &) const = default;
};

// Works out each photo's folder and file name before anything is
// downloaded, so they can be shown.
class DownloadPlan
{
public:
    // What's in the folders photos could go into, each read once.
    class Folders
    {
    public:
        struct Listing
        {
            bool exists = false;
            QSet<QString> stems;                 // file names without extensions, lower case
            QHash<QString, QString> subfolders;  // lower case -> as it's written
        };
        const Listing &at(const QString &path);
        void forget() { m_listings.clear(); }

    private:
        QHash<QString, Listing> m_listings;
    };

    struct Options
    {
        QString folder;
        bool speciesFolders = false;
        scan::LibraryRenamer::NameForm folderForm = scan::LibraryRenamer::NameForm::Common;
        collection::FileNamePattern pattern;
        QString author;
    };

    struct File
    {
        QString subfolder;        // empty: straight in the folder
        bool newSubfolder = false;
        QString fileName;
        bool numbered = false;    // its name was taken, by a file there or a photo before it
        QString path(const QString &folder) const;
    };

    // One for each item, in order. A name is taken when any file in the
    // folder has it, whatever its extension or capitals: files that share a
    // name are one photo to the library (a RAW and its JPEG).
    static QList<File> plan(const QList<ImportItem> &items, const Options &options, Folders &folders);

    // What `item`'s name can be built from. With no common name, its
    // scientific name stands in, unless the pattern has that as well.
    static collection::NameFields fieldsFor(const ImportItem &item, const collection::FileNamePattern &pattern);

    // The ready-made names, the first being what downloads were always called.
    static QList<collection::FileNamePattern> presets();
    static collection::FileNamePattern defaultPattern() { return presets().first(); }

    // `wanted`, or "wanted 2"... if `parent` has something of that name.
    static QString freeFolderName(const QString &parent, const QString &wanted);
    // The first free "name - 2.jpg", "name - 3.jpg"... beside `path`.
    static QString nextFree(const QString &path);
};

} // namespace pl::inat
