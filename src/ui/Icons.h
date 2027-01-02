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
    Plan,       // the Trip Planner
    Stats,      // the Stats view
    Guide,      // Getting Started
    Catalogue,  // a local catalogue
    Server,     // a server catalogue
    // The full-size viewer's bars.
    Star,       // best shot (filled when on)
    Pin,        // on a map
    PinAdd,     // set a location
    Reject,     // reject / keep
    Name,       // name it
    Identify,   // ask iNaturalist
    Folder,     // open in the file manager
    Copy,       // copy the image
    Panel,      // the info panel
    Filmstrip,  // the strip of thumbnails
    FullScreen, // full screen
    Close,      // close
    Previous,   // the photo before
    Next,       // the photo after
};

// Where an icon sits: on the app's own surfaces, or on the viewer's bars
// (light on its dark frame, whatever the theme).
enum class Ink { Theme, Viewer };

QIcon icon(Id id, Ink ink = Ink::Theme);

} // namespace pl::icons
