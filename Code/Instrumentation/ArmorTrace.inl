// [CHOSEN, not recovered] Ryan1490/OpenBF2#1. Copy only values on the simulation thread.
#ifdef OPENBF2_INSTRUMENTATION
namespace {
void recordArmor(IObject* owner, obf2diag::ArmorEvent event, float previous, float hp,
                 bool spectacular, bool pending, int threshold, unsigned effectId,
                 const IObjectTemplate* effect)
{
    if (!owner || !(owner->getFlags() & 8u) || owner->getParent() ||
        !owner->getTemplate() || owner->getTemplate()->getClassID()==CID_SoldierTemplate) return;
    obf2diag::Visibility sample={};
    const std::string& name=(effect ? effect : owner->getTemplate())->getName();
    std::memcpy(sample.name,name.data(),name.size()<sizeof(sample.name)?name.size():sizeof(sample.name));
    float* d=sample.data;
    d[0]=previous; d[1]=hp; d[2]=static_cast<float>(threshold);
    d[3]=static_cast<float>(effectId&65535u); d[4]=static_cast<float>(effectId>>16);
    d[11]=-1;
    auto* node=static_cast<IPhysicsNode*>(object_detail::LayoutAccess::physicsNode(owner));
    if (node) {
        const Vec3 v=node->getPositionalSpeed();
        const Vec3 w=node->getRotationalSpeed();
        d[5]=v.x; d[6]=v.y; d[7]=v.z;
        d[8]=w.x; d[9]=w.y; d[10]=w.z;
        d[11]=node->getIsSleeping()?1.f:0.f;
    }
    d[12]=spectacular?1.f:0.f; d[13]=pending?1.f:0.f;
    d[14]=gameLogic && gameLogic->isServer()?1.f:0.f;
    d[15]=static_cast<float>(WorldPref::getTickCount());
    obf2diag::armor(owner->getObjectId(),event,sample);
}
}
#define ARMOR_TRACE(event, level, id, type) do { if (obf2diag::armorEnabled()) \
    recordArmor(m_object,obf2diag::event,m_previousHitPoints,m_hitPoints,m_byte238, \
                m_pendingDestroy,level,id,type); } while (false)
#else
#define ARMOR_TRACE(event, level, id, type) ((void)0)
#endif
