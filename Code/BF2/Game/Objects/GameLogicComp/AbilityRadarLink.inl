// [CHOSEN, not recovered] Ryan1490/OpenBF2#13. Included inside world::radar.
// Private, ordered DataBlockEvent. One outstanding block per human connection.
// Offer (no points), response, then bounded replacement snapshots and receipts.
// Explicit little-endian fields; no object pointers or target network IDs on the wire.
namespace {
constexpr unsigned offer = 1, ack = 2, replace = 3, version = 1;
constexpr unsigned header = 28, limit = 20;
static_assert(header + limit * 8 <= sizeof(Block::bytes), "three chunks maximum");

void put(unsigned char* b, unsigned v)
{
    for (unsigned i = 0; i != 4; ++i) b[i] = static_cast<unsigned char>(v >> (8*i));
}
unsigned read32(const unsigned char* b)
{
    return b[0] | unsigned(b[1]) << 8 | unsigned(b[2]) << 16 | unsigned(b[3]) << 24;
}
unsigned vehicleId(IPlayer* player)
{
    auto* net = player->getVehicle()->getNetworkable();
    return net ? static_cast<unsigned>(net->m_networkableId) : ~0u;
}

struct View
{
    unsigned session = 0, sequence = 0, vehicle = ~0u;
    int team = 0, seat = 0, squad = 0;
    bool commander = false;
    std::vector<Point> points;
    std::vector<double> expiry;

    void clear() { points.clear(); expiry.clear(); }
    void bind(IPlayer* p)
    {
        vehicle = vehicleId(p);
        team = p->getTeam();
        seat = p->getInputId();
        squad = p->getSquadId();
        commander = p->getIsCommander();
    }
    bool current(IPlayer* p) const
    {
        return live(p) && team == p->getTeam() && seat == p->getInputId() &&
            squad == p->getSquadId() && commander == p->getIsCommander() && vehicle == vehicleId(p);
    }
};
View& view() { static View local; return local; }

struct Peer
{
    unsigned session = 0, sequence = 0;
    bool waiting = false, delivered = false;
    double next = 0;
    Block pending = {};
};
std::map<int, Peer>& peers() { static std::map<int, Peer> data; return data; }
unsigned nextSession() { static unsigned value = 0; return ++value; }

void prefix(Block& b, unsigned type, unsigned session, unsigned sequence)
{
    b.bytes[0] = version;
    b.bytes[1] = static_cast<unsigned char>(type);
    b.bytes[2] = b.bytes[3] = 0;
    put(b.bytes + 4, session);
    put(b.bytes + 8, sequence);
    b.size = 12;
}

void queue(Peer& peer, IPlayer* player, const Tracks* tracks, double now)
{
    Block& b = peer.pending;
    if (b.size && b.bytes[1] == offer) return;
    b.size = 0;
    if (peer.waiting) return;
    if (!peer.session)
    {
        peer.session = nextSession();
        prefix(b, offer, peer.session, 0);
        return;
    }
    const bool clear = !tracks || tracks->empty();
    if (clear ? !peer.delivered : now < peer.next) return;
    prefix(b, replace, peer.session, ++peer.sequence);
    put(b.bytes + 12, WorldPref::getTickCount());
    put(b.bytes + 16, player ? vehicleId(player) : ~0u);
    put(b.bytes + 20, player ? player->getInputId() : 0);
    b.bytes[24] = player ? static_cast<unsigned char>(player->getTeam()) : 0;
    b.bytes[25] = player ? static_cast<unsigned char>(player->getSquadId()) : 0;
    b.bytes[26] = player && player->getIsCommander();
    b.bytes[27] = 0;
    b.size = header;
    if (clear) return;
    for (const auto& entry : *tracks)
    {
        const Sample& s = entry.second;
        if (b.bytes[27] == limit) break;
        // Quarter metres, signed, covers +/- 8192 m. Never wrap out-of-range positions.
        if (std::abs(s.position.x) >= 8192 || std::abs(s.position.y) >= 8192 || std::abs(s.position.z) >= 8192) continue;
        for (float v : {s.position.x, s.position.y, s.position.z})
        {
            unsigned q = static_cast<unsigned>(static_cast<int>(v*4.f));
            b.bytes[b.size++] = static_cast<unsigned char>(q);
            b.bytes[b.size++] = static_cast<unsigned char>(q >> 8);
        }
        const double life = s.until == s.time ? s.time + .1 - now : s.until - now;
        unsigned ms = static_cast<unsigned>((std::max)(0., (std::min)(1000., life*1000)));
        b.bytes[b.size++] = static_cast<unsigned char>(ms);
        b.bytes[b.size++] = static_cast<unsigned char>(ms >> 8);
        ++b.bytes[27];
    }
}

void publish(const std::map<int, Viewer>& viewers, const std::map<int, Tracks>& filtered, double now)
{
    auto* local = playerManager->getLocalHumanPlayer();
    View& v = view();
    v.clear();
    if (live(local))
    {
        v.bind(local);
        auto it = filtered.find(local->getId());
        if (it != filtered.end())
            for (const auto& t : it->second)
            {
                v.points.push_back(t.second.position);
                v.expiry.push_back(t.second.until == t.second.time ? t.second.time + .1 : t.second.until);
            }
    }
    for (const auto& entry : filtered)
        if (viewers.at(entry.first).player != local) peers().emplace(entry.first, Peer());
    for (auto& entry : peers())
    {
        auto it = filtered.find(entry.first);
        const bool present = it != filtered.end();
        queue(entry.second, present ? viewers.at(entry.first).player : nullptr, present ? &it->second : nullptr, now);
    }
}
} // anonymous

