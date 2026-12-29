#include "ui/LibraryFoldersDialog.h"

#include "app/Application.h"
#include "db/Database.h"
#include "scan/CatalogueMaintenance.h"
#include "scan/LibraryWatcher.h"
#include "scan/UnsortedFolders.h"
#include "settings/Settings.h"
#include "ui/Theme.h"

#include <QApplication>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QLocale>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QVBoxLayout>

namespace pl {

namespace {

using Dialog = LibraryFoldersDialog;

QString chipText(const QString &status)
{
    if (status == QLatin1String("missing"))
        return LibraryFoldersDialog::tr("Missing");
    if (status == QLatin1String("scanning"))
        return LibraryFoldersDialog::tr("Scanning…");
    if (status == QLatin1String("unsorted"))
        return LibraryFoldersDialog::tr("Unsorted");
    return LibraryFoldersDialog::tr("OK");
}

// A folder: its name (bold) and a status chip, then its path (or an Unsorted
// folder's runs) muted with the photo count at the right.
class FolderDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        QStyleOptionViewItem opt = option;
        initStyleOption(&opt, index);
        const QString name = opt.text;
        opt.text.clear();
        QStyle *style = opt.widget ? opt.widget->style() : QApplication::style();
        style->drawControl(QStyle::CE_ItemViewItem, &opt, painter, opt.widget);

        const ThemeColors &t = currentThemeColors();
        const bool selected = opt.state & QStyle::State_Selected;
        const int indent = index.data(Dialog::IndentRole).toInt() * 20;
        const QRect r = opt.rect.adjusted(10 + indent, 6, -10, -6);
        const QFontMetrics fm(opt.font);
        QFont bold = opt.font;
        bold.setBold(true);
        const QFontMetrics bfm(bold);
        const int line = fm.height();

        // The chip, top right.
        const QString status = index.data(Dialog::StatusRole).toString();
        const QString chip = chipText(status);
        const QColor tone = status == QLatin1String("missing")    ? t.statusErr
                            : status == QLatin1String("scanning") ? t.accent
                            : status == QLatin1String("unsorted") ? t.statusWarn
                                                                  : t.statusOk;
        const int chipW = fm.horizontalAdvance(chip) + 14;
        const QRect chipRect(r.right() - chipW + 1, r.top(), chipW, line + 2);
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        QColor fill = tone;
        fill.setAlpha(40);
        painter->setPen(QPen(tone, 1));
        painter->setBrush(fill);
        painter->drawRoundedRect(QRectF(chipRect).adjusted(0.5, 0.5, -0.5, -0.5), chipRect.height() / 2.0,
                                 chipRect.height() / 2.0);
        painter->setPen(selected ? opt.palette.color(QPalette::HighlightedText) : tone);
        painter->drawText(chipRect, Qt::AlignCenter, chip);

        // The name, and the muted line under it.
        const QColor text = selected ? opt.palette.color(QPalette::HighlightedText) : t.textPrimary;
        const QColor muted = selected ? opt.palette.color(QPalette::HighlightedText) : t.textMuted;
        painter->setFont(bold);
        painter->setPen(text);
        const QRect nameRect(r.left(), r.top(), r.width() - chipW - 10, line + 2);
        painter->drawText(nameRect, Qt::AlignLeft | Qt::AlignVCenter,
                          bfm.elidedText(name, Qt::ElideRight, nameRect.width()));
        painter->setFont(opt.font);
        const QString count = index.data(Dialog::CountRole).toString();
        const int countW = count.isEmpty() ? 0 : fm.horizontalAdvance(count) + 12;
        const QRect second(r.left(), r.top() + line + 4, r.width(), line);
        painter->setPen(muted);
        painter->drawText(second.adjusted(0, 0, -countW, 0), Qt::AlignLeft | Qt::AlignVCenter,
                          fm.elidedText(index.data(Dialog::DetailRole).toString(), Qt::ElideMiddle,
                                        second.width() - countW));
        if (!count.isEmpty()) {
            painter->setPen(text);
            painter->drawText(second, Qt::AlignRight | Qt::AlignVCenter, count);
        }
        painter->restore();
    }

    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &) const override
    {
        return {200, option.fontMetrics.height() * 2 + 18};
    }
};

bool under(const QString &folder, const QString &root)
{
#ifdef Q_OS_WIN
    constexpr Qt::CaseSensitivity kCase = Qt::CaseInsensitive;
#else
    constexpr Qt::CaseSensitivity kCase = Qt::CaseSensitive;
#endif
    const QString f = QDir::cleanPath(folder), r = QDir::cleanPath(root);
    return f.compare(r, kCase) == 0 || f.startsWith(r + QLatin1Char('/'), kCase);
}

