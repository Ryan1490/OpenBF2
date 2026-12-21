// Code/Tools/BF2Editor/App/ViewportNavmesh.cpp - the view's side of the bots' navigation mesh (App/LevelNavmesh): the mouse of
// its tools, and the changes by hand, the way that was tried and the warnings drawn over the world. The mesh itself is drawn in
// the scene (App/NavmeshPicture). Editor-only code (D3).
#include "Framework/EditorConfig.h"
#include "App/ViewportTools.h"

#include "App/EditSession.h"
#include "App/FreeCamera.h"
#include "App/ImGuiHost.h"
#include "App/LevelNavmesh.h"
#include "App/NavmeshPicture.h"
#include "App/ViewProjection.h"
#include "Framework/EditorLog.h"

#include "Game/Objects/IObject.h"
#include "Game/Objects/IObjectTemplate.h"

#include "imgui.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace bf2editor
{

using dice::hfe::Vec3;
using namespace dice::hfe::ai;

namespace
{

const float kOver = 0.12f;              // metres over the floor
const float kPi = 3.14159265f;

struct Painter
{
    const float* viewProjection;
    ImDrawList*  list;
    ImVec2       size;

    bool at(const Vec3& place, ImVec2& out) const
    {
        const float p[3] = { place.x, place.y + kOver, place.z };
        return project(viewProjection, p, size.x, size.y, out);
    }
    void line(const Vec3& a, const Vec3& b, ImU32 colour, float thickness) const
    {
        ImVec2 from, to;
        if (at(a, from) && at(b, to))
            list->AddLine(from, to, colour, thickness);
    }
    // A shape on the ground, filled when all of it is in front of the camera.
    void shape(const std::vector<Vec3>& corners, ImU32 colour, float thickness) const
    {
        std::vector<ImVec2> points;
        for (size_t i = 0; i < corners.size(); ++i)
        {
            ImVec2 point;
            if (at(corners[i], point))
                points.push_back(point);
        }
        if (points.size() < corners.size())
        {
            for (size_t i = 0; i < corners.size(); ++i)
                line(corners[i], corners[(i + 1) % corners.size()], colour, thickness);
            return;
        }
        list->AddConvexPolyFilled(&points[0], static_cast<int>(points.size()), (colour & ~IM_COL32_A_MASK) | (36u << IM_COL32_A_SHIFT));
        list->AddPolyline(&points[0], static_cast<int>(points.size()), colour, thickness, ImDrawFlags_Closed);
    }
    void ring(const Vec3& middle, float radius, ImU32 colour, float thickness) const
    {
        std::vector<Vec3> corners;
        for (int i = 0; i < 36; ++i)
        {
            const float angle = 2.0f * kPi * static_cast<float>(i) / 36.0f;
            const Vec3 corner = { middle.x + std::cos(angle) * radius, middle.y, middle.z + std::sin(angle) * radius };
            corners.push_back(corner);
        }
        shape(corners, colour, thickness);
    }
    void arrow(const Vec3& from, const Vec3& to, bool both, ImU32 colour, float thickness) const
    {
        ImVec2 a, b;
        if (!at(from, a) || !at(to, b))
            return;
        list->AddLine(a, b, colour, thickness);
        head(a, b, colour, thickness);
        if (both)
            head(b, a, colour, thickness);
        list->AddCircleFilled(a, thickness + 1.5f, colour);
    }
    void head(const ImVec2& a, const ImVec2& b, ImU32 colour, float thickness) const
    {
        const float x = b.x - a.x, y = b.y - a.y, length = std::sqrt(x * x + y * y);
        if (length < 4.0f)
            return;
        const float ux = x / length, uy = y / length, size = 7.0f + thickness;
        list->AddTriangleFilled(b, ImVec2(b.x - ux * size - uy * size * 0.5f, b.y - uy * size + ux * size * 0.5f),
                                ImVec2(b.x - ux * size + uy * size * 0.5f, b.y - uy * size - ux * size * 0.5f), colour);
    }
};

ImU32 colourOf(NavmeshDab::Kind kind)
{
    return kind == NavmeshDab::Close ? IM_COL32(255, 70, 60, 255) : kind == NavmeshDab::Open ? IM_COL32(80, 255, 110, 255)
                                                                                           : IM_COL32(255, 170, 40, 255);
}

const ImU32 kFloorColour = IM_COL32(90, 200, 255, 255), kWayColour = IM_COL32(255, 235, 80, 255);

std::vector<Vec3> cornersOf(const NavmeshPlank& plank)
{
    Vec3 corners[4];
    plank.corners(corners);
    return std::vector<Vec3>(corners, corners + 4);
}

// The change two clicks with that tool make.
std::string lineOf(const NavmeshTool& tool, const float a[3], const float b[3])
{
    char line[200];
    if (tool.kind == NavmeshTool::Floor)
        std::snprintf(line, sizeof(line), "layNavmesh %.2f/%.2f/%.2f %.2f/%.2f/%.2f %.2f %s", a[0], a[1], a[2], b[0], b[1], b[2], tool.width,
                      tool.bodies.c_str());
    else
        std::snprintf(line, sizeof(line), "joinNavmesh %.2f/%.2f/%.2f %.2f/%.2f/%.2f %s %d %s", a[0], a[1], a[2], b[0], b[1], b[2],
                      tool.crossing.c_str(), tool.bothWays ? 1 : 0, tool.bodies.c_str());
    return line;
}

// The places under the mouse's way from one point of the screen to another, close enough together for a stroke without holes
// however fast it went.
struct Trail
{
    const EditSession& session;
    float              spacing;         // metres
    int                rays;            // that may still be cast
    std::vector<Vec3>  places;

    bool under(const ImVec2& point, Vec3& place)
    {
        float at[3];
        std::string detail;
        --rays;
        if (!session.surfaceAt(point.x, point.y, at, detail))
            return false;
        place.x = at[0];
        place.y = at[1];
        place.z = at[2];
        return true;
    }
    // From `a`, which is done, to `b`.
    void follow(const ImVec2& a, bool hasA, const Vec3& placeA, const ImVec2& b, bool hasB, const Vec3& placeB)
    {
        const float x = b.x - a.x, y = b.y - a.y;
        const float aside = placeB.x - placeA.x, up = placeB.y - placeA.y, along = placeB.z - placeA.z;
        const bool isFar = hasA && hasB ? aside * aside + up * up + along * along > spacing * spacing : hasA || hasB;
        if (isFar && rays > 0 && x * x + y * y > 4.0f)
        {
            const ImVec2 middle((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f);
            Vec3 place = {};
            const bool has = under(middle, place);
            follow(a, hasA, placeA, middle, has, place);
            follow(middle, has, place, b, hasB, placeB);
        }
        else if (hasB)
            places.push_back(placeB);
    }
};

ImU32 colourOf(unsigned char crossing)
{
    return crossing == CrossLadder ? IM_COL32(255, 150, 40, 255) : crossing == CrossSwim ? IM_COL32(70, 130, 255, 255)
         : crossing == CrossWalk ? IM_COL32(255, 255, 255, 255) : kWayColour;
}

} // namespace

// From where the stroke had come to, to where the mouse is now.
void ViewportTools::strokeNavmesh(EditSession& session, bool everything)
{
    const ImGuiIO& io = ImGui::GetIO();
    Trail trail = { session, session.navmeshTool().spacing(), 400, std::vector<Vec3>() };
    const ImVec2 from(m_navmeshMouse[0], m_navmeshMouse[1]);
    Vec3 first = {}, last = { m_navmeshAt[0], m_navmeshAt[1], m_navmeshAt[2] };
    if (m_navmeshStroke && !pointerOverUi())
    {
        const bool began = trail.under(from, first);
        trail.follow(from, began, first, io.MousePos, m_navmeshOver, last);
    }
    else if (m_navmeshOver)
        trail.places.push_back(last);
    m_navmeshMouse[0] = io.MousePos.x;
    m_navmeshMouse[1] = io.MousePos.y;
    m_navmeshStroke = session.navmeshStroke(trail.places, everything);
}

void ViewportTools::handleNavmesh(EditSession& session)
{
    const ImGuiIO& io = ImGui::GetIO();
    const NavmeshTool& tool = session.navmeshTool();
    if (tool.isBrush() && io.MouseWheel != 0.0f && io.KeyCtrl && !pointerOverUi())
        session.runCommand("EditorNavmesh.set radius " + formatConsoleFloat(tool.radius * (io.MouseWheel > 0.0f ? 1.25f : 0.8f)),
                           "navigation mesh");
    if (!tool.takesTwo() || tool.kind != m_navmeshKind)
        m_navmeshFirst = false;
    m_navmeshKind = tool.kind;
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) && !io.WantTextInput && !m_navmeshStroke)
    {
        if (m_navmeshFirst)
            m_navmeshFirst = false;
        else
            session.setNavmeshTool(NavmeshTool::None);
        return;
    }
    std::string detail;
    m_navmeshOver = !pointerOverUi() && session.surfaceAt(io.MousePos.x, io.MousePos.y, m_navmeshAt, detail);
    if (m_navmeshStroke)
    {
        // A click of the eraser takes one change away, a drag all of them. A stroke that something else has ended, an undo say, is
        // over until the next click.
        const bool drags = tool.isBrush() || ImGui::IsMouseDragging(ImGuiMouseButton_Left);
        if (ImGui::IsMouseDown(ImGuiMouseButton_Left) && tool.isDragged() && session.isNavmeshStroking())
        {
            if (drags)
                strokeNavmesh(session, true);
            if (m_navmeshStroke)
                return;
        }
        m_navmeshStroke = false;
        session.endNavmeshStroke();
        return;
    }
    if (!ImGui::IsMouseClicked(ImGuiMouseButton_Left) || pointerOverUi() || ImGui::GetDragDropPayload())
        return;
    if (session.navmesh().state() != LevelNavmesh::Ready)
    {
        logLine(LogLevel::Warning, "navmesh: open the mesh first (the Navigation mesh panel)");
        return;
    }
    if (!m_navmeshOver)
        return;
    if (tool.isDragged())
        return strokeNavmesh(session, false);
    char line[256];
    if (tool.takesTwo())
    {
        if (!m_navmeshFirst)
        {
            m_navmeshFirst = true;
            std::copy(m_navmeshAt, m_navmeshAt + 3, m_navmeshFrom);
            session.navmesh().forgetTrial();
            return;
        }
        m_navmeshFirst = false;
        const float *const a = m_navmeshFrom, *const b = m_navmeshAt;
        std::snprintf(line, sizeof(line), "EditorNavmesh.try %.2f/%.2f/%.2f %.2f/%.2f/%.2f", a[0], a[1], a[2], b[0], b[1], b[2]);
        session.runCommand(tool.kind == NavmeshTool::Try ? std::string(line) : "EditorNavmesh.add \"" + lineOf(tool, a, b) + "\"",
                           "navigation mesh");
        return;
    }
    const unsigned under = session.pick(io.MousePos.x, io.MousePos.y, detail);
    dice::hfe::world::IObject* const object = EditSession::object(under);
    if (object && object->getTemplate())
        session.runCommand("EditorNavmesh.add \"ignoreNavmesh " + std::string(object->getTemplate()->getName().c_str()) + " " + tool.bodies + "\"",
                           "navigation mesh");
}

