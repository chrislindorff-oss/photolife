#include "ui/FileNamingDialog.h"

#include "db/Database.h"
#include "ui/Theme.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QKeyEvent>
#include <QListWidget>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QVBoxLayout>

namespace pl {

using collection::FileNamePattern;
using collection::NamePart;
using collection::NameToken;

namespace {

constexpr int kTokenRole = Qt::UserRole;
constexpr int kTextRole = Qt::UserRole + 1;

struct Preset
{
    const char *label;
    QList<NameToken> tokens;
};

const QList<Preset> &presets()
{
    static const QList<Preset> list = {
        {QT_TRANSLATE_NOOP("pl::FileNamingDialog", "Scientific name, date, sequence"),
         {NameToken::ScientificName, NameToken::DateTaken, NameToken::Sequence}},
        {QT_TRANSLATE_NOOP("pl::FileNamingDialog", "Scientific name, common name, town, date"),
         {NameToken::ScientificName, NameToken::CommonName, NameToken::Town, NameToken::DateTaken}},
        {QT_TRANSLATE_NOOP("pl::FileNamingDialog", "Date, time, scientific name"),
         {NameToken::DateTaken, NameToken::TimeTaken, NameToken::ScientificName}},
        {QT_TRANSLATE_NOOP("pl::FileNamingDialog", "Scientific name, date, author, sequence"),
         {NameToken::ScientificName, NameToken::DateTaken, NameToken::Author, NameToken::Sequence}},
        {QT_TRANSLATE_NOOP("pl::FileNamingDialog", "Scientific name, original filename"),
         {NameToken::ScientificName, NameToken::OriginalName}},
    };
    return list;
}

QString itemText(NameToken token, const QString &text)
{
    return token == NameToken::Text ? QStringLiteral("“%1”").arg(text)
                                    : FileNamePattern::tokenLabel(token);
}

// A part of the name as a chip: its label, and ✕ at the right to take it out.
class PartChipDelegate : public QStyledItemDelegate
{
public:
    PartChipDelegate(std::function<void(int)> remove, QObject *parent)
        : QStyledItemDelegate(parent), m_remove(std::move(remove))
    {
    }

    static constexpr int kClose = 16;

    static QRect chipRect(const QRect &cell) { return cell.adjusted(2, 3, -2, -3); }
    static QRect closeRect(const QRect &cell)
    {
        const QRect chip = chipRect(cell);
        return {chip.right() - kClose - 5, chip.center().y() - kClose / 2, kClose, kClose};
    }

    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        const QFontMetrics fm(option.font);
        return {fm.horizontalAdvance(index.data().toString()) + 12 + kClose + 12, fm.height() + 16};
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        const ThemeColors &t = currentThemeColors();
        const bool selected = option.state & QStyle::State_Selected;
        const bool hover = option.state & QStyle::State_MouseOver;
        const QRect chip = chipRect(option.rect);
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        QColor fill = t.accent;
        fill.setAlpha(selected ? 80 : 30);
        painter->setPen(QPen(t.accent, selected ? 2 : 1));
        painter->setBrush(fill);
        painter->drawRoundedRect(QRectF(chip).adjusted(0.5, 0.5, -0.5, -0.5), chip.height() / 2.0, chip.height() / 2.0);
        painter->setPen(t.textPrimary);
        painter->drawText(chip.adjusted(12, 0, -(kClose + 8), 0), Qt::AlignLeft | Qt::AlignVCenter, index.data().toString());
        painter->setPen(hover ? t.textPrimary : t.textMuted);
        painter->drawText(closeRect(option.rect), Qt::AlignCenter, QStringLiteral("\u2715"));
        painter->restore();
    }

    bool editorEvent(QEvent *event, QAbstractItemModel *model, const QStyleOptionViewItem &option,
                     const QModelIndex &index) override
    {
        if (event->type() == QEvent::MouseButtonRelease
            && closeRect(option.rect).adjusted(-3, -3, 3, 3).contains(static_cast<QMouseEvent *>(event)->position().toPoint())) {
            const int row = index.row();
            // Not while the view is still handling the click.
            QMetaObject::invokeMethod(this, [this, row] { m_remove(row); }, Qt::QueuedConnection);
            return true;
        }
        return QStyledItemDelegate::editorEvent(event, model, option, index);
    }

private:
    std::function<void(int)> m_remove;
};

} // namespace

