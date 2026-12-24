// [CHOSEN, not recovered] The shaders of a mod, made at the main menu. docs/loading.md, "At the menu".
//
// The meshes of a level ask for some thousand compiled effects, whatever the level holds, and nearly all of the first
// loading is their compilation. The list is known without a level, so other threads make them while the player is at the menu.
#ifndef RENDDX9_RA_SHADERPREPARATION_H
#define RENDDX9_RA_SHADERPREPARATION_H

namespace dice {
namespace hfe {
namespace dx9rend {
namespace Ra {

void shaderPreparationFrame();                  // with every picture that is shown, of a menu or of a level, from the thread that draws
void shaderPreparationLevel(bool loading);      // a level begins to load, which goes before, or has loaded
void shaderPreparationLevelGone();              // the player is at the menu again, or another level comes
void shaderPreparationHandOver();               // the level has effects of its own to compile now
void shaderPreparationEnd();                    // the renderer goes
void shaderPreparationRebuild();                // forgets the compiled shaders of this mod and renderer, and makes them again; at the menu only

// "idle", "listing", "running", "paused", "done" or "failed".
const char* shaderPreparationState();
int         shaderPreparationDone();
int         shaderPreparationTotal();           // 0 while the list is not made

bool        shaderPreparationAtMenu();          // openbf2.shaderCache.atMenu: 0 leaves all of it to the levels, but for a rebuild
void        shaderPreparationSetAtMenu(bool value);

} // namespace Ra
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // RENDDX9_RA_SHADERPREPARATION_H
