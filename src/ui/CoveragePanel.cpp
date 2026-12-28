#include "ui/CoveragePanel.h"

#include "ui/Theme.h"

#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QProgressBar>
#include <QResizeEvent>
#include <QTextDocument>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace pl {

namespace {

// How wide a label's text is on one line (0 when it's empty or hidden).
int naturalWidth(const QLabel *label)
{
    if (label->isHidden() || label->text().isEmpty())
        return 0;
    QTextDocument doc;
    doc.setDefaultFont(label->font());
    doc.setDocumentMargin(0);
    if (label->textFormat() == Qt::PlainText)
        doc.setPlainText(label->text());
    else
        doc.setHtml(label->text());
    return int(std::ceil(doc.idealWidth())) + 2 * label->margin() + 2;
}

} // namespace

CoveragePanel::CoveragePanel(QWidget *parent)
    : QWidget(parent)
{
    m_headline = new QLabel(this);
    m_headline->setTextFormat(Qt::PlainText);
    QFont bold = m_headline->font();
    bold.setBold(true);
    m_headline->setFont(bold);

    m_bar = new QProgressBar(this);
    m_bar->setRange(0, 100);
    m_bar->setTextVisible(true);

    m_threatened = new QLabel(this);
    m_threatened->setTextFormat(Qt::RichText);
    connect(m_threatened, &QLabel::linkActivated, this, [this](const QString &) {
        emit anyThreatenedClicked();
    });

    m_clearFilterLink = new QLabel(
        tr("<a href=\"clear\">Clear filter</a>"), this);
    m_clearFilterLink->setTextFormat(Qt::RichText);
    m_clearFilterLink->setVisible(false);
    connect(m_clearFilterLink, &QLabel::linkActivated, this, [this](const QString &) {
        emit clearFilterRequested();
    });

    m_newest = new QLabel(this);
    m_newest->setEnabled(false);
    m_cacheUsage = new QLabel(this);
    m_cacheUsage->setEnabled(false);

    auto *tierBox = new QWidget(this);
    m_tierBox = tierBox;
    m_tiers = new QFormLayout(tierBox);
    m_tiers->setContentsMargins(0, 0, 0, 0);
    m_tiers->setLabelAlignment(Qt::AlignLeft);

    // Introduced species sit on the right, level with the threatened block
    // (or under it, when the panel is too narrow: see fit()).
    m_introduced = new QLabel(this);
    m_introduced->setAlignment(Qt::AlignRight | Qt::AlignTop);
    m_introduced->setTextFormat(Qt::RichText);
    connect(m_introduced, &QLabel::linkActivated, this,
            [this](const QString &) { emit introducedClicked(); });
    m_introducedDetail = new QLabel(this);
    m_introducedDetail->setAlignment(Qt::AlignRight | Qt::AlignTop);
    m_introducedDetail->setEnabled(false);
    const QString introducedTip =
        tr("Species introduced in this tree's region (or a region containing it), from an "
           "imported checklist's origin column or, failing that, iNaturalist.");
    m_introduced->setToolTip(introducedTip);
    m_introducedDetail->setToolTip(introducedTip);

    auto *threatenedColumn = new QVBoxLayout;
    threatenedColumn->addWidget(m_threatened);
    threatenedColumn->addWidget(tierBox);
    threatenedColumn->addWidget(m_clearFilterLink);
    threatenedColumn->addStretch(1);
    auto *introducedColumn = new QVBoxLayout;
    introducedColumn->addWidget(m_introduced);
    introducedColumn->addWidget(m_introducedDetail);
    introducedColumn->addStretch(1);
    m_statusRow = new QBoxLayout(QBoxLayout::LeftToRight);
    m_statusRow->addLayout(threatenedColumn, 1);
    m_statusRow->addLayout(introducedColumn);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->addWidget(m_headline);
    layout->addWidget(m_bar);
    layout->addLayout(m_statusRow);
    layout->addWidget(m_newest);
    layout->addWidget(m_cacheUsage);
    layout->addStretch(1);

    clear();
    // Wrapping, so the summary never makes the Reference Trees panel (and
    // with it the window) wider: it takes the panel's width instead.
    for (QLabel *label : findChildren<QLabel *>()) {
        label->setWordWrap(true);
        label->setMinimumWidth(1);
    }
    fit();
}

