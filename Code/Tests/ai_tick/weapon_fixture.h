// [TEMP] [CHOSEN, not recovered] Weapon sampling for the security-return case.
#pragma once
#include "../../BF2/AI/AIInterface/BFKnowledge/IWeapon.h"
#include <cstdlib>

struct SecurityWeapon : dice::hfe::ai::IWeapon {
    mutable unsigned samples=0;
    void addRef() override { std::abort(); }
    int getRef() override { std::abort(); }
    int release() override { std::abort(); }
    void* queryInterface(unsigned int) const override { std::abort(); }
    unsigned int getInterfaceID() const override { std::abort(); }
    void setObject(dice::hfe::world::IObject*) override { std::abort(); }
    dice::hfe::world::IObject* getObject() const override { std::abort(); }
    bool update() override { std::abort(); }
    unsigned getInformation(int,int) override { std::abort(); }
    unsigned createInformation(int,int) override { std::abort(); }
    unsigned createInformation(double,int,int) override { std::abort(); }
    void deleteInformation(int) override { std::abort(); }
    void deleteAllInformation() override { std::abort(); }
    const dice::hfe::Mat4& getAbsoluteTransformation() const override { std::abort(); }
    const dice::hfe::Vec3& getPosition() const override { std::abort(); }
    const dice::hfe::Mat4& getProjectileOrigin() override { std::abort(); }
    int getWeaponActivate() const override { std::abort(); }
    int getWeaponFire() const override { std::abort(); }
    int getWeaponZoom() const override { std::abort(); }
    int getWeaponAltFire() const override { std::abort(); }
    bool isZoomed() const override { std::abort(); }
    int getWeaponState() const override { std::abort(); }
    float getDrag() const override { std::abort(); }
    float getGravityModifier() const override { std::abort(); }
    float getExitVelocity() const override { std::abort(); }
    float getMinRange() const override { std::abort(); }
    float getMaxRange() const override { std::abort(); }
    float getOptimalRangePercentage() const override { std::abort(); }
    dice::hfe::ai::SoldierPose getFiringPose() const override { std::abort(); }
    float getAllowedDeviation() const override { std::abort(); }
    bool getFiresThroughTransparent() const override { std::abort(); }
    const int* getStrengths() const override { std::abort(); }
    int getStrength(int) const override { std::abort(); }
    float getExplosionRadius() const override { std::abort(); }
    bool getIsThrown() const override { std::abort(); }
    bool useAimerOnly() const override { std::abort(); }
    int getFireRate() const override { std::abort(); }
    int getAmmo() const override { ++samples;return 7; }
    int getCurrentAmmo() const override { ++samples;return 3; }
    int getAmmoInMag(int) const override { std::abort(); }
    int getMaxAmmo() const override { std::abort(); }
    int getMaxAmmoInMag() const override { std::abort(); }
    int getNumberOfMags() const override { ++samples;return 0; }
    bool hasAutoReload() const override { std::abort(); }
    float getReloadTime() const override { std::abort(); }
    bool refillAmmo(float) override { std::abort(); }
    int getWeaponType() const override { std::abort(); }
    int getWeaponGuidingSystem() const override { std::abort(); }
    void setTimeOfFiring(double) override { std::abort(); }
    double getTimeOfFiring() const override { ++samples;return .1; }
    bool getBurst() const override { std::abort(); }
    bool getIndirect() const override { std::abort(); }
    float getHeat() const override { ++samples;return .13f; }
    bool hasHeat() const override { std::abort(); }
    bool usesHeat() const override { std::abort(); }
    bool isReadyToFire() const override { ++samples;return true; }
    bool setFakeFire(bool) override { std::abort(); }
    bool getFakeFire() const override { std::abort(); }
    float getSoundSphereRadius() const override { std::abort(); }
    int getProjectileMaterial() const override { std::abort(); }
    float getReplenishRadius() const override { std::abort(); }
    void setBotSkill(float,double,float) override { std::abort(); }
    dice::hfe::world::IObject* getProjectile() const override { std::abort(); }
    bool setTarget(unsigned) override { std::abort(); }
    bool hasTargetLocked() const override { std::abort(); }
    dice::hfe::ai::IAIObject* getLockedTarget() const override { std::abort(); }
    const std::string& getName() const override { std::abort(); }
    float getBombingAltitude() const override { std::abort(); }
    const dice::hfe::ai::WeaponUse& getUse() const override { std::abort(); }
    int getProjectileTargets() const override { std::abort(); }
    float getStandoffRange() const override { std::abort(); }
};
