#include "ui/PhotoPanel.h"

#include "ui/ThemeManager.h"

#include <QEvent>
#include <QLabel>
#include <QStyle>
#include <QVBoxLayout>

namespace pl {

namespace {

QLabel *valueLabel(QWidget *parent)
{
    auto *label = new QLabel(parent);
    label->setWordWrap(true);
    label->setTextFormat(Qt::RichText);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    label->setFocusPolicy(Qt::NoFocus);
    return label;
}

QColor themeTone(PhotoPanel::Tone tone)
{
    const ThemeColors &c = ThemeManager::instance().colors();
    switch (tone) {
    case PhotoPanel::Tone::Error: return c.statusErr;
    case PhotoPanel::Tone::Gold: return c.bestShotGold;
    case PhotoPanel::Tone::Accent: return c.accent;
    case PhotoPanel::Tone::Ok: return c.statusOk;
    case PhotoPanel::Tone::Warn: return c.statusWarn;
    case PhotoPanel::Tone::Muted: return c.textMuted;
    }
    return c.textMuted;
}

} // namespace

QString PhotoPanel::muted(const QString &text)
{
    return QStringLiteral("<span style='color:%1'>%2</span>")
        .arg(ThemeManager::instance().colors().textMuted.name(), text.toHtmlEscaped());
}

QLabel *PhotoPanel::heading(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    label->setProperty("inspectorHeading", true);   // views.qss: bold and muted
    return label;
}

PhotoPanel::PhotoPanel(QWidget *parent) : QFrame(parent)
{
    setObjectName(QStringLiteral("photoPanel"));   // views.qss
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);

    m_empty = new QLabel(tr("Select a photo"), this);
    m_empty->setAlignment(Qt::AlignCenter);
    m_empty->setWordWrap(true);
    m_empty->setProperty("keyHint", true);   // muted

    m_details = new QWidget(this);
    m_title = new QLabel(m_details);
    {
        QFont f = m_title->font();
        f.setBold(true);
        f.setPointSizeF(f.pointSizeF() * 1.15);
        m_title->setFont(f);
    }
    m_title->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_subtitle = valueLabel(m_details);
    m_subtitle->setProperty("keyHint", true);
    m_badges = valueLabel(m_details);
    auto *details = new QVBoxLayout(m_details);
    details->setContentsMargins(0, 0, 0, 0);
    details->setSpacing(4);
    details->addWidget(m_title);
    details->addWidget(m_subtitle);
    details->addWidget(m_badges);
    m_rowsLayout = new QVBoxLayout;
    m_rowsLayout->setContentsMargins(0, 0, 0, 0);
    m_rowsLayout->setSpacing(4);
    details->addLayout(m_rowsLayout);

    m_sections = new QVBoxLayout;
    m_sections->setContentsMargins(0, 0, 0, 0);
    m_sections->setSpacing(6);

    auto *layout = m_layout = new QVBoxLayout(this);
    layout->addWidget(m_empty, 1);
    layout->addWidget(m_details);
    layout->addSpacing(8);
    layout->addLayout(m_sections);   // index 3
    layout->addStretch(1);           // index 4: gives way to a stretching section

    showEmpty();
    // The marks' colours, and the width, follow the theme and text size.
    followTheme(this, [this] {
        applyWidth();
        if (m_onDark)
            setOnDark(true);   // the viewer's link colour, again
        render();
    });
}

void PhotoPanel::setOnDark(bool onDark)
{
    m_onDark = onDark;
    if (property("onDark").toBool() != onDark) {
        setProperty("onDark", onDark);   // views.qss
        style()->unpolish(this);
        style()->polish(this);
        for (QWidget *child : findChildren<QWidget *>()) {
            style()->unpolish(child);
            style()->polish(child);
        }
    }
    QPalette pal = palette();
    pal.setColor(QPalette::Link, onDark ? ThemeManager::instance().colors().viewerAccent
                                        : ThemeManager::instance().colors().accent);
    setPalette(pal);
    render();
}

QColor PhotoPanel::toneColour(Tone tone) const
{
    if (!m_onDark)
        return themeTone(tone);
    const ThemeColors &c = ThemeManager::instance().colors();
    switch (tone) {
    case Tone::Error: return c.viewerError;
    case Tone::Gold: return c.viewerGold;
    case Tone::Accent: return c.viewerAccent;
    case Tone::Ok: return c.viewerOk;
    case Tone::Warn: return c.viewerWarn;
    case Tone::Muted: return c.viewerChromeMuted;
    }
    return c.viewerChromeMuted;
}

