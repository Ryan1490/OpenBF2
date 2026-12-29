// Code/Tools/BF2Editor/App/NavmeshPanel.cpp - see NavmeshPanel.h. Editor-only code (D3).
#include "Framework/EditorConfig.h"
#include "App/NavmeshPanel.h"

#include "App/EditSession.h"
#include "App/LevelNavmesh.h"
#include "App/NavmeshPicture.h"

#include "imgui.h"
#include "imgui_internal.h"

#include <cstdio>
#include <string>
#include <vector>

#include "Game/NavmeshPreparation.h"

namespace bf2editor
{

namespace
{

const ImVec4 kWarning(1.0f, 0.55f, 0.35f, 1.0f);

void run(EditSession& session, const std::string& line)
{
    session.runCommand(line, "navigation mesh");
}

struct ToolButton
{
    NavmeshTool::Kind kind;
    const char*       label;
    const char*       hint;
};

const ToolButton kTools[] = {
    { NavmeshTool::Close, "Close", "Paint where they must not go. Ctrl+wheel: the size." },
    { NavmeshTool::Open, "Open", "Paint where they may go all the same: on what is too steep for them, or under what you closed before." },
    { NavmeshTool::Avoid, "Avoid", "Paint where they go only when there is no better way." },
    { NavmeshTool::Floor, "Floor", "Click where it begins, then where it ends: a board over a gap, a ramp over steps. Esc forgets the first click." },
    { NavmeshTool::Way, "Way", "Click where it begins, then where it ends: a jump, a drop, a step the mesh does not have." },
    { NavmeshTool::Ignore, "Ignore object", "Click an object: none of its kind stops them any more in this level." },
    { NavmeshTool::Erase, "Erase", "Click a change in the view to take it away. Hold the button down to wipe away all of them on your way." },
    { NavmeshTool::Try, "Try a way", "Click where a bot stands, then where it wants to go: the way it would take, or why there is none." },
};

struct Choice
{
    const char* value;
    const char* label;
};

const Choice kBodies[] = {
    { "all", "everybody" }, { "soldier", "soldiers" }, { "vehicles", "land vehicles" }, { "jeep", "jeeps" },
    { "armour", "light armour" }, { "tank", "tanks" }, { "boat", "boats" },
};
const Choice kCrossings[] = { { "jump", "a jump" }, { "fall", "a drop" }, { "walk", "on foot" } };

template <size_t N>
void choose(EditSession& session, const char* label, const char* name, const Choice (&choices)[N], const std::string& now)
{
    const char* shown = now.c_str();
    for (size_t i = 0; i < N; ++i)
        if (now == choices[i].value)
            shown = choices[i].label;
    ImGui::SetNextItemWidth(150.0f);
    if (!ImGui::BeginCombo(label, shown))
        return;
    for (size_t i = 0; i < N; ++i)
        if (ImGui::Selectable(choices[i].label, now == choices[i].value))
            run(session, std::string("EditorNavmesh.set ") + name + " " + choices[i].value);
    ImGui::EndCombo();
}

void slider(EditSession& session, const char* label, const char* name, float value, float least, float most)
{
    ImGui::SetNextItemWidth(150.0f);
    if (ImGui::SliderFloat(label, &value, least, most, "%.1f m", ImGuiSliderFlags_Logarithmic))
        run(session, std::string("EditorNavmesh.set ") + name + " " + formatConsoleFloat(value));
}

void goTo(EditSession& session, const dice::hfe::Vec3& at, float radius)
{
    const float centre[3] = { at.x, at.y, at.z };
    session.frameSphere(centre, radius < 8.0f ? 8.0f : radius);
}

void wrappedDim(const char* text)
{
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::TextWrapped("%s", text);
    ImGui::PopStyleColor();
}

void legend(unsigned colour, const char* text)
{
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float size = ImGui::GetTextLineHeight();
    ImGui::GetWindowDrawList()->AddRectFilled(at, ImVec2(at.x + size, at.y + size), colour);
    ImGui::Dummy(ImVec2(size, size));
    ImGui::SameLine();
    ImGui::TextUnformatted(text);
}

} // namespace

void NavmeshPanel::draw(EditSession& session, bool* open)
{
    // A layout saved before the panel existed: open it beside the Terrain panel the first time.
    ImGuiWindow* neighbour = ImGui::FindWindowByName("Terrain");
    if (!neighbour)
        neighbour = ImGui::FindWindowByName("Level settings");
    if (neighbour && neighbour->DockId != 0)
        ImGui::SetNextWindowDockID(neighbour->DockId, ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Navigation mesh", open))
    {
        drawMesh(session);
        if (session.navmesh().state() == LevelNavmesh::Ready)
        {
            drawView(session);
            drawTools(session);
            drawChanges(session);
            drawCheck(session);
            drawSave(session);
        }
        drawPreparation(session);
    }
    ImGui::End();
}

void NavmeshPanel::drawMesh(EditSession& session)
{
    LevelNavmesh& mesh = session.navmesh();
    if (mesh.state() == LevelNavmesh::Making)
    {
        char text[48];
        std::snprintf(text, sizeof(text), "making it: %.0f %%", mesh.progress() * 100.0f);
        ImGui::ProgressBar(mesh.progress(), ImVec2(-80.0f, 0.0f), text);
        ImGui::SameLine();
        if (ImGui::Button("Cancel"))
            run(session, "EditorNavmesh.cancel");
        return;
    }
    if (mesh.state() == LevelNavmesh::NoMesh)
    {
        ImGui::TextWrapped("Where the bots can go in this level, on foot and in each size of vehicle.");
        if (ImGui::Button("Open the mesh", ImVec2(-1.0f, 0.0f)))
            run(session, "EditorNavmesh.make");
        wrappedDim(mesh.hasOwnMesh() ? "The one saved with the level." : "The level has none of its own: one is made, some 10 seconds, longer for a large level.");
        return;
    }
    ImGui::TextWrapped("%s", mesh.describe().c_str());
    if (session.navmeshIsStale() && mesh.lastRead() > 0.0 && !mesh.isBusy())
        ImGui::TextColored(kWarning, "The level has changed since: press Update.");
    if (ImGui::Button("Update"))
        run(session, "EditorNavmesh.update");
    ImGui::SetItemTooltip("Reads the level again and makes what has changed in it, and only that: objects you moved, ground you raised, "
                          "overgrowth you saved. It does so by itself after an edit when that takes no time to speak of.");
    ImGui::SameLine();
    if (ImGui::Button("Make it anew"))
        run(session, "EditorNavmesh.make again");
    ImGui::SetItemTooltip("From the level alone. Your changes are laid over the new one again: nothing of them is lost.");
}

void NavmeshPanel::drawView(EditSession& session)
{
    ImGui::SeparatorText("Show");
    static const char* const kShown[] = { "Nobody", "Soldier", "Jeep", "Light armour", "Tank", "Boat" };
    const NavmeshTool& tool = session.navmeshTool();
    for (int i = 0; i < 6; ++i)
    {
        if (i % 3)
            ImGui::SameLine((ImGui::CalcTextSize("Light armour").x + 40.0f) * static_cast<float>(i % 3));
        if (ImGui::RadioButton(kShown[i], tool.shown == i - 1))
            run(session, std::string("EditorNavmesh.show ") + (i ? LevelNavmesh::nameOf(i - 1) : "0"));
    }
    slider(session, "around the camera", "distance", tool.distance, 20.0f, 600.0f);
    if (session.navmeshPicture().isCut())
        ImGui::TextColored(kWarning, "Not all of it fits in the view: shorten the distance.");
    wrappedDim("Flag poles, guns and vehicles do not show here: the game goes round them by itself, for each size of the level.");
    if (ImGui::TreeNode("What the colours mean"))
    {
        legend(IM_COL32(0x30, 0xB0, 0x40, 255), "where they go from flag to flag (darker along a drop)");
        legend(IM_COL32(0xB0, 0x50, 0xC0, 255), "any other colour: a place apart, not joined to the green");
        legend(IM_COL32(0xD0, 0x70, 0x10, 255), "to be avoided");
        legend(IM_COL32(0xC0, 0xB0, 0x20, 255), "crouched");
        legend(IM_COL32(0x80, 0x80, 0x80, 255), "lying down");
        legend(IM_COL32(0x20, 0x50, 0xC0, 255), "swimming");
        ImGui::TreePop();
    }
}

void NavmeshPanel::drawTools(EditSession& session)
{
    ImGui::SeparatorText("Change it by hand");
    const NavmeshTool& tool = session.navmeshTool();
    const char* hint = 0;
    for (size_t i = 0; i < sizeof(kTools) / sizeof(kTools[0]); ++i)
    {
        const bool on = tool.kind == kTools[i].kind;
        if (i % 4)
            ImGui::SameLine();
        if (on)
        {
            hint = kTools[i].hint;
            ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
        }
        if (ImGui::Button(kTools[i].label))
            run(session, std::string("EditorNavmesh.tool ") + (on ? "0" : navmeshToolName(kTools[i].kind)));
        if (on)
            ImGui::PopStyleColor();
        else
            ImGui::SetItemTooltip("%s", kTools[i].hint);
    }
    if (!hint)
    {
        ImGui::TextDisabled("Pick a tool, then work in the view.");
        return;
    }
    ImGui::TextWrapped("%s", hint);
    if (tool.isBrush())
        slider(session, "size", "radius", tool.radius, 0.25f, 50.0f);
    if (tool.kind == NavmeshTool::Floor)
        slider(session, "width", "width", tool.width, 0.6f, 50.0f);
    if (tool.kind == NavmeshTool::Avoid)
    {
        ImGui::TextUnformatted("a metre there counts for");
        static const int kTimes[] = { 2, 4, 8 };
        for (int i = 0; i < 3; ++i)
        {
            ImGui::SameLine();
            if (ImGui::RadioButton(std::to_string(kTimes[i]).c_str(), tool.times == kTimes[i]))
                run(session, "EditorNavmesh.set times " + std::to_string(kTimes[i]));
        }
    }
    if (tool.kind == NavmeshTool::Way)
    {
        choose(session, "crossed by", "crossing", kCrossings, tool.crossing);
        bool both = tool.bothWays;
        if (ImGui::Checkbox("and back again", &both))
            run(session, std::string("EditorNavmesh.set bothWays ") + (both ? "1" : "0"));
    }
    if (tool.kind != NavmeshTool::Erase && tool.kind != NavmeshTool::Try)
        choose(session, "for", "bodies", kBodies, tool.bodies);
    if (tool.kind == NavmeshTool::Try)
    {
        if (tool.shown >= 0)
            ImGui::TextDisabled("for the one shown: %s", LevelNavmesh::nameOf(tool.shown));
        if (!session.navmesh().trial().text.empty())
            ImGui::TextWrapped("%s", session.navmesh().trial().text.c_str());
    }
}

void NavmeshPanel::drawChanges(EditSession& session)
{
    LevelNavmesh& mesh = session.navmesh();
    const std::vector<std::string>& lines = mesh.editLines();
    if (!ImGui::CollapsingHeader(("Changes by hand (" + std::to_string(lines.size()) + ")###changes").c_str()))
        return;
    if (lines.empty())
    {
        ImGui::TextDisabled("none");
        return;
    }
    const float height = ImGui::GetTextLineHeightWithSpacing() * (lines.size() < 10 ? static_cast<float>(lines.size()) + 0.5f : 10.0f);
    int taken = -1;
    if (ImGui::BeginChild("##changes", ImVec2(0.0f, height)))
    {
        ImGuiListClipper clipper;
        clipper.Begin(static_cast<int>(lines.size()));
        while (clipper.Step())
            for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i)
            {
                ImGui::PushID(i);
                if (ImGui::SmallButton("x"))
                    taken = i;
                ImGui::SetItemTooltip("Take it away.");
                ImGui::SameLine();
                const size_t dot = lines[static_cast<size_t>(i)].find('.');
                if (ImGui::Selectable(lines[static_cast<size_t>(i)].c_str() + (dot == std::string::npos ? 0 : dot + 1)))
                {
                    float radius = 0.0f;
                    const dice::hfe::Vec3 at = LevelNavmesh::placeOf(mesh.wanted(), static_cast<size_t>(i), radius);
                    if (radius > 0.0f)
                        goTo(session, at, radius);
                }
                ImGui::PopID();
            }
    }
    ImGui::EndChild();
    if (taken >= 0)
        run(session, "EditorNavmesh.remove " + std::to_string(taken));
    if (ImGui::Button("Take them all away"))
        run(session, "EditorNavmesh.clear");
}

void NavmeshPanel::drawCheck(EditSession& session)
{
    LevelNavmesh& mesh = session.navmesh();
    ImGui::SeparatorText("Check it");
    if (ImGui::Button("Check"))
        session.checkNavmesh();
    ImGui::SetItemTooltip("Flags and spawn points nobody gets to, and changes that do nothing.");
    const std::vector<NavmeshIssue>& issues = mesh.issues();
    size_t fresh = 0;
    for (size_t i = 0; i < issues.size(); ++i)
        fresh += issues[i].isNew;
    ImGui::SameLine();
    if (!mesh.isChecked())
        ImGui::TextDisabled("%s", issues.empty() ? "not checked yet" : "changed since the last check");
    else if (fresh)
        ImGui::TextColored(kWarning, "%u new since you opened it", static_cast<unsigned>(fresh));
    else
        ImGui::TextUnformatted("nothing your changes have brought");
    const auto list = [&](size_t from, size_t to, bool warn)
    {
        for (size_t i = from; i < to; ++i)
        {
            ImGui::PushID(static_cast<int>(i));
            if (warn)
                ImGui::PushStyleColor(ImGuiCol_Text, kWarning);
            if (ImGui::Selectable(issues[i].text.c_str()) && issues[i].isPlaced)
                goTo(session, issues[i].at, 12.0f);
            if (warn)
                ImGui::PopStyleColor();
            ImGui::SetItemTooltip("%s%s", issues[i].text.c_str(), issues[i].isPlaced ? "\nClick to look at it." : "");
            ImGui::PopID();
        }
    };
    list(0, fresh, true);
    if (issues.size() > fresh && ImGui::TreeNode("##known", "known before (%u)", static_cast<unsigned>(issues.size() - fresh)))
    {
        list(fresh, issues.size(), false);
        ImGui::TreePop();
    }
}

void NavmeshPanel::drawSave(EditSession& session)
{
    ImGui::SeparatorText("Keep it");
    const LevelNavmesh& mesh = session.navmesh();
    if (ImGui::Button("Save the mesh"))
        run(session, "EditorNavmesh.save");
    ImGui::SetItemTooltip("The mesh and your changes to it, nothing else. Saving the level saves them as well.");
    ImGui::SameLine();
    if (mesh.changedSinceSave())
        ImGui::TextColored(kWarning, "not saved");
    else if (mesh.hasOwnMesh() || !mesh.wanted().empty())
        ImGui::TextDisabled("saved");
    else
        ImGui::TextColored(kWarning, "the level has none until you save it");
    ImGui::TextWrapped("Writes AI/Navmesh.ai (your changes) and AIPathFinding/Navmesh.bin (the mesh). The game loads both first as a trial here, "
                       "only reads them, and never writes over them.");
}

// Every level of the mod, by a server of its own: the one that is open here stays as it is.
void NavmeshPanel::drawPreparation(EditSession& session)
{
    namespace navmesh = dice::hfe::navmesh;
    if (!ImGui::CollapsingHeader("All levels of the mod"))
        return;
    const bool runs = navmesh::isRunning();
    if (m_looked < 0.0 || (runs && ImGui::GetTime() > m_looked + 0.5) || (!runs && !m_progress.over && m_isTold))
    {
        m_isTold = navmesh::look(m_progress);
        m_looked = ImGui::GetTime();
    }
    std::string why;
    if (runs)
    {
        if (ImGui::Button("Stop"))
            run(session, "EditorNavmesh.prepare stop");
        ImGui::SetItemTooltip("The levels that are done keep theirs.");
        const int now = m_progress.current();
        if (now >= 0)
        {
            const float part = static_cast<float>(m_progress.levels[static_cast<size_t>(now)].percent) / 100.0f;
            ImGui::ProgressBar(part, ImVec2(-1.0f, 0.0f), navmesh::describe(m_progress.levels[static_cast<size_t>(now)]).c_str());
        }
    }
    else if (!navmesh::canStart(why))
        wrappedDim(("Not from here: " + why + ".").c_str());
    else if (ImGui::Button("Make those that are missing"))
    {
        run(session, "EditorNavmesh.prepare all");
        m_looked = -1.0;
        m_progress = navmesh::Progress();
    }
    wrappedDim("Writes AIPathFinding/Navmesh.bin beside the archives of each level that has none, with the settings of its own AI/AI.ai. Close the "
               "game first.");
    if (m_isTold && m_progress.over && m_progress.levels.empty())
        ImGui::TextColored(kWarning, "The server ended without a word: it cannot run in this folder.");
    for (size_t i = 0; m_isTold && i < m_progress.levels.size(); ++i)
    {
        const navmesh::LevelProgress& level = m_progress.levels[i];
        const bool bad = level.state == navmesh::LevelProgress::Failed || !level.flags.empty();
        if (bad)
            ImGui::PushStyleColor(ImGuiCol_Text, kWarning);
        ImGui::TextWrapped("%s", navmesh::describe(level).c_str());
        if (bad)
            ImGui::PopStyleColor();
        std::string lost;
        for (size_t j = 0; j < level.flags.size() + level.vehicles.size(); ++j)
            lost += (j ? "\n" : "") + (j < level.flags.size() ? level.flags[j] : level.vehicles[j - level.flags.size()]);
        if (!lost.empty())
            ImGui::SetItemTooltip("%s", lost.c_str());
    }
}

} // namespace bf2editor