FileNamingDialog::FileNamingDialog(pl::Database &db, int projectId, const FileNamePattern &pattern,
                                   const QString &authorName, QWidget *parent)
    : FileNamingDialog(loadSamples(db, projectId), pattern, authorName,
                       tr("Build the name each exported file gets. Parts a photo has no value for "
                          "(e.g. no common name or no location) are left out of its name. A photo's RAW "
                          "and JPEG get the same name, and each keeps its own extension."),
                       parent)
{
}

FileNamingDialog::FileNamingDialog(const QList<Sample> &samples, const FileNamePattern &pattern,
                                   const QString &authorName, const QString &hintText, QWidget *parent, For use)
    : QDialog(parent), m_samples(samples), m_for(use)
{
    setWindowTitle(tr("File Naming"));
    setModal(true);
    resize(620, 500);

    auto *hint = new QLabel(hintText, this);
    hint->setObjectName(QStringLiteral("settingsNote"));
    hint->setWordWrap(true);

    m_presets = new QComboBox(this);
    m_presets->addItem(tr("Start from a preset…"));
    for (const Preset &preset : presets())
        m_presets->addItem(tr(preset.label));
    connect(m_presets, &QComboBox::activated, this, &FileNamingDialog::applyPreset);
    m_presets->setVisible(m_for == For::Library);   // downloads have their own list, where this is opened

    m_chosen = new QListWidget(this);
    m_chosen->setObjectName(QStringLiteral("namingParts"));
    m_chosen->setItemDelegate(new PartChipDelegate([this](int row) { removePart(row); }, m_chosen));
    m_chosen->setViewMode(QListView::ListMode);
    m_chosen->setFlow(QListView::LeftToRight);
    m_chosen->setWrapping(true);
    m_chosen->setResizeMode(QListView::Adjust);
    m_chosen->setSpacing(1);
    m_chosen->setMouseTracking(true);
    m_chosen->setDragDropMode(QAbstractItemView::InternalMove);
    m_chosen->setDefaultDropAction(Qt::MoveAction);
    m_chosen->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_chosen->setFixedHeight((fontMetrics().height() + 16) * 2 + 12);
    m_chosen->setToolTip(tr("The parts of the name, in order. Drag one, or Alt+\u2190 / Alt+\u2192, to move it; "
                            "\u2715 or Delete takes it out. Double-click custom text to change it."));
    m_chosen->installEventFilter(this);
    connect(m_chosen, &QListWidget::itemDoubleClicked, this, &FileNamingDialog::editCustomText);
    connect(m_chosen->model(), &QAbstractItemModel::rowsMoved, this, &FileNamingDialog::updatePreview);

    m_add = new QPushButton(tr("+ &Add Part"), this);
    m_add->setObjectName(QStringLiteral("namingAddPart"));
    m_add->setAutoDefault(false);
    m_addMenu = new QMenu(m_add);
    m_add->setMenu(m_addMenu);
    connect(m_addMenu, &QMenu::aboutToShow, this, &FileNamingDialog::fillAddMenu);
    fillAddMenu();
    m_presets->setToolTip(tr("Replace the parts with a ready-made set"));
    auto *partButtons = new QHBoxLayout;
    partButtons->addWidget(m_add);
    partButtons->addStretch(1);
    partButtons->addWidget(m_presets);
    auto *partsLabel = new QLabel(tr("File name:"), this);
    auto *lists = new QVBoxLayout;
    lists->addWidget(partsLabel);
    lists->addWidget(m_chosen);
    lists->addLayout(partButtons);

    m_separator = new QComboBox(this);
    m_separator->addItem(tr("Underscore  ( _ )"), QStringLiteral("_"));
    m_separator->addItem(tr("Hyphen  ( - )"), QStringLiteral("-"));
    m_separator->addItem(tr("Space"), QStringLiteral(" "));
    m_separator->addItem(tr("Dot  ( . )"), QStringLiteral("."));
    m_separator->addItem(tr("Hyphen with spaces  ( - )"), QStringLiteral(" - "));
    m_separator->addItem(tr("None"), QString());

    m_dateFormat = new QComboBox(this);
    const QDate example(2024, 3, 9);
    for (const QString &format : {QStringLiteral("yyyy-MM-dd"), QStringLiteral("yyyyMMdd"),
                                  QStringLiteral("dd-MM-yyyy"), QStringLiteral("yyyy-MM"),
                                  QStringLiteral("d MMM yyyy")}) {
        m_dateFormat->addItem(example.toString(format), format);
    }
    if (m_for == For::Download)
        m_dateFormat->addItem(example.toString(QStringLiteral("ddMMyyyy")), QStringLiteral("ddMMyyyy"));

    m_spacesToSeparator = new QCheckBox(
        tr("Replace spaces inside parts with the separator (\"Caladenia carnea\" → "
           "\"Caladenia_carnea\")"),
        this);

    m_author = new QLineEdit(authorName, this);
    m_author->setPlaceholderText(tr("Your name, for the Author part"));

    auto *form = new QFormLayout;
    form->addRow(tr("&Separator:"), m_separator);
    form->addRow(tr("Date &format:"), m_dateFormat);
    form->addRow(QString(), m_spacesToSeparator);
    form->addRow(tr("Au&thor:"), m_author);

    auto *previewBox = new QGroupBox(tr("Preview"), this);
    m_preview = new QLabel(previewBox);
    m_preview->setTextFormat(Qt::RichText);
    m_preview->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_preview->setWordWrap(true);
    m_warning = new QLabel(previewBox);
    m_warning->setObjectName(QStringLiteral("dialogMessage"));
    m_warning->setProperty("tone", QStringLiteral("warn"));
    m_warning->setWordWrap(true);
    auto *previewLayout = new QVBoxLayout(previewBox);
    previewLayout->addWidget(m_preview);
    previewLayout->addWidget(m_warning);
    previewLayout->addStretch(1);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    m_ok = buttons->button(QDialogButtonBox::Ok);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(hint);
    layout->addLayout(lists);
    layout->addLayout(form);
    layout->addWidget(previewBox, 1);
    layout->addWidget(buttons);

    if (m_samples.isEmpty()) {
        Sample sample;
        sample.fields.originalStem = QStringLiteral("IMG_4821");
        sample.suffix = QStringLiteral("jpg");
        sample.fields.captured = QDateTime(QDate(2024, 3, 9), QTime(10, 42, 7));
        sample.fields.scientificName = QStringLiteral("Litoria caerulea");
        sample.fields.commonName = QStringLiteral("Australian Green Tree Frog");
        sample.fields.town = QStringLiteral("Cairns");
        sample.fields.state = QStringLiteral("Queensland");
        sample.fields.country = QStringLiteral("Australia");
        sample.fields.fileLocality = QStringLiteral("Barron Gorge");
        m_samples << sample;
    }
    setPattern(pattern.isEmpty() ? defaultPattern() : pattern);

    connect(m_separator, &QComboBox::currentIndexChanged, this, &FileNamingDialog::updatePreview);
    connect(m_dateFormat, &QComboBox::currentIndexChanged, this, &FileNamingDialog::updatePreview);
    connect(m_spacesToSeparator, &QCheckBox::toggled, this, &FileNamingDialog::updatePreview);
    connect(m_author, &QLineEdit::textChanged, this, &FileNamingDialog::updatePreview);
    updatePreview();
}

