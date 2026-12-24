// [INFERRED] Fragment of Engine.cpp, not a separate retail translation unit.
// ELF 082A17E0..082A2657, native dedicated arithmetic and dispatch order.
    using namespace response_arithmetic;
    (void)dt;
    typedef object_detail::LayoutAccess L;
    if ((L::flags(getRootParent(this))&1u)!=0) return;
    IPhysicsNode* const physicsNode=static_cast<IPhysicsNode*>(L::physicsNode(getRootParent(this)));
    if (!physicsNode) return;
    const auto clampUnit=[](Real value) {
        if (less(value,wide(0))) return wide(0);
        return greater(value,wide(1)) ? wide(1) : value;
    };
    if ((m_template->getEngineType()&1)!=0) {
        const Vec3 position=getAbsolutePosition();
        const Real water=wide(static_cast<IHeightmapCluster*>(heightmapCluster)->getWaterLevelInWorldCoords(position.x,position.z));
        bool skip=false;
        if (!greater(water,wide(position.y))) {
            if ((m_template->getEngineType()&8)!=0 && std::fabs(m_input)>0.02f) { m_input=1; skip=true; }
        } else if ((m_template->getEngineType()&8)==0) { m_input=0; skip=true; }
        const float output=drivePower(); // [CHOSEN, not recovered] Ryan1490/OpenBF2#4
        if (!skip && output>0) {
            if ((m_template->getEngineType()&0x20)!=0) {
                const Mat4& t=getAbsoluteTransformation();
                Vec3 forward{t.m[8],t.m[9],t.m[10]};
                Vec3 air=physicsNode->getTangentSpeed(position);
                if (m_template->getPureRotational()) {
                    const float retained=store(sub(wide(1),wide(m_template->m_airFlowAffect)));
                    const Vec3& speed=physicsNode->getPositionalSpeed();
                    air=stored(minus(load(air),times(load(speed),wide(retained))));
                }
                float force=store(add(wide(0),div(mul(dot(load(forward),load(air)),
                    -add(wide(std::fabs(m_currentAngle)),wide(1))),wide(m_template->m_noPropellerEffectAtSpeed))));
                force=store(add(mul(forceIntoEngine(0),wide(m_currentAngle)),wide(force)));
                forward.y=store(mul(getAirDensity(position.y),wide(forward.y)));
                const Vec3& velocity=physicsNode->getPositionalSpeed();
                const Vec3 horizontal{velocity.x,0,velocity.z};
                const Real horizontalLength=root(squaredXYZ(load(horizontal)));
                // The first clamp tests 1 > value; unordered chooses value, then zero.
                Real ratio=div(horizontalLength,wide(m_template->m_noEffectAtPerpSpeed));
                if (!greater(wide(1),ratio)) ratio=wide(1);
                if (!greater(ratio,wide(0))) ratio=wide(0);
                Real attenuated=mul(sub(wide(1),ratio),wide(force));
                force=store(attenuated);
                if (m_input<FLT_EPSILON) {
                    force=store(mul(attenuated,wide(0.05f)));
                    const Vec3& speed=physicsNode->getPositionalSpeed();
                    const Mat4& nodeTransform=physicsNode->getAbsoluteTransformation();
                    const Vec3 side{nodeTransform.m[4],nodeTransform.m[5],nodeTransform.m[6]};
                    const Real sideways=dot(load(side),load(speed));
                    if (m_template->m_spinWhenNoEngineInAir>FLT_EPSILON && std::fabs(store(sideways))>3)
                        force=store(add(mul(sideways,wide(m_template->m_spinWhenNoEngineInAir)),wide(force)));
                }
                if (output<1) force*=output;
                if (m_template->getPureRotational()) {
                    const Real half=mul(wide(force),wide(0.5f));
                    force=store(half);
                    const Vec3 first{store(mul(half,wide(forward.x))),store(mul(wide(force),wide(forward.y))),store(mul(wide(force),wide(forward.z)))};
                    physicsNode->addAccelerationAtAbsolutePosition(position,first);
                    const Vec3 opposite=stored(times(load(forward),-wide(force)));
                    const Vec3& centre1=physicsNode->getAbsolutePosition();
                    const Vec3& centre2=physicsNode->getAbsolutePosition();
                    const Vec3 at=stored(minus(plus(load(centre2),load(centre1)),load(position)));
                    physicsNode->addAccelerationAtAbsolutePosition(at,opposite);
                } else {
                    if (force<*g_forceRegLimit && m_template->m_horizontalDampAngle>0) {
                        const Vec3& speed3=physicsNode->getPositionalSpeed();
                        const Vec3 horizontal{speed3.x,0,speed3.z};
                        const float maximum=m_template->m_dampHorizontalVel;
                        const Real speed=root(squaredXYZ(load(horizontal)));
                        if (greater(wide(maximum),speed)) {
                            if (greater(speed,wide(0.01f))) {
                                const Vector direction=times(load(horizontal),div(wide(1),speed));
                                stored(direction);
                                const Real factor=wide(m_template->m_dampHorizontalVelFactor);
                                Real damping=mul(factor,speed);
                                const Real half=mul(wide(maximum),wide(0.5f));
                                if (greater(speed,half)) damping=sub(damping,mul(sub(speed,half),add(factor,factor)));
                                const Vec3 acceleration=stored(times(direction,damping));
                                physicsNode->addAccelerationAtAbsolutePosition(position,acceleration);
                            }
                            const float limit=store(mul(wide(0.017453292f),wide(m_template->m_horizontalDampAngle)));
                            const float up=store(clampUnit(wide(physicsNode->getAbsoluteTransformation().m[5])));
                            const Real angle=libAcosf(up); // ELF calls 082A2142
                            if (greater(wide(limit),angle)) {
                                const float phaseInput=store(mul(div(div(wide(1.5707964f),wide(limit)),wide(m_template->m_horizontalDampAngleFactor)),angle));
                                const float phase=::fmodf(phaseInput,6.2831855f);
                                forward.x=store(mul(libSinf(phase),wide(forward.x))); // ELF calls 082A219C
                                forward.z=store(mul(libSinf(phase),wide(forward.z))); // ELF calls 082A21AA
                            }
                        }
                    }
                    const Vec3 acceleration=stored(times(load(forward),wide(force)));
                    physicsNode->addAccelerationAtAbsolutePosition(position,acceleration);
                    if (m_input>FLT_EPSILON) {
                        forward.y=0;
                        const Real extra=mul(sub(wide(m_template->getHorizontalSpeedMagnifier()),wide(1)),wide(force));
                        const Vec3 acceleration=stored(times(load(forward),extra));
                        physicsNode->addAccelerationAtRelativePosition(Vec3::getZero(),acceleration);
                    }
                }
            } else {
                const Mat4& t=getAbsoluteTransformation();
                Vec3 forward{t.m[8],t.m[9],t.m[10]};
                const float density=store(getAirDensity(position.y));
                const Real projection=dot(load(forward),load(physicsNode->getPositionalSpeed()));
                const Real liveScalar=engine_arithmetic::propellerScalar(m_input,density,projection,m_template->m_noPropellerEffectAtSpeed);
                const float scalar=store(liveScalar);
                feedbackLoop(stored(times(load(forward),liveScalar)),forward);
                const Mat4& updated=getAbsoluteTransformation();
                forward={updated.m[8],updated.m[9],updated.m[10]};
                const Real amount=mul(bf2x87::engineRegister(getCurrentRatio()),wide(scalar));
                Vec3 acceleration=stored(times(load(forward),amount));
                IPlayerControlObject* const pco=findParentPlayerControlObject(this);
                if (pco && pco->getIsSprinting()) acceleration=stored(times(load(acceleration),wide(pco->getSprintFactor())));
                if (output<1) acceleration=stored(times(load(acceleration),wide(output)));
                physicsNode->addAccelerationAtAbsolutePosition(position,acceleration);
            }
        }
    }
    if (m_template->getEngineType()==2 || m_template->getEngineType()==9) {
        IPlayerControlObject* const pco=findParentPlayerControlObject(this);
        if (!pco || !pco->getIsSprinting()) return;
        IPhysicsNode* const node=static_cast<IPhysicsNode*>(L::physicsNode(getRootParent(this)));
        if (!node) return;
        const Mat4& t=getAbsoluteTransformation();
        Vec3 force{t.m[8],t.m[9],t.m[10]};
        float dampen=0;
        switch (m_gear) {
            case 1: dampen=m_template->m_sprintGear1Dampen; break;
            case 2: dampen=m_template->m_sprintGear2Dampen; break;
            case 3: dampen=m_template->m_sprintGear3Dampen; break;
            case 4: dampen=m_template->m_sprintGear4Dampen; break;
            case 5: dampen=m_template->m_sprintGear5Dampen; break;
        }
        force=stored(times(load(force),dampen>0 ? div(wide(12),wide(dampen)) : wide(0)));
        force=stored(times(load(force),wide(pco->getSprintFactor())));
        if (m_gear==m_template->m_numberOfGears) force=stored(times(load(force),sub(wide(1),clampUnit(wide(m_input)))));
        float modifier=1;
        ICollisionMesh* const mesh=static_cast<ICollisionMesh*>(L::collisionMesh(getRootParent(this)));
        if (mesh && mesh->hasLod(1)) {
            const LocalBoundingBox* const box=mesh->getBoundingBox(1);
            const bool terrain=m_template->getEngineType()==2;
            const Vec3& z=getAbsolutePosition();
            const Vec3& x=getAbsolutePosition();
            IHeightmapCluster* const heights=static_cast<IHeightmapCluster*>(heightmapCluster);
            const float surface=terrain ? store(heights->getHeightInWorldCoords(x.x,z.z)) : heights->getWaterLevelInWorldCoords(x.x,z.z);
            const Vec3& position=getRootParent(this)->getAbsolutePosition();
            if (greater(sub(add(wide(box->m_min.y),wide(position.y)),wide(0.25f)),wide(surface)))
                modifier=m_template->m_dampenSprintRotationalForceInAirMod;
        }
        node->addPositionalAccelerationToRootParent(force);
        const Vec3 rotation=stored(times(load(force),wide(modifier)));
        node->addRotationalAccelerationAtAbsolutePosition(getAbsolutePosition(),rotation);
    }
