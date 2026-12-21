// Code/Tools/BF2Editor/App/NavmeshPicture.h

// The bots' navigation mesh drawn over the world (App/LevelNavmesh): the triangles of one body around the camera, drawn inside
// the frame's scene after the world and before the UI (App/SceneOverlay), so that walls and hills hide what lies behind them.
// The colours are the game's own (aiSettings.showNavmesh). Editor-only code (D3).
#ifndef BF2EDITOR_APP_NAVMESHPICTURE_H
#define BF2EDITOR_APP_NAVMESHPICTURE_H

#include "Framework/EditorConfig.h"

#include <vector>

struct IDirect3DDevice9;

namespace bf2editor
{

class LevelNavmesh;

class NavmeshPicture
{
public:
    NavmeshPicture();

    // This frame's view of it. `body` -1 shows nothing.
    void aim(const LevelNavmesh& mesh, int body, float distance, const float eye[3], const float view[16], const float projection[16]);
    // Inside the scene. Draws once for each aim().
    void draw(IDirect3DDevice9* device);
    size_t triangles() const { return m_corners.size() / 3; }
    bool isCut() const { return m_isCut; }              // there is more of it than it shows

private:
    struct Corner
    {
        float        x, y, z;
        unsigned int colour;
    };
    std::vector<Corner> m_corners;
    int                 m_body, m_main;
    bool                m_isCut;
    unsigned int        m_version;
    float               m_distance;
    float               m_eye[3];
    float               m_view[16], m_projection[16];
    bool                m_aimed;
};

} // namespace bf2editor

#endif // BF2EDITOR_APP_NAVMESHPICTURE_H