void CoveragePanel::setSummaryShown(bool shown)
{
    m_headline->setVisible(shown);
    m_bar->setVisible(shown);
}

QString CoveragePanel::headline() const
{
    return m_headline->text();
}

int CoveragePanel::percent() const
{
    return m_bar->value();
}

bool CoveragePanel::isStacked() const
{
    return m_statusRow->direction() == QBoxLayout::TopToBottom;
}

void CoveragePanel::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    fit();
}

void CoveragePanel::fit()
{
    const int threatened = std::max({naturalWidth(m_threatened), naturalWidth(m_clearFilterLink),
                                     m_tierBox->sizeHint().width()});
    const int introduced = std::max(naturalWidth(m_introduced), naturalWidth(m_introducedDetail));
    const QMargins margins = layout()->contentsMargins();
    const int available = width() - margins.left() - margins.right();
    const bool stack = introduced > 0 && threatened + m_statusRow->spacing() + introduced > available;
    // Beside it, the introduced lines keep their width (the threatened column
    // takes what's left); under it, they wrap to the panel's.
    m_introduced->setMinimumWidth(stack ? 1 : std::max(1, naturalWidth(m_introduced)));
    m_introducedDetail->setMinimumWidth(stack ? 1 : std::max(1, naturalWidth(m_introducedDetail)));
    if (stack == isStacked())
        return;
    m_statusRow->setDirection(stack ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
    const Qt::Alignment align = (stack ? Qt::AlignLeft : Qt::AlignRight) | Qt::AlignTop;
    m_introduced->setAlignment(align);
    m_introducedDetail->setAlignment(align);
}

void CoveragePanel::clear()
{
    m_headline->setText(tr("No reference tree selected."));
    m_bar->setValue(0);
    m_threatened->clear();
    m_introduced->clear();
    m_introducedDetail->clear();
    m_newest->clear();
    m_cacheUsage->clear();
    while (m_tiers->rowCount() > 0)
        m_tiers->removeRow(0);
    m_tierLabels.clear();
    m_activeAny = false;
    m_activeTier.clear();
    m_threatenedWithPhotos = 0;
    m_threatenedTotal = 0;
    m_activeIntroduced = false;
    m_introducedWithPhotos = 0;
    m_introducedTotal = 0;
    m_speciesTotal = 0;
    m_clearFilterLink->setVisible(false);
    fit();
    emit summaryChanged();
}

void CoveragePanel::setCoverage(const coverage::ProjectCoverage &coverage)
{
    while (m_tiers->rowCount() > 0)
        m_tiers->removeRow(0);
    m_tierLabels.clear();

    if (coverage.speciesTotal == 0) {
        m_headline->setText(tr("No species in this tree yet."));
        m_bar->setValue(0);
        m_threatened->clear();
        m_introduced->clear();
        m_introducedDetail->clear();
        m_newest->clear();
        m_cacheUsage->clear();
        m_threatenedWithPhotos = 0;
        m_threatenedTotal = 0;
        m_introducedWithPhotos = 0;
        m_introducedTotal = 0;
        m_speciesTotal = 0;
        m_clearFilterLink->setVisible(false);
        fit();
        emit summaryChanged();
        return;
    }

    const int pct = int(std::lround(coverage.photographedFraction() * 100.0));
    m_headline->setText(tr("%1 of %2 species photographed")
                            .arg(coverage.speciesWithPhotos)
                            .arg(coverage.speciesTotal));
    m_bar->setValue(pct);
    m_bar->setFormat(QStringLiteral("%1%").arg(pct));

    m_threatenedWithPhotos = coverage.threatenedWithPhotos;
    m_threatenedTotal = coverage.threatenedTotal;

    if (coverage.threatenedTotal > 0) {
        QList<QString> tiers = coverage.byStatus.keys();
        std::sort(tiers.begin(), tiers.end());
        for (const QString &tier : tiers) {
            const auto t = coverage.byStatus.value(tier);
            auto *label = new QLabel(this);
            label->setTextFormat(Qt::RichText);
            connect(label, &QLabel::linkActivated, this, [this, tier](const QString &) {
                emit tierClicked(tier);
            });
            m_tierLabels.insert(tier, label);
            m_tiers->addRow(label, new QLabel(tr("%1 of %2").arg(t.withPhotos).arg(t.total), this));
            label->setMinimumWidth(1);
        }
    } else {
        m_threatened->setText(tr("No threatened taxa listed."));
    }

    m_introducedWithPhotos = coverage.introducedWithPhotos;
    m_introducedTotal = coverage.introducedTotal;
    m_speciesTotal = coverage.speciesTotal;

    m_newest->setText(coverage.newestCapture.isEmpty()
                          ? tr("No dated captures.")
                          : tr("Most recent capture: %1").arg(coverage.newestCapture));

    applyHighlight();
    emit summaryChanged();
}

void CoveragePanel::setActiveIntroducedFilter(bool active)
{
    m_activeIntroduced = active;
    applyHighlight();
}

void CoveragePanel::setActiveStatusFilter(bool anyThreatened, const QString &tier)
{
    m_activeAny = anyThreatened;
    m_activeTier = tier;
    applyHighlight();
}

void CoveragePanel::applyHighlight()
{
    const pl::ThemeColors &theme = pl::themeColors(pl::currentThemeVariant());
    const QString color = theme.warning.name();

    for (auto it = m_tierLabels.constBegin(); it != m_tierLabels.constEnd(); ++it) {
        const QString &tier = it.key();
        const QString text = tier.toHtmlEscaped();
        it.value()->setText(tier == m_activeTier
                                 ? QStringLiteral("<a href=\"%1\" style=\"color:%2;\"><b>%3</b></a>")
                                       .arg(text, color, text)
                                 : QStringLiteral("<a href=\"%1\">%2</a>").arg(text, text));
    }

    if (m_threatenedTotal > 0) {
        const QString summary =
            tr("%1 of %2 threatened taxa photographed")
                .arg(m_threatenedWithPhotos)
                .arg(m_threatenedTotal);
        m_threatened->setText(m_activeAny
                                   ? QStringLiteral("<a href=\"any\" style=\"color:%1;\"><b>%2</b></a>")
                                         .arg(color, summary)
                                   : QStringLiteral("<a href=\"any\">%1</a>").arg(summary));
    }

    if (m_introducedTotal > 0) {
        const QString summary = tr("%1 of %2 introduced species photographed")
                                    .arg(m_introducedWithPhotos)
                                    .arg(m_introducedTotal);
        m_introduced->setText(
            m_activeIntroduced
                ? QStringLiteral("<a href=\"introduced\" style=\"color:%1;\"><b>%2</b></a>")
                      .arg(theme.introduced.name(), summary)
                : QStringLiteral("<a href=\"introduced\">%1</a>").arg(summary));
        m_introducedDetail->setText(
            tr("%1% of this tree's species")
                .arg(int(std::lround(100.0 * m_introducedTotal / std::max(1, m_speciesTotal)))));
    } else if (m_speciesTotal > 0) {
        m_introduced->setText(tr("No introduced species listed."));
        m_introducedDetail->clear();
    }

    m_clearFilterLink->setVisible(m_activeAny || !m_activeTier.isEmpty() || m_activeIntroduced);
    fit();
}

void CoveragePanel::setCacheUsage(int cachedCount, int totalWithUrl, qint64 bytes)
{
    if (totalWithUrl == 0) {
        m_cacheUsage->setText(tr("No reference photos fetched yet."));
        return;
    }
    m_cacheUsage->setText(tr("Reference photo cache: %1 of %2 downloaded (%3)")
                              .arg(cachedCount)
                              .arg(totalWithUrl)
                              .arg(QLocale().formattedDataSize(bytes)));
}

} // namespace pl