FileNamePattern FileNamingDialog::defaultPattern()
{
    FileNamePattern pattern;
    pattern.parts = {{NameToken::ScientificName, {}},
                     {NameToken::DateTaken, {}},
                     {NameToken::Sequence, {}}};
    pattern.spacesToSeparator = true;
    return pattern;
}

QList<FileNamingDialog::Sample> FileNamingDialog::loadSamples(pl::Database &db, int projectId)
{
    QList<Sample> samples;
    // A few real photos from this tree, so the preview shows names the user
    // will actually get -- preferring ones with a date and a locality.
    QSqlQuery q(QSqlDatabase::database(db.connectionName(), false));
    q.prepare(QStringLiteral(
        "SELECT r.path, c.captured_on, t.name, t.common_name, g.locality, c.locality_text "
        "FROM capture c "
        "JOIN capture_match m ON m.id = ("
        "   SELECT id FROM capture_match WHERE capture_id = c.id "
        "   ORDER BY (decided_by = 'user') DESC, confidence DESC LIMIT 1) "
        "JOIN taxon t ON t.id = m.taxon_id "
        "JOIN rendition r ON r.id = ("
        "   SELECT id FROM rendition WHERE capture_id = c.id ORDER BY (kind = 'raw'), id LIMIT 1) "
        "LEFT JOIN geocode_cache g ON g.lat_round = ROUND(CAST(c.latitude AS NUMERIC), 3) "
        "   AND g.lon_round = ROUND(CAST(c.longitude AS NUMERIC), 3) "
        "WHERE m.status IN ('confirmed', 'auto') "
        "  AND m.taxon_id IN (SELECT taxon_id FROM project_taxon WHERE project_id = ?) "
        "ORDER BY (c.captured_on IS NULL), (g.locality IS NULL), c.id DESC LIMIT 3"));
    q.addBindValue(projectId);
    if (q.exec()) {
        while (q.next()) {
            Sample sample;
            const QFileInfo file(q.value(0).toString());
            sample.fields.originalStem = file.completeBaseName();
            sample.suffix = file.suffix();
            sample.fields.captured = collection::parseCapturedOn(q.value(1).toString());
            sample.fields.scientificName = q.value(2).toString();
            const QString common = q.value(3).toString();
            if (common != sample.fields.scientificName)
                sample.fields.commonName = common;
            const collection::LocalityParts place = collection::splitLocality(q.value(4).toString());
            sample.fields.town = place.town;
            sample.fields.state = place.state;
            sample.fields.country = place.country;
            sample.fields.fileLocality = q.value(5).toString();
            samples << sample;
        }
    }
    return samples;
}