void resetView() { view() = View(); }

bool outgoing(int player, Block& block)
{
    auto it = peers().find(player);
    if (it == peers().end() || !it->second.pending.size) return false;
    Peer& peer = it->second;
    block = peer.pending;
    peer.pending.size = 0;
    peer.waiting = true;
    peer.delivered = block.size > header;
    peer.next = WorldPref::getWorldTime() + .25;
    return true;
}

void confirm(int player, const unsigned char* b, unsigned size)
{
    auto it = peers().find(player);
    if (it == peers().end() || !b || size != 12 || b[0] != version || b[1] != ack) return;
    Peer& peer = it->second;
    if (peer.waiting && read32(b+4) == peer.session && read32(b+8) == peer.sequence)
        peer.waiting = false;
}

bool receive(const unsigned char* b, unsigned size, Block& reply)
{
    if (!b || size < 12 || b[0] != version || !read32(b+4)) return false;
    View& v = view();
    const unsigned session = read32(b+4), sequence = read32(b+8);
    if (b[1] == offer && size == 12 && !sequence)
    {
        if (v.session && session < v.session) return false;
        if (session != v.session) { resetView(); v.session = session; }
        prefix(reply, ack, session, 0);
        return true;
    }
    if (b[1] != replace || session != v.session || size < header || b[27] > limit ||
        size != header + 8u*b[27] || !sequence) return false;
    prefix(reply, ack, session, sequence);
    if (sequence <= v.sequence) return true;
    v.sequence = sequence;
    v.clear();
    v.vehicle = read32(b+16);
    v.seat = static_cast<int>(read32(b+20));
    v.team = b[24];
    v.squad = b[25];
    v.commander = b[26] != 0;
    if (!playerManager || !v.current(playerManager->getLocalHumanPlayer())) return true;
    const double sample = read32(b+12) * WorldPref::getTickTime();
    const double now = WorldPref::getWorldTime();
    if (sample > now + 1.) return true;
    for (unsigned i = header; i < size; i += 8)
    {
        auto coord = [&](unsigned offset) {
            unsigned n = b[i+offset] | b[i+offset+1] << 8;
            return (n > 32767 ? int(n)-65536 : int(n)) * .25f;
        };
        const double until = (std::min)(sample, now) + (std::min)(1000, b[i+6] | b[i+7] << 8) * .001;
        if (until <= now) continue;
        v.points.push_back({coord(0), coord(2), coord(4)});
        v.expiry.push_back(until);
    }
    return true;
}

const std::vector<Point>& visible()
{
    View& v = view();
    if (v.points.empty()) return v.points;
    if (!playerManager || !v.current(playerManager->getLocalHumanPlayer())) v.clear();
    const double now = WorldPref::getWorldTime();
    for (std::size_t i = v.points.size(); i--; )
        if (now >= v.expiry[i])
        {
            v.points[i] = v.points.back();
            v.expiry[i] = v.expiry.back();
            v.points.pop_back();
            v.expiry.pop_back();
        }
    return v.points;
}
