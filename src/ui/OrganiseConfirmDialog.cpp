#include "ui/OrganiseConfirmDialog.h"

#include "settings/Settings.h"
#include "ui/DialogParts.h"
#include "ui/RowDelegate.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QRadioButton>
#include <QVBoxLayout>

namespace pl {

namespace {

QString photos(int n)
{
    return n == 1 ? OrganiseConfirmDialog::tr("1 photo") : OrganiseConfirmDialog::tr("%1 photos").arg(n);
}

QString arrow(const QString &from, const QString &to)
{
    return QStringLiteral("%1  \u2192  %2").arg(from, to);
}

// A muted line under a choice, lined up with its text.
QLabel *choiceNote(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    label->setObjectName(QStringLiteral("organiseChoiceNote"));
    label->setWordWrap(true);
    label->setContentsMargins(24, 0, 0, 4);
    return label;
}

} // namespace

OrganiseConfirmDialog::OrganiseConfirmDialog(const Input &input, Settings &settings, QWidget *parent)
    : QDialog(parent), m_in(input), m_settings(settings)
{
    setObjectName(QStringLiteral("organiseConfirmDialog"));
    setWindowTitle(tr("Organise into Folders"));

    const int total = photosInGroups() + m_in.rejects + m_in.unnamed;
    const QString folderName = QFileInfo(QDir::cleanPath(m_in.folder)).fileName();
    auto *intro = dialogIntro(tr("What should happen to the %1 in %2?")
                                  .arg(photos(total), folderName.isEmpty() ? QDir::toNativeSeparators(m_in.folder)
                                                                           : QStringLiteral("\u201c%1\u201d").arg(folderName)),
                              this);
    intro->setObjectName(QStringLiteral("organiseIntro"));
    intro->setToolTip(QDir::toNativeSeparators(m_in.folder));

    m_move = new QRadioButton(tr("Move into species folders"), this);
    m_move->setObjectName(QStringLiteral("organiseMove"));
    m_moveRename = new QRadioButton(tr("Move into species folders and rename"), this);
    m_moveRename->setObjectName(QStringLiteral("organiseMoveRename"));
    m_renameOnly = new QRadioButton(tr("Rename only \u2014 leave them in this folder"), this);
    m_renameOnly->setObjectName(QStringLiteral("organiseRenameOnly"));
    auto *choices = new QButtonGroup(this);
    for (QRadioButton *b : {m_move, m_moveRename, m_renameOnly})
        choices->addButton(b);
    auto *moveNote = choiceNote(tr("A folder for each name, here; the file names are kept."), this);
    auto *moveRenameNote =
        choiceNote(tr("A folder for each name, and each photo named for it, where it was taken and the date."), this);
    auto *renameOnlyNote = choiceNote(tr("Named the same way, but nothing is moved and no folders are made."), this);
    // With no names given there's nothing to rename for: just the rejects.
    const bool named = !m_in.groups.isEmpty();
    m_moveRename->setVisible(named);
    moveRenameNote->setVisible(named);

    m_renameRejects = new QCheckBox(tr("Rename the rejects (\u201cREJECT - DSC_1240\u201d), to tell them from the rest"),
                                    this);
    m_renameRejects->setObjectName(QStringLiteral("organiseRenameRejects"));
    m_renameRejects->setVisible(m_in.rejects > 0);
    m_rejectsChoice[0] = settings.organiseRenameRejects(false);
    m_rejectsChoice[1] = settings.organiseRenameRejects(true);

    m_summary = dialogSummary(this);
    m_summary->setObjectName(QStringLiteral("organiseSummary"));
    m_preview = new QListWidget(this);
    m_preview->setObjectName(QStringLiteral("organisePreview"));
    m_preview->setSelectionMode(QAbstractItemView::NoSelection);
    m_preview->setFocusPolicy(Qt::NoFocus);
    useRows(m_preview);
    m_notes = new DialogMessage(this);
    m_notes->setObjectName(QStringLiteral("organiseNotes"));

    auto *buttons = new QDialogButtonBox(this);
    m_go = buttons->addButton(tr("Organise"), QDialogButtonBox::AcceptRole);
    m_go->setObjectName(QStringLiteral("organiseGo"));
    QPushButton *cancel = buttons->addButton(QDialogButtonBox::Cancel);
    cancel->setAutoDefault(false);
    m_go->setDefault(true);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    // As last time.
    const bool rename = settings.organiseRenameOnOrganise() && named;
    const bool inPlace = settings.organiseRenameInPlace();
    (inPlace && (rename || !named) ? m_renameOnly : rename ? m_moveRename : m_move)->setChecked(true);
    connect(choices, &QButtonGroup::buttonToggled, this, [this](QAbstractButton *, bool on) {
        if (on)
            update();
    });
    connect(m_renameRejects, &QCheckBox::toggled, this, [this](bool on) {
        if (m_updating)
            return;
        m_rejectsChoice[action() == Action::RenameOnly ? 1 : 0] = on;
        update();
    });

    auto *layout = new QVBoxLayout(this);
    layout->setSpacing(6);
    layout->addWidget(intro);
    layout->addWidget(m_move);
    layout->addWidget(moveNote);
    layout->addWidget(m_moveRename);
    layout->addWidget(moveRenameNote);
    layout->addWidget(m_renameOnly);
    layout->addWidget(renameOnlyNote);
    layout->addWidget(m_renameRejects);
    layout->addSpacing(6);
    layout->addWidget(m_summary);
    layout->addWidget(m_preview, 1);
    layout->addWidget(m_notes);
    layout->addWidget(buttons);
    resize(680, 600);
    update();
}

int OrganiseConfirmDialog::photosInGroups() const
{
    int n = 0;
    for (const Group &g : m_in.groups)
        n += g.photos;
    return n;
}

OrganiseConfirmDialog::Action OrganiseConfirmDialog::action() const
{
    if (m_renameOnly->isChecked())
        return Action::RenameOnly;
    if (m_moveRename->isChecked())
        return Action::MoveRename;
    return Action::Move;
}

void OrganiseConfirmDialog::setAction(Action action)
{
    (action == Action::RenameOnly ? m_renameOnly : action == Action::MoveRename ? m_moveRename : m_move)
        ->setChecked(true);
}

OrganiseConfirmDialog::Choice OrganiseConfirmDialog::choice() const
{
    Choice c;
    c.inPlace = action() == Action::RenameOnly;
    c.rename = action() != Action::Move && !m_in.groups.isEmpty();
    c.renameRejects = m_in.rejects > 0 && m_renameRejects->isChecked();
    return c;
}

QString OrganiseConfirmDialog::goText() const
{
    return m_go->text();
}

void OrganiseConfirmDialog::accept()
{
    const Choice c = choice();
    if (!m_in.groups.isEmpty()) {
        m_settings.setOrganiseRenameOnOrganise(c.rename);
        m_settings.setOrganiseRenameInPlace(c.inPlace);
    }
    if (m_in.rejects > 0)
        m_settings.setOrganiseRenameRejects(c.inPlace, c.renameRejects);
    QDialog::accept();
}

void OrganiseConfirmDialog::update()
{
    const Action act = action();
    const bool inPlace = act == Action::RenameOnly;
    const bool rename = act != Action::Move;
    // The rejects' box: as ticked for this choice.
    m_updating = true;
    m_renameRejects->setChecked(m_rejectsChoice[inPlace ? 1 : 0]);
    m_updating = false;
    const bool renameRejects = m_in.rejects > 0 && m_renameRejects->isChecked();
    const int named = photosInGroups();

    // What happens, group by group.
    m_preview->clear();
    for (const Group &g : std::as_const(m_in.groups)) {
        auto *item = new QListWidgetItem(inPlace ? g.folderName : g.folderName + QLatin1Char('/'), m_preview);
        QStringList chips;
        if (inPlace)
            chips << tr("renamed here") + QStringLiteral("|muted");
        if (g.hasBestShot)
            chips << tr("best shot \u2605") + QStringLiteral("|accent");
        item->setData(RowDelegate::ChipsRole, chips);
        item->setData(RowDelegate::DetailRole, rename ? arrow(g.exampleFile, g.renamedFile)
                                                      : tr("%1, name kept").arg(g.exampleFile));
        item->setData(RowDelegate::CountRole, photos(g.photos));
    }
    if (m_in.rejects > 0) {
        auto *item = new QListWidgetItem(inPlace ? tr("Rejects, staying here") : tr("Rejects/"), m_preview);
        item->setData(RowDelegate::ChipsRole, QStringList{tr("rejects") + QStringLiteral("|warn")});
        item->setData(RowDelegate::DetailRole,
                      renameRejects ? arrow(m_in.rejectExample, m_in.rejectRenamed)
                      : inPlace     ? tr("%1, left as it is, among the others").arg(m_in.rejectExample)
                                    : tr("%1, name kept").arg(m_in.rejectExample));
        item->setData(RowDelegate::CountRole, photos(m_in.rejects));
    }
    if (m_in.unnamed > 0) {
        auto *item = new QListWidgetItem(tr("Left where they are"), m_preview);
        item->setData(RowDelegate::ChipsRole, QStringList{tr("unchanged") + QStringLiteral("|muted")});
        item->setData(RowDelegate::DetailRole, tr("Before the first photo you named, so they have no name"));
        item->setData(RowDelegate::CountRole, photos(m_in.unnamed));
    }

    // In a line.
    QStringList parts;
    if (named > 0)
        parts << (inPlace ? tr("%1 renamed here").arg(photos(named))
                          : (m_in.groups.size() == 1 ? tr("%1 into 1 folder") : tr("%1 into %2 folders"))
                                .arg(photos(named))
                                .arg(m_in.groups.size()));
    if (m_in.rejects > 0)
        parts << (inPlace ? (renameRejects ? tr("%1 renamed REJECT").arg(photos(m_in.rejects))
                                           : tr("%1 rejects left as they are").arg(m_in.rejects))
                          : tr("%1 into Rejects").arg(photos(m_in.rejects)));
    if (m_in.unnamed > 0)
        parts << tr("%1 left alone").arg(m_in.unnamed);
    m_summary->setText(parts.join(QStringLiteral(" \u00b7 ")));

    // The fine print, kept short.
    QStringList notes;
    if (m_in.bestShots > 0)
        notes << (m_in.bestShots == 1 ? tr("The best shot is rated 5 stars, so the library takes it as a Best Shot.")
                                      : tr("The %1 best shots are rated 5 stars, so the library takes them as Best "
                                           "Shots.")
                                            .arg(m_in.bestShots));
    if (rename && m_in.placesToFind > 0 && named > 0)
        notes << (m_in.placesToFind == 1 ? tr("Where 1 spot is will be looked up on OpenStreetMap first.")
                                         : tr("Where %1 spots are will be looked up on OpenStreetMap first (about "
                                              "a second each).")
                                               .arg(m_in.placesToFind));
    if (m_in.rejects > 0)
        notes << tr("Rejects aren't added to the library.");
    notes << tr("RAW, JPEG and sidecar files stay together, nothing is overwritten (a name already taken gets "
                "\u201c(2)\u201d), and Undo Organise puts everything back, old names too.");
    m_notes->show(notes.join(QLatin1Char(' ')));

    // The button: what it'll do.
    int n = 0;
    QString text;
    if (inPlace) {
        n = (m_in.groups.isEmpty() ? 0 : named) + (renameRejects ? m_in.rejects : 0);
        text = n == 1 ? tr("Rename 1 Photo") : tr("Rename %1 Photos").arg(n);
    } else {
        n = named + m_in.rejects;
        if (rename && !m_in.groups.isEmpty())
            text = n == 1 ? tr("Move and Rename 1 Photo") : tr("Move and Rename %1 Photos").arg(n);
        else
            text = n == 1 ? tr("Move 1 Photo") : tr("Move %1 Photos").arg(n);
    }
    m_go->setText(text);
    m_go->setEnabled(n > 0);
}

} // namespace pl
