#pragma once
// [CHOSEN, not recovered] AIX build: Commander.log, an observation log of the command chain
// (commander -> squad -> members). It records who gives which order to which squad, whether the
// squad takes it and why not, how its mission ends, and every 30 s the state of each squad.
// It only reads game state: no decision of the retail code depends on it. The last five logs are
// kept as Commander.1.log .. Commander.5.log.

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <string>
#include <vector>

#include "../AIBot/SquadCoordinator.h"
#include "../AIBot/SquadManager.h"
#include "../AIBot/SquadMember.h"
#include "../AIKnowledge/Information.h"
#include "../AIStrategic/SAI.h"
#include "../AIStrategicEntity/AIStrategicArea.h"
#include "../Main/AIMain.h"
#include "../Main/CommonSingletonServer.h"
#include "../Main/InformationManager.h"
#include "../../../AIInterface/BFKnowledge/IAIObject.h"
#include "../../../AIInterface/BFKnowledge/AIPlayer.h"
#include "../../../AIInterface/BFKnowledge/BFTimer.h"

namespace dice { namespace hfe { namespace ai { namespace aixcmd {

inline double now()
{
    const IBFTimer* const timer = static_cast<const IBFTimer*>(CommonSingletonServer::m_iBFTimer);
    return timer ? timer->getGameTime() : 0.0;
}

inline std::FILE* logFile()
{
    static std::FILE* file = 0;
    static bool opened = false;
    if (!opened)
    {
        opened = true;
        char from[32];
        char to[32];
        std::remove("Commander.5.log");
        for (int i = 4; i >= 1; --i)
        {
            std::snprintf(from, sizeof(from), "Commander.%d.log", i);
            std::snprintf(to, sizeof(to), "Commander.%d.log", i + 1);
            std::rename(from, to);
        }
        std::rename("Commander.log", "Commander.1.log");
        file = std::fopen("Commander.log", "w");
        if (file)
        {
            std::fprintf(file, "# OpenBF2 AIX command chain (AixCommandLog.h). t side squad: event. Squads are the engine's"
                               " numbers (1..9), sides 1 and 2, positions x z.\n"
                               "# Orders: attack defend move repair none. Mission status: 0 free, 1 requested, 2 accepted.\n");
            std::fflush(file);
        }
    }
    return file;
}

inline void logLine(const char* format, ...)
{
    std::FILE* const file = logFile();
    if (!file)
        return;
    char line[768];
    va_list args;
    va_start(args, format);
    std::vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    std::fprintf(file, "%.1f %s\n", now(), line);
    std::fflush(file);
}

inline const char* orderName(int type)
{
    switch (type)
    {
    case 0: return "attack";
    case 1: return "defend";
    case 2: return "move";
    case 3: return "repair";
    case 4: return "none";
    default: return "?";
    }
}

// Engine order ids (SquadOrder::orderId, BF2HudManager::announceSquadOrder).
inline const char* engineOrderName(int id)
{
    switch (id)
    {
    case 0: return "artillery";
    case 1: return "uav";
    case 2: return "vehicle drop";
    case 3: return "supply";
    case 4: return "move";
    case 5: return "attack";
    case 6: return "defend";
    case 7: return "repair";
    case 8: return "destroy";
    case 9: return "mines";
    case 10: return "attack cp";
    default: return "?";
    }
}

inline bool humanCommands(int side)
{
    return IAIMain::m_instance && IAIMain::m_instance->getSAI(side)->isPlayerCommander();
}

// "side 1 squad 3" for a squad (sides and squads as the engine counts them).
inline void squadLine(SquadCoordinator* squad, const char* format, ...)
{
    char text[640];
    va_list args;
    va_start(args, format);
    std::vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    if (squad)
        logLine("side %d squad %d: %s", squad->getSide() + 1, squad->getSquadId() + 1, text);
    else
        logLine("squad ?: %s", text);
}

inline float distanceXZ(const Vec3& a, const Vec3& b)
{
    const float dx = a.x - b.x;
    const float dz = a.z - b.z;
    return std::sqrt(dx * dx + dz * dz);
}

// The state of one squad: leader, members (alive, in a vehicle, humans), mission and distance.
inline void describeSquad(SquadCoordinator* squad)
{
    const int count = squad->getNumberOfSquadMembers();
    if (count <= 0)
        return;
    const int side = squad->getSide() + 1;
    int alive = 0;
    int inVehicle = 0;
    int humans = 0;
    std::string vehicles;
    for (int i = 0; i < count; ++i)
    {
        SquadMember* const member = squad->getSquadMember(i);
        IAIPlayer* const player = member ? member->getPlayer() : 0;
        if (!player)
            continue;
        if (!member->isBot())
            ++humans;
        if (!player->getIsAlive())
            continue;
        ++alive;
        IAIObject* const object = player->getCurrentVehicle();
        Information* const info = object && informationManager
            ? informationManager->getInformation(object->getInformation(side)) : 0;
        if (info && !info->isOfType(ITSoldier))
        {
            ++inVehicle;
            if (vehicles.size() < 120)
            {
                vehicles += vehicles.empty() ? " " : ",";
                vehicles += info->getName();
            }
        }
    }
    SquadMember* const leader = squad->getSquadLeader();
    IAIPlayer* const leaderPlayer = leader ? leader->getPlayer() : 0;
    Vec3 position;
    position.x = position.y = position.z = 0.0f;
    squad->getSquadPosition(position);
    const int status = squad->getMissionStatus();
    char mission[200];
    if (status == 2)
        std::snprintf(mission, sizeof(mission), "%s%s to %.0f %.0f, %.0f m away, area %d, for %.0f s",
                      orderName(squad->m_i40), squad->m_b56 ? " (commander)" : "",
                      squad->m_v28.x, squad->m_v28.z, distanceXZ(position, squad->m_v28),
                      squad->m_strategicAreaAssignment ? squad->m_strategicAreaAssignment->getIndex() : -1,
                      now() - squad->m_d48);
    else if (status == 1)
        std::snprintf(mission, sizeof(mission), "requested %s to %.0f %.0f, %.0f m away",
                      orderName(squad->m_i76), squad->m_v64.x, squad->m_v64.z, distanceXZ(position, squad->m_v64));
    else
        std::snprintf(mission, sizeof(mission), "free");
    squadLine(squad, "state: leader %s%s, %d members, %d alive, %d in vehicles%s, %d humans, at %.0f %.0f | %s",
              leaderPlayer ? leaderPlayer->getName().c_str() : "none", leader && !leader->isBot() ? " (human)" : "",
              count, alive, inVehicle, vehicles.c_str(), humans, position.x, position.z, mission);
}

// Every 30 s: who commands each side, and the state of every squad with members.
// squadsBySide: SquadManager::m_Squads (two vectors, side 1 then side 2).
inline void snapshot(std::vector<SquadCoordinator*>* squadsBySide)
{
    static double next = 0.0;
    const double t = now();
    if (t < next || !IAIMain::m_instance)
        return;
    next = t + 30.0;
    for (int side = 1; side <= 2; ++side)
    {
        logLine("side %d: commander %s", side, humanCommands(side) ? "human" : "AI");
        std::vector<SquadCoordinator*>& squads = squadsBySide[side - 1];
        for (unsigned int i = 0; i < squads.size(); ++i)
            if (squads[i])
                describeSquad(squads[i]);
    }
}

} } } }
