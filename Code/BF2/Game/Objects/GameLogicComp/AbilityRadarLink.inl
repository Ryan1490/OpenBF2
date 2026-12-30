// [CHOSEN, not recovered] Ryan1490/OpenBF2#13, #14. Included inside world::radar.
// Private little-endian replacement frames. No target handle or asset path crosses the wire.
namespace {
// 3: where a contact looks. Whoever knows another version does not answer the offer, and gets the enemies themselves, as from the original server.
constexpr unsigned offer = 1, ack = 2, replace = 3, version = 4;
static_assert(SeaOther < 16, "the kind has four bits, and the one above them says that an antenna has him");
constexpr unsigned header = 28, limit = 20, channelBytes = 13, markBytes = 18;
static_assert(header + 4*channelBytes + limit*markBytes <= sizeof(Block::bytes), "seven chunks maximum");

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
    if (!net || !net->m_networkableId)
    {
        IObject* root = getRootParent(player->getVehicle());
        net = root ? root->getNetworkable() : nullptr;
    }
    return net ? static_cast<unsigned>(net->m_networkableId) : 0;
}

struct View
{
    unsigned session = 0, sequence = 0, vehicle = 0, pendingTone = 0, pendingKey = 0;
    int team = 0, seat = 0, squad = 0;
    bool commander = false, initialized = false;
    bool original = false; // the server has openbf2.radar.system Legacy: only the drones of its commanders are measured
    double deadline = 0, lastTone = -1, lastTickAt = -1;
    unsigned serverTick = 0;
    std::vector<Channel> sources;
    std::vector<Point> points;
    Display frame;
    void clear()
    {
        points.clear();
        frame.marks.clear();
        frame.merged.clear();
        frame.panels.clear();
        sources.clear();
        initialized = false;
        pendingTone = pendingKey = 0;
        lastTone = -1;
    }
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
    void accept(std::vector<Mark>& incoming, double now)
    {
        for (Mark& mark : incoming)
        {
            auto old = std::find_if(frame.merged.begin(), frame.merged.end(),
                [&](const Mark& m) { return m.key == mark.key && m.expires > now; });
            if (old != frame.merged.end())
            {
                mark.acquired = old->acquired;
                auto prior = std::find_if(frame.marks.begin(),frame.marks.end(),[&](const Mark& m) {
                    return m.key == mark.key && m.slot == mark.slot && m.kind == mark.kind && m.expires > now;
                });
                if (prior == frame.marks.end()) continue;
                const double dt = mark.measured-prior->measured;
                if (dt >= .075 && dt <= 10.)
                {
                    mark.velocity = {float((mark.pos.x-prior->pos.x)/dt),float((mark.pos.y-prior->pos.y)/dt),
                                     float((mark.pos.z-prior->pos.z)/dt)};
                    mark.movingSample = true;
                }
                else if (dt > -.11 && dt < .075)
                {
                    mark.velocity = prior->velocity;
                    mark.movingSample = prior->movingSample;
                }
            }
            else if (!initialized || now - mark.measured > .5) mark.acquired = -1;
            else if (mark.tone && (lastTone < 0 || now > lastTone))
            {
                // A tone shared by different configurations uses the longest interval.
                double gap = 0.;
                for (const auto& cfg : registry().settings)
                    if (cfg.second.valid && toneId(cfg.second.policy.sound)==mark.tone)
                        gap = (std::max)(gap,cfg.second.policy.soundCooldown);
                for (const auto& said : registry().missionSounds)
                    if (toneId(said.first) == mark.tone) gap = (std::max)(gap, said.second);
                if (lastTone >= 0 && now-lastTone < gap) continue;
                pendingTone = mark.tone;
                pendingKey = mark.key;
                lastTone = now;
            }
        }
        frame.marks.swap(incoming);
        frame.merged.clear();
        for (const Mark& mark : frame.marks) Display::merge(frame.merged, mark);
        initialized = true;
    }
};
View& view() { static View local; return local; }

