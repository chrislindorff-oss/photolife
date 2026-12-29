#include "ui/CataloguesPage.h"

#include "settings/Settings.h"
#include "ui/CatalogueSettingsDialog.h"
#include "ui/StoragePanel.h"
#include "ui/Theme.h"

#include <QApplication>
#include <QCheckBox>
#include <QDir>
#include <QFileInfo>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QLocale>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QUuid>
#include <QVBoxLayout>

namespace pl {

namespace {

using Page = CataloguesPage;

// A catalogue: its name (bold) and chips ("text|tone"), then where it is
// muted with what it holds at the right.
class CatalogueDelegate : public QStyledItemDelegate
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
        const QRect r = opt.rect.adjusted(10, 6, -10, -6);
        const QFontMetrics fm(opt.font);
        QFont bold = opt.font;
        bold.setBold(true);
        const QFontMetrics bfm(bold);
        const int line = fm.height();
        const QColor text = selected ? opt.palette.color(QPalette::HighlightedText) : t.textPrimary;
        const QColor muted = selected ? opt.palette.color(QPalette::HighlightedText) : t.textMuted;

        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        // The chips, right to left from the top right.
        int right = r.right() + 1;
        const QStringList chips = index.data(Page::ChipsRole).toStringList();
        for (auto it = chips.crbegin(); it != chips.crend(); ++it) {
            const QString chip = it->section(QLatin1Char('|'), 0, 0);
            const QString toneName = it->section(QLatin1Char('|'), 1, 1);
            const QColor tone = toneName == QLatin1String("accent") ? t.accent
                                : toneName == QLatin1String("ok")   ? t.statusOk
                                                                    : t.textMuted;
            const int w = fm.horizontalAdvance(chip) + 14;
            const QRect chipRect(right - w, r.top(), w, line + 2);
            QColor fill = tone;
            fill.setAlpha(36);
            painter->setPen(QPen(tone, 1));
            painter->setBrush(fill);
            painter->drawRoundedRect(QRectF(chipRect).adjusted(0.5, 0.5, -0.5, -0.5), chipRect.height() / 2.0,
                                     chipRect.height() / 2.0);
            painter->setPen(selected ? opt.palette.color(QPalette::HighlightedText) : tone);
            painter->drawText(chipRect, Qt::AlignCenter, chip);
            right -= w + 6;
        }
        painter->setFont(bold);
        painter->setPen(text);
        const QRect nameRect(r.left(), r.top(), right - r.left() - 6, line + 2);
        painter->drawText(nameRect, Qt::AlignLeft | Qt::AlignVCenter,
                          bfm.elidedText(name, Qt::ElideRight, nameRect.width()));
        painter->setFont(opt.font);
        const QString count = index.data(Page::CountRole).toString();
        const int countW = count.isEmpty() ? 0 : fm.horizontalAdvance(count) + 12;
        const QRect second(r.left(), r.top() + line + 4, r.width(), line);
        painter->setPen(muted);
        painter->drawText(second.adjusted(0, 0, -countW, 0), Qt::AlignLeft | Qt::AlignVCenter,
                          fm.elidedText(index.data(Page::DetailRole).toString(), Qt::ElideMiddle,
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

} // namespace

QString CataloguesPage::describeCatalogueFile(const QString &path)
{
    const QFileInfo info(path);
    if (!info.exists())
        return tr("No copy on this computer yet");
    QString counts;
    const QString name = QStringLiteral("photolife-describe-") + QUuid::createUuid().toString();
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), name);
        db.setDatabaseName(path);
        db.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY"));
        if (db.open()) {
            QSqlQuery q(db);
            if (q.exec(QStringLiteral("SELECT (SELECT COUNT(*) FROM project), (SELECT COUNT(*) FROM capture)"))
                && q.next())
                counts = tr("%n reference tree(s)", nullptr, q.value(0).toInt()) + QStringLiteral(" · ")
                         + tr("%1 photos").arg(QLocale().toString(q.value(1).toInt())) + QStringLiteral(" · ");
            db.close();
        }
    }
    QSqlDatabase::removeDatabase(name);
    return counts + tr("%1 MB").arg(QString::number(info.size() / 1048576.0, 'f', 1));
}

