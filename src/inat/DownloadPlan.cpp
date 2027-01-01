#include "inat/DownloadPlan.h"

#include "util/PathSanitize.h"

#include <QDir>
#include <QFileInfo>

namespace pl::inat {

using collection::FileNamePattern;
using collection::NameFields;
using collection::NameToken;
using scan::LibraryRenamer;
using NameForm = LibraryRenamer::NameForm;

namespace {

constexpr std::pair<NameForm, const char *> kForms[] = {
    {NameForm::Common, "common"},
    {NameForm::Scientific, "scientific"},
    {NameForm::CommonScientific, "commonScientific"},
    {NameForm::ScientificCommon, "scientificCommon"},
};

// A name a folder can have on every system.
QString folderSafe(const QString &name)
{
    QString safe = util::sanitizeFilenameComponent(name);
    while (safe.endsWith(QLatin1Char('.')) || safe.endsWith(QLatin1Char(' ')))
        safe.chop(1);
    return safe;
}

FileNamePattern patternOf(const QList<NameToken> &tokens)
{
    FileNamePattern p;
    for (NameToken t : tokens)
        p.parts.append({t, {}});
    p.separator = QStringLiteral(" - ");
    p.dateFormat = QStringLiteral("ddMMyyyy");
    return p;
}

// The folder among `there` named after the species in any form, or empty.
QString folderNamedFor(const DownloadPlan::Folders::Listing &there, const QString &scientific, const QString &common,
                       NameForm first)
{
    QList<NameForm> forms{first};
    for (const auto &[form, key] : kForms)
        if (form != first)
            forms << form;
    for (NameForm form : std::as_const(forms)) {
        const QString name = folderSafe(LibraryRenamer::speciesName(scientific, common, form)).toLower();
        if (const auto it = there.subfolders.constFind(name); !name.isEmpty() && it != there.subfolders.constEnd())
            return *it;
    }
    return {};
}

} // namespace

QJsonObject DownloadChoices::toJson() const
{
    QString form;
    for (const auto &[f, key] : kForms)
        if (f == folderForm)
            form = QLatin1String(key);
    return {{QStringLiteral("newFolder"), newFolder},
            {QStringLiteral("folder"), folder},
            {QStringLiteral("parent"), parent},
            {QStringLiteral("speciesFolders"), speciesFolders},
            {QStringLiteral("folderForm"), form},
            {QStringLiteral("pattern"), pattern.toJson()}};
}

DownloadChoices DownloadChoices::fromJson(const QJsonObject &json)
{
    DownloadChoices c;
    c.newFolder = json.value(QStringLiteral("newFolder")).toBool(true);
    c.folder = json.value(QStringLiteral("folder")).toString();
    c.parent = json.value(QStringLiteral("parent")).toString();
    c.speciesFolders = json.value(QStringLiteral("speciesFolders")).toBool();
    for (const auto &[f, key] : kForms)
        if (json.value(QStringLiteral("folderForm")).toString() == QLatin1String(key))
            c.folderForm = f;
    c.pattern = FileNamePattern::fromJson(json.value(QStringLiteral("pattern")).toObject());
    return c;
}

const DownloadPlan::Folders::Listing &DownloadPlan::Folders::at(const QString &path)
{
    const QString clean = QDir::cleanPath(path);
    if (const auto it = m_listings.constFind(clean); it != m_listings.constEnd())
        return *it;
    Listing listing;
    const QDir dir(clean);
    listing.exists = !path.isEmpty() && dir.exists();
    if (listing.exists) {
        const QFileInfoList entries =
            dir.entryInfoList(QDir::Files | QDir::Dirs | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
        for (const QFileInfo &e : entries) {
            if (e.isDir())
                listing.subfolders.insert(e.fileName().toLower(), e.fileName());
            else
                listing.stems.insert(e.completeBaseName().toLower());
        }
    }
    return *m_listings.insert(clean, listing);
}

QString DownloadPlan::File::path(const QString &folder) const
{
    const QDir dir(folder);
    return subfolder.isEmpty() ? dir.filePath(fileName) : QDir(dir.filePath(subfolder)).filePath(fileName);
}

NameFields DownloadPlan::fieldsFor(const ImportItem &item, const FileNamePattern &pattern)
{
    NameFields f;
    f.scientificName = item.taxonName;
    if (item.commonName != item.taxonName)
        f.commonName = item.commonName;
    if (f.commonName.isEmpty() && !pattern.uses(NameToken::ScientificName))
        f.commonName = f.scientificName;
    const QDate day = QDate::fromString(item.observedOn.left(10), Qt::ISODate);
    f.hasTime = item.observedAt.isValid();
    if (f.hasTime)
        f.captured = item.observedAt;
    else if (day.isValid())
        f.captured = QDateTime(day, QTime(0, 0));
    f.place = item.placeGuess;
    f.observationId = item.observationId;
    f.originalStem = QStringLiteral("inat-%1-%2").arg(item.observationId).arg(item.photoId);
    return f;
}

QList<DownloadPlan::File> DownloadPlan::plan(const QList<ImportItem> &items, const Options &options, Folders &folders)
{
    const FileNamePattern pattern = options.pattern.isEmpty() ? defaultPattern() : options.pattern;
    const bool sequenced = pattern.uses(NameToken::Sequence);
    const Folders::Listing top = folders.at(options.folder);
    QHash<QString, QSet<QString>> used;     // by subfolder, lower case
    QHash<QString, QString> made;           // new subfolders: lower case -> name
    QHash<QString, int> sequences;
    QHash<QString, int> numbers;            // the last " - 2" given to a name

    QList<File> out;
    out.reserve(items.size());
    for (const ImportItem &item : items) {
        File file;
        if (options.speciesFolders && !item.taxonName.isEmpty()) {
            file.subfolder = folderNamedFor(top, item.taxonName, item.commonName, options.folderForm);
            if (file.subfolder.isEmpty() && !item.speciesName.isEmpty())
                file.subfolder = folderNamedFor(top, item.speciesName, item.speciesCommonName, options.folderForm);
            if (file.subfolder.isEmpty()) {
                const QString name =
                    folderSafe(LibraryRenamer::speciesName(item.taxonName, item.commonName, options.folderForm));
                if (!name.isEmpty()) {
                    file.newSubfolder = true;
                    file.subfolder = *made.insert(name.toLower(), made.value(name.toLower(), name));
                }
            }
        }

        const QString key = file.subfolder.toLower();
        const auto taken = [&](const QString &stem) {
            const QString lower = stem.toLower();
            if (used.value(key).contains(lower))
                return true;
            if (file.newSubfolder)
                return false;
            const QString dir = file.subfolder.isEmpty() ? options.folder : QDir(options.folder).filePath(file.subfolder);
            return folders.at(dir).stems.contains(lower);
        };

        NameFields fields = fieldsFor(item, pattern);
        fields.author = options.author;
        QString stem;
        if (sequenced) {
            // fields.sequence is 0 here: the name without its number.
            int &n = sequences[key + QLatin1Char('\n') + pattern.renderParts(fields).toLower()];
            do {
                fields.sequence = ++n;
                stem = pattern.render(fields);
            } while (taken(stem) && n < 100000 && stem.contains(QString::number(n)));
        } else {
            stem = pattern.render(fields);
        }
        const QString base = stem;
        if (taken(stem)) {
            int &n = numbers[key + QLatin1Char('\n') + base.toLower()];
            n = std::max(n, 1);
            do
                stem = QStringLiteral("%1 - %2").arg(base).arg(++n);
            while (taken(stem));
            file.numbered = true;
        }
        used[key].insert(stem.toLower());
        file.fileName = stem + QStringLiteral(".jpg");
        out << file;
    }
    return out;
}

QList<FileNamePattern> DownloadPlan::presets()
{
    return {patternOf({NameToken::ScientificName, NameToken::Place, NameToken::DateTaken}),
            patternOf({NameToken::CommonName, NameToken::Place, NameToken::DateTaken}),
            patternOf({NameToken::CommonAndScientific, NameToken::Place, NameToken::DateTaken}),
            patternOf({NameToken::DateTaken, NameToken::CommonName})};
}

QString DownloadPlan::freeFolderName(const QString &parent, const QString &wanted)
{
    Folders folders;
    const Folders::Listing &there = folders.at(parent);
    QString name = wanted;
    for (int n = 2; there.subfolders.contains(name.toLower()); ++n)
        name = QStringLiteral("%1 (%2)").arg(wanted).arg(n);
    return name;
}

QString DownloadPlan::nextFree(const QString &path)
{
    const QFileInfo info(path);
    Folders folders;
    const Folders::Listing &there = folders.at(info.absolutePath());
    for (int n = 2;; ++n) {
        const QString stem = QStringLiteral("%1 - %2").arg(info.completeBaseName()).arg(n);
        if (!there.stems.contains(stem.toLower()))
            return info.dir().filePath(stem + QLatin1Char('.') + info.suffix());
    }
}

} // namespace pl::inat
