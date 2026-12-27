#pragma once

#include "pl/Version.h"

#include <QIcon>
#include <QString>

namespace pl::DesktopIntegration {

// The name the desktop knows PhotoLife by: its .desktop file (photolife.desktop,
// photolife-ui-preview.desktop for a preview build) and its icon in the icon theme.
using pl::kDesktopId;

// The app's icon, at every size it carries (":/icons/photolife-<size>.png").
QIcon appIcon();

// Gives the windows their icon and tells the desktop which .desktop file
// they belong to (so the panel and Alt-Tab show PhotoLife's icon). Call once
// QApplication exists.
void applyToApplication();

// Linux: puts PhotoLife in the applications menu with its icon, if it isn't
// there already -- ~/.local/share/applications/photolife.desktop and
// ~/.local/share/icons/hicolor/<size>/apps/photolife.png -- launching the
// copy that's running (an AppImage's own file, else this executable), so a
// moved or newer copy takes the entry over. Files are rewritten only when
// they've changed. When PhotoLife is installed for the whole system (a
// photolife.desktop in the system's data folders), that one is the menu
// entry, and one written here before is taken away. Elsewhere: nothing.
void ensureInApplicationsMenu();

// The .desktop entry launching `executable`: exposed for tests.
QString desktopEntry(const QString &executable);

} // namespace pl::DesktopIntegration
