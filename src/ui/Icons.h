#pragma once

#include <QIcon>

namespace pl::icons {

// PhotoLife's own icons: simple line drawings, painted at whatever size is
// asked for, in the theme's colours at the moment they're drawn -- muted
// normally, the text colour when active, the accent when on -- so they
// follow light, dark and the accent without being made again.
enum class Id {
    Tree,       // the Reference Tree view
    Library,    // All Library Photos
    Review,     // Review Unmatched
    Inat,       // iNaturalist
    Organise,   // Organise New Photos
    Guide,      // Getting Started
    Catalogue,  // a local catalogue
    Server,     // a server catalogue
};

QIcon icon(Id id);

} // namespace pl::icons
