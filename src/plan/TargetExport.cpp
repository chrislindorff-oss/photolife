#include "plan/TargetExport.h"

#include <QCoreApplication>
#include <QFile>
#include <QPageLayout>
#include <QPageSize>
#include <QPdfWriter>
#include <QStringList>
#include <QTextDocument>
#include <QUrl>

#include <algorithm>

namespace pl::plan {
namespace {
constexpr char kMapResource[] = "plan-map.png";
constexpr int kMapWidth = 640;   // in the document's pixels: the page's width, about
constexpr int kMaxHotspotColumns = 8;   // tick columns, one per hotspot (more: their numbers)
QString tr(const char *text)
{
    return QCoreApplication::translate("pl::plan::TargetExport", text);
}

QString csvField(QString field)
{
    if (field.contains(QLatin1Char(',')) || field.contains(QLatin1Char('"')) || field.contains(QLatin1Char('\n'))
        || field.contains(QLatin1Char('\r'))) {
        field.replace(QLatin1String("\""), QLatin1String("\"\""));
        return QLatin1Char('"') + field + QLatin1Char('"');
    }
    return field;
}

QString yesNo(bool on)
{
    return on ? tr("yes") : QString();
}
} // namespace

QString targetsCsv(const TargetSheet &sheet)
{
    QStringList lines;
    QStringList header{tr("Pinned"), tr("Common name"), tr("Scientific name"), tr("Records nearby"),
                       tr("Best months"), tr("Seen"), tr("Your photos"), tr("On the trip")};
    // A column for each hotspot, headed by its number and name.
    for (const SheetHotspot &h : sheet.hotspots)
        header << csvField(QStringLiteral("%1. %2").arg(h.number).arg(h.name));
    lines << header.join(QLatin1Char(','));
    for (const TargetRow &r : sheet.rows) {
        QStringList fields{yesNo(r.pinned), csvField(r.commonName), csvField(r.scientificName),
                           QString::number(r.records), csvField(r.bestMonths), yesNo(r.seen),
                           QString::number(r.yourPhotos), yesNo(r.onTrip)};
        for (int i = 0; i < sheet.hotspots.size(); ++i)
            fields << yesNo(r.atHotspot.value(i));
        lines << fields.join(QLatin1Char(','));
    }
    return lines.join(QLatin1Char('\n')) + QLatin1Char('\n');
}

QString targetsHtml(const TargetSheet &sheet)
{
    // The hotspots: a tick column each (headed by its number), or with more
    // than fit, one column of numbers.
    const int spots = int(sheet.hotspots.size());
    const bool columns = spots > 0 && spots <= kMaxHotspotColumns;
    QString spotHeads;
    if (columns)
        for (const SheetHotspot &h : sheet.hotspots)
            spotHeads += QStringLiteral("<th align=\"center\">%1</th>").arg(h.number);
    else if (spots > 0)
        spotHeads = QStringLiteral("<th align=\"left\">%1</th>").arg(tr("Hotspots"));
    QString spotList;
    if (spots > 0) {
        spotList = QStringLiteral("<h3 style=\"margin-bottom: 2px;\">%1</h3>"
                                  "<table cellspacing=\"0\" cellpadding=\"3\" style=\"margin-bottom: 10px;\">"
                                  "<tr style=\"background: #e8e8e8;\"><th align=\"right\">#</th><th align=\"left\">%2</th>"
                                  "<th align=\"left\">%3</th><th align=\"left\">%4</th><th align=\"right\">%5</th></tr>")
                       .arg(tr("Hotspots"), tr("Where"), tr("Day"), tr("Area"), tr("Species recorded"));
        for (const SheetHotspot &h : sheet.hotspots)
            spotList += QStringLiteral("<tr><td align=\"right\"><b>%1</b></td><td>%2</td><td>%3</td><td>%4</td>"
                                       "<td align=\"right\">%5</td></tr>")
                            .arg(h.number)
                            .arg(h.name.toHtmlEscaped(), h.day.toHtmlEscaped(), h.kind.toHtmlEscaped(),
                                 h.species >= 0 ? QString::number(h.species) : QStringLiteral("\u2013"));
        spotList += QStringLiteral("</table>");
    }
    QString html = QStringLiteral(
        "<html><body style=\"font-family: sans-serif;\">"
        "<h2 style=\"margin-bottom: 2px;\">%1</h2><p style=\"color: #555;\">%2</p>%7%8"
        "<table width=\"100%\" cellspacing=\"0\" cellpadding=\"4\" style=\"border-collapse: collapse;\">"
        "<tr style=\"background: #e8e8e8;\"><th></th><th align=\"left\">%3</th><th align=\"right\">%4</th>"
        "%9<th align=\"left\">%5</th><th align=\"left\">%6</th></tr>")
                       .arg(sheet.title.toHtmlEscaped(), sheet.subtitle.toHtmlEscaped(), tr("Species"),
                            tr("Records"), tr("Best months"), tr("Notes"),
                            sheet.map.isNull()
                                ? QString()
                                : QStringLiteral("<p><img src=\"%1\" width=\"%2\" height=\"%3\"></p>")
                                      .arg(QLatin1String(kMapResource))
                                      .arg(kMapWidth)
                                      .arg(kMapWidth * sheet.map.height() / std::max(1, sheet.map.width())),
                            spotList, spotHeads);
    int i = 0;
    for (const TargetRow &r : sheet.rows) {
        QStringList notes;
        if (r.pinned)
            notes << tr("pinned");
        if (r.yourPhotos > 0 && !r.onTrip)
            notes << tr("photographed");
        if (r.seen)
            notes << tr("seen, but yet to photograph");
        if (r.onTrip)
            notes << tr("got it on the trip");
        const QString name =
            r.commonName.isEmpty()
                ? QStringLiteral("<i>%1</i>").arg(r.scientificName.toHtmlEscaped())
                : QStringLiteral("<b>%1</b> <i>%2</i>").arg(r.commonName.toHtmlEscaped(), r.scientificName.toHtmlEscaped());
        QString spotCells;
        if (columns) {
            for (int s = 0; s < spots; ++s)
                spotCells += QStringLiteral("<td align=\"center\">%1</td>")
                                 .arg(r.atHotspot.value(s) ? QStringLiteral("\u2713") : QString());
        } else if (spots > 0) {
            QStringList numbers;
            for (int s = 0; s < spots; ++s)
                if (r.atHotspot.value(s))
                    numbers << QString::number(sheet.hotspots.at(s).number);
            spotCells = QStringLiteral("<td>%1</td>").arg(numbers.join(QStringLiteral(", ")));
        }
        html += QStringLiteral("<tr%1><td style=\"font-size: 14pt;\">%2</td><td>%3</td><td align=\"right\">%4</td>"
                               "%7<td>%5</td><td>%6</td></tr>")
                    .arg(i++ % 2 ? QStringLiteral(" style=\"background: #f6f6f6;\"") : QString(),
                         r.onTrip ? QStringLiteral("\u2611") : QStringLiteral("\u2610"), name)
                    .arg(r.records)
                    .arg(r.bestMonths.toHtmlEscaped(), notes.join(QStringLiteral(", ")).toHtmlEscaped(), spotCells);
    }
    html += QStringLiteral("</table></body></html>");
    return html;
}

bool writeTargetsPdf(const TargetSheet &sheet, const QString &path, QString *error)
{
    {
        QFile probe(path);
        if (!probe.open(QIODevice::WriteOnly)) {
            if (error)
                *error = probe.errorString();
            return false;
        }
    }
    QPdfWriter writer(path);
    writer.setResolution(150);
    writer.setPageLayout(QPageLayout(QPageSize(QPageSize::A4), QPageLayout::Portrait, QMarginsF(12, 12, 12, 12),
                                     QPageLayout::Millimeter));
    writer.setTitle(sheet.title);
    writer.setCreator(QStringLiteral("PhotoLife"));
    QTextDocument doc;
    if (!sheet.map.isNull())
        doc.addResource(QTextDocument::ImageResource, QUrl(QLatin1String(kMapResource)), sheet.map);
    doc.setHtml(targetsHtml(sheet));
    doc.print(&writer);
    return true;
}

} // namespace pl::plan
