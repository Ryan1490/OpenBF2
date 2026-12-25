// [CHOSEN, not recovered] Vanilla HUD layout, issues #33 and #45.
// Inspired by marekzajac97/BF2-HUD-fix (GPL-3.0); see docs/widescreen-hud.md for credit and scope.
#ifndef MENU_HUDWIDESCREEN_H
#define MENU_HUDWIDESCREEN_H
#include "../Core/BuildConfig.h"
#if !DEDICATED
#include <string>
namespace dice { namespace meme { class System; struct Rect; } }
namespace dice { namespace hfe { namespace hud { namespace widescreen {
// Select the vanilla policy after all startup arguments have been parsed.
void configureMod(const std::string& modPath);
// Attach before constructing the HUD tree; detach on close/destruction. UI thread only.
void attach(meme::System*);
void detach(meme::System*);
bool enabled(meme::System*);
bool attached(meme::System*);           // a HUD, of vanilla or of another mod
// Invalid/zero dimensions retain the last valid layout; inactive systems stay at 800x600. `zone`: the shape of the screen that the player wants his HUD within
// (openbf2.hud.zone), 0 the whole one; `factor`: the shader of the mod does it (GeomMisc/MenuRend/HudScreenFit.h).
void updateViewport(meme::System*, float pixelWidth, float pixelHeight, float zone = 0.0f, bool factor = false);
float width(meme::System*);             // of the screen, in units of the HUD
float reach(meme::System*);             // of the zone
float spread(meme::System*);            // how many times wider than its 800 units the screen is for a HUD that knows only those
float edgeOffset(meme::System*);

// Vanilla node construction policy. Null parent means keep the script's parent unchanged.
const char* parentFor(const std::string& name);
bool makeMovable(const std::string& name);
// Adjust a freshly computed rectangle, never persistent authored node coordinates.
void adjustBounds(meme::System*, const char* name, meme::Rect&);
} } } }
#endif
#endif
