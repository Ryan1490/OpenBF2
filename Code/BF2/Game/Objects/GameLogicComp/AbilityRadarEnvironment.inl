// [CHOSEN, not recovered] Ryan1490/OpenBF2#18. Server simulation, after physics.
// Included inside world::radar's private namespace.
enum class Condition { Normal, Damaged, Offline };

void unavailableService(Settings& cfg, const char* name)
{
    if (cfg.warned) return;
    cfg.warned = true;
    std::fprintf(stderr, "Ability radar requires unavailable %s, suppressing measurements\n", name);
}

bool runningMotor(IObject* root, unsigned depth = 0)
{
    if (!root || depth >= 32) return false;
    for (auto* child = root->getChild(); child; child = child->getSibling())
    {
        if (unavailable(child)) continue;
        if (child->getTemplate() && child->getTemplate()->getClassID() == CID_EngineTemplate &&
            static_cast<EngineBase*>(child)->runningForRadar()) return true;
        if (runningMotor(child, depth + 1)) return true;
    }
    return false;
}

// A missing independent system cannot be inferred from hull HP.
Condition subsystem(IObject* root, const std::string& part, Settings& cfg, bool optional)
{
#ifdef BF2_RADAR_SYSTEMS
    const int index = functional::systemIndex(part);
    const auto& liveSystems = functional::db().live;
    auto it = liveSystems.find(root);
    if (index >= 0 && it != liveSystems.end() && it->second.profile &&
        it->second.profile->rules[index].active)
    {
        const auto& state = it->second;
        if (state.stages[index] >= 3 || !(state.factor[index] > 0)) return Condition::Offline;
        return state.stages[index] ? Condition::Damaged : Condition::Normal;
    }
#else
    (void)root;
#endif
    if (optional) return Condition::Normal;
    unavailableService(cfg, part.c_str());
    return Condition::Offline;
}

Condition service(IObject* root, Settings& cfg)
{
    const auto& p = cfg.policy;
    if (p.requiresEngine && (!runningMotor(root) ||
        subsystem(root, "Engine", cfg, true) == Condition::Offline)) return Condition::Offline;
    if (p.requiresPower && subsystem(root, "Electric", cfg, false) == Condition::Offline)
        return Condition::Offline;
    if (p.damagePart.empty()) return Condition::Normal;
    if (p.damagePart != "Armor") return subsystem(root, p.damagePart, cfg, false);
    auto* a = root ? static_cast<IArmorGLComp*>(Layout::armorComponent(root)) : nullptr;
    if (!a || !(a->getMaxHitPoints() > 0))
    {
        unavailableService(cfg, "Armor");
        return Condition::Offline;
    }
    if (!(a->getHitPoints() > 0)) return Condition::Offline;
    return a->isCriticalDamaged() ? Condition::Damaged : Condition::Normal;
}

class SightFilter final : public ObjectFlagPredicator
{
    IObject* source;
    IObject* target;
public:
    SightFilter(IObject* from, IObject* to) : ObjectFlagPredicator(0x100), source(from), target(to) {}
    bool predicate(IObject* o) override
    {
        if (!o || !ObjectFlagPredicator::predicate(o)) return false;
        auto* root = getRootParent(o);
        return root != source && root != target;
    }
};

// `antenna`: none for a mission, which looks from a place in the sky.
bool unobstructed(Vec3 a, IObject* antenna, const Target& t, Settings& cfg)
{
    const auto mode = cfg.policy.occlusion;
    Vec3 b = t.root->getAbsolutePosition();
    // Only the visibility ray is raised above a soldier's ground pivot.
    if (antenna && antenna->queryInterface(IID_ISoldier)) a.y += 1.f;
    if (t.kind == Infantry) b.y += t.prone ? .25f : 1.f;
    auto* terrain = reinterpret_cast<IHeightmapCluster*>(heightmapCluster);
    if (!terrain || !terrain->getHeightmapInWorldCoords(a.x, a.z) ||
        !terrain->getHeightmapInWorldCoords(b.x, b.z)) return false;
    Vec3 hit{}, normal{};
    float fraction = 0;
    unsigned char material = 0;
    if (terrain->intersectRayInWorldCoords(a,b,hit,fraction,normal,material,true)) return false;
    if (mode == Occlusion::Terrain) return true;
    if (!objectManager) return false;
    // A mobile sticky host becomes the projectile's parent after stick().
    SightFilter filter(antenna ? getRootParent(antenna) : nullptr, t.root);
    IObject* obstacle = nullptr;
    int part = 0;
    const Vec3 delta{b.x-a.x,b.y-a.y,b.z-a.z};
    if (objectManager->intersectLine(obstacle,hit,normal,part,a,delta,&filter,
            mode != Occlusion::Static, false, false, false, 0)) return false;
    if (mode != Occlusion::Optical) return true;
#ifdef BF2_RADAR_SMOKE
    return !smoke::hides(a,b);
#else
    unavailableService(cfg, "smoke visibility");
    return false;
#endif
}