CataloguesPage::CataloguesPage(Settings &settings, Application *app, QWidget *parent)
    : QWidget(parent), m_settings(settings)
{
    setObjectName(QStringLiteral("cataloguesPage"));

    auto *catalogues = new QGroupBox(tr("Catalogues"), this);
    auto *intro = new QLabel(tr("Each catalogue is completely separate: its own reference trees, photos and "
                                "folders. Your Local catalogue is your own library on this computer; a Server "
                                "catalogue is shared with collaborators and synced on demand. Opening another "
                                "catalogue restarts PhotoLife."),
                             catalogues);
    intro->setObjectName(QStringLiteral("settingsNote"));
    intro->setWordWrap(true);

    m_list = new QListWidget(catalogues);
    m_list->setObjectName(QStringLiteral("catalogueList"));
    m_list->setItemDelegate(new CatalogueDelegate(m_list));
    m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_list->setMinimumHeight(fontMetrics().height() * 7);
    connect(m_list, &QListWidget::currentRowChanged, this, &CataloguesPage::updateButtons);
    connect(m_list, &QListWidget::itemDoubleClicked, this, [this] {
        if (m_open->isEnabled())
            m_open->click();
    });

    m_open = new QPushButton(tr("Open"), catalogues);
    m_open->setToolTip(tr("Open this catalogue instead: PhotoLife restarts."));
    auto *add = new QPushButton(tr("Add Server…"), catalogues);
    m_edit = new QPushButton(tr("Edit…"), catalogues);
    m_remove = new QPushButton(tr("Remove…"), catalogues);
    for (QPushButton *b : {m_open, add, m_edit, m_remove})
        b->setAutoDefault(false);
    connect(m_open, &QPushButton::clicked, this, [this] {
        const QString id = selectedId();
        if (!id.isEmpty())
            emit openRequested(id);
    });
    connect(add, &QPushButton::clicked, this, &CataloguesPage::addServer);
    connect(m_edit, &QPushButton::clicked, this, &CataloguesPage::editServer);
    connect(m_remove, &QPushButton::clicked, this, &CataloguesPage::removeServer);
    auto *buttons = new QHBoxLayout;
    buttons->addWidget(m_open);
    buttons->addStretch(1);
    buttons->addWidget(add);
    buttons->addWidget(m_edit);
    buttons->addWidget(m_remove);

    m_message = new QLabel(catalogues);
    m_message->setObjectName(QStringLiteral("dialogMessage"));
    m_message->setWordWrap(true);
    m_message->hide();

    m_cataloguesBox = catalogues;
    auto *box = new QVBoxLayout(catalogues);
    box->addWidget(intro);
    box->addWidget(m_list, 1);
    box->addLayout(buttons);
    box->addWidget(m_message);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(catalogues, 1);
    if (app) {
        auto *disk = new QGroupBox(tr("On this computer"), this);
        m_storage = new StoragePanel(*app, disk);
        auto *diskBox = new QVBoxLayout(disk);
        diskBox->addWidget(m_storage);
        layout->addWidget(disk);
    }
    reload();
}

void CataloguesPage::setCataloguesShown(bool shown)
{
    m_cataloguesBox->setVisible(shown);
}

void CataloguesPage::reload()
{
    const QString previous = selectedId();
    const QString active = m_settings.activeProfile().id;
    m_list->clear();
    for (const Settings::CatalogueProfile &p : m_settings.profiles()) {
        auto *item = new QListWidgetItem(p.name, m_list);
        const bool isActive = p.id == active;
        QStringList chips{p.server ? tr("Server") + QStringLiteral("|accent") : tr("Local") + QStringLiteral("|muted")};
        if (isActive)
            chips << tr("Open now") + QStringLiteral("|ok");
        item->setData(ChipsRole, chips);
        item->setData(DetailRole, p.server ? tr("%1 on %2 · photos in %3")
                                                 .arg(p.pg.pgDbName, p.pg.pgHost,
                                                      p.libraryRoot.isEmpty() ? tr("(not set)")
                                                                              : QDir::toNativeSeparators(p.libraryRoot))
                                           : QDir::toNativeSeparators(m_settings.profileDatabasePath(p.id)));
        item->setData(CountRole, describeCatalogueFile(m_settings.profileDatabasePath(p.id)));
        item->setData(IdRole, p.id);
        item->setToolTip(item->data(DetailRole).toString());
        if (p.id == previous || (previous.isEmpty() && isActive))
            m_list->setCurrentItem(item);
    }
    updateButtons();
}

