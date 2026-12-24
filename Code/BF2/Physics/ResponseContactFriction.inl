// [INFERRED] Source fragment of ResponsePhysics.cpp, not a separate retail TU.
// ELF 0836C3D0..0836E14F; included only in the native dedicated body.
    using namespace response_arithmetic;
    typedef object_detail::LayoutAccess L;
    static float lat_lim=1;
    if (!m_enabled || L::objectTemplate(m_object)->getClassID()!=CID_SpringTemplate) return;
    EngineBase* const engine=static_cast<EngineBase*>(static_cast<Spring*>(m_object)->getEngine());
    if (engine && (engine->getEngineType()&0x80)!=0) { addFrictionNew(node); return; }
    Vec3 force{0,0,0},relative{0,0,0};
    if ((getPermanentGrip()&0x80)!=0) return;
    if (!m_contactCount || !getPermanentGrip()) { m_grip=1; return; }
    IPhysicsNode* const rootNode=node->getRootNode();
    getRootResponse();
    Vec3 speed=m_averageSpeed;
    // [CHOSEN, not recovered] docs/retail-fixes.md: A vehicle keeps its place on a slope. Retail takes the plain gravity.
    const Real speedY=add(wide(slopePull(static_cast<IPhysicsSystem*>(basicPhysicsSystem)->getGravity(),rootNode->getGravityModifier())),wide(speed.y));
    speed.y=store(speedY);
    const Vec3 normalPart=stored(vehicle_friction_arithmetic::project({wide(speed.x),speedY,wide(speed.z)},load(m_averageNormal)));
    const Vec3 tangent=stored(difference(speed,normalPart));
    IObject* const parent=L::parent(m_object);
    const Mat4& transform=parent ? parent->getAbsoluteTransformation() : m_object->getAbsoluteTransformation();
    const Vec3 forward{transform.m[8],transform.m[9],transform.m[10]};
    if (m_averageResistance>0) {
        const Vec3 drag=stored(times(load(tangent),-wide(m_averageResistance)));
        rootNode->addAccelerationAtRelativePosition(Vec3::getZero(),drag);
    }
    float drive=0;
    const unsigned char grip=m_grip;
    bool haveForce=true;
    if ((grip&8)!=0) {
        if (!engine) haveForce=false;
        else if ((engine->getEngineType()&0x40)!=0) {
            const float spin=static_cast<PhysicsSpring*>(L::physicsNode(m_object))->m_wheelSpin;
            Vec3 np=stored(vehicle_friction_arithmetic::project(load(forward),load(m_averageNormal)));
            for (float* p : {&np.x,&np.y,&np.z}) if (std::fabs(*p)<0.001f) *p=0;
            stored(difference(forward,np)); // ELF 0836C7A2..0836C7BE copies before snapping.
            Vec3 dir=snappedDifference(forward,np);
            normalize(dir);
            force=stored(times(load(dir),wide(spin)));
            const Real slope=vehicle_friction_arithmetic::clampSlope(
                greaterEqual(wide(spin),wide(0)) ? wide(dir.y) : -wide(dir.y));
            const Real reduction=sub(wide(1),mul(slope,wide(s_uphillDriveReduction)));
            force=stored(times(load(force),reduction));
            relative=stored(difference(force,tangent));
            const Real slip=sub(wide(spin),dot(load(dir),load(tangent)));
            drive=vehicle_friction_arithmetic::drive(slip,spin,dir.y,s_slopeDriveGain);
        } else {
            const float numerator=store(mul(wide(3.5f),wide(engine->m_template->m_differential)));
            const float ratio=store(div(wide(numerator),bf2x87::engineRegister(engine->getGearRatio(engine->m_gear))));
            const Real rpm=mul(engine->getCurrentDifferentialRPM(node->getRelativePosition().x),wide(ratio));
            if (engine->m_byte1DC!=true) {
                const Real k=sub(wide(1),mul(wide(engine->m_soundInput),wide(0.5f)));
                const Vector powered=times(load(forward),rpm);
                stored(powered); // ELF 0836D77D..0836D797 copies before the throttle factor.
                force=stored(times(powered,k));
            }
            const Vec3 alongForward=stored(vehicle_friction_arithmetic::project(load(tangent),load(forward)));
            const Vec3 np=vehicle_friction_arithmetic::trackNormalPart(force,alongForward,engine->m_soundInput,m_averageNormal);
            const Vector liveForce=difference(force,np);
            force=stored(liveForce);
            relative=stored(minus(liveForce,load(tangent)));
            static_cast<PhysicsSpring*>(L::physicsNode(m_object))->m_wheelSpin=store(dot(liveForce,load(forward)));
            if (!static_cast<const SpringTemplate*>(L::objectTemplate(m_object))->m_rotateUV) {
                const float degrees=store(mul(wide(57.295776f),wide(static_cast<PhysicsSpring*>(node)->m_wheelAngle)));
                IObject* const object=m_object;
                const Mat4& base=L::parent(object) ? object->getRelativeTransformation() : object->getAbsoluteTransformation();
                Mat4 turned=base;
                if (std::fabs(degrees)>FLT_EPSILON) {
                    Mat4 rotation=Mat4::getIdentity();
                    setRotateAboutLine(rotation,degrees,*reinterpret_cast<const Vec3*>(&turned.m[0]));
                    const Mat4 copy(turned);
                    turned.rotMult(copy,rotation);
                }
                if (L::parent(object)) object->setRelativeTransformation(turned);
                else object->setAbsoluteTransformation(turned);
            }
        }
    } else if ((grip&4)!=0) {
        const Mat4& first=node->getAbsoluteTransformation();
        const Vec3 right{first.m[0],first.m[1],first.m[2]};
        const Vec3 np=stored(vehicle_friction_arithmetic::project(load(right),load(m_averageNormal)));
        const Mat4& second=node->getAbsoluteTransformation();
        const Vec3 part=vehicle_friction_arithmetic::lateralPart(tangent,{second.m[0],second.m[1],second.m[2]},np);
        relative={-part.x,-part.y,-part.z};
        force=stored(difference(tangent,part));
        if (L::objectTemplate(getObject())->getClassID()==CID_SpringTemplate)
            static_cast<PhysicsSpring*>(node)->m_wheelSpin=store(dot(load(forward),load(force)));
    } else relative=stored(minus({wide(0),wide(0),wide(0)},load(tangent)));

    if (haveForce && engine && (engine->getEngineType()&0x40)!=0) {
        const float along=store(dot(load(relative),load(forward)));
        if (std::fabs(along)>lat_lim) {
            const Vector right{wide(transform.m[0]),wide(transform.m[1]),wide(transform.m[2])};
            const Vec3 side=stored(vehicle_friction_arithmetic::project(load(relative),right,false));
            const Real gain=sub(wide(s_lateralAmplification),wide(1));
            const Vector amplified=times(load(side),gain);
            stored(amplified); // ELF 0836CB88..0836CBB4 copies before the additions.
            relative=stored(plus(load(relative),amplified));
        }
    }
    Vec3 out;
    // [CHOSEN, not recovered] docs/retail-fixes.md: A vehicle keeps its place on a slope.
    const Real holds=wide(slopeHold(static_cast<IPhysicsSystem*>(basicPhysicsSystem)->getGravity(),rootNode->getGravityModifier(),m_averageNormal.y));
    if (engine && (engine->getEngineType()&0x40)!=0) {
        Vector live=times(load(relative),wide(s_frictionForceScale));
        out=stored(live);
        const auto snap=[](Real value) { return less(bf2x87::abs(value),wide(0.001f)) ? wide(0) : value; };
        live={wide(store(snap(live.x))),snap(live.y),snap(live.z)};
        out=stored(live);
        const Vec3 original=out;
        const Real power=contactNormalPower(m_averageNormal.y,s_normalPowerExtra);
        const auto limit=[&](float factor) {
            return add(mul(mul(mul(wide(factor),wide(m_averageFriction)),wide(s_carFrictionScale)),power),holds);
        };
        if ((m_grip&0x40)!=0) {
            if (clipContactFriction(out,live,limit(s_grippingFrictionFactor))) {
                m_grip=static_cast<unsigned char>(m_grip&~0x40u);
                vehicle_friction_arithmetic::slidingAfterGrip(out,original,limit(s_slidingFrictionFactor));
            }
        } else if (!clipContactFriction(out,live,limit(s_slidingFrictionFactor))) m_grip=static_cast<unsigned char>(m_grip|0x40u);
    } else {
        const Real ny=wide(m_averageNormal.y);
        const Real gripping=add(mul(div(mul(mul(wide(m_averageFriction),wide(2.25f)),wide(9.8199997f)),wide(30)),ny),holds);
        const Real sliding=add(mul(ny,div(mul(wide(9.8199997f),mul(wide(m_averageFriction),wide(1.5f))),wide(30))),holds);
        out=relative;
        if ((m_grip&0x40)==0) {
            if (!clipContactFriction(out,load(out),sliding)) m_grip=static_cast<unsigned char>(m_grip|0x40u);
        } else if (clipContactFriction(out,load(out),gripping)) {
            m_grip=static_cast<unsigned char>(m_grip&~0x40u);
            clipContactFriction(out,load(out),sliding);
        }
    }
    if (engine) {
        if ((engine->getEngineType()&0x40)!=0) {
            const Real feedback=mul(wide(drive),wide(engine->m_soundInput));
            store(feedback);
            engine->m_dword1EC=store(add(feedback,wide(engine->m_dword1EC)));
            engine->m_dword1F0=increment(engine->m_dword1F0);
        } else {
            if (s_projectTrackForce) out=stored(vehicle_friction_arithmetic::project(load(out),load(forward)));
            Engine* const tracked=static_cast<Engine*>(engine);
            tracked->feedbackLoop(out,forward);
            tracked->m_dword210=store(add(wide(tracked->m_dword210),wide(m_averageFriction)));
            tracked->m_dword214=increment(tracked->m_dword214);
            tracked->setTrackHasContact(getObject()->getRelativePosition().x);
        }
    }
    const Vec3 impulse=stored(times(load(out),wide(30)));
    const Vec3& at=node->getAbsolutePosition();
    const Vec3 where=stored(plus(load(m_averagePosition),load(at)));
    rootNode->addFrictionAtAbsolutePosition(where,impulse);
    if (greater(squaredXYZ(load(m_averageSpeed)),wide(0.1f)) && rootNode->getSleepiness()>=0) rootNode->setIsAwake();
    m_contactCount=0;
    m_averageNormal={0,0,0}; m_averageSpeed={0,0,0}; m_averagePosition={0,0,0};