struct Peer
{
    unsigned session = 0, sequence = 0;
    bool waiting = false, delivered = false, follows = false;
    double next = 0, idle = 0;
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

void collect(const Feed& feed, double now, std::vector<Mark>& out)
{
    auto append = [&](const Tracks& tracks, int slot) {
        for (const auto& entry : tracks)
        {
            const Sample& s = entry.second;
            const double until = s.expiry();
            if (until > now)
                out.push_back({s.position, s.key, s.plain ? Infantry : s.kind, slot, s.time, now, until, s.tone, {}, false, s.heading, s.facing, s.echo, s.mission});
        }
    };
    for (std::size_t i = 0; i < feed.channels.size(); ++i)
        append(*feed.channels[i].tracks, int(i));
    append(feed.shared, -1);
}

void queue(Peer& peer, IPlayer* player, const Feed* feed, double now)
{
    Block& b = peer.pending;
    if (b.size && b.bytes[1] == offer) return;
    b.size = 0;
    if (peer.waiting) return;
    if (!peer.session)
    {
        peer.session = nextSession();
        prefix(b, offer, peer.session, 0);
        b.bytes[2] = registry().original ? 1 : 0;
        return;
    }
    const bool clear = !player || !feed || !vehicleId(player);
    if (clear ? !peer.delivered : now < peer.next) return;
    if (!clear && feed->channels.empty() && feed->shared.empty() && now < peer.idle) return;
    prefix(b, replace, peer.session, ++peer.sequence);
    put(b.bytes + 12, WorldPref::getTickCount());
    put(b.bytes + 16, player ? vehicleId(player) : 0);
    put(b.bytes + 20, player ? player->getInputId() : 0);
    b.bytes[24] = player ? static_cast<unsigned char>(player->getTeam()) : 0;
    b.bytes[25] = player ? static_cast<unsigned char>(player->getSquadId()) : 0;
    b.bytes[26] = player && player->getIsCommander();
    b.bytes[27] = 0;
    b.size = header;
    peer.follows = false;
    if (clear) return;
    b.bytes[3] = 1; // authorized, even when there are no contacts yet
    for (const Channel& c : feed->channels)
    {
        unsigned char* dest = b.bytes+b.size;
        put(dest, c.model);
        put(dest+4, c.seat);
        put(dest+8, static_cast<unsigned>((std::min)(4294967295., (std::max)(0., (now-c.since)*1000.))));
        dest[12] = (c.root ? 1 : 0) | (c.active ? 2 : 0) | (c.damaged ? 4 : 0);
        b.size += channelBytes;
        ++b.bytes[2];
    }
    std::vector<Mark> marks;
    collect(*feed, now, marks);
    if (marks.size() > limit)
    {
        std::stable_sort(marks.begin(), marks.end(), [](const Mark& a, const Mark& b) { return a.measured > b.measured; });
        std::set<unsigned> used;
        std::vector<Mark> extra, unique;
        for (const Mark& m : marks) (used.insert(m.key).second ? unique : extra).push_back(m);
        unique.insert(unique.end(), extra.begin(), extra.end());
        marks.swap(unique);
    }
    for (const Mark& m : marks)
    {
        if (b.bytes[27] == limit) break;
        if (std::abs(m.pos.x) >= 8192 || std::abs(m.pos.y) >= 8192 || std::abs(m.pos.z) >= 8192) continue;
        for (float v : {m.pos.x, m.pos.y, m.pos.z})
        {
            unsigned q = static_cast<unsigned>(static_cast<int>(v*4.f));
            b.bytes[b.size++] = static_cast<unsigned char>(q);
            b.bytes[b.size++] = static_cast<unsigned char>(q >> 8);
        }
        // 10 ms life, 100 ms age. Clamp the lease and never extend it on receipt.
        b.bytes[b.size++] = static_cast<unsigned char>((std::min)(100., (m.expires-now)*100.) + (m.facing ? 128 : 0));
        b.bytes[b.size++] = static_cast<unsigned char>((std::min)(255., (std::max)(0., (now-m.measured)*10.)));
        b.bytes[b.size++] = static_cast<unsigned char>((m.slot+1)*32 + (m.echo ? 16 : 0) + int(m.kind));
        put(b.bytes+b.size, m.key);
        put(b.bytes+b.size+4, m.tone);
        b.size += 8;
        // 0: nobody knows; else a turn in 255 steps
        const double turn = m.heading == noHeading ? 0. : m.heading*.15915494309 - std::floor(m.heading*.15915494309);
        b.bytes[b.size++] = m.heading == noHeading ? 0 : static_cast<unsigned char>(1 + int(turn*255.)%255);
        peer.follows = peer.follows || m.mission;
        ++b.bytes[27];
    }
}

void publish(const std::map<int, Viewer>& viewers, const Feeds& feeds, double now)
{
    auto* local = playerManager->getLocalHumanPlayer();
    View& v = view();
    auto mine = local ? feeds.find(local->getId()) : feeds.end();
    if (mine == feeds.end() || !live(local)) v.clear();
    else
    {
        if (!v.current(local)) v.clear();
        v.bind(local);
        v.sources = mine->second.channels;
        for (auto& c : v.sources) c.tracks = nullptr;
        std::vector<Mark> incoming;
        collect(mine->second, now, incoming);
        v.accept(incoming, now);
        v.deadline = now + 1.;
    }
    for (const auto& entry : feeds)
        if (viewers.at(entry.first).player != local) peers().emplace(entry.first, Peer());
    for (auto& entry : peers())
    {
        auto it = feeds.find(entry.first);
        const bool present = it != feeds.end();
        queue(entry.second, present ? viewers.at(entry.first).player : nullptr, present ? &it->second : nullptr, now);
    }
}

Panel resolve(const Channel& c, IPlayer* player, double now)
{
    Panel panel = {};
    auto* root = getRootParent(player->getVehicle());
    for (const auto& item : registry().sources)
    {
        IObject* o = item.first;
        if (!root || getRootParent(o) != root || (o == root) != c.root) continue;
        auto* seat = control(o);
        const auto* model = Layout::objectTemplate(o);
        if (!seat || seat->getPcoId() != c.seat || !model || model->getId() != c.model) continue;
        const auto found = registry().settings.find(item.second.model);
        if (found == registry().settings.end() || !found->second.valid || destroyed(o)) continue;
        if (panel.art) return Panel(); // ambiguous instance
        const Policy& p = found->second.policy;
        const auto& pos = o->getAbsolutePosition();
        const auto& m = o->getAbsoluteTransformation().m;
        const double age = (std::max)(0., now-c.since);
        const double elapsed = (std::max)(0., age-p.startup);
        const double period = p.sweepPeriod(c.damaged);
        const double phase = std::fmod(elapsed, period) / period;
        const double angle = p.mode == Rotating ? phase-.5 : p.mode == Sector ? .5-std::abs(phase*2.-1.) : 0.;
        const float range = float(item.second.model->getRadarRadius() * (c.damaged ? p.damagedRange : 1.));
        panel = {{pos.x,pos.y,pos.z}, float(std::atan2(m[8],m[10])), range,
                 float(phase), p.startup ? float((std::min)(1.,age/p.startup)) : 1.f,
                 float(angle*p.aperture()*.01745329252), float(p.aperture()*.01745329252),
                 float((std::max)(.0001, (std::min)(period,1.e9))), float(elapsed), p.mode,
                 c.active, !c.active && age < p.startup, c.root, seat == findOwningPlayerControlObject(player->getVehicle()),
                 p.id, &p.art, c.damaged, &p};
    }
    return panel;
}
} // anonymous