void FileNamingDialog::setPattern(const FileNamePattern &pattern)
{
    m_chosen->clear();
    for (const NamePart &part : pattern.parts)
        addToken(part.token, part.text);

    int sep = m_separator->findData(pattern.separator);
    if (sep < 0) {
        m_separator->addItem(QStringLiteral("“%1”").arg(pattern.separator), pattern.separator);
        sep = m_separator->count() - 1;
    }
    m_separator->setCurrentIndex(sep);

    int date = m_dateFormat->findData(pattern.dateFormat);
    if (date < 0) {
        m_dateFormat->addItem(QDate(2024, 3, 9).toString(pattern.dateFormat), pattern.dateFormat);
        date = m_dateFormat->count() - 1;
    }
    m_dateFormat->setCurrentIndex(date);
    m_spacesToSeparator->setChecked(pattern.spacesToSeparator);
}

FileNamePattern FileNamingDialog::pattern() const
{
    FileNamePattern pattern;
    for (int row = 0; row < m_chosen->count(); ++row) {
        const QListWidgetItem *item = m_chosen->item(row);
        pattern.parts.append({NameToken(item->data(kTokenRole).toInt()),
                              item->data(kTextRole).toString()});
    }
    pattern.separator = m_separator->currentData().toString();
    pattern.dateFormat = m_dateFormat->currentData().toString();
    pattern.spacesToSeparator = m_spacesToSeparator->isChecked();
    return pattern;
}

QString FileNamingDialog::authorName() const
{
    return m_author->text().trimmed();
}

void FileNamingDialog::applyPreset(int index)
{
    if (index <= 0 || index > presets().size())
        return;
    m_chosen->clear();
    for (NameToken token : presets().at(index - 1).tokens)
        addToken(token, {});
    m_presets->setCurrentIndex(0);
    updatePreview();
}

void FileNamingDialog::fillAddMenu()
{
    m_addMenu->clear();
    QSet<int> used;
    for (int row = 0; row < m_chosen->count(); ++row)
        used.insert(m_chosen->item(row)->data(kTokenRole).toInt());
    for (NameToken token : m_for == For::Download ? FileNamePattern::downloadTokens()
                                                  : FileNamePattern::availableTokens()) {
        if (token != NameToken::Text && used.contains(int(token)))
            continue;   // custom text can go in more than once; the rest once
        QAction *action = m_addMenu->addAction(token == NameToken::Text ? tr("Custom Text…")
                                                                        : FileNamePattern::tokenLabel(token));
        action->setData(int(token));
        connect(action, &QAction::triggered, this, [this, token] { addPart(token); });
    }
}

void FileNamingDialog::addPart(NameToken token)
{
    QString text;
    if (token == NameToken::Text) {
        bool ok = false;
        text = QInputDialog::getText(this, tr("Custom Text"),
                                     tr("Text to put in every file name:"), QLineEdit::Normal,
                                     QString(), &ok)
                   .trimmed();
        if (!ok || text.isEmpty())
            return;
    }
    addToken(token, text);
    m_chosen->setCurrentRow(m_chosen->count() - 1);
    updatePreview();
}