QString folderName(const QString &path)
{
    const QString name = QFileInfo(QDir::cleanPath(path)).fileName();
    return name.isEmpty() ? QDir::toNativeSeparators(path) : name;
}

} // namespace

LibraryFoldersDialog::LibraryFoldersDialog(Application &app, QWidget *parent)
    : QDialog(parent), m_app(app)
{
    setObjectName(QStringLiteral("libraryFoldersDialog"));
    setWindowTitle(tr("Manage Library Folders"));

    auto *intro = new QLabel(tr("The folders PhotoLife reads your photos from. Nothing in them is moved or "
                                "changed here: removing one only stops PhotoLife watching it."),
                             this);
    intro->setObjectName(QStringLiteral("dialogIntro"));
    intro->setWordWrap(true);

    m_list = new QListWidget(this);
    m_list->setObjectName(QStringLiteral("libraryFolders"));
    m_list->setItemDelegate(new FolderDelegate(m_list));
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_list->setUniformItemSizes(true);
    connect(m_list, &QListWidget::currentRowChanged, this, &LibraryFoldersDialog::updateButtons);

    m_add = new QPushButton(tr("&Add Folder…"), this);
    m_add->setToolTip(tr("Add a folder of photos to the library, and scan it"));
    connect(m_add, &QPushButton::clicked, this, &LibraryFoldersDialog::addFolderRequested);
    m_rescan = new QPushButton(tr("Re&scan"), this);
    m_rescan->setToolTip(tr("Look through this folder again for new, changed or removed photos"));
    connect(m_rescan, &QPushButton::clicked, this, [this] {
        int kind = 0;
        const QString path = selectedPath(&kind);
        if (!path.isEmpty() && kind == LibraryFolder)
            emit rescanRequested(path);
    });
    m_markUnsorted = new QPushButton(tr("Mark &Unsorted…"), this);
    m_markUnsorted->setToolTip(
        tr("A folder of unculled runs of shots: PhotoLife keeps one photo of each run in the catalogue (so its "
           "species count) and only remembers the others. Rescans and matching get faster. No file is changed, "
           "and Mark as Sorted brings everything back."));
    connect(m_markUnsorted, &QPushButton::clicked, this, &LibraryFoldersDialog::markUnsorted);
    m_markSorted = new QPushButton(tr("Mark as S&orted"), this);
    m_markSorted->setToolTip(tr("Culled and sorted: every photo there is catalogued (and matched) again."));
    connect(m_markSorted, &QPushButton::clicked, this, &LibraryFoldersDialog::markSorted);
    m_remove = new QPushButton(tr("&Remove…"), this);
    m_remove->setToolTip(tr("Stop watching this folder; its photos' records are kept unless it's gone and "
                            "you choose to purge them"));
    connect(m_remove, &QPushButton::clicked, this, &LibraryFoldersDialog::removeSelected);

    // Enter closes; none of these is pressed by it, nor drawn as the default.
    for (QPushButton *b : {m_add, m_rescan, m_markUnsorted, m_markSorted, m_remove})
        b->setAutoDefault(false);
    auto *actions = new QHBoxLayout;
    actions->addWidget(m_add);
    actions->addWidget(m_rescan);
    actions->addWidget(m_markUnsorted);
    actions->addWidget(m_markSorted);
    actions->addStretch(1);
    actions->addWidget(m_remove);

    m_message = new QLabel(this);
    m_message->setObjectName(QStringLiteral("dialogMessage"));
    m_message->setWordWrap(true);
    m_message->hide();

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::accept);
    connect(this, &QDialog::finished, this, [this] {
        if (m_dirty)
            emit librariesChanged();
    });

    auto *layout = new QVBoxLayout(this);
    layout->setSpacing(10);
    layout->addWidget(intro);
    layout->addWidget(m_list, 1);
    layout->addLayout(actions);
    layout->addWidget(m_message);
    layout->addWidget(buttons);
    resize(680, 480);

    reload();
}