void resetView() { view() = View(); }
void serverClock(unsigned tick)
{
    View& v = view();
    v.serverTick = tick;
    v.lastTickAt = WorldPref::getWorldTime();
}

double serverTicks()
{
    const double step = WorldPref::getTickTime();
    if (gameLogic && gameLogic->isServer()) return WorldPref::getTickCount();
    const View& v = view();
    return v.lastTickAt < 0 || !(step > 0) ? -1. : v.serverTick + (std::max)(0., WorldPref::getWorldTime()-v.lastTickAt)/step;
}

bool outgoing(int player, Block& block)
{
    auto it = peers().find(player);
    if (it == peers().end() || !it->second.pending.size) return false;
    Peer& peer = it->second;
    block = peer.pending;
    peer.pending.size = 0;
    peer.waiting = true;
    peer.delivered = block.bytes[3] == 1;
    peer.next = WorldPref::getWorldTime() + (peer.follows ? .1 : .25); // who is followed is shown as he goes
    peer.idle = peer.delivered && block.size == header ? peer.next + .5 : 0.;
    return true;
}

void confirm(int player, const unsigned char* b, unsigned size)
{
    auto it = peers().find(player);
    if (it == peers().end() || !b || size != 12 || b[0] != version || b[1] != ack || b[2] || b[3]) return;
    Peer& peer = it->second;
    if (peer.waiting && read32(b+4) == peer.session && read32(b+8) == peer.sequence)
        peer.waiting = false;
}