void PhotoPanel::applyWidth()
{
    setFixedWidth(std::max(220, fontMetrics().averageCharWidth() * m_widthChars));
}

void PhotoPanel::changeEvent(QEvent *event)
{
    QFrame::changeEvent(event);
    // The app's font reaches the panel after the theme's signal: the width again.
    if (event->type() == QEvent::FontChange) {
        applyWidth();
        render();
    }
}

void PhotoPanel::setWidthChars(int chars)
{
    m_widthChars = chars;
    applyWidth();
    render();
}

void PhotoPanel::showEmpty(const QString &text)
{
    if (!text.isEmpty())
        m_empty->setText(text);
    m_empty->show();
    m_details->hide();
}

bool PhotoPanel::isEmptyShown() const
{
    return !m_empty->isHidden();
}

void PhotoPanel::setHeader(const QString &title, const QString &subtitleHtml, const QList<Badge> &badges)
{
    m_titleText = title;
    m_titleItalic = false;
    m_subtitleHtml = subtitleHtml;
    m_badgeData = badges;
    m_empty->hide();
    m_details->show();
    render();
}

void PhotoPanel::setRows(const QList<Row> &rows)
{
    m_rowData = rows;
    // The labels are kept and reused while the count stays the same.
    if (m_rowLabels.size() != 2 * rows.size()) {
        qDeleteAll(m_rowLabels);
        m_rowLabels.clear();
        while (QLayoutItem *item = m_rowsLayout->takeAt(0))
            delete item;
        for (int i = 0; i < rows.size(); ++i) {
            m_rowsLayout->addSpacing(6);
            QLabel *h = heading(QString(), m_details);
            QLabel *v = valueLabel(m_details);
            m_rowsLayout->addWidget(h);
            m_rowsLayout->addWidget(v);
            m_rowLabels << h << v;
        }
    }
    render();
}

void PhotoPanel::addSection(QWidget *section, const QString &title, int stretch)
{
    if (!title.isEmpty())
        m_sections->addWidget(heading(title, this));
    section->setParent(this);
    m_sections->addWidget(section, stretch);
    if (stretch > 0) {
        m_layout->setStretch(3, 1);
        m_layout->setStretch(4, 0);
    }
}

void PhotoPanel::addLead(QWidget *lead)
{
    auto *details = static_cast<QVBoxLayout *>(m_details->layout());
    lead->setParent(m_details);
    details->insertWidget(details->indexOf(m_rowsLayout), lead);
}

QString PhotoPanel::badgesText() const
{
    QStringList out;
    for (const Badge &b : m_badgeData)
        out << b.text;
    return out.join(QStringLiteral(", "));
}

void PhotoPanel::setTitleItalic(bool on)
{
    m_titleItalic = on;
    render();
}

void PhotoPanel::render()
{
    QFont titleFont = m_title->font();
    if (titleFont.italic() != m_titleItalic) {
        titleFont.setItalic(m_titleItalic);
        m_title->setFont(titleFont);
    }
    m_title->setText(m_title->fontMetrics().elidedText(m_titleText, Qt::ElideMiddle, std::max(60, width() - 24)));
    m_title->setToolTip(m_titleText);
    // The muted spans (muted()) in the viewer's muted colour, on its chrome.
    const ThemeColors &c = ThemeManager::instance().colors();
    const auto shade = [this, &c](QString html) {
        if (m_onDark)
            html.replace(c.textMuted.name(), c.viewerChromeMuted.name(), Qt::CaseInsensitive);
        return html;
    };
    m_subtitle->setText(shade(m_subtitleHtml));
    m_subtitle->setVisible(!m_subtitleHtml.isEmpty());
    QStringList badges;
    for (const Badge &b : std::as_const(m_badgeData))
        badges << QStringLiteral("<span style='color:%1'>\u25CF</span>&nbsp;%2")
                      .arg(toneColour(b.tone).name(), b.text.toHtmlEscaped());
    m_badges->setText(badges.join(QStringLiteral("&nbsp;&nbsp; ")));
    m_badges->setVisible(!badges.isEmpty());
    for (int i = 0; i < m_rowData.size() && 2 * i + 1 < m_rowLabels.size(); ++i) {
        m_rowLabels.at(2 * i)->setText(m_rowData.at(i).heading);
        m_rowLabels.at(2 * i + 1)->setText(shade(m_rowData.at(i).html));
        m_rowLabels.at(2 * i + 1)->setToolTip(m_rowData.at(i).tooltip);
    }
}

} // namespace pl