void LibraryFoldersDialog::reload()
{
    const QString keep = selectedPath();
    m_list->clear();

    const QStringList roots = m_app.settings().watchedRoots();
    const QString conn = m_app.database().connectionName();
    scan::CatalogueMaintenance maint(conn);
    QList<scan::Unsorted::FolderStats> unsorted = scan::Unsorted::stats(conn);
    const QLocale loc;

    auto addUnsorted = [&](const scan::Unsorted::FolderStats &s, int indent) {
        auto *item = new QListWidgetItem(folderName(s.path), m_list);
        item->setData(PathRole, s.path);
        item->setData(KindRole, UnsortedFolder);
        item->setData(StatusRole, QStringLiteral("unsorted"));
        item->setData(DetailRole, tr("%1 runs catalogued · %2 other shots only remembered")
                                      .arg(loc.toString(s.catalogued), loc.toString(s.remembered)));
        item->setData(IndentRole, indent);
        item->setToolTip(tr("%1\n\nUnsorted: unculled runs of shots. PhotoLife catalogues one photo of each run "
                            "(shots of the same subject up to 10 seconds apart), so their species still count, "
                            "and remembers the rest. Mark it Sorted once you've culled it.")
                             .arg(QDir::toNativeSeparators(s.path)));
    };

    for (const QString &root : roots) {
        const bool exists = QDir(root).exists();
        bool scanning = false;
        for (const QString &s : std::as_const(m_scanning))
            scanning = scanning || under(root, s) || under(s, root);
        const int count = maint.captureCountUnderFolder(root);
        auto *item = new QListWidgetItem(folderName(root), m_list);
        item->setData(PathRole, root);
        item->setData(KindRole, LibraryFolder);
        item->setData(StatusRole, scanning ? QStringLiteral("scanning")
                                  : exists ? QStringLiteral("ok")
                                           : QStringLiteral("missing"));
        item->setData(DetailRole, QDir::toNativeSeparators(root));
        item->setData(CountRole, count == 1 ? tr("1 photo") : tr("%1 photos").arg(loc.toString(count)));
        item->setToolTip(exists ? QDir::toNativeSeparators(root)
                                : tr("%1\n\nThis folder isn't there any more: it may have been renamed or deleted, "
                                     "or be on a drive that isn't connected. Remove it to stop watching it, "
                                     "keeping or purging its photos' records.")
                                      .arg(QDir::toNativeSeparators(root)));
        // Its Unsorted folders, under it.
        for (auto it = unsorted.begin(); it != unsorted.end();) {
            if (under(it->path, root)) {
                addUnsorted(*it, 1);
                it = unsorted.erase(it);
            } else {
                ++it;
            }
        }
    }
    for (const scan::Unsorted::FolderStats &s : std::as_const(unsorted))
        addUnsorted(s, 0);

    int row = 0;
    for (int i = 0; i < m_list->count(); ++i)
        if (m_list->item(i)->data(PathRole).toString() == keep)
            row = i;
    if (m_list->count() > 0)
        m_list->setCurrentRow(row);
    updateButtons();
}

void LibraryFoldersDialog::setScanning(const QStringList &roots)
{
    const bool was = !m_scanning.isEmpty();
    m_scanning = roots;
    reload();
    if (!roots.isEmpty())
        showMessage(tr("Scanning… The folders can be changed once it's done."), QStringLiteral("muted"));
    else if (was && m_message->property("tone").toString() == QLatin1String("muted"))
        showMessage(tr("Scan finished."), QStringLiteral("ok"));
}

QString LibraryFoldersDialog::message() const
{
    return m_message->isVisible() || !m_message->text().isEmpty() ? m_message->text() : QString();
}

QString LibraryFoldersDialog::selectedPath(int *kind, QString *status) const
{
    const QListWidgetItem *item = m_list->currentItem();
    if (!item)
        return {};
    if (kind)
        *kind = item->data(KindRole).toInt();
    if (status)
        *status = item->data(StatusRole).toString();
    return item->data(PathRole).toString();
}

void LibraryFoldersDialog::updateButtons()
{
    int kind = -1;
    QString status;
    const bool any = !selectedPath(&kind, &status).isEmpty();
    const bool idle = m_scanning.isEmpty();
    m_add->setEnabled(idle);
    m_rescan->setEnabled(idle && any && kind == LibraryFolder && status == QLatin1String("ok"));
    m_markUnsorted->setEnabled(idle && !m_app.settings().watchedRoots().isEmpty());
    m_markSorted->setEnabled(idle && any && kind == UnsortedFolder);
    m_remove->setEnabled(idle && any && kind == LibraryFolder);
}

void LibraryFoldersDialog::showMessage(const QString &text, const QString &tone)
{
    m_message->setProperty("tone", tone);
    m_message->style()->unpolish(m_message);
    m_message->style()->polish(m_message);
    m_message->setText(text);
    m_message->setVisible(!text.isEmpty());
}

