#pragma once

#include <QString>

namespace pl::names {

// A photo's taxon shown with both its names: the scientific name first
// ("Corvus mellori · Little Raven") or the common name first (View >
// Display…). Set from Settings at start-up and when it's changed.
void setCommonFirst(bool on);
bool commonFirst();

// Both names in the chosen order, " · " between; just the one there is
// when the other is empty (or the same).
QString plain(const QString &scientific, const QString &common);
// The same as HTML, the scientific name in italics.
QString html(const QString &scientific, const QString &common);

// The two parts in the chosen order, for drawing them in different fonts:
// `first` and `second` ("" when there's only one), and whether the first is
// the scientific name.
struct Ordered
{
    QString first;
    QString second;
    bool firstIsScientific = true;
};
Ordered ordered(const QString &scientific, const QString &common);

inline constexpr const char *kSeparator = " \u00b7 ";

} // namespace pl::names