bool receive(const unsigned char* b, unsigned size, Block& reply)
{
    if (!b || size < 12 || b[0] != version || !read32(b+4)) return false;
    View& v = view();
    const unsigned session = read32(b+4), sequence = read32(b+8);
    if (b[1] == offer && size == 12 && !sequence && b[2] <= 1 && !b[3])
    {
        if (v.session && session < v.session) return false;
        if (session != v.session) { v.clear(); v.sequence = 0; v.session = session; }
        v.original = b[2] == 1;
        prefix(reply, ack, session, 0);
        return true;
    }
    if (b[1] != replace || session != v.session || size < header || b[2] > 4 || b[27] > limit ||
        b[3] > 1 || b[26] > 1 || (!b[3] && size != header) ||
        size != header + channelBytes*b[2] + markBytes*b[27] || !sequence) return false;
    // Validate the entire frame before acknowledging or discarding a prior view.
    for (unsigned i=header; i<header+channelBytes*b[2]; i+=channelBytes)
        if (b[i+12] & ~7u) return false;
    for (unsigned i=header+channelBytes*b[2]; i<size; i+=markBytes)
        if ((b[i+6]&127) > 100 || b[i+8]/32 > b[2]) return false;
    prefix(reply, ack, session, sequence);
    if (sequence <= v.sequence) return true;
    v.sequence = sequence;
    if (!playerManager || !v.current(playerManager->getLocalHumanPlayer())) v.clear();
    v.vehicle = read32(b+16);
    v.seat = static_cast<int>(read32(b+20));
    v.team = b[24];
    v.squad = b[25];
    v.commander = b[26] != 0;
    if (!b[3] || !v.vehicle || !playerManager || !v.current(playerManager->getLocalHumanPlayer()))
    { v.clear(); return true; }
    const double now = WorldPref::getWorldTime();
    const double tick = WorldPref::getTickTime();
    const double lag = (std::max)(0., v.lastTickAt < 0 ? now - read32(b+12)*tick :
        int(v.serverTick - read32(b+12))*tick + (std::max)(0., now-v.lastTickAt));
    if (lag >= 1.) { v.clear(); return true; }
    v.deadline = now + 1. - lag;
    v.sources.clear();
    unsigned i = header;
    for (; i < header + channelBytes*b[2]; i += channelBytes)
        v.sources.push_back({read32(b+i), int(read32(b+i+4)), now-lag-read32(b+i+8)*.001,
                             bool(b[i+12]&1), bool(b[i+12]&2), nullptr, bool(b[i+12]&4)});
    std::vector<Mark> incoming;
    for (; i < size; i += markBytes)
    {
        auto coord = [&](unsigned offset) {
            unsigned n = b[i+offset] | b[i+offset+1] << 8;
            return (n > 32767 ? int(n)-65536 : int(n)) * .25f;
        };
        const double until = now-lag+(b[i+6]&127)*.01;
        if (until <= now) continue;
        incoming.push_back({{coord(0), coord(2), coord(4)}, read32(b+i+9), Kind(b[i+8]&15),
                            int(b[i+8]/32)-1, now-lag-b[i+7]*.1, now, until, read32(b+i+13), {}, false,
                            b[i+17] ? float((b[i+17]-.5)*(6.28318530718/255.)) : noHeading, bool(b[i+6]&128), bool(b[i+8]&16)});
    }
    v.accept(incoming, now);
    return true;
}

const Display& display()
{
    View& v = view();
    const double now = WorldPref::getWorldTime();
    IPlayer* local = playerManager ? playerManager->getLocalHumanPlayer() : nullptr;
    if (!v.initialized || now >= v.deadline || !v.current(local)) { v.clear(); return v.frame; }
    Display& frame = v.frame;
    frame.now = now;
    frame.panels.clear();
    for (const Channel& c : v.sources) frame.panels.push_back(resolve(c, local, now));
    auto lost = [&](const Mark& m) { return now >= m.expires; };
    if (std::any_of(frame.marks.begin(), frame.marks.end(), lost))
    {
        frame.marks.erase(std::remove_if(frame.marks.begin(), frame.marks.end(), lost), frame.marks.end());
        frame.merged.clear();
        for (const Mark& m : frame.marks) Display::merge(frame.merged, m);
    }
    return frame;
}
const std::vector<Point>& visible()
{
    View& v = view();
    v.points.clear();
    for (const Mark& m : display().merged) v.points.push_back(m.pos);
    return v.points;
}

std::string takeTone(bool (*ready)(const std::string&))
{
    View& v = view();
    const unsigned tone = v.pendingTone;
    v.pendingTone = 0;
    if (!tone) return {};
    const auto& frame = display();
    // A newer silent sample may win the drawing merge. Check the original
    // authorized channels so a still-live acquisition can play exactly once.
    if (frame.now - v.lastTone > .5 || std::none_of(frame.marks.begin(), frame.marks.end(),
        [&](const Mark& mark) { return mark.key == v.pendingKey && mark.tone == tone; })) return {};
    for (const auto& cfg : registry().settings)
    {
        const auto& sound = cfg.second.policy.sound;
        if (!cfg.second.valid || toneId(sound) != tone) continue;
        // [CHOSEN, not recovered] #14. Retry only within the same acquisition
        // window. Every attempt rechecks the recipient and the live contact.
        if (ready && !ready(sound))
        {
            v.pendingTone = tone;
            return {};
        }
        return sound;
    }
    for (const auto& said : registry().missionSounds)
    {
        if (toneId(said.first) != tone) continue;
        if (!ready || ready(said.first)) return said.first;
        v.pendingTone = tone;
        return {};
    }
    return {};
}

void missionSounds(const std::string& name, double gap)
{
    if (name.empty()) registry().missionSounds.clear();
    else registry().missionSounds[name] = gap;
}
