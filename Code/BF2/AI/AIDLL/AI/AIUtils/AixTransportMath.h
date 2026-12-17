#pragma once
// [CHOSEN, not recovered] AIX: pure parts of the bot transport dispatcher (AixHeli.h), tested by
// Code/Tests/heli_flight.cpp. One dispatcher per side gives each transport helicopter at most one
// demand: a player's request first (the first asked), then swimmers, then squads far from their
// objective. A helicopter keeps its demand while it exists; only a player's request takes one over,
// never from a helicopter already on a player's.

#include <vector>
#include <cmath>

namespace dice { namespace hfe { namespace ai { namespace aixheli {

enum DemandKind { DemandPlayer = 0, DemandSwimmer = 1, DemandSquad = 2 };

struct TransportDemand
{
    int key;         // the player to pick up (a squad: the member the helicopter lands by)
    int kind;        // DemandKind
    double since;    // when it was asked or seen
    float x, z;
    int size;        // soldiers to carry
};

struct TransportOffer
{
    int key;         // the helicopter
    float x, z;
    int seats;       // free passenger seats
    bool free;       // may take a demand (no passengers to deliver, not repairing)
    int current;     // the key of the demand it works on, -1 for none
};

inline float transportReach(int kind)
{
    return kind == DemandPlayer ? 2000.0f : (kind == DemandSwimmer ? 1500.0f : 1000.0f);
}

// True when a comes before b.
inline bool demandFirst(const TransportDemand& a, const TransportDemand& b)
{
    if (a.kind != b.kind)
        return a.kind < b.kind;
    if (a.kind == DemandSquad && a.size != b.size)
        return a.size > b.size;
    return a.since < b.since;
}

// For each offer, the index of its demand in `demands`, -1 for none.
inline void assignTransport(const std::vector<TransportDemand>& demands, const std::vector<TransportOffer>& offers,
                            std::vector<int>& result)
{
    result.assign(offers.size(), -1);
    std::vector<bool> served(demands.size(), false);
    // Order of the demands (insertion sort: a few dozen at most).
    std::vector<int> order;
    for (int i = 0; i < static_cast<int>(demands.size()); ++i)
    {
        std::vector<int>::iterator at = order.begin();
        while (at != order.end() && !demandFirst(demands[i], demands[*at]))
            ++at;
        order.insert(at, i);
    }
    // Kept: an offer on a demand that still exists.
    for (std::size_t o = 0; o < offers.size(); ++o)
        for (std::size_t d = 0; d < demands.size() && offers[o].current >= 0; ++d)
            if (!served[d] && demands[d].key == offers[o].current)
            {
                result[o] = static_cast<int>(d);
                served[d] = true;
                break;
            }
    // The rest, in order: the nearest idle offer in reach; a player's request may take an offer
    // working on something else than a player.
    for (std::size_t n = 0; n < order.size(); ++n)
    {
        const int d = order[n];
        if (served[d])
            continue;
        const TransportDemand& demand = demands[d];
        int best = -1;
        bool bestIdle = false;
        float bestDistance = transportReach(demand.kind);
        for (std::size_t o = 0; o < offers.size(); ++o)
        {
            const TransportOffer& offer = offers[o];
            if (offer.seats <= 0)
                continue;
            const bool idle = result[o] < 0 && offer.free;
            const bool takeOver = demand.kind == DemandPlayer && result[o] >= 0 && demands[result[o]].kind != DemandPlayer;
            if (!idle && !takeOver)
                continue;
            const float dx = offer.x - demand.x, dz = offer.z - demand.z;
            const float distance = std::sqrt(dx * dx + dz * dz);
            // An idle one first; among the same, the nearest.
            if (distance > transportReach(demand.kind) || (bestIdle && !idle) || (best >= 0 && idle == bestIdle && distance >= bestDistance))
                continue;
            best = static_cast<int>(o);
            bestIdle = idle;
            bestDistance = distance;
        }
        if (best < 0)
            continue;
        if (result[best] >= 0)
            served[result[best]] = false;   // taken over: its demand waits for another
        result[best] = d;
        served[d] = true;
    }
}

}}}} // namespace dice::hfe::ai::aixheli
