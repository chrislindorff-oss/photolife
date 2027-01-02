#include "ui/InatDownloadDialog.h"

#include "net/PhotoCache.h"
#include "scan/FileScanner.h"
#include "settings/Settings.h"
#include "ui/DialogParts.h"
#include "ui/FileNamingDialog.h"
#include "util/PathSanitize.h"

#include <QAbstractTableModel>
#include <QCheckBox>
#include <QComboBox>
#include <QDate>
#include <QDialogButtonBox>
#include <QDir>
#include <QDirIterator>
#include <QFileDialog>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPushButton>
#include <QRadioButton>
#include <QStandardPaths>
#include <QThread>
#include <QTimer>
#include <QTreeView>
#include <QVBoxLayout>

namespace pl {

using collection::FileNamePattern;
using inat::DownloadChoices;
using inat::DownloadPlan;
using scan::FileScanner;
using NameForm = scan::LibraryRenamer::NameForm;

namespace {
constexpr int kCountMost = 5000;   // "more than 5,000" is as good as the number
constexpr int kThumbPx = 40;

Qt::CaseSensitivity pathCase()
{
#ifdef Q_OS_WIN
    return Qt::CaseInsensitive;
#else
    return Qt::CaseSensitive;
#endif
}

bool isAtOrUnder(const QString &path, const QString &root)
{
    const QString p = QDir::cleanPath(path), r = QDir::cleanPath(root);
    return p.compare(r, pathCase()) == 0
           || p.startsWith(r.endsWith(QLatin1Char('/')) ? r : r + QLatin1Char('/'), pathCase());
}
} // namespace

// Each photo with the name and folder it will have.
class DownloadNamesModel : public QAbstractTableModel
{
public:
    DownloadNamesModel(const QList<inat::ImportItem> &items, net::PhotoCache *photos, QObject *parent)
        : QAbstractTableModel(parent), m_items(items), m_photos(photos)
    {
        if (m_photos)
            connect(m_photos, &net::PhotoCache::ready, this, [this](const QString &url) {
                for (int r = 0; r < m_items.size(); ++r)
                    if (m_items.at(r).previewUrl == url)
                        emit dataChanged(index(r, 0), index(r, 0), {Qt::DecorationRole});
            });
    }

    void setFiles(const QList<DownloadPlan::File> &files, const QString &folder)
    {
        m_files = files;
        m_folder = folder;
        if (!m_items.isEmpty())
            emit dataChanged(index(0, 0), index(int(m_items.size()) - 1, 1));
    }

    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(m_items.size()); }
    int columnCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : 2; }

    QVariant headerData(int section, Qt::Orientation orientation, int role) const override
    {
        if (orientation != Qt::Horizontal || role != Qt::DisplayRole)
            return {};
        return section == 0 ? InatDownloadDialog::tr("Will be called") : InatDownloadDialog::tr("Folder");
    }

    QVariant data(const QModelIndex &index, int role) const override
    {
        if (!index.isValid() || index.row() >= m_files.size())
            return {};
        const DownloadPlan::File &f = m_files.at(index.row());
        if (index.column() == 1) {
            if (role == Qt::DisplayRole)
                return f.newSubfolder ? InatDownloadDialog::tr("%1 (new)").arg(f.subfolder) : f.subfolder;
            return {};
        }
        if (role == Qt::DisplayRole)
            return f.fileName;
        if (role == Qt::ToolTipRole) {
            QString tip = m_folder.isEmpty() ? f.fileName : QDir::toNativeSeparators(f.path(m_folder));
            if (f.numbered)
                tip += QLatin1Char('\n') + InatDownloadDialog::tr("Another file has the name, so this one is numbered.");
            return tip;
        }
        if (role == Qt::DecorationRole && m_photos) {
            const QPixmap pm = m_photos->photo(m_items.at(index.row()).previewUrl);
            return pm.isNull() ? QVariant() : QVariant(QIcon(pm));
        }
        return {};
    }

private:
    QList<inat::ImportItem> m_items;
    net::PhotoCache *m_photos;
    QList<DownloadPlan::File> m_files;
    QString m_folder;
};

