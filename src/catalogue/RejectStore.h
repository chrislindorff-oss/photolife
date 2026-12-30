#pragma once

#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

namespace pl::catalogue {

// Photos rejected in the library (R in the photo grids or the viewer). A
// reject is hidden wherever photos are shown -- add notRejectedClause() to
// those queries -- but keeps its match, iNaturalist link and best-shot star,
// so keep() brings it all back. Its files may also be renamed "REJECT - ..."
// to stand out in the folders; keep() names them back. Nothing is deleted.
//
// Give it an open connection name; all calls run on the caller's thread.
class RejectStore
{
public:
    explicit RejectStore(QString connectionName);

    struct Outcome
    {
        int changed = 0;        // photos marked (reject) or unmarked (keep)
        int renamed = 0;        // of them, photos whose files were renamed
        QStringList failures;   // "DSC_1240: why" -- still marked or unmarked, files as they were
    };
    // Marks each photo as a reject; with `renameFiles`, first renames its
    // files "REJECT - <name>" (RAW, JPEG and sidecars together, never
    // overwriting). A photo whose files can't be renamed is still marked.
    Outcome reject(const QList<int> &captureIds, bool renameFiles);
    // Takes the mark off; files reject() renamed get their old name back
    // (or the next free "(n)" when it's taken meanwhile).
    Outcome keep(const QList<int> &captureIds);

    bool isRejected(int captureId) const;
    QSet<int> rejectedAmong(const QList<int> &captureIds) const;
    // The name the photo had before reject() renamed its files; empty: not renamed.
    QString renamedFrom(int captureId) const;

    // SQL conditions on a capture id column (no leading AND): not a reject /
    // a reject. SQLite and PostgreSQL alike.
    static QString notRejectedClause(const QString &idColumn);
    static QString rejectedClause(const QString &idColumn);

    QString error() const { return m_error; }

private:
    // Renames capture `id`'s files to `stem`, keeping the name the catalogue
    // read from them (a "REJECT - " prefix isn't a species). Empty on
    // success (or nothing to do), else why not; `newBase` gets the name.
    QString renameKeepingName(int id, const QString &stem, QString *newBase);

    QString m_connectionName;
    mutable QString m_error;
};

} // namespace pl::catalogue