void FileNamingDialog::addToken(NameToken token, const QString &text)
{
    auto *item = new QListWidgetItem(itemText(token, text), m_chosen);
    item->setData(kTokenRole, int(token));
    item->setData(kTextRole, text);
}

void FileNamingDialog::removePart(int row)
{
    if (row < 0 || row >= m_chosen->count())
        return;
    delete m_chosen->takeItem(row);
    if (m_chosen->count() > 0)
        m_chosen->setCurrentRow(std::min(row, m_chosen->count() - 1));
    updatePreview();
}

bool FileNamingDialog::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_chosen && event->type() == QEvent::KeyPress) {
        auto *key = static_cast<QKeyEvent *>(event);
        if (key->modifiers() == Qt::AltModifier && (key->key() == Qt::Key_Left || key->key() == Qt::Key_Right)) {
            moveSelected(key->key() == Qt::Key_Left ? -1 : 1);
            return true;
        }
        if (key->key() == Qt::Key_Delete || key->key() == Qt::Key_Backspace) {
            removePart(m_chosen->currentRow());
            return true;
        }
    }
    return QDialog::eventFilter(watched, event);
}

void FileNamingDialog::moveSelected(int delta)
{
    const int row = m_chosen->currentRow();
    const int target = row + delta;
    if (row < 0 || target < 0 || target >= m_chosen->count())
        return;
    QListWidgetItem *item = m_chosen->takeItem(row);
    m_chosen->insertItem(target, item);
    m_chosen->setCurrentRow(target);
    updatePreview();
}

void FileNamingDialog::editCustomText(QListWidgetItem *item)
{
    if (!item || NameToken(item->data(kTokenRole).toInt()) != NameToken::Text)
        return;
    bool ok = false;
    const QString text = QInputDialog::getText(this, tr("Custom Text"),
                                               tr("Text to put in every file name:"),
                                               QLineEdit::Normal, item->data(kTextRole).toString(),
                                               &ok)
                             .trimmed();
    if (!ok || text.isEmpty())
        return;
    item->setData(kTextRole, text);
    item->setText(itemText(NameToken::Text, text));
    updatePreview();
}

void FileNamingDialog::updatePreview()
{
    const FileNamePattern p = pattern();
    m_ok->setEnabled(!p.isEmpty());
    if (p.isEmpty()) {
        m_preview->setText(tr("<i>Add at least one part to the file name.</i>"));
        m_warning->hide();
        return;
    }

    QStringList lines;
    int sequence = 0;
    for (Sample sample : m_samples) {
        sample.fields.author = authorName();
        if (p.uses(NameToken::Sequence))
            sample.fields.sequence = ++sequence;
        QString name = p.render(sample.fields);
        if (!sample.suffix.isEmpty())
            name += QLatin1Char('.') + sample.suffix;
        const QString original = sample.suffix.isEmpty()
                                     ? sample.fields.originalStem
                                     : sample.fields.originalStem + QLatin1Char('.') + sample.suffix;
        if (m_for == For::Download) {
            lines << QStringLiteral("<b>%1</b>").arg(name.toHtmlEscaped());
            continue;
        }
        lines << QStringLiteral("%1 &nbsp;→&nbsp; <b>%2</b>")
                     .arg(original.toHtmlEscaped(), name.toHtmlEscaped());
    }
    m_preview->setText(lines.join(QStringLiteral("<br>")));

    QStringList warnings;
    if (!p.uses(NameToken::Sequence) && !p.uses(NameToken::OriginalName)
        && !p.uses(NameToken::TimeTaken)) {
        warnings << (m_for == For::Download
                         ? tr("Photos that end up with the same name (e.g. from one observation) are told apart "
                              "with \" - 2\", \" - 3\"… Add a sequence number for tidier names.")
                         : tr("Photos that end up with the same name (e.g. the same species on the "
                              "same day) are told apart with \" (2)\", \" (3)\"… Add a sequence "
                              "number or the time taken for tidier names."));
    }
    if (p.uses(NameToken::Author) && authorName().isEmpty())
        warnings << tr("The Author part is empty — type a name above.");
    m_warning->setText(warnings.join(QLatin1Char('\n')));
    m_warning->setVisible(!warnings.isEmpty());
}

} // namespace pl
