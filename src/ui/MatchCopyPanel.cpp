#include "ui/MatchCopyPanel.h"

#include "ui/DialogParts.h"
#include "ui/Theme.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QRadioButton>
#include <QSignalBlocker>
#include <QVBoxLayout>

namespace pl {

namespace Matcher = inat::ObservationMatcher;

namespace {
constexpr int kIndent = 24;

QWidget *indented(QWidget *a, QWidget *b, QWidget *parent)
{
    auto *box = new QWidget(parent);
    auto *row = new QHBoxLayout(box);
    row->setContentsMargins(kIndent, 0, 0, 0);
    row->addWidget(a);
    row->addWidget(b);
    row->addStretch(1);
    return box;
}
} // namespace

MatchCopyPanel::MatchCopyPanel(bool preferCommonName, QWidget *parent)
    : QWidget(parent)
{
    QGroupBox *copy = dialogSection(tr("Copy to your photos"), this);
    auto *list = new QVBoxLayout(copy);
    list->setSpacing(3);
    const auto add = [&](const char *name, const QString &text, const QString &tip, QLabel *&note) {
        auto *box = new QCheckBox(text, copy);
        box->setObjectName(QLatin1String(name));
        box->setToolTip(tip);
        QFont bold = box->font();
        bold.setBold(true);
        box->setFont(bold);
        note = new QLabel(copy);
        note->setObjectName(QLatin1String(name) + QStringLiteral("Note"));
        note->setProperty("dialogPart", QStringLiteral("intro"));   // muted
        note->setWordWrap(true);
        note->setContentsMargins(kIndent, 0, 0, 0);
        if (list->count() > 0)
            list->addSpacing(5);
        list->addWidget(box);
        list->addWidget(note);
        connect(box, &QCheckBox::clicked, this, [this, box] { m_touched.insert(box); });
        connect(box, &QCheckBox::toggled, this, [this] {
            refresh();
            emit changed();
        });
        return box;
    };
    m_species = add("copySpecies", tr("Species"), tr("Each photo gets its observation's species, as a confirmed match."),
                    m_speciesNote);
    m_location = add("copyLocation", tr("Location"),
                     tr("Each photo gets its observation's coordinates, written as Set Location on Map writes them."),
                     m_locationNote);
    m_keep = new QRadioButton(tr("Keep theirs"), copy);
    m_replace = new QRadioButton(tr("Replace"), copy);
    m_replace->setObjectName(QStringLiteral("copyReplace"));
    m_keep->setChecked(true);
    auto *placeGroup = new QButtonGroup(this);
    placeGroup->addButton(m_keep);
    placeGroup->addButton(m_replace);
    m_locationChoice = indented(m_keep, m_replace, copy);
    list->addWidget(m_locationChoice);
    m_rename = add("copyFileName", tr("File name"),
                   tr("Puts the species' name in place of the name part of each file name, keeping the rest (place, "
                      "date, number) and the RAW, JPEG and sidecar files together. Nothing is overwritten."),
                   m_renameNote);
    m_common = new QRadioButton(tr("Common"), copy);
    m_common->setObjectName(QStringLiteral("copyCommonName"));
    m_scientific = new QRadioButton(tr("Scientific"), copy);
    m_scientific->setObjectName(QStringLiteral("copyScientificName"));
    (preferCommonName ? m_common : m_scientific)->setChecked(true);
    auto *nameGroup = new QButtonGroup(this);
    nameGroup->addButton(m_common);
    nameGroup->addButton(m_scientific);
    m_nameChoice = indented(m_common, m_scientific, copy);
    list->addWidget(m_nameChoice);
    m_link = add("copyLink", tr("Link to iNaturalist"),
                 tr("Remembers which observation each photo is of: Upload Observations and Already on iNaturalist? "
                    "count it as on iNaturalist."),
                 m_linkNote);
    for (QRadioButton *b : {m_replace, m_common})
        connect(b, &QRadioButton::toggled, this, [this] {
            refresh();
            emit changed();
        });

    QGroupBox *chosen = dialogSection(tr("This photo, after Apply"), this);
    auto *grid = new QGridLayout(chosen);
    grid->setVerticalSpacing(4);
    grid->setColumnStretch(1, 1);
    const QString names[4] = {tr("Species"), tr("Location"), tr("File"), tr("Link")};
    const char *ids[4] = {"afterSpecies", "afterLocation", "afterFile", "afterLink"};
    for (int i = 0; i < 4; ++i) {
        m_what[i] = new QLabel(names[i], chosen);
        m_what[i]->setProperty("dialogPart", QStringLiteral("intro"));
        m_after[i] = new QLabel(chosen);
        m_after[i]->setObjectName(QLatin1String(ids[i]));
        m_after[i]->setTextFormat(Qt::RichText);
        m_after[i]->setWordWrap(true);
        grid->addWidget(m_what[i], i, 0, Qt::AlignTop);
        grid->addWidget(m_after[i], i, 1, Qt::AlignTop);
    }
    m_chosenWhy = new QLabel(chosen);
    m_chosenWhy->setObjectName(QStringLiteral("afterNothing"));
    m_chosenWhy->setProperty("dialogPart", QStringLiteral("intro"));
    m_chosenWhy->setWordWrap(true);
    grid->addWidget(m_chosenWhy, 4, 0, 1, 2);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(copy);
    layout->addWidget(chosen);
    layout->addStretch(1);
    refresh();
}

void MatchCopyPanel::setPairs(const QList<Pair> &pairs)
{
    m_pairs = pairs;
    bool needSpecies = false, needPlace = false;
    for (const auto &[photo, obs] : m_pairs) {
        needSpecies = needSpecies || (Matcher::hasTaxon(obs) && photo.taxonInatId != obs.taxonInatId);
        needPlace = needPlace || (Matcher::hasCoordinates(obs) && !photo.hasGps());
    }
    const auto setDefault = [this](QCheckBox *box, bool on) {
        const QSignalBlocker block(box);
        if (!m_touched.contains(box))
            box->setChecked(on);
    };
    setDefault(m_species, needSpecies);
    setDefault(m_location, needPlace);
    setDefault(m_link, true);
    refresh();
    emit changed();
}

void MatchCopyPanel::setChosen(const std::optional<Pair> &chosen, const QString &why)
{
    m_chosen = chosen;
    m_why = why;
    refresh();
}

Matcher::CopyChoices MatchCopyPanel::choices() const
{
    Matcher::CopyChoices c;
    c.species = m_species->isEnabled() && m_species->isChecked();
    c.location = m_location->isEnabled() && m_location->isChecked();
    c.replaceLocation = c.location && m_replace->isChecked();
    c.rename = c.species && m_rename->isEnabled() && m_rename->isChecked();
    c.commonName = m_common->isChecked();
    c.link = m_link->isEnabled() && m_link->isChecked();
    return c;
}

bool MatchCopyPanel::anything() const
{
    return m_willName > 0 || m_willPlace > 0 || m_willRename > 0 || (choices().link && !m_pairs.isEmpty());
}

QString MatchCopyPanel::summary() const
{
    if (m_pairs.isEmpty())
        return {};
    QStringList parts;
    if (m_willName > 0)
        parts << tr("sets the species of %n", nullptr, m_willName);
    if (m_willPlace > 0)
        parts << tr("gives a location to %n", nullptr, m_willPlace);
    if (m_willRename > 0)
        parts << tr("renames %n", nullptr, m_willRename);
    if (choices().link)
        parts << tr("links %n", nullptr, int(m_pairs.size()));
    return parts.isEmpty() ? tr("Nothing to copy: tick something on the right.")
                           : tr("Apply %1.").arg(parts.join(QStringLiteral(", ")));
}

void MatchCopyPanel::refresh()
{
    int identified = 0, right = 0, placed = 0, having = 0;
    for (const auto &[photo, obs] : std::as_const(m_pairs)) {
        if (Matcher::hasTaxon(obs)) {
            ++identified;
            right += photo.taxonInatId == obs.taxonInatId ? 1 : 0;
        }
        if (Matcher::hasCoordinates(obs)) {
            ++placed;
            having += photo.hasGps() ? 1 : 0;
        }
    }
    const int total = int(m_pairs.size());
    m_species->setEnabled(identified > 0);
    m_location->setEnabled(placed > 0);
    m_link->setEnabled(total > 0);
    m_rename->setEnabled(identified > 0 && m_species->isChecked());
    const Matcher::CopyChoices c = choices();

    m_willName = c.species ? identified - right : 0;
    m_willPlace = c.location ? placed - (c.replaceLocation ? 0 : having) : 0;
    m_willRename = 0;
    if (c.rename)
        for (const auto &[photo, obs] : std::as_const(m_pairs))
            for (const Matcher::CopyLine &line : Matcher::changesFor(photo, obs, c))
                if (line.what == Matcher::CopyLine::FileName && !line.after.isEmpty())
                    ++m_willRename;

    // What each does, to how many; and what it leaves alone.
    const auto say = [total](QLabel *label, const QString &off, const QStringList &parts) {
        label->setText(total == 0 ? tr("no photos matched yet") : parts.isEmpty() ? off : parts.join(QStringLiteral("; ")));
    };
    QStringList species;
    if (identified - right > 0)
        species << (c.species ? tr("sets %n", nullptr, identified - right) : tr("would set %n", nullptr, identified - right));
    if (right > 0)
        species << tr("%n already right", nullptr, right);
    if (total - identified > 0)
        species << tr("%n not identified there", nullptr, total - identified);
    say(m_speciesNote, {}, species);
    QStringList location;
    if (placed - having > 0)
        location << (c.location ? tr("adds it to %n", nullptr, placed - having)
                                : tr("would add it to %n", nullptr, placed - having));
    if (having > 0)
        location << tr("%n already have one", nullptr, having);
    if (total - placed > 0)
        location << tr("%n have none there", nullptr, total - placed);
    say(m_locationNote, {}, location);
    m_locationChoice->setVisible(c.location && having > 0);
    say(m_renameNote, {},
        {!m_species->isChecked() ? tr("needs Species too")
         : c.rename              ? tr("renames %n", nullptr, m_willRename)
                                 : tr("names the files after the species")});
    m_nameChoice->setVisible(c.rename);
    say(m_linkNote, {}, {tr("Upload won't send them again")});

    // The chosen photo.
    m_chosenWhy->setText(m_why);
    m_chosenWhy->setVisible(!m_chosen && !m_why.isEmpty());
    for (int i = 0; i < 4; ++i) {
        m_what[i]->setVisible(m_chosen.has_value());
        m_after[i]->setVisible(m_chosen.has_value());
    }
    if (!m_chosen)
        return;
    const QString muted = currentThemeColors().textMuted.name();
    for (const Matcher::CopyLine &line : Matcher::changesFor(m_chosen->first, m_chosen->second, c)) {
        const QString now = line.now.toHtmlEscaped();
        QString text;
        if (!line.after.isEmpty())
            text = (now.isEmpty() ? QString() : QStringLiteral("<span style=\"color:%1\">%2</span><br>").arg(muted, now))
                   + QStringLiteral("\u2192 <b>%1</b>").arg(line.after.toHtmlEscaped());
        else
            text = QStringLiteral("%1<span style=\"color:%2\">%3</span>")
                       .arg(now.isEmpty() ? QString() : now + QStringLiteral("<br>"), muted, line.why.toHtmlEscaped());
        m_after[line.what]->setText(text);
    }
}

} // namespace pl
