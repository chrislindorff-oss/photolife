#include "ui/CardImportDialog.h"

#include "app/Application.h"
#include "settings/Settings.h"
#include "ui/RowDelegate.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QFutureWatcher>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QMap>
#include <QProgressBar>
#include <QPromise>
#include <QPushButton>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QStyle>
#include <QVBoxLayout>
#include <QtConcurrent>

#include <algorithm>

namespace pl {

using organise::CardImporter;

namespace {

constexpr int kPathRole = Qt::UserRole;        // a source row's folder
constexpr int kDayRole = Qt::UserRole + 10;    // a day row's date

// A card by its volume's name ("NIKON D500"); a folder by its own.
QString sourceName(const QString &path, bool card)
{
    if (card) {
        const QStorageInfo volume(path);
        const QString label = volume.displayName();
        if (QDir::cleanPath(volume.rootPath()) == QDir::cleanPath(path) && !label.isEmpty()
            && QDir::cleanPath(label) != QDir::cleanPath(path))
            return label;   // the card itself, not a folder on some drive
    }
    const QString name = QFileInfo(QDir::cleanPath(path)).fileName();
    return name.isEmpty() ? QDir::toNativeSeparators(path) : name;
}

} // namespace

CardImportDialog::CardImportDialog(Application &app, QWidget *parent) : QDialog(parent), m_app(app)
{
    setWindowTitle(tr("Import from Card"));

    // From: the cards found, and folders chosen.
    m_sources = new QListWidget(this);
    m_sources->setObjectName(QStringLiteral("cardSources"));
    m_sources->setItemDelegate(new RowDelegate(m_sources));
    m_sources->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    for (const QString &card : CardImporter::cardsMounted())
        addSourceRow(card, true);
    connect(m_sources, &QListWidget::currentRowChanged, this, [this] { survey(); });
    m_noCard = new QLabel(tr("No camera card found. Put a card in (a drive with a DCIM folder), or choose a "
                             "folder of photos."),
                          this);
    m_noCard->setObjectName(QStringLiteral("settingsNote"));
    m_noCard->setWordWrap(true);
    auto *chooseSourceButton = new QPushButton(tr("Choose Folder…"), this);
    chooseSourceButton->setAutoDefault(false);
    chooseSourceButton->setToolTip(tr("Import from any folder: a card the computer didn't recognise, or photos "
                                      "copied off a phone"));
    connect(chooseSourceButton, &QPushButton::clicked, this, &CardImportDialog::chooseSource);
    auto *sourceButtons = new QHBoxLayout;
    sourceButtons->addWidget(m_noCard, 1);
    sourceButtons->addStretch(0);
    sourceButtons->addWidget(chooseSourceButton, 0, Qt::AlignTop);
    auto *fromBox = new QGroupBox(tr("From"), this);
    auto *from = new QVBoxLayout(fromBox);
    from->addWidget(m_sources);
    from->addLayout(sourceButtons);

    // On it: a row per day.
    m_days = new QListWidget(this);
    m_days->setObjectName(QStringLiteral("cardDays"));
    m_days->setItemDelegate(new RowDelegate(m_days));
    m_days->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_days->setSelectionMode(QAbstractItemView::NoSelection);
    m_days->setToolTip(tr("Days by the files' dates on the card; each photo's own date taken decides in the end. "
                          "Untick a day to leave it on the card."));
    connect(m_days, &QListWidget::itemChanged, this, [this](QListWidgetItem *item) {
        const QDate day = item->data(kDayRole).toDate();
        if (item->checkState() == Qt::Checked)
            m_leftOut.remove(day);
        else
            m_leftOut.insert(day);
        showInto();
        updateButtons();
    });
    m_again = new QCheckBox(this);
    m_again->hide();
    connect(m_again, &QCheckBox::toggled, this, &CardImportDialog::updateButtons);
    m_progress = new QProgressBar(this);
    m_progress->setTextVisible(false);
    m_progress->setMaximumHeight(6);
    m_progress->hide();
    auto *daysBox = new QGroupBox(tr("On the Card"), this);
    auto *days = new QVBoxLayout(daysBox);
    days->addWidget(m_progress);
    days->addWidget(m_days, 1);
    days->addWidget(m_again);

    // Into: where the day folders go.
    QString dest = m_app.settings().cardImportFolder();
    if (dest.isEmpty()) {
        // Beside the folders sorted before, else in Pictures.
        const QString last = m_app.settings().organiseFolder();
        dest = !last.isEmpty() && QFileInfo(last).dir().exists()
                   ? QFileInfo(last).absolutePath()
                   : QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    }
    m_destination = new QLineEdit(QDir::toNativeSeparators(dest), this);
    m_destination->setObjectName(QStringLiteral("cardDestination"));
    auto *chooseDestButton = new QPushButton(tr("Choose…"), this);
    chooseDestButton->setAutoDefault(false);
    connect(chooseDestButton, &QPushButton::clicked, this, &CardImportDialog::chooseDestination);
    // Only when it's actually changed: leaving the field (to click Import,
    // say) mustn't start anything.
    connect(m_destination, &QLineEdit::editingFinished, this, &CardImportDialog::destinationChanged);
    connect(m_destination, &QLineEdit::textEdited, this, &CardImportDialog::showInto);
    auto *destRow = new QHBoxLayout;
    destRow->addWidget(m_destination, 1);
    destRow->addWidget(chooseDestButton);
    m_name = new QLineEdit(this);
    m_name->setObjectName(QStringLiteral("cardFolderName"));
    m_name->setPlaceholderText(tr("optional, e.g. Anakie"));
    m_name->setToolTip(tr("Added after the date in each folder's name: “2026-11-13 Anakie”."));
    connect(m_name, &QLineEdit::textChanged, this, &CardImportDialog::showSurvey);
    m_into = new QLabel(this);
    m_into->setObjectName(QStringLiteral("settingsNote"));
    m_into->setWordWrap(true);
    m_into->setTextInteractionFlags(Qt::TextSelectableByMouse);
    auto *intoBox = new QGroupBox(tr("Into"), this);
    auto *intoForm = new QFormLayout;
    auto *folderLabel = new QLabel(tr("&Folder:"), this);
    folderLabel->setBuddy(m_destination);
    intoForm->addRow(folderLabel, destRow);
    intoForm->addRow(tr("&Name:"), m_name);
    auto *into = new QVBoxLayout(intoBox);
    into->addLayout(intoForm);
    into->addWidget(m_into);

    m_message = new QLabel(this);
    m_message->setObjectName(QStringLiteral("dialogMessage"));
    m_message->setWordWrap(true);
    m_message->hide();
    auto *note = new QLabel(tr("Each photo is copied, read back and compared with the original before it counts; "
                               "the copy keeps the photo's date. Nothing on the card is changed or deleted — "
                               "format it in the camera once you're happy."),
                            this);
    note->setWordWrap(true);
    note->setObjectName(QStringLiteral("settingsNote"));

    m_buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    m_buttons->button(QDialogButtonBox::Ok)->setText(tr("Import"));
    connect(m_buttons, &QDialogButtonBox::accepted, this, &CardImportDialog::startImport);
    connect(m_buttons, &QDialogButtonBox::rejected, this, &CardImportDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(fromBox);
    layout->addWidget(daysBox, 1);
    layout->addWidget(intoBox);
    layout->addWidget(m_message);
    layout->addWidget(note);
    layout->addWidget(m_buttons);
    resize(680, 640);

    fitSources();
    showSurvey();
    if (m_sources->count() > 0)
        m_sources->setCurrentRow(0);   // reads it (currentRowChanged)
}

CardImportDialog::~CardImportDialog()
{
    if (m_surveyCancel)
        *m_surveyCancel = true;
}

QString CardImportDialog::currentSource() const
{
    const QListWidgetItem *item = m_sources->currentItem();
    return item ? item->data(kPathRole).toString() : QString();
}

QListWidgetItem *CardImportDialog::addSourceRow(const QString &path, bool card)
{
    auto *item = new QListWidgetItem(sourceName(path, card), m_sources);
    item->setData(kPathRole, path);
    item->setData(RowDelegate::DetailRole, QDir::toNativeSeparators(path));
    item->setData(RowDelegate::ChipsRole, QStringList{card ? tr("Card") + QStringLiteral("|accent")
                                                           : tr("Folder") + QStringLiteral("|muted")});
    item->setToolTip(QDir::toNativeSeparators(path));
    return item;
}

void CardImportDialog::setSource(const QString &path)
{
    for (int i = 0; i < m_sources->count(); ++i) {
        if (QDir::cleanPath(m_sources->item(i)->data(kPathRole).toString()) == QDir::cleanPath(path)) {
            if (i == m_sources->currentRow())
                survey();   // read again
            else
                m_sources->setCurrentRow(i);
            return;
        }
    }
    addSourceRow(path, CardImporter::looksLikeCard(path));
    fitSources();
    m_sources->setCurrentRow(m_sources->count() - 1);
}

void CardImportDialog::fitSources()
{
    // As tall as its rows, up to three; none: the line saying so instead.
    const int rows = std::clamp(m_sources->count(), 1, 3);
    const int rowHeight = m_sources->count() > 0 ? m_sources->sizeHintForRow(0) : fontMetrics().height() * 2 + 18;
    m_sources->setFixedHeight(rowHeight * rows + 2 * m_sources->frameWidth());
    m_sources->setVisible(m_sources->count() > 0);
    m_noCard->setVisible(m_sources->count() == 0);
}

void CardImportDialog::chooseSource()
{
    const QString start = currentSource();
    const QString dir = QFileDialog::getExistingDirectory(this, tr("Import Photos From"),
                                                          start.isEmpty() ? QDir::rootPath() : start);
    if (!dir.isEmpty())
        setSource(dir);
}

void CardImportDialog::chooseDestination()
{
    const QString dir = QFileDialog::getExistingDirectory(this, tr("Import Photos Into"), m_destination->text());
    if (dir.isEmpty())
        return;
    m_destination->setText(QDir::toNativeSeparators(dir));
    destinationChanged();
}

void CardImportDialog::destinationChanged()
{
    const QString dest = QDir::fromNativeSeparators(m_destination->text().trimmed());
    showInto();
    if (dest == m_markedDestination)
        return;
    m_markedDestination = dest;
    if (m_surveying) {
        updateButtons();   // the running survey reads the new destination's log when it's done
        return;
    }
    CardImporter::markImported(m_files, dest);
    startUnticked();
    showSurvey();
}

void CardImportDialog::startUnticked()
{
    // A day that all came off before starts unticked: there's nothing new on it.
    QSet<QDate> days, withNew;
    for (const CardImporter::Source &s : std::as_const(m_files)) {
        days.insert(s.taken);
        if (!s.alreadyImported)
            withNew.insert(s.taken);
    }
    m_leftOut = days - withNew;
}

void CardImportDialog::survey()
{
    const QString source = currentSource();
    const QString dest = QDir::fromNativeSeparators(m_destination->text().trimmed());
    // A survey of another source still going: stop it (it's reading the card).
    if (m_surveyCancel)
        *m_surveyCancel = true;
    m_files.clear();
    m_leftOut.clear();
    m_surveyedSource = source;
    m_markedDestination = dest;
    m_message->hide();
    const int generation = ++m_surveyGeneration;
    if (source.isEmpty()) {
        m_surveying = false;
        m_progress->hide();
        showSurvey();
        return;
    }
    m_surveying = true;
    m_days->clear();
    m_again->hide();
    m_progress->setRange(0, 0);   // busy: it's only a listing, so quick
    m_progress->show();
    showMessage(tr("Looking at what's on %1…").arg(QDir::toNativeSeparators(source)));
    updateButtons();
    m_surveyCancel = std::make_shared<std::atomic<bool>>(false);
    auto cancel = m_surveyCancel;
    auto *watcher = new QFutureWatcher<QList<CardImporter::Source>>(this);
    connect(watcher, &QFutureWatcher<QList<CardImporter::Source>>::finished, this, [this, watcher, generation] {
        watcher->deleteLater();
        if (generation != m_surveyGeneration)
            return;
        m_surveying = false;
        m_progress->hide();
        m_message->hide();
        m_files = watcher->result();
        // The destination may have changed while it ran.
        const QString dest = QDir::fromNativeSeparators(m_destination->text().trimmed());
        CardImporter::markImported(m_files, dest);
        m_markedDestination = dest;
        startUnticked();
        showSurvey();
    });
    watcher->setFuture(QtConcurrent::run([source, dest, cancel](QPromise<QList<CardImporter::Source>> &promise) {
        promise.addResult(CardImporter::survey(source, dest, cancel.get()));
    }));
}

void CardImportDialog::showSurvey()
{
    if (m_surveying)
        return;
    QMap<QDate, QPair<int, int>> days;   // day -> (new, before)
    int before = 0;
    for (const CardImporter::Source &s : std::as_const(m_files)) {
        auto &d = days[s.taken];
        ++(s.alreadyImported ? d.second : d.first);
        before += s.alreadyImported ? 1 : 0;
    }

    // The source row says what's on it.
    if (QListWidgetItem *source = m_sources->currentItem()) {
        QStringList chips{source->data(RowDelegate::ChipsRole).toStringList().value(0)};
        if (!m_files.isEmpty()) {
            chips.prepend(tr("%n day(s)", nullptr, int(days.size())) + QStringLiteral("|muted"));
            chips.prepend(tr("%n photo(s)", nullptr, int(m_files.size())) + QStringLiteral("|ok"));
        } else {
            chips.prepend(tr("No photos") + QStringLiteral("|warn"));
        }
        source->setData(RowDelegate::ChipsRole, chips);
    }

    const QSignalBlocker block(m_days);
    m_days->clear();
    const QLocale locale;
    for (auto it = days.cbegin(); it != days.cend(); ++it) {
        const QString folder = CardImporter::folderName(it.key(), m_name->text());
        auto *item = new QListWidgetItem(it.key().isValid() ? locale.toString(it.key(), QLocale::LongFormat)
                                                            : tr("No date"),
                                         m_days);
        item->setData(kDayRole, it.key());
        item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsUserCheckable);
        item->setCheckState(m_leftOut.contains(it.key()) ? Qt::Unchecked : Qt::Checked);
        item->setData(RowDelegate::DetailRole, tr("Into “%1”").arg(folder));
        QStringList chips;
        if (it.value().first > 0)
            chips << tr("%n new", nullptr, it.value().first) + QStringLiteral("|ok");
        if (it.value().second > 0)
            chips << tr("%n imported before", nullptr, it.value().second) + QStringLiteral("|muted");
        item->setData(RowDelegate::ChipsRole, chips);
        item->setToolTip(tr("%1: %2").arg(item->text(), folder));
    }

    if (!currentSource().isEmpty() && m_files.isEmpty())
        showMessage(tr("There are no photos in %1.").arg(QDir::toNativeSeparators(currentSource())),
                    QStringLiteral("warn"));
    m_again->setText(tr("Also copy the %n file(s) imported before", nullptr, before));
    m_again->setVisible(before > 0);
    showInto();
    updateButtons();
}

void CardImportDialog::showInto()
{
    const QString dest = QDir::fromNativeSeparators(m_destination->text().trimmed());
    QDate first;
    for (const CardImporter::Source &s : std::as_const(m_files))
        if (!m_leftOut.contains(s.taken) && (!first.isValid() || s.taken < first))
            first = s.taken;
    if (dest.isEmpty())
        m_into->setText(tr("Choose where the day folders go."));
    else if (first.isValid())
        m_into->setText(tr("A folder for each day, the first: %1")
                            .arg(QDir::toNativeSeparators(QDir(dest).filePath(
                                CardImporter::folderName(first, m_name->text())))));
    else
        m_into->setText(tr("A folder for each day, named like “%1”.")
                            .arg(CardImporter::folderName(QDate::currentDate(), m_name->text())));
}

QList<CardImporter::Source> CardImportDialog::filesToCopy() const
{
    QList<CardImporter::Source> files;
    for (const CardImporter::Source &s : m_files)
        if (!m_leftOut.contains(s.taken))
            files << s;
    return files;
}

void CardImportDialog::updateButtons()
{
    int toCopy = 0;
    for (const CardImporter::Source &s : filesToCopy())
        toCopy += !s.alreadyImported || m_again->isChecked() ? 1 : 0;
    QPushButton *ok = m_buttons->button(QDialogButtonBox::Ok);
    ok->setText(m_surveying ? tr("Reading the Card…")
                : toCopy > 0 ? tr("Import %n File(s)", nullptr, toCopy)
                             : tr("Import"));
    ok->setEnabled(!m_surveying && toCopy > 0 && !m_destination->text().trimmed().isEmpty());
}

void CardImportDialog::showMessage(const QString &text, const QString &tone)
{
    m_message->setProperty("tone", tone);
    m_message->style()->unpolish(m_message);
    m_message->style()->polish(m_message);
    m_message->setText(text);
    m_message->setVisible(!text.isEmpty());
}

void CardImportDialog::startImport()
{
    const QString dest = QDir::fromNativeSeparators(m_destination->text().trimmed());
    const QList<CardImporter::Source> files = filesToCopy();
    if (dest.isEmpty() || files.isEmpty())
        return;
    // A copy onto the card itself would be a write to it.
    const QString source = QDir(currentSource()).absolutePath();
    if (QDir(dest).absolutePath().startsWith(source + QLatin1Char('/')) || QDir(dest).absolutePath() == source) {
        showMessage(tr("That folder is on the card. Choose a folder on this computer: nothing is ever written to "
                       "the card."),
                    QStringLiteral("error"));
        m_destination->setFocus();
        return;
    }
    m_app.settings().setCardImportFolder(dest);
    m_request.files = files;
    m_request.source = currentSource();
    m_request.destination = dest;
    m_request.folderName = m_name->text();
    m_request.again = m_again->isChecked();
    QDialog::accept();   // it's copied in the background (CardImportJob)
}

} // namespace pl
