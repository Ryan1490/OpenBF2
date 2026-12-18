// [INFERRED] Private source placement. ELF 080DCD00..080DD6B4, read in full.
using namespace bf2x87;
(void)faceA;
const auto prepared=projectile_collision_arithmetic::prepare(velocity,normal);
Vec3 unitVelocity=prepared.direction;
const float impactCos=prepared.incidence;
bool playImpact=prepared.impact,damaged=false;
IObject* const root=getRootParent(projectile);
IProjectileObject* proj=nullptr;
if(root)proj=static_cast<IProjectileObject*>(root->queryInterface(IID_IProjectileObject));
GenericProjectile* const gp=static_cast<GenericProjectile*>(proj);
const Vec3& rootPosition=root->getAbsolutePosition();
const Vec3 contact=collision_direction_arithmetic::contact(collisionOffset,rootPosition);
const unsigned tick=WorldPref::getTickCount();
if(tick-gp->getPlayedImpactEffectAtTick()<=10u)playImpact=false;
float ricochetFraction=0;
int collisionType=1;
bool queryType=hitObject && hitObject!=projectile;
if(!queryType)
{
    const float speed=projectile_collision_arithmetic::detonationSpeed(velocity);
    const float minimum=gp->getMinDetonationSpeed();
    queryType=!quietGreater(wide(minimum),wide(speed));
}
if(queryType)
{
    collisionType=gp->getDefaultCollisionType(materialB);
    if(!collisionType)collisionType=calculateCollisionType(normal,unitVelocity,materialA,materialB,ricochetFraction)?1:0;
}
if(hitObject)
{
    IArmorGLComp* const armor=findArmor(hitObject);
    if(armor)
    {
        if(root==getRootParent(hitObject))return false;
        const float baseDamage=gp->getDamage(contact);
        const float angle=armor->getAngleMod();
        const float term=projectile_collision_arithmetic::angleTerm(angle,impactCos,*g_damageAngleModChoke);
        const float modifier=materials()->getDamageMod(materialA,materialB);
        const float damage=projectile_collision_arithmetic::damage(modifier,term,baseDamage);
        if(quietGreater(wide(damage),wide(.0099999998f)))
        {
            const bool canTK=gp->canTK();
            const Vec3 damageDirection=unitVelocity;
            const Vec3 startPos=gp->getStartPos();
            IObject* launcherVehicle=gp->getLauncherVehicle();
            IObject* launcherWeapon=gp->getLauncherWeapon();
            const int team=gp->getTeam();
            auto* assists=gp->getAssistPlayers();
            IPlayer* const owner=gp->getPlayer();
            IObject* const target=armor->getObject();
            IGameLogic* const logic=gameLogic;
            const functional::Strike strike(target,hitObject,materialB); // [CHOSEN, not recovered] Ryan1490/OpenBF2#4
            damaged=logic->giveDamage(target,damage,owner,assists,projectile,team,
                launcherWeapon,launcherVehicle,startPos,damageDirection,materialB,true,canTK,false);
        }
    }
    if(playImpact)
    {
        gp->setPlayedImpactEffectAtTick(tick);
        doProjectileImpact(materialA,materialB,static_cast<MaterialCollisionType>(collisionType),
            contact,normal,unitVelocity,proj,projectile,hitObject,armor,damaged,faceB);
    }
    if(auto* collision=static_cast<ai::IBFCollisionHandler*>(ai::CommonSingletonServer::m_iBFCollisionHandler))
        collision->handleCollision(projectile,hitObject,contact);
}
else
{
    if(playImpact)
    {
        gp->setPlayedImpactEffectAtTick(tick);
        doProjectileImpact(materialA,materialB,static_cast<MaterialCollisionType>(collisionType),
            contact,normal,unitVelocity,proj,projectile,nullptr,nullptr,false,faceB);
    }
    if(auto* collision=static_cast<ai::IBFCollisionHandler*>(ai::CommonSingletonServer::m_iBFCollisionHandler))
    {
        IPlayer* const owner=gp->getPlayer();
        const int ownerId=owner?owner->getId():-1;
        collision->handleProjectileMiss(ownerId,projectile,projectile->getObjectId(),contact);
    }
}
if(collisionType==1)
    gp->ricochet(collisionOffset,velocity,normal,store(sub(wide(1),wide(ricochetFraction))));
else if(!collisionType)
    gp->penetrate(hitObject,collisionOffset,materialA,materialB,store(sub(wide(1),wide(ricochetFraction))));
IPlayer* const owner=getPlayer(gp->getPlayer());
IArmorGLComp* const hitArmor=hitObject?findArmor(hitObject):nullptr;
if(hitArmor && owner && damaged)
{
    IPlayerControlObject* const pco=findPco(getRootParent(hitArmor->getObject()));
    if(pco)
    {
        const int team=pco->getTeam();
        const int ownerTeam=owner->getTeam();
        if(team==ownerTeam || !pco->getTeam())damaged=false;
        IObject* const hitRoot=getRootParent(hitObject);
        if(hitRoot)
        {
            ISoldier* const soldier=static_cast<ISoldier*>(hitRoot->queryInterface(IID_ISoldier));
            if(soldier)
            {
                IPlayer* const victim=soldier->getOccupingPlayer();
                if(victim)
                {
                    if(!victim->getIsAlive())return false;
                    if(victim->getIsManDown())
                    {
                        const unsigned downTick=victim->getManDownAtTick();
                        if(downTick!=WorldPref::getTickCount())return false;
                    }
                }
            }
        }
    }
}
return damaged;
