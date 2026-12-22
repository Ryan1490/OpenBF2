// Code/Tools/BF2Editor/App/NavmeshPanel.h

// The Navigation mesh panel: where the bots can go (App/LevelNavmesh), from top to bottom as it is worked with - make the mesh,
// look at it, change it with a tool in the view, check it, save it. Every change is an undoable EditorNavmesh line.
// Editor-only code (D3).
#ifndef BF2EDITOR_APP_NAVMESHPANEL_H
#define BF2EDITOR_APP_NAVMESHPANEL_H

#include "Framework/EditorConfig.h"

#include "Game/NavmeshProgress.h"

namespace bf2editor
{

class EditSession;

class NavmeshPanel
{
public:
    void draw(EditSession& session, bool* open);

private:
    void drawMesh(EditSession& session);
    void drawView(EditSession& session);
    void drawTools(EditSession& session);
    void drawChanges(EditSession& session);
    void drawCheck(EditSession& session);
    void drawSave(EditSession& session);
    void drawPreparation(EditSession& session);

    dice::hfe::navmesh::Progress m_progress;    // of the levels of the mod
    double m_looked = -1.0;                     // when it was last asked for
    bool m_isTold = false;                      // there is something to show
};

} // namespace bf2editor

#endif // BF2EDITOR_APP_NAVMESHPANEL_H