void LibraryFoldersDialog::markUnsorted()
{
    const QStringList roots = m_app.settings().watchedRoots();
    int kind = -1;
    const QString selected = selectedPath(&kind);
    const QString start = !selected.isEmpty() ? selected : roots.isEmpty() ? QDir::homePath() : roots.first();
    const QString folder = QDir::cleanPath(QFileDialog::getExistingDirectory(this, tr("Mark a Folder Unsorted"), start));
    if (folder.isEmpty() || folder == QStringLiteral("."))
        return;
    bool inLibrary = false;
    for (const QString &r : roots)
        inLibrary = inLibrary || under(folder, r);
    if (!inLibrary) {
        showMessage(tr("\u201c%1\u201d isn't in the library. Add it first.").arg(QDir::toNativeSeparators(folder)),
                    QStringLiteral("warn"));
        return;
    }
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const scan::Unsorted::ThinResult r = scan::Unsorted::mark(m_app.database().connectionName(), folder);
    QApplication::restoreOverrideCursor();
    if (!r.ok) {
        showMessage(tr("Couldn't mark it Unsorted: %1").arg(r.error), QStringLiteral("error"));
        return;
    }
    m_dirty = true;
    reload();
    for (int i = 0; i < m_list->count(); ++i)
        if (QDir::cleanPath(m_list->item(i)->data(PathRole).toString()) == folder)
            m_list->setCurrentRow(i);
    showMessage(tr("\u201c%1\u201d is Unsorted: %2 photos in %3 runs, %4 kept in the catalogue and %5 only "
                   "remembered. No file was changed.")
                    .arg(folderName(folder))
                    .arg(r.photos)
                    .arg(r.runs)
                    .arg(r.kept)
                    .arg(r.removed),
                QStringLiteral("ok"));
}

void LibraryFoldersDialog::markSorted()
{
    int kind = -1;
    const QString folder = selectedPath(&kind);
    if (folder.isEmpty() || kind != UnsortedFolder)
        return;
    if (!scan::Unsorted::unmark(m_app.database().connectionName(), folder)) {
        showMessage(tr("Couldn't mark \u201c%1\u201d as Sorted.").arg(folderName(folder)), QStringLiteral("error"));
        return;
    }
    m_dirty = true;
    reload();
    showMessage(tr("\u201c%1\u201d is Sorted: all its photos are catalogued and matched again when you close "
                   "this.")
                    .arg(folderName(folder)),
                QStringLiteral("ok"));
    emit folderSorted(folder);
}

void LibraryFoldersDialog::removeSelected()
{
    int kind = -1;
    const QString root = selectedPath(&kind);
    if (root.isEmpty() || kind != LibraryFolder)
        return;
    const bool exists = QDir(root).exists();

    auto stopWatching = [this, &root] {
        QStringList roots = m_app.settings().watchedRoots();
        roots.removeAll(root);
        m_app.settings().setWatchedRoots(roots);
        m_app.libraryWatcher().setRoots(roots);
        m_dirty = true;
    };

    if (exists) {
        const auto reply = QMessageBox::question(
            this, tr("Remove Folder"),
            tr("Stop watching \u201c%1\u201d? Its catalogued photos are kept: this only takes it off the "
               "library's list of folders.")
                .arg(QDir::toNativeSeparators(root)),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (reply != QMessageBox::Yes)
            return;
        stopWatching();
        reload();
        showMessage(tr("No longer watching \u201c%1\u201d.").arg(folderName(root)), QStringLiteral("ok"));
        return;
    }

    scan::CatalogueMaintenance maint(m_app.database().connectionName());
    const int captureCount = maint.captureCountUnderFolder(root);

    QMessageBox box(QMessageBox::Warning, tr("Remove Folder"),
                    tr("\u201c%1\u201d isn't there any more: it may have been renamed or deleted, or be on a drive "
                       "that isn't connected.\n\n%n catalogued photo(s) are still on record from it. Purge "
                       "them, or keep them in case it comes back?",
                       nullptr, captureCount)
                        .arg(QDir::toNativeSeparators(root)),
                    QMessageBox::NoButton, this);
    QPushButton *purgeButton = box.addButton(tr("Purge"), QMessageBox::DestructiveRole);
    QPushButton *retainButton = box.addButton(tr("Keep Records"), QMessageBox::AcceptRole);
    box.addButton(QMessageBox::Cancel);
    box.setDefaultButton(retainButton);
    box.exec();

    if (box.clickedButton() == purgeButton) {
        const int removed = maint.purgeFolder(root);
        if (removed < 0) {
            showMessage(tr("Couldn't purge \u201c%1\u201d: %2").arg(folderName(root), maint.error()),
                        QStringLiteral("error"));
            return;
        }
        stopWatching();
        reload();
        showMessage(tr("Removed \u201c%1\u201d and purged its %2 photos' records.")
                        .arg(folderName(root))
                        .arg(captureCount),
                    QStringLiteral("ok"));
    } else if (box.clickedButton() == retainButton) {
        stopWatching();
        reload();
        showMessage(tr("No longer watching \u201c%1\u201d; its records are kept.").arg(folderName(root)),
                    QStringLiteral("ok"));
    }
    // Cancel (or the box closed some other way): nothing.
}

} // namespace pl
