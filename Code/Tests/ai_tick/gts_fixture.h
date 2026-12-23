// [TEMP] [CHOSEN, not recovered] Bounded stream and combat-area observers for GTS import.
#pragma once
#include "../../BF2/AI/AIInterface/BFKnowledge/BFObjectEnvironment.h"
#include "../../BF2/IO/File/File.h"
#include <algorithm>

struct GTSStream : io::INonlinearStream {
    std::string bytes;
    unsigned position=0,releases=0;
    template<class T> void append(const T& value) { bytes.append(reinterpret_cast<const char*>(&value),sizeof(value)); }
    void addRef() override {}
    int getRef() override { return 1; }
    int release() override { return ++releases; }
    void* queryInterface(unsigned) const override { std::abort(); }
    unsigned read(void* out,unsigned size) override {
        size=std::min(size,static_cast<unsigned>(bytes.size())-position);
        std::memcpy(out,bytes.data()+position,size);position+=size;return size;
    }
    unsigned write(const void*,unsigned) override { std::abort(); }
    int skip(unsigned) override { std::abort(); }
    int getAvailableBytes() override { return bytes.size()-position; }
    io::IStream* clone() override { std::abort(); }
    bool canRead() override { return true; }
    bool canWrite() override { return false; }
    int seek(io::SeekOrigin,int) override { std::abort(); }
    int getPosition() override { return position; }
    int getSize() override { return bytes.size(); }
};
struct GTSCombatArea : IAIObjectEnvironment {
    mutable unsigned initializes=0,queries=0;
    unsigned refuseAt=0;
    bool initAiCombatAreas() const override { ++initializes;return true; }
    bool isAiPositionInsideCombatArea(const Vec3&) const override { return ++queries!=refuseAt; }
    void getWorldFrustumObjects(std::vector<IAIObject*>& out, const Frustum& frustum, AIObjectPredicate* filter) const override { std::abort(); }
    void getWorldSphereObjects(std::vector<IAIObject*>& out, const Vec3& centre, float radius, AIObjectPredicate* filter) const override { std::abort(); }
    void getAllWorldObjects(std::vector<IAIObject*>& out, AIObjectPredicate* filter) const override { std::abort(); }
    void getAllDestroyableObjects(std::vector<DestroyableObject>& out) const override { std::abort(); }
    void getWorldPlayerIds(std::vector<int>& out) const override { std::abort(); }
    void getWorldPlayerOccupiedObjects(std::vector<IAIObject*>& out, AIObjectPredicate* filter) const override { std::abort(); }
    void getWorldPlayerOccupiedObjectsWithIds(std::vector<std::pair<int, IAIObject*> >& out, AIObjectPredicate* filter) const override { std::abort(); }
    IAIObject* getLocalPlayerObject() const override { std::abort(); }
    bool getLocalPlayerPosition(Vec3& position) const override { std::abort(); }
    bool getLocalPlayerCameraTransformation(Mat4& transform) const override { std::abort(); }
    int getLocalPlayerId() const override { std::abort(); }
    const std::vector<int>& getActivePlayerIds() const override { std::abort(); }
    bool isValidPlayerId(int id) const override { std::abort(); }
    int getNextPlayerId(int id) const override { std::abort(); }
    bool collideLineWithWorld(const Vec3& from, const Vec3& to, const std::vector<IAIObject*>& ignore, bool a, float b, bool c, bool& hit) override { std::abort(); }
    bool collideLineWithWorld(const Vec3& from, const Vec3& to, AIObjectPredicate* filter, Vec3* hit) override { std::abort(); }
    bool getMaxHeight(const Vec3& from, const Vec3& to, AIObjectPredicate* filter, float& height) override { std::abort(); }
    bool hasIndirectLineOfFire(IWeapon* weapon, const Vec3& from, const Vec3& to, const std::vector<IAIObject*>& ignore) override { std::abort(); }
    void pickRandomSensePosition(Vec3& position, Vec3& normal, Vec3 hint, IAIObject* object) override { std::abort(); }
    bool pickSoldierRandomSensePosition(Vec3& position, Vec3& normal, IAIObject* object, unsigned int& part) override { std::abort(); }
    bool getSoldierSensePosition(Vec3& position, Vec3& normal, IAIObject* object, unsigned int part) override { std::abort(); }
    int getHeightAndNormalForObject(IAIObject* object, const Vec3& position, float& height, Vec3& normal, float& slope) override { std::abort(); }
    void getVehicleSpawnerPositions(std::vector<Vec3>& out, unsigned char team) const override { std::abort(); }
    IAIObject* getObjectFromName(const std::string& name) override { std::abort(); }
    bool getAllStaticCollisionMeshes(std::list<MeshAndBoundingBox>& meshes, std::list<WaterMesh>& water, std::map<const IAIObject*, DestroyableAddOnMesh>& addOns, std::list<MeshAndBoundingBox>& more, std::pair<Vec2, Vec2>& bounds, unsigned char team) const override { std::abort(); }
    bool getAllStaticCollisionMeshesWithinBoundary(const Vec2& min, const Vec2& max, std::list<MeshAndBoundingBox>& meshes, std::list<WaterMesh>& water, std::map<const IAIObject*, DestroyableAddOnMesh>& addOns, std::list<MeshAndBoundingBox>& more, std::pair<Vec2, Vec2>& bounds, unsigned char team) const override { std::abort(); }
    bool isAsleep(unsigned int id) const override { std::abort(); }
    void getTargetObjects(std::vector<TargetData>& out, int team) const override { std::abort(); }
    bool loadOvergrowthCollision(const std::string& path) const override { std::abort(); }
    int getAiCombatAreaLayer() const override { std::abort(); }
    void getAICombatArea(std::list<Vec2>& out) const override { std::abort(); }
    void damageSeverelyDamagedVehicles() override { std::abort(); }
    int collideLineWithObjects(const Vec3& from, const Vec3& to, const std::vector<IAIObject*>& ignore, bool a, float b, bool c, bool& hit) override { std::abort(); }
    void getProjectileThreats(std::vector<ProjectileThreatData>&, const Vec3&, float) const override { std::abort(); }
    bool bodyMeets(IAIObject*, const Vec3&, const Vec3&, float, const BodyGround&, BodyHit&) const override { std::abort(); }
    bool bodyRests(IAIObject*, const Vec3&, float, const BodyGround&, BodyFloor&) const override { std::abort(); }
    void bodyGround(IAIObject*, const Vec3&, float, BodyGround&) const override { std::abort(); }
    INavmeshWorld* getNavmeshWorld() const override { std::abort(); }
};
