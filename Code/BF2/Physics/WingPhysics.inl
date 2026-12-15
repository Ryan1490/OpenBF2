// [INFERRED] Expression fragment of PhysicsWing.cpp, not a separate retail TU.
// ELF 082ABC00..082AC2B5; dt is unread.
    using namespace wing_arithmetic;
    if (m_template->m_startDelay>0) {
        if (m_startTick==-1) {
            const unsigned tick=WorldPref::getTickCount();
            const auto delay=bf2x87::toInt64Truncate(mul(wide(30),wide(m_template->m_startDelay)));
            const unsigned deadline=tick+static_cast<unsigned>(delay);
            std::memcpy(&m_startTick,&deadline,sizeof(deadline));
            return;
        }
        if (static_cast<unsigned>(m_startTick)>static_cast<unsigned>(WorldPref::getTickCount())) return;
    }
    if (IPhysicsNode* root=getRootNode()) setSleepiness(root->getSleepiness());
    if (getIsSleeping()) return;

    const WingTemplate* const scaleTemplate=static_cast<const Wing*>(m_object2)->m_template;
    const float liftScale=store(add(wide(scaleTemplate->m_flapLift),wide(scaleTemplate->m_wingLift)));
    const float scale=store(div(mul(wide(static_cast<IPhysicsSystem*>(basicPhysicsSystem)->getGravity()),wide(liftScale)),wide(-9.8199997f)));
    const float* const tm=getTopFixParent()->getAbsoluteTransformation().m;
    const float* const rm=getRelativeTransformation().m;
    const Vector local{add(wide(m_template->m_positionOffset.x),wide(rm[12])),
        add(wide(m_template->m_positionOffset.y),wide(rm[13])),add(wide(m_template->m_positionOffset.z),wide(rm[14]))};
    stored(local);
    const Vec3 offset{
        store(add(add(mul(wide(tm[4]),local.y),mul(wide(tm[0]),local.x)),mul(wide(tm[8]),local.z))),
        store(add(mul(wide(tm[9]),local.z),add(mul(wide(tm[5]),local.y),mul(wide(tm[1]),local.x)))),
        store(add(mul(local.z,wide(tm[10])),add(mul(local.y,wide(tm[6])),mul(local.x,wide(tm[2])))))};
    const Vec3& parentPosition=getObject()->getParent()->getAbsolutePosition();
    const Vec3 at{store(add(wide(parentPosition.x),wide(offset.x))),store(add(wide(parentPosition.y),wide(offset.y))),
        store(add(wide(parentPosition.z),wide(offset.z)))};
    const Real water=wide(static_cast<IHeightmapCluster*>(heightmapCluster)->getWaterLevelInWorldCoords(at.x,at.z));
    const bool underwater=greater(water,wide(at.y));
    Vec3 airflow;
    if (!underwater) {
        const Vec3& tangent=getTangentSpeed(at);
        const Vec3 wind=static_cast<IPhysicsSystem*>(basicPhysicsSystem)->getWind();
        airflow=stored(difference(tangent,wind));
    } else airflow=getTangentSpeed(at);

    const Vec3 up{m_matrix.m[4],m_matrix.m[5],m_matrix.m[6]};
    const Vec3& forward=*reinterpret_cast<const Vec3*>(m_matrix.m+8);
    const Real lift=calculateLift(airflow,forward,up,scale);
    Real force;
    if (underwater) force=mul(lift,wide(*g_phyWingWaterMod));
    else {
        // ELF 082AC1B8 spills lift across the density-height callback.
        const float savedLift=store(lift);
        Real altitude=div(wide(at.y),wide(static_cast<IPhysicsSystem*>(basicPhysicsSystem)->getAirDensityZeroAtHeight()));
        if (greater(altitude,wide(1))) altitude=wide(1);
        if (less(altitude,wide(0))) altitude=wide(0);
        force=mul(sub(wide(1),altitude),wide(savedLift));
    }
    if (greater(force,wide(200))) force=wide(200);
    if (less(force,wide(-200))) force=wide(-200);
    // [CHOSEN, not recovered] Ryan1490/OpenBF2#4
    const Real along=mul(-force,wide(functional::factor(m_object,functional::Aero))),zero=wide(0);
    const auto forceLane=[&](int i) { return store(add(add(mul(wide(m_matrix.m[4+i]),along),
        mul(wide(m_matrix.m[i]),zero)),mul(wide(m_matrix.m[8+i]),zero))); };
    const Vec3 acceleration{forceLane(0),forceLane(1),
        store(add(add(mul(wide(m_matrix.m[2]),zero),mul(along,wide(m_matrix.m[6]))),mul(zero,wide(m_matrix.m[10]))))};
    getTopFixParent()->addAccelerationAtAbsolutePosition(at,acceleration);
    if (!m_template->m_liftRegulated) return;

    const Real speed=root(squaredXYZ(load(airflow)));
    const Vec3 along3{store(mul(wide(tm[8]),speed)),store(mul(wide(tm[9]),speed)),store(mul(speed,wide(tm[10])))};
    // ELF 082AC0BC passes the live matrix row again, allowing the callback's writes.
    const Vec3& currentUp=*reinterpret_cast<const Vec3*>(m_matrix.m+4);
    const float regulated=store(calculateLift(along3,forward,currentUp,scale));
    const WingTemplate* const ratioTemplate=m_template;
    const Real neutral=static_cast<Wing*>(m_object)->calculateNeutralLift(along3,-m_template->m_pitchOffset,scale);
    Real value=mul(neutral,wide(ratioTemplate->m_wingToRegulatorRatio));
    value=add(value,wide(regulated));
    const float saved=store(-add(value,wide(m_template->m_regulateToLift)));
    value=div(mul(wide(static_cast<IPhysicsSystem*>(basicPhysicsSystem)->getGravity()),wide(saved)),wide(-9.8199997f));
    if (greater(value,wide(1))) value=wide(1);
    if (less(value,wide(-1))) value=wide(-1);
    static_cast<Wing*>(m_object)->m_liftRegulator=store(value);