void ViewportTools::drawNavmesh(EditSession& session, const float view[16], const float projection[16], const float viewProjection[16])
{
    LevelNavmesh& mesh = session.navmesh();
    const NavmeshTool& tool = session.navmeshTool();
    if (!tool.takesTwo())
        m_navmeshFirst = false;                     // a click made before the tool went off is not the first of the next two
    const FreeCamera& camera = session.camera();
    const float eye[3] = { camera.x(), camera.y(), camera.z() };
    session.navmeshPicture().aim(mesh, tool.shown, tool.distance, eye, view, projection);
    if (mesh.state() != LevelNavmesh::Ready || (tool.shown < 0 && !session.navmeshToolActive()))
        return;
    const ImGuiIO& io = ImGui::GetIO();
    const Painter paint = { viewProjection, ImGui::GetBackgroundDrawList(), io.DisplaySize };
    const float reach = std::max(150.0f, tool.distance * 1.5f);
    const auto isNear = [&](const Vec3& at)
    {
        const float x = at.x - eye[0], y = at.y - eye[1], z = at.z - eye[2];
        return x * x + y * y + z * z < reach * reach;
    };
    const Vec3 cursor = { m_navmeshAt[0], m_navmeshAt[1], m_navmeshAt[2] };
    const int under = tool.kind == NavmeshTool::Erase && m_navmeshOver ? LevelNavmesh::editAt(mesh.wanted(), cursor) : -1;

    // The changes by hand; the one the eraser would take in white.
    const NavmeshEdits& edits = mesh.wanted();
    const int planks = static_cast<int>(edits.ignored.size()), dabs = planks + static_cast<int>(edits.planks.size()),
              ways = dabs + static_cast<int>(edits.dabs.size());
    const ImU32 white = IM_COL32(255, 255, 255, 255);
    for (size_t i = 0; i < edits.planks.size(); ++i)
        if (isNear(edits.planks[i].from) || isNear(edits.planks[i].to))
            paint.shape(cornersOf(edits.planks[i]), under == planks + static_cast<int>(i) ? white : kFloorColour, 1.5f);
    for (size_t i = 0; i < edits.dabs.size(); ++i)
        if (isNear(edits.dabs[i].at))
            paint.ring(edits.dabs[i].at, edits.dabs[i].radius, under == dabs + static_cast<int>(i) ? white : colourOf(edits.dabs[i].kind), 1.5f);
    for (size_t i = 0; i < edits.ways.size(); ++i)
        if (isNear(edits.ways[i].from) || isNear(edits.ways[i].to))
            paint.arrow(edits.ways[i].from, edits.ways[i].to, edits.ways[i].bothWays, under == ways + static_cast<int>(i) ? white : kWayColour, 2.5f);

    // The way that was tried.
    const NavmeshTrial& trial = mesh.trial();
    for (size_t i = 1; i < trial.points.size(); ++i)
    {
        paint.line(trial.points[i - 1].at, trial.points[i].at, IM_COL32(0, 0, 0, 160), 6.0f);
        paint.line(trial.points[i - 1].at, trial.points[i].at, colourOf(trial.points[i].crossing), 3.0f);
    }
    if (!trial.text.empty())
    {
        paint.ring(trial.from, 0.5f, white, 2.0f);
        paint.ring(trial.to, 0.5f, trial.points.empty() ? IM_COL32(255, 70, 60, 255) : white, 2.0f);
    }

    // The warnings the changes have brought.
    const std::vector<NavmeshIssue>& issues = mesh.issues();
    for (size_t i = 0; i < issues.size(); ++i)
    {
        ImVec2 at;
        if (!issues[i].isNew || !issues[i].isPlaced || !mesh.isChecked() || !paint.at(issues[i].at, at))
            continue;
        paint.list->AddCircleFilled(at, 9.0f, IM_COL32(230, 80, 40, 230));
        paint.list->AddText(ImVec2(at.x - 2.0f, at.y - 8.0f), white, "!");
        const float x = at.x - io.MousePos.x, y = at.y - io.MousePos.y;
        if (x * x + y * y < 120.0f && !pointerOverUi())
            ImGui::SetTooltip("%s", issues[i].text.c_str());
    }

    // What the tool would do here.
    if (!session.navmeshToolActive() || !m_navmeshOver)
        return;
    if (tool.isBrush())
        paint.ring(cursor, tool.radius, colourOf(tool.kind == NavmeshTool::Close ? NavmeshDab::Close : tool.kind == NavmeshTool::Open
                                                 ? NavmeshDab::Open : NavmeshDab::Avoid), 2.5f);
    if (!tool.takesTwo())
        return;
    if (!m_navmeshFirst)
    {
        paint.ring(cursor, tool.kind == NavmeshTool::Floor ? tool.width * 0.5f : 0.4f, white, 2.0f);
        return;
    }
    const Vec3 from = { m_navmeshFrom[0], m_navmeshFrom[1], m_navmeshFrom[2] };
    const NavmeshPlank plank = { from, cursor, tool.width, kAllBodies };
    const std::string wrong = tool.kind == NavmeshTool::Try ? std::string() : mesh.wrongWith(lineOf(tool, m_navmeshFrom, m_navmeshAt));
    const ImU32 red = IM_COL32(255, 70, 60, 255);
    if (tool.kind == NavmeshTool::Floor)
        paint.shape(cornersOf(plank), wrong.empty() ? kFloorColour : red, 2.0f);
    else if (tool.kind == NavmeshTool::Way)
        paint.arrow(from, cursor, tool.bothWays, wrong.empty() ? kWayColour : red, 2.5f);
    else
        paint.line(from, cursor, IM_COL32(255, 255, 255, 120), 1.5f);
    const float x = cursor.x - from.x, y = cursor.y - from.y, z = cursor.z - from.z;
    char text[64];
    std::snprintf(text, sizeof(text), "%.1f m, %+.1f m up", std::sqrt(x * x + z * z), y);
    paint.list->AddText(ImVec2(io.MousePos.x + 16.0f, io.MousePos.y + 12.0f), white, text);
    if (!wrong.empty())
        paint.list->AddText(ImVec2(io.MousePos.x + 16.0f, io.MousePos.y + 12.0f + ImGui::GetTextLineHeight()), red, wrong.c_str());
}

} // namespace bf2editor
