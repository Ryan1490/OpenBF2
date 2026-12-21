// Code/Tools/BF2Editor/App/NavmeshTool.h

// What the view does with the bots' navigation mesh: whose mesh it shows, and the tool that has the mouse with its settings
// (EditorNavmesh.*, the Navigation mesh panel). Editor-only code (D3).
#ifndef BF2EDITOR_APP_NAVMESHTOOL_H
#define BF2EDITOR_APP_NAVMESHTOOL_H

#include "Framework/EditorConfig.h"

#include <string>

namespace bf2editor
{

struct NavmeshTool
{
    enum Kind
    {
        None,
        Close, Open, Avoid,     // brushes
        Floor, Way, Try,        // two clicks
        Ignore,                 // one click
        Erase,                  // a click takes one change away, a drag all it meets
        kKinds
    };
    Kind        kind = None;
    float       radius = 2.0f;          // of the brush, metres
    float       width = 3.0f;           // of a floor, metres
    int         times = 4;              // what a metre to be avoided costs against any other: 2, 4 or 8
    std::string bodies = "all";         // whom a change is for
    std::string crossing = "jump";      // how a way is crossed: walk, jump or fall
    bool        bothWays = false;
    int         shown = -1;             // whose mesh the view shows, -1 for nobody's
    float       distance = 120.0f;      // how far around the camera, metres

    bool isBrush() const { return kind == Close || kind == Open || kind == Avoid; }
    bool isDragged() const { return isBrush() || kind == Erase; }
    float spacing() const { return isBrush() ? (radius > 0.5f ? radius * 0.5f : 0.25f) : 0.5f; }    // of its places in a stroke, metres
    bool takesTwo() const { return kind == Floor || kind == Way || kind == Try; }
};

// "close", "open" ...; "0" for None.
const char* navmeshToolName(NavmeshTool::Kind kind);

} // namespace bf2editor

#endif // BF2EDITOR_APP_NAVMESHTOOL_H