QString CataloguesPage::selectedId() const
{
    const QListWidgetItem *item = m_list->currentItem();
    return item ? item->data(IdRole).toString() : QString();
}

void CataloguesPage::selectId(const QString &id)
{
    for (int i = 0; i < m_list->count(); ++i)
        if (m_list->item(i)->data(IdRole).toString() == id)
            m_list->setCurrentRow(i);
}

void CataloguesPage::updateButtons()
{
    const QString id = selectedId();
    const bool server = !id.isEmpty() && id != QLatin1String(Settings::kLocalProfileId);
    const bool active = id == m_settings.activeProfile().id;
    m_open->setEnabled(!id.isEmpty() && !active);
    m_edit->setEnabled(server);
    m_remove->setEnabled(server && !active);
    m_remove->setToolTip(active ? tr("Open another catalogue first.") : QString());
}

void CataloguesPage::showMessage(const QString &text, const QString &tone)
{
    m_message->setProperty("tone", tone);
    m_message->style()->unpolish(m_message);
    m_message->style()->polish(m_message);
    m_message->setText(text);
    m_message->setVisible(!text.isEmpty());
}

void CataloguesPage::addServer()
{
    CatalogueSettingsDialog dialog(Settings::CatalogueProfile{}, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    const QString id = m_settings.saveServerProfile(dialog.profile());
    reload();
    selectId(id);
    showMessage(tr("Added \u201c%1\u201d. Open it to download its catalogue, or to start one: PhotoLife "
                   "restarts.")
                    .arg(dialog.profile().name),
                QStringLiteral("ok"));
}

void CataloguesPage::editServer()
{
    const auto p = m_settings.profile(selectedId());
    if (!p || !p->server)
        return;
    const bool active = p->id == m_settings.activeProfile().id;
    CatalogueSettingsDialog dialog(*p, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    const Settings::CatalogueProfile edited = dialog.profile();
    if (active && m_settings.syncEditing()
        && (edited.pg.pgHost != p->pg.pgHost || edited.pg.pgDbName != p->pg.pgDbName)) {
        showMessage(tr("Nothing was changed: finish Editing before pointing this catalogue at another server."),
                    QStringLiteral("error"));
        return;
    }
    m_settings.saveServerProfile(edited);
    reload();
    showMessage(tr("Saved \u201c%1\u201d.").arg(edited.name), QStringLiteral("ok"));
    if (active)
        emit activeServerEdited(*p);
}

void CataloguesPage::removeServer()
{
    const auto p = m_settings.profile(selectedId());
    if (!p || !p->server || p->id == m_settings.activeProfile().id)
        return;
    QMessageBox box(QMessageBox::Warning, tr("Remove Server Catalogue"),
                    tr("Remove \"%1\" from this computer?").arg(p->name), QMessageBox::NoButton, this);
    box.setInformativeText(tr("The shared catalogue on the server isn't affected, and you can add "
                              "it again later."));
    auto *deleteCopy = new QCheckBox(tr("Also delete this computer's working copy and its backups"), &box);
    box.setCheckBox(deleteCopy);
    QPushButton *remove = box.addButton(tr("Remove"), QMessageBox::DestructiveRole);
    box.addButton(QMessageBox::Cancel);
    box.exec();
    if (box.clickedButton() != remove)
        return;
    const QString folder = QFileInfo(m_settings.profileDatabasePath(p->id)).absolutePath();
    m_settings.removeServerProfile(p->id);
    // Only ever a server's own folder (data/servers/<id>), never the Local one.
    bool deleted = false;
    if (deleteCopy->isChecked() && QFileInfo(folder).dir().dirName() == QLatin1String("servers"))
        deleted = QDir(folder).removeRecursively();
    reload();
    showMessage(deleted ? tr("Removed \u201c%1\u201d and this computer's working copy.").arg(p->name)
                        : tr("Removed \u201c%1\u201d. The server's catalogue is as it was.").arg(p->name),
                QStringLiteral("ok"));
}

} // namespace pl
