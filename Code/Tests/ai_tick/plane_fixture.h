// [TEMP] [CHOSEN, not recovered] Only control accessors used by the plane scenarios return.
#pragma once
#include "../../BF2/AI/AIInterface/BFKnowledge/IAIObjectPlugIn.h"
#include "../../BF2/AI/AIDLL/AI/AIKnowledge/IPIControlInfo.h"
#include "../../BF2/AI/AIDLL/AI/AIKnowledge/IPIMobileReal.h"
#include "../../BF2/AI/AIDLL/AI/AIKnowledge/InformationReal.h"
#include "../../BF2/AI/AIDLL/AI/AIPlanInterpreter/PlaneControl.h"
namespace plane_fixture {
using namespace dice::hfe;
using namespace dice::hfe::ai;
using namespace dice::hfe::world;
struct Controls : IAIObjectControlInfo {
    Controls() : IAIObjectControlInfo(nullptr) {}
    int getId() const override { std::abort(); }
    void createInformationPlugIn(unsigned int handle, bool real) override { std::abort(); }
    void init() override { std::abort(); }
    void update() override { std::abort(); }
    unsigned long long getDriveControls() const override { std::abort(); }
    io::PlayerInputMap getDriveThrottleControl() const override { return static_cast<io::PlayerInputMap>(0); }
    io::PlayerInputMap getDriveTurnControl() const override { return static_cast<io::PlayerInputMap>(3); }
    unsigned long long getAimControls() const override { std::abort(); }
    io::PlayerInputMap getAimVerticalControl() const override { std::abort(); }
    io::PlayerInputMap getAimHorizontalControl() const override { std::abort(); }
    unsigned long long getLookControls() const override { std::abort(); }
    io::PlayerInputMap getLookVerticalControl() const override { std::abort(); }
    io::PlayerInputMap getLookHorizontalControl() const override { std::abort(); }
    float getThrottleSensitivity() const override { std::abort(); }
    float getPitchSensitivity() const override { return 1; }
    float getRollSensitivity() const override { return 1; }
    float getYawSensitivity() const override { return 1; }
    float getProportionalConstant() const override { std::abort(); }
    float getDerivativeConstant() const override { std::abort(); }
    float getAngleSpeedConstant() const override { std::abort(); }
    float getThrottleLookAhead() const override { std::abort(); }
    float getPitchLookAhead() const override { return 1; }
    float getRollLookAhead() const override { return 1; }
    float getYawLookAhead() const override { return 1; }
    float getThrottleScale() const override { std::abort(); }
    float getPitchScale() const override { return 1; }
    float getRollScale() const override { return 1; }
    float getYawScale() const override { return 1; }
    float getLookVerticalSensitivity() const override { std::abort(); }
    float getLookHorizontalSensitivity() const override { std::abort(); }
    float getLookVerticalLookAhead() const override { std::abort(); }
    float getLookHorizontalLookAhead() const override { std::abort(); }
    float getLookVerticalScale() const override { std::abort(); }
    float getLookHorizontalScale() const override { std::abort(); }
    float getMaxSpeedBumpinessFallOff() const override { std::abort(); }
    float getCameraRelativeDofRotationOffset() const override { std::abort(); }
    const Vec3& getCameraRelativeMinRotation() const override { std::abort(); }
    const Vec3& getCameraRelativeMaxRotation() const override { std::abort(); }
    void getCameraRelativeRotation(Vec3& out) const override { std::abort(); }
    const Mat4& getCameraTransformation() const override { std::abort(); }
    void getCameraBaseTransformation(Mat4& out) const override { std::abort(); }
    void getCameraBaseRight(Vec3& out) const override { std::abort(); }
    void getCameraBaseUp(Vec3& out) const override { std::abort(); }
    void getCameraBaseDof(Vec3& out) const override { std::abort(); }
    void getCameraBasePos(Vec3& out) const override { std::abort(); }
    bool validateCameraDirection(const Vec3& direction) const override { std::abort(); }
    bool validateCameraDirectionYaw(const Vec3& direction) const override { std::abort(); }
    bool validateCameraDirectionPitch(const Vec3& direction) const override { std::abort(); }
    bool validateCameraDirectionByPos(const Vec3& position) const override { std::abort(); }
    float getMaxClimbAngle() const override { return 0.5f; }
    float getMaxRollAngle() const override { return 0.8f; }
    io::PlayerInputMap getDriveRollControl() const override { return static_cast<io::PlayerInputMap>(2); }
    io::PlayerInputMap getDrivePitchControl() const override { return static_cast<io::PlayerInputMap>(1); }
    io::PlayerInputMap getAimThrottleControl() const override { std::abort(); }
    io::PlayerInputMap getAimRollControl() const override { std::abort(); }
    float getHeliCruiseHeight() const override { std::abort(); }
    float getHeliRetreatHealth() const override { std::abort(); }
};
struct Object : IAIObject {
    Controls controls;
    unsigned released = 0;
    void addRef() override { std::abort(); }
    int getRef() override { std::abort(); }
    int release() override { std::abort(); }
    void* queryInterface(unsigned int iid) const override { std::abort(); }
    unsigned int getInterfaceID() const override { std::abort(); }
    void init(IObject*) override { std::abort(); }
    void destroy() override { std::abort(); }
    void setObject(IObject*) override { std::abort(); }
    IObject* getObject() const override { std::abort(); }
    bool hasUpdate() const override { std::abort(); }
    void handleUpdate(float) override { std::abort(); }
    bool hasFrameUpdate() const override { std::abort(); }
    void handleFrameUpdate(float) override { std::abort(); }
    void handleMessage(TemplateMessage, IPlayer*, bool) override { std::abort(); }
    void lockInit() override { std::abort(); }
    void unlockInit() override { std::abort(); }
    void init() override { std::abort(); }
    void update() override { std::abort(); }
    const std::string& getName() const override { std::abort(); }
    const std::string& getAIName() const override { std::abort(); }
    const std::string& getObjectTypeName() const override { std::abort(); }
    int getPlayerControlObjectId() override { std::abort(); }
    void addPlugIn(IAIObjectPlugIn* plugIn) override { std::abort(); }
    bool isArmament() const override { std::abort(); }
    bool isCover() const override { std::abort(); }
    bool isPhysical() const override { std::abort(); }
    bool isMobile() const override { std::abort(); }
    bool isUnit() const override { std::abort(); }
    IAIObjectPlugIn* getPlugIn(IAIObjectFlags which) const override { std::abort(); }
    void borrowArmament(IAIObject* from) override { std::abort(); }
    void resetArmament() override { std::abort(); }
    IAIObjectArmament* getArmament() const override { std::abort(); }
    IAIObjectControlInfo* getControlInfo() const override { return const_cast<Controls*>(&controls); }
    IAIObjectCover* getCover() const override { std::abort(); }
    IAIObjectMobile* getMobile() const override { std::abort(); }
    IAIObjectPhysical* getPhysical() const override { std::abort(); }
    IAIObjectUnit* getUnit() const override { std::abort(); }
    void setIsAllowedByBots(bool allowed) override { std::abort(); }
    bool getIsAllowedByBots() override { std::abort(); }
    bool isOfType(InformationType type) const override { std::abort(); }
    bool isSame(int flags) const override { std::abort(); }
    unsigned int createInformation(int side, bool addToGrid) override { std::abort(); }
    unsigned int createInformation(double time, int side, bool addToGrid) override { std::abort(); }
    unsigned int forceGetInformation(int side, bool addToGrid) override { std::abort(); }
    unsigned int getInformation(int side) override { std::abort(); }
    void deleteInformation(int side) override { std::abort(); }
    void deleteAllInformation() override { std::abort(); }
    void addInformationToGrid(int side) override { std::abort(); }
    void removeFromGrid() override { std::abort(); }
    void reInsertInGrid() override { std::abort(); }
    unsigned int getHandle(int side) const override { std::abort(); }
    const Vec3& getPosition() const override { std::abort(); }
    bool setPosition(const Vec3& position, int side) override { std::abort(); }
    const Mat4& getTransformation() const override { std::abort(); }
    bool setTransformation(const Mat4& transformation, int side) override { std::abort(); }
    unsigned int getObjectId() const override { std::abort(); }
    float getBoundingRadius() override { std::abort(); }
    SoldierPose getSoldierPose() const override { std::abort(); }
    const Vec3& getSoldierPoseCameraPosition(SoldierPose pose) const override { std::abort(); }
    int getKitType() const override { std::abort(); }
    bool isPrimary() const override { std::abort(); }
    IAIObject* getPrimaryObject() override { std::abort(); }
    void setPrimaryObject(IAIObject* primary) override { std::abort(); }
    void positionChanged() override { std::abort(); }
    bool hasSecondaryPosition() const override { std::abort(); }
    void registrateSecondaryPosition(IAIObject* secondary) override { std::abort(); }
    void unregisterSecondaryPosition(IAIObject* secondary) override { std::abort(); }
    IAIObject* getSecondaryObject(int& iterator) override { std::abort(); }
    const IAIObject* getSecondaryObject(int& iterator) const override { std::abort(); }
    IAIObject* getFirstSecondaryObject(int& iterator) override { std::abort(); }
    const IAIObject* getFirstSecondaryObject(int& iterator) const override { std::abort(); }
    int getFirstSecondaryObjectIterator() const override { std::abort(); }
    void setSide(int side) override { std::abort(); }
    int getSide() const override { std::abort(); }
    bool hasSameParentObject(const IAIObject* other) const override { std::abort(); }
    void releaseObjectFromSpawner() override { ++released; }
    bool getObjectSpawnerHolding() const override { std::abort(); }
    IAIObject* getObjectSpawner() const override { std::abort(); }
    bool isRootObject() const override { std::abort(); }
    void striveForRotationalSpeed(int axis, float target, float step) override { std::abort(); }
    int getPlayerId() const override { std::abort(); }
    IAIObject* getWreckObject(world::IObject* wreck) const override { std::abort(); }
};
struct Mobile : IPIMobileReal {
    Mobile() : IPIMobileReal(nullptr) {}
    Vec3 rotation = {0,0,0};
    Vec3 velocity = {0,0,0};
    CoordinateScalar magnitude = 0;
    const Vec3& getSpeed() override { return velocity; }
    CoordinateScalar getSpeedMagnitude() override { return magnitude; }
    const Vec3& getRotationalSpeed() override { return rotation; }
};
struct InformationView : InformationReal {
    explicit InformationView(IAIObject* owner) : InformationReal(owner,0,0,0,0) {}
    Mat4 transform = {{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1}};
    Vec3 position = {0,0,0};
    Vec3 facing = {0,0,1};
    Mat4& getTransformation() override { return transform; }
    Vec3& getPosition() override { return position; }
    Vec3 getFaceing() override { return facing; }
};
}
