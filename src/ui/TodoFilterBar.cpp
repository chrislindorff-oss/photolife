#include "ui/TodoFilterBar.h"

#include "model/CaptureListModel.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QSignalBlocker>
#include <QToolButton>

namespace pl {

using model::CaptureListModel;

TodoFilterBar::TodoFilterBar(bool withNotInTree, QWidget *parent)
    : QWidget(parent)
{
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    auto *label = new QLabel(tr("To do:"), this);
    label->setToolTip(tr("Show only the photos that still need something. Tick several to see the "
                         "photos needing any of them."));
    layout->addWidget(label);
    layout->addWidget(addChip(tr("Unnamed"),
                              tr("No species yet: never matched, or waiting in Review Unmatched."),
                              CaptureListModel::TodoUnnamed));
    layout->addWidget(addChip(tr("To upload"),
                              tr("Named and with a location, but not known to be on iNaturalist. Photos you posted from the "
                                 "iNaturalist app or website count until checked: iNaturalist Tools → Already on "
                                 "iNaturalist? finds them, or right-click → Mark as On iNaturalist."),
                              CaptureListModel::TodoToUpload));
    layout->addWidget(addChip(tr("No location"),
                              tr("No coordinates, so they can't be mapped or uploaded yet. Set Location "
                                 "on Map, Paste Location or a GPX track gives them one."),
                              CaptureListModel::TodoNoLocation));
    if (withNotInTree)
        layout->addWidget(addChip(tr("Not in a tree"),
                                  tr("Named, but the species isn't in any of your reference trees."),
                                  CaptureListModel::TodoNotInTree));
    layout->addWidget(addChip(tr("Missing"),
                              tr("Their files aren't where PhotoLife has them: moved, renamed or deleted outside "
                                 "PhotoLife. Library \u2192 Missing Photos\u2026 looks for them, or removes them."),
                              CaptureListModel::TodoMissing));
    layout->addWidget(addChip(tr("Rejected"),
                              tr("Photos you rejected (R): hidden everywhere else. Select them and press R, or "
                                 "Keep, to bring them back. Nothing was deleted."),
                              CaptureListModel::TodoRejected));
    m_clear = new QToolButton(this);
    m_clear->setText(tr("Clear"));
    m_clear->setAutoRaise(true);
    m_clear->setVisible(false);
    connect(m_clear, &QToolButton::clicked, this, &TodoFilterBar::clear);
    layout->addWidget(m_clear);
    layout->addStretch(1);
    m_area = new QToolButton(this);
    m_area->setProperty("chip", true);
    m_area->setCheckable(true);
    m_area->setToolTip(tr("Only the photos in this area of the map. Click to show them all again (or Esc on "
                          "the map)."));
    m_area->hide();
    connect(m_area, &QToolButton::clicked, this, [this] {
        m_area->hide();
        emit areaChipCleared();
    });
    layout->addWidget(m_area);
}

QToolButton *TodoFilterBar::addChip(const QString &text, const QString &tip, int flag)
{
    auto *chip = new QToolButton(this);
    chip->setText(text);
    chip->setToolTip(tip);
    chip->setCheckable(true);
    chip->setProperty("chip", true);   // styled as a chip (theme.qss)
    chip->setProperty("todoFlag", flag);
    connect(chip, &QToolButton::toggled, this, [this] {
        m_clear->setVisible(flags() != 0);
        emit flagsChanged(flags());
    });
    m_chips << chip;
    return chip;
}

void TodoFilterBar::setUploadChipVisible(bool visible)
{
    for (QToolButton *chip : m_chips) {
        if (chip->property("todoFlag").toInt() != CaptureListModel::TodoToUpload)
            continue;
        if (!visible)
            chip->setChecked(false);   // toggled: the grid follows
        chip->setVisible(visible);
    }
}

int TodoFilterBar::flags() const
{
    int f = 0;
    for (const QToolButton *chip : m_chips)
        f |= chip->isChecked() ? chip->property("todoFlag").toInt() : 0;
    return f;
}

void TodoFilterBar::setAreaChip(const QString &text)
{
    m_area->setText(text + QStringLiteral("  \u2715"));
    m_area->setChecked(true);
    m_area->setVisible(!text.isEmpty());
}

void TodoFilterBar::clear()
{
    if (flags() == 0)
        return;
    for (QToolButton *chip : std::as_const(m_chips)) {
        const QSignalBlocker quiet(chip);
        chip->setChecked(false);
    }
    m_clear->setVisible(false);
    emit flagsChanged(0);
}

} // namespace pl