InatDownloadDialog::InatDownloadDialog(const QList<inat::ImportItem> &items, Settings &settings,
                                       net::PhotoCache *photos, const QString &retryFolder, QWidget *parent)
    : QDialog(parent), m_settings(settings), m_items(items), m_author(settings.exportAuthorName()),
      m_retryFolder(retryFolder)
{
    setWindowTitle(tr("Download from iNaturalist"));
    setModal(true);
    DownloadChoices was = settings.inatDownloadChoices();
    if (!retryFolder.isEmpty()) {
        was.newFolder = false;
        was.folder = retryFolder;
    }
    m_pattern = was.pattern.isEmpty() ? DownloadPlan::defaultPattern() : was.pattern;
    if (was.parent.isEmpty() || !QDir(was.parent).exists()) {
        const QStringList lib = roots();
        was.parent = !lib.isEmpty() ? lib.first() : QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    }

    auto *where = dialogSection(tr("Where to put them"), this);
    m_existing = new QRadioButton(tr("In a folder I &already have"), where);
    m_new = new QRadioButton(tr("In a &new folder"), where);
    m_folder = new QLineEdit(QDir::toNativeSeparators(was.folder), where);
    m_folder->setObjectName(QStringLiteral("downloadFolder"));
    m_folder->setPlaceholderText(tr("Choose a folder"));
    m_folder->setAccessibleName(tr("Folder"));
    m_chooseFolder = new QPushButton(tr("&Choose…"), where);
    m_parent = new QLineEdit(QDir::toNativeSeparators(was.parent), where);
    m_parent->setObjectName(QStringLiteral("downloadParent"));
    m_chooseParent = new QPushButton(tr("C&hoose…"), where);
    m_name = new QLineEdit(where);
    m_name->setObjectName(QStringLiteral("downloadName"));
    m_name->setText(DownloadPlan::freeFolderName(
        was.parent, tr("iNaturalist %1").arg(QDate::currentDate().toString(Qt::ISODate))));
    for (QPushButton *b : {m_chooseFolder, m_chooseParent})
        b->setAutoDefault(false);
    auto *inside = new QLabel(tr("&Inside"), where);
    inside->setBuddy(m_parent);
    auto *named = new QLabel(tr("Na&med"), where);
    named->setBuddy(m_name);

    m_species = new QCheckBox(tr("A folder for each &species, named by"), where);
    m_species->setToolTip(tr("A species' folder that's there already is used, whichever way it's named."));
    m_speciesForm = new QComboBox(where);
    m_speciesForm->setAccessibleName(tr("How new species folders are named"));
    m_speciesForm->addItem(tr("Common name"), int(NameForm::Common));
    m_speciesForm->addItem(tr("Scientific name"), int(NameForm::Scientific));
    m_speciesForm->addItem(tr("Common name (Scientific name)"), int(NameForm::CommonScientific));
    m_speciesForm->addItem(tr("Scientific name (Common name)"), int(NameForm::ScientificCommon));
    m_species->setChecked(was.speciesFolders);
    m_speciesForm->setCurrentIndex(std::max(0, m_speciesForm->findData(int(was.folderForm))));
    (was.newFolder ? m_new : m_existing)->setChecked(true);

    m_speciesWhere = new QLabel(where);
    m_speciesWhere->setObjectName(QStringLiteral("downloadSpeciesWhere"));
    m_speciesWhere->setTextFormat(Qt::PlainText);
    m_speciesWhere->setWordWrap(true);
    m_straight = new QPushButton(where);
    m_straight->setObjectName(QStringLiteral("downloadStraight"));
    m_straight->setAutoDefault(false);
    m_straight->setToolTip(tr("Leaves out the new folder in between: each species' folder goes straight into the "
                              "folder you chose"));

    m_library = new QLabel(where);
    m_library->setObjectName(QStringLiteral("downloadLibrary"));
    m_library->setProperty("keyHint", true);   // muted
    m_library->setWordWrap(true);

    auto *grid = new QGridLayout(where);
    grid->setColumnMinimumWidth(0, 22);
    grid->setColumnStretch(2, 1);
    grid->addWidget(m_existing, 0, 0, 1, 4);
    grid->addWidget(m_folder, 1, 1, 1, 2);
    grid->addWidget(m_chooseFolder, 1, 3);
    grid->addWidget(m_new, 2, 0, 1, 4);
    grid->addWidget(inside, 3, 1);
    grid->addWidget(m_parent, 3, 2);
    grid->addWidget(m_chooseParent, 3, 3);
    grid->addWidget(named, 4, 1);
    grid->addWidget(m_name, 4, 2);
    auto *speciesRow = new QHBoxLayout;
    speciesRow->addWidget(m_species);
    speciesRow->addWidget(m_speciesForm);
    speciesRow->addStretch(1);
    grid->addLayout(speciesRow, 5, 0, 1, 4);
    grid->addWidget(m_speciesWhere, 6, 1, 1, 3);
    grid->addWidget(m_straight, 7, 1, 1, 3, Qt::AlignLeft);
    grid->addWidget(m_library, 8, 0, 1, 4);

    auto *what = dialogSection(tr("What to call them"), this);
    m_names = new QComboBox(what);
    m_names->setObjectName(QStringLiteral("downloadNames"));
    m_names->setAccessibleName(tr("What to call the files"));
    auto *change = new QPushButton(tr("C&hange…"), what);
    change->setAutoDefault(false);
    change->setToolTip(tr("Choose the parts of the name, their order, and how the date is written"));
    m_model = new DownloadNamesModel(m_items, photos, this);
    m_view = new QTreeView(what);
    m_view->setModel(m_model);
    m_view->setRootIsDecorated(false);
    m_view->setUniformRowHeights(true);
    m_view->setIconSize({kThumbPx, kThumbPx});
    m_view->setSelectionMode(QAbstractItemView::NoSelection);
    m_view->setTextElideMode(Qt::ElideMiddle);
    m_view->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_view->setMinimumHeight(4 * (kThumbPx + 6) + 30);
    m_view->header()->setStretchLastSection(false);
    m_view->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_view->header()->setSectionResizeMode(1, QHeaderView::Interactive);
    m_view->header()->resizeSection(1, fontMetrics().averageCharWidth() * 30);
    m_summary = new QLabel(what);
    m_summary->setObjectName(QStringLiteral("downloadNumbered"));
    m_summary->setProperty("keyHint", true);
    auto *namesRow = new QHBoxLayout;
    namesRow->addWidget(m_names, 1);
    namesRow->addWidget(change);
    auto *whatLayout = new QVBoxLayout(what);
    whatLayout->addLayout(namesRow);
    whatLayout->addWidget(m_view, 1);
    whatLayout->addWidget(m_summary);

    m_message = new DialogMessage(this);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    m_ok = buttons->button(QDialogButtonBox::Ok);
    m_ok->setText(m_items.size() == 1 ? tr("Download 1 Photo")
                                      : tr("Download %1 Photos").arg(QLocale().toString(m_items.size())));
    connect(buttons, &QDialogButtonBox::accepted, this, &InatDownloadDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(where);
    layout->addWidget(what, 1);
    layout->addWidget(m_message);
    layout->addWidget(buttons);

    m_countSoon = new QTimer(this);
    m_countSoon->setSingleShot(true);
    m_countSoon->setInterval(300);
    connect(m_countSoon, &QTimer::timeout, this, [this] { countPhotos(folder()); });

    fillNames();
    connect(m_existing, &QRadioButton::toggled, this, &InatDownloadDialog::update);
    for (QLineEdit *e : {m_folder, m_parent, m_name})
        connect(e, &QLineEdit::textChanged, this, &InatDownloadDialog::update);
    connect(m_species, &QCheckBox::toggled, this, &InatDownloadDialog::update);
    connect(m_speciesForm, &QComboBox::currentIndexChanged, this, &InatDownloadDialog::update);
    connect(m_straight, &QPushButton::clicked, this, [this] {
        m_folder->setText(m_parent->text());
        m_existing->setChecked(true);
        m_existing->setFocus();   // the button is about to go
    });
    connect(m_names, &QComboBox::activated, this, &InatDownloadDialog::nameChosen);
    connect(change, &QPushButton::clicked, this, &InatDownloadDialog::buildName);
    connect(m_chooseFolder, &QPushButton::clicked, this,
            [this] { browse(m_folder, tr("Choose a Folder for the Photos")); });
    connect(m_chooseParent, &QPushButton::clicked, this,
            [this] { browse(m_parent, tr("Choose Where to Make the New Folder")); });
    update();
    fitToWidth(this, 700);
}

InatDownloadDialog::~InatDownloadDialog()
{
    if (m_stopCount)
        *m_stopCount = true;
}

QStringList InatDownloadDialog::roots() const
{
    return m_settings.watchedRoots();
}

bool InatDownloadDialog::isInLibrary(const QString &folder, const QStringList &roots)
{
    return !folder.isEmpty()
           && std::any_of(roots.cbegin(), roots.cend(), [&](const QString &r) { return isAtOrUnder(folder, r); });
}

QString InatDownloadDialog::folder() const
{
    const auto path = [](const QLineEdit *e) {
        const QString text = e->text().trimmed();
        return text.isEmpty() ? QString() : QDir::cleanPath(QDir::fromNativeSeparators(text));
    };
    if (m_existing->isChecked())
        return path(m_folder);
    const QString parent = path(m_parent), name = m_name->text().trimmed();
    return parent.isEmpty() || name.isEmpty() ? QString() : QDir::cleanPath(QDir(parent).filePath(name));
}

QList<inat::ImportItem> InatDownloadDialog::items() const
{
    QList<inat::ImportItem> out = m_items;
    const QString into = folder();
    for (int i = 0; i < out.size() && i < m_files.size(); ++i)
        out[i].destPath = m_files.at(i).path(into);
    return out;
}

void InatDownloadDialog::browse(QLineEdit *into, const QString &title)
{
    QString start = into->text().trimmed();
    if (start.isEmpty() || !QDir(start).exists())
        start = m_parent->text();
    const QString dir = QFileDialog::getExistingDirectory(this, title, start);
    if (!dir.isEmpty())
        into->setText(QDir::toNativeSeparators(dir));
}

void InatDownloadDialog::fillNames()
{
    const QStringList labels{tr("Scientific name - Place - Date"), tr("Common name - Place - Date"),
                             tr("Common name (Scientific name) - Place - Date"), tr("Date - Common name")};
    const QList<FileNamePattern> presets = DownloadPlan::presets();
    m_names->clear();
    m_names->addItems(labels);
    int current = int(presets.indexOf(m_pattern));
    if (current < 0) {
        current = m_names->count();
        m_names->addItem(tr("My own: %1").arg(m_pattern.describe().simplified()));
    }
    m_names->addItem(tr("Build your own…"));
    m_names->setCurrentIndex(current);
}

void InatDownloadDialog::nameChosen(int index)
{
    const QList<FileNamePattern> presets = DownloadPlan::presets();
    if (index == m_names->count() - 1) {
        buildName();
        return;
    }
    if (index < presets.size() && m_pattern != presets.at(index)) {
        m_pattern = presets.at(index);
        fillNames();
        update();
    }
}

bool InatDownloadDialog::buildName()
{
    QList<FileNamingDialog::Sample> samples;
    QSet<qint64> seen;   // of different observations: their names differ
    for (const inat::ImportItem &i : std::as_const(m_items)) {
        if (samples.size() >= 3)
            break;
        if (seen.contains(i.observationId))
            continue;
        seen.insert(i.observationId);
        samples.append({DownloadPlan::fieldsFor(i, m_pattern), QStringLiteral("jpg")});
    }
    FileNamingDialog dialog(samples, m_pattern, m_author,
                            tr("Build each downloaded photo's file name. Parts a photo has no value for (no place, "
                               "say) are left out of its name."),
                            this, FileNamingDialog::For::Download);
    const bool ok = dialog.exec() == QDialog::Accepted;
    if (ok) {
        m_pattern = dialog.pattern();
        m_author = dialog.authorName();
    }
    fillNames();   // back from "Build your own…" if it was cancelled
    update();
    return ok;
}

QString InatDownloadDialog::problem() const
{
    const QString into = folder();
    const bool isNew = m_new->isChecked();
    if (isNew) {
        const QString parent = m_parent->text().trimmed();
        if (parent.isEmpty() || !QDir::isAbsolutePath(parent) || !QDir(parent).exists())
            return tr("Choose a folder to make the new one in.");
        const QString name = m_name->text().trimmed();
        if (name.isEmpty())
            return tr("Type a name for the new folder.");
        if (util::sanitizeFilenameComponent(name) != name.simplified() || name.endsWith(QLatin1Char('.')))
            return tr("A folder's name can't have any of < > : \" / \\ | ? * in it, or end with a full stop.");
        if (FileScanner::isIgnoredDir(name) || FileScanner::isRejectsDir(name))
            return tr("PhotoLife leaves folders called “%1” out of the library. Choose another name.").arg(name);
        if (DownloadPlan::freeFolderName(parent, name) != name)
            return tr("There's already a folder called “%1” there. Choose another name, or use it as a folder you "
                      "already have.")
                .arg(name);
        if (!QFileInfo(parent).isWritable())
            return tr("PhotoLife can't write to that folder.");
    } else {
        if (into.isEmpty() || !QDir::isAbsolutePath(into))
            return tr("Choose the folder to put them in.");
        if (!QDir(into).exists())
            return tr("That folder isn't there. Choose another, or make a new one.");
        if (!QFileInfo(into).isWritable())
            return tr("PhotoLife can't write to that folder.");
    }

    // Folders a scan passes over: the photos would never reach the library.
    QStringList folders{into};
    for (const DownloadPlan::File &f : m_files)
        if (!f.subfolder.isEmpty() && !f.newSubfolder && !folders.contains(QDir(into).filePath(f.subfolder)))
            folders << QDir(into).filePath(f.subfolder);
    const QStringList lib = roots();
    for (const QString &start : std::as_const(folders)) {
        const bool inside = isInLibrary(start, lib);
        for (QDir d(start);;) {
            if (FileScanner::isAwaitingOrganise(d.path()))
                return tr("“%1” is waiting to be organised, so its photos aren't in the library yet. Organise it "
                          "first, or choose another folder.")
                    .arg(d.dirName());
            const bool atRoot = std::any_of(lib.cbegin(), lib.cend(), [&](const QString &r) {
                return QDir::cleanPath(d.path()).compare(QDir::cleanPath(r), pathCase()) == 0;
            });
            if (atRoot)
                break;
            if (inside && (FileScanner::isIgnoredDir(d.dirName()) || FileScanner::isRejectsDir(d.dirName())))
                return tr("PhotoLife leaves folders called “%1” out of the library. Choose another folder.")
                    .arg(d.dirName());
            const QString up = QFileInfo(QDir::cleanPath(d.path())).path();
            if (up == QDir::cleanPath(d.path()))
                break;
            d.setPath(up);
        }
    }
    return {};
}

void InatDownloadDialog::update()
{
    const bool existing = m_existing->isChecked();
    for (QWidget *w : std::initializer_list<QWidget *>{m_folder, m_chooseFolder})
        w->setEnabled(existing);
    for (QWidget *w : std::initializer_list<QWidget *>{m_parent, m_chooseParent, m_name})
        w->setEnabled(!existing);
    m_speciesForm->setEnabled(m_species->isChecked());

    const QString into = folder();
    m_files = DownloadPlan::plan(m_items,
                                 {into, m_species->isChecked(), NameForm(m_speciesForm->currentData().toInt()),
                                  m_pattern, m_author},
                                 m_folders);
    m_model->setFiles(m_files, into);
    m_view->setColumnHidden(1, !m_species->isChecked());

    int numbered = 0;
    QSet<QString> made;
    for (const DownloadPlan::File &f : std::as_const(m_files)) {
        numbered += f.numbered ? 1 : 0;
        if (f.newSubfolder)
            made.insert(f.subfolder);
    }
    QStringList notes;
    if (!made.isEmpty())
        notes << (made.size() == 1 ? tr("Makes 1 species folder.") : tr("Makes %1 species folders.").arg(made.size()));
    if (numbered > 0)
        notes << (numbered == 1 ? tr("1 is numbered, as its name is taken. Nothing already there is changed.")
                                : tr("%1 are numbered, as their names are taken. Nothing already there is changed.")
                                      .arg(numbered));
    m_summary->setText(notes.join(QLatin1Char(' ')));

    const QString why = problem();
    m_ok->setEnabled(why.isEmpty());
    if (why.isEmpty())
        m_message->clear();
    else
        m_message->show(why, QStringLiteral("warn"));
    updateSpeciesLine();
    updateLibraryLine();
}

void InatDownloadDialog::updateSpeciesLine()
{
    const auto called = [](const QString &path) {
        const QString name = QDir(path).dirName();
        return name.isEmpty() ? QDir::toNativeSeparators(path) : name;
    };
    QStringList species;
    for (const DownloadPlan::File &f : std::as_const(m_files))
        if (!f.subfolder.isEmpty() && !species.contains(f.subfolder))
            species << f.subfolder;
    const QString into = folder();
    const bool shown = m_species->isChecked() && !species.isEmpty() && m_ok->isEnabled();
    const bool isNew = m_new->isChecked();
    m_speciesWhere->setVisible(shown);
    m_straight->setVisible(shown && isNew);
    if (!shown)
        return;
    constexpr int kNamed = 3;
    QString names = species.mid(0, kNamed).join(QStringLiteral(", "));
    if (species.size() > kNamed)
        names = tr("%1 and %2 more").arg(names).arg(species.size() - kNamed);
    if (isNew) {
        const QString parent = called(QFileInfo(into).path());
        m_speciesWhere->setText(tr("In “%1”, a new folder inside “%2”: %3").arg(called(into), parent, names));
        m_straight->setText(tr("Put Them Straight into “%1”").arg(QString(parent).replace(u'&', QLatin1String("&&"))));
    } else {
        m_speciesWhere->setText(tr("Straight into “%1”: %2").arg(called(into), names));
    }
}

void InatDownloadDialog::updateLibraryLine()
{
    const QString into = folder();
    QString text;
    if (!into.isEmpty() && m_ok->isEnabled()) {
        if (isInLibrary(into, roots()))
            text = m_new->isChecked() ? tr("It will be inside your library.") : tr("It's in your library already.");
        else if (m_new->isChecked())
            text = tr("It will be added to your library.");
        else if (m_counted != into) {
            text = tr("It will be added to your library, with any other photos in it.");
            m_countSoon->start();
        }
        else if (m_photosThere == 0)
            text = tr("It will be added to your library.");
        else if (m_photosThere == 1)
            text = tr("It will be added to your library, with the 1 other photo file in it.");
        else
            text = (m_photosThere > kCountMost
                        ? tr("It will be added to your library, with the more than %1 other photo files in it.")
                        : tr("It will be added to your library, with the %1 other photo files in it."))
                       .arg(QLocale().toString(std::min(m_photosThere, kCountMost)));
    }
    m_library->setText(text.isEmpty() ? QStringLiteral(" ") : text);
}

void InatDownloadDialog::countPhotos(const QString &path)
{
    if (m_stopCount)
        *m_stopCount = true;
    if (path.isEmpty() || !QDir(path).exists())
        return;
    auto stop = m_stopCount = std::make_shared<std::atomic<bool>>(false);
    auto count = std::make_shared<int>(0);
    QThread *thread = QThread::create([path, stop, count] {
        QDirIterator it(path, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext() && !*stop && *count <= kCountMost) {
            it.next();
            const QString ext = it.fileInfo().suffix().toLower();
            if (FileScanner::imageExtensions().contains(ext) || FileScanner::rawExtensions().contains(ext))
                ++*count;
        }
    });
    connect(thread, &QThread::finished, this, [this, path, stop, count] {
        if (*stop)
            return;
        m_counted = path;
        m_photosThere = *count;
        updateLibraryLine();
    });
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    thread->start();
}

void InatDownloadDialog::accept()
{
    // As the folder is now, not as it was when the window opened.
    m_folders.forget();
    update();
    if (!m_ok->isEnabled())
        return;

    DownloadChoices c = m_settings.inatDownloadChoices();
    c.newFolder = m_new->isChecked();
    if (c.newFolder)
        c.parent = QDir::cleanPath(QDir::fromNativeSeparators(m_parent->text().trimmed()));
    // Trying again in the folder just made doesn't change what was chosen.
    else if (folder() != QDir::cleanPath(m_retryFolder))
        c.folder = folder();
    else
        c.newFolder = m_settings.inatDownloadChoices().newFolder;
    c.speciesFolders = m_species->isChecked();
    c.folderForm = NameForm(m_speciesForm->currentData().toInt());
    c.pattern = m_pattern;
    m_settings.setInatDownloadChoices(c);
    m_settings.setExportAuthorName(m_author);
    QDialog::accept();
}

} // namespace pl
