// [INFERRED] Arithmetic fragment of ResponsePhysics.cpp, not a separate retail TU.
// ELF 0x0836B4A0..0x0836C3CC. Included inside the native dedicated method.
    using namespace response_arithmetic;
    typedef object_detail::LayoutAccess L;

    Vec3 force;
    force.x = force.y = force.z = 0.0f;
    Vec3 relative;
    relative.x = relative.y = relative.z = 0.0f;

    IPhysicsNode* const rootNode = node->getRootNode();                   // +0x150
    getRootResponse();                                                    // dead, as shipped
    PhysicsSpring* const wheel = static_cast<PhysicsSpring*>(L::physicsNode(m_object));   // +0x44

    Vec3 speed = m_averageSpeed;
    // [CHOSEN, not recovered] docs/retail-fixes.md: A vehicle keeps its place on a slope. Retail takes the plain gravity.
    const Real speedY=add(wide(slopePull(static_cast<IPhysicsSystem*>(basicPhysicsSystem)->getGravity(),rootNode->getGravityModifier())),wide(speed.y));
    speed.y=store(speedY);
    const Vec3 normalPart=stored(projectOn({wide(speed.x),speedY,wide(speed.z)},load(m_averageNormal)));
    Vec3 tangent;
    tangent.x = speed.x - normalPart.x;
    tangent.y = speed.y - normalPart.y;
    tangent.z = speed.z - normalPart.z;

    IObject* const parent = L::parent(m_object);
    const Mat4& transform = parent ? parent->getAbsoluteTransformation()
                                   : m_object->getAbsoluteTransformation();
    const Vec3& forward = *reinterpret_cast<const Vec3*>(&transform.m[8]);
    const Vec3& right   = *reinterpret_cast<const Vec3*>(&transform.m[0]);
    float forwardSpeed=store(mul(wide(forward.x),wide(tangent.x)));
    forwardSpeed=store(add(mul(wide(forward.y),wide(tangent.y)),wide(forwardSpeed)));
    forwardSpeed=store(add(mul(wide(forward.z),wide(tangent.z)),wide(forwardSpeed)));

    Vec3 friction;
    friction.x = friction.y = friction.z = 0.0f;
    float longForce = 0.0f;
    float latForce = 0.0f;
    EngineBase* const engine =
        static_cast<EngineBase*>(static_cast<Spring*>(m_object)->getEngine());   // +0x180, not null-tested
    // [CHOSEN, not recovered] Native return carriers for the exact shipped engine
    // classes. Unknown overrides keep their virtual float API; no vtable slots change.
    const auto gearRatio=[&](int gear) -> Real {
        if (typeid(*engine)!=typeid(CarEngine)) return wide(engine->getGearRatio(gear));
        if ((static_cast<unsigned>(engine->m_template->getEngineType())&0x80u)==0)
            return wide(engine_arithmetic::fixedGearRatio(gear));
        const EngineTemplate* t=engine->m_template;
        const Real ratio=engine_arithmetic::gearCurve(gear ? gear : 1,t->m_numberOfGears,t->m_distributionB.m_samples);
        return gear ? ratio : mul(ratio,wide(1.2f));
    };
    const auto currentTorque=[&]() -> Real {
        if (typeid(*engine)==typeid(CarEngine)) {
            if ((static_cast<unsigned>(engine->m_template->getEngineType())&0x80u)==0)
                return wideQuiet(engine->m_template->m_torque);
            const EngineTemplate* t=engine->m_template;
            const float factor=engine_arithmetic::carTorqueFactor(engine->m_gear,engine->m_rotationInput.z,
                t->m_newCar2UseClutchedTorque,engine->m_soundInput);
            return mul(engine_arithmetic::torqueCurve(engine->m_input,t->m_distributionA.m_samples,t->m_torque),wide(factor));
        }
        if (typeid(*engine)==typeid(Engine)) {
            const EngineTemplate* t=engine->m_template;
            return engine_arithmetic::torqueCurve(engine->m_input,t->m_distributionA.m_samples,t->m_torque);
        }
        return wide(engine->getCurrentTorque());
    };
    const unsigned char grip = m_grip;

    if ((grip & 8) != 0)
    {
        Vec3 dir = forward;
        Vec3 np=stored(projectOn(load(forward),load(m_averageNormal)));
        if (fabsf(np.x) < 0.001f) np.x = 0.0f;
        if (fabsf(np.y) < 0.001f) np.y = 0.0f;
        if (fabsf(np.z) < 0.001f) np.z = 0.0f;
        dir=snappedDifference(dir,np);
        normalize(dir);

        const float massTerm=store(mul(wide(rootNode->getMass()),wide(0.25f)));
        const float ratio=store(gearRatio(engine->m_gear));
        const float driveFactor=store(mul(mul(wide(3.5f),wide(engine->m_template->m_differential)),wide(ratio)));
        const float driveTorque=store(mul(mul(currentTorque(),wide(driveFactor)),wide(0.5f)));
        const float spin = wheel->m_wheelSpin;                            // +0x250
        float slopeMod = engine->m_template->m_newCar2SlopeTorqueMod;
        if (engine->m_gear == 1)
            slopeMod=store(mul(wide(slopeMod),wide(s_firstGearSlopeTorqueMod)));
        const float radius = wheel->getWheelRadius();
        const float slopeTorque=store(mul(slopeTorqueExtended(m_averageNormal,forward,radius,massTerm,
            wide(static_cast<IPhysicsSystem*>(basicPhysicsSystem)->getGravity())),wide(slopeMod)));
        const float torque=store(add(wide(driveTorque),wide(slopeTorque)));
        const EngineTemplate* const engineTemplate=engine->m_template;
        float resist = engineTemplate->m_newCar2FrictionTorque;
        if (engine->m_rotationInput.z == 0.0f)                            // +0x160 - no throttle
            resist=store(add(wide(resist),wide(engineTemplate->m_newCar2EngineBrakeTorque)));
        if (engine->m_byte1DC)                                            // +0x1DC - braking
            resist=store(add(wide(resist),wide(engineTemplate->m_newCar2BrakeTorque)));
        const float inertia = engineTemplate->m_newCar2WheelInertia + engineTemplate->m_newCar2WheelInertia;   // +0x62C

        const Real spin1=wheelSpeedExtended(spin,wide(torque),resist,inertia,0.033333335f);
        const Vec3 w=stored(times(load(dir),spin1));
        const float radius2 = wheel->getWheelRadius();
        const Vector liveForce=times(load(w),wide(radius2));
        force=stored(liveForce);
        relative=stored(minus(liveForce,load(tangent)));
        computeFriction(&friction, &longForce, &latForce, engine->m_template, relative, forwardSpeed,
                        forward, right, true);
        const Vector liveFriction=times(load(friction),wide(engine->m_template->m_newCar2FrictionMod));
        friction=stored(liveFriction);
        const float feedback=store(mul(mul(mul(-wide(engine->m_template->m_newCar2EngineFeedbackMod),
            dot(liveFriction,load(forward))),wide(30)),wide(massTerm)));
        const float feedbackTorque=store(add(mul(wide(wheel->getWheelRadius()),wide(feedback)),wide(slopeTorque)));
        const float torque2=store(add(wide(driveTorque),wide(feedbackTorque)));
        const float spin2=store(wheelSpeedExtended(spin,wide(torque2),resist,inertia,0.033333335f));

        const Real gearRatio2=gearRatio(engine->m_gear);
        const EngineTemplate* const rpmTemplate=engine->m_template;
        const Real rpmFactor=mul(mul(mul(wide(3.5f),wide(rpmTemplate->m_differential)),gearRatio2),wide(9.5492964f));
        const Real maxSpin=div(wide(rpmTemplate->m_newCar2MaxRpm),rpmFactor);
        float sign = 1.0f;
        if (!greater(wide(spin2),wide(0)))
        {
            sign = -1.0f;
            if (!less(wide(spin2),wide(0)))
                sign = 0.0f;
        }
        const Real magnitude=greater(wide(fabsf(spin2)),maxSpin) ? maxSpin : wide(fabsf(spin2));
        Real kept=mul(wide(sign),magnitude);
        Real rpm=mul(rpmFactor,kept);
        const bool agrees=engine->m_gear<=0 ? !greater(rpm,wide(0)) : !less(rpm,wide(0));
        if (!agrees)
        {
            rpm=wide(0);
            kept=wide(0);
        }
        wheel->m_wheelSpin=store(kept);
        engine->m_dword1EC=store(add(rpm,wide(engine->m_dword1EC)));
        engine->m_dword1F0=increment(engine->m_dword1F0);
    }
    else
    {
        bool lateralArm = true;
        if ((grip & 4) == 0)
        {
            if ((getPermanentGrip() & 0x80) == 0)
            {
                lateralArm = false;
                relative.x = 0.0f - tangent.x;
                relative.y = 0.0f - tangent.y;
                relative.z = 0.0f - tangent.z;
                computeFriction(&friction, &longForce, &latForce, engine->m_template, relative,
                                forwardSpeed, forward, right, false);
            }
        }
        if (lateralArm)
        {
            const Mat4& nodeTransform = node->getAbsoluteTransformation();   // +0x3C
            Vec3 nodeRight;
            nodeRight.x = nodeTransform.m[0];
            nodeRight.y = nodeTransform.m[1];
            nodeRight.z = nodeTransform.m[2];
            const Vec3 np=stored(projectOn(load(nodeRight),load(m_averageNormal)));
            const Mat4& nodeTransform2 = node->getAbsoluteTransformation();
            const Vector lateral=minus({wide(nodeTransform2.m[0]),wide(nodeTransform2.m[1]),wide(nodeTransform2.m[2])},load(np));
            const Vec3 lateralPart=stored(projectOn(load(tangent),lateral));
            relative.x = -lateralPart.x;
            relative.y = -lateralPart.y;
            relative.z = -lateralPart.z;
            force.x = tangent.x - lateralPart.x;
            force.y = tangent.y - lateralPart.y;
            force.z = tangent.z - lateralPart.z;
            if (L::objectTemplate(getObject())->getClassID() == CID_SpringTemplate)
            {
                const float along=store(dot(load(forward),load(force)));
                static_cast<PhysicsSpring*>(node)->m_wheelSpin=store(div(wide(along),wide(wheel->getWheelRadius())));
            }
            if ((m_grip & 4) != 0)
                computeFriction(&friction, &longForce, &latForce, engine->m_template, relative,
                                forwardSpeed, forward, right, false);
        }
    }

    if ((m_grip & 0x80) == 0)
    {
        Vec3 impulse;
        impulse.x = friction.x * 30.0f;
        impulse.y = friction.y * 30.0f;
        impulse.z = 30.0f * friction.z;
        const Vec3& at = node->getAbsolutePosition();                     // +0x48
        Vec3 where;
        where.x = m_averagePosition.x + at.x;
        where.y = m_averagePosition.y + at.y;
        where.z = m_averagePosition.z + at.z;
        rootNode->addFrictionAtAbsolutePosition(where, impulse);          // +0x98
    }
    if (greater(squaredXYZ(load(m_averageSpeed)),wide(0.1f))
        && rootNode->getSleepiness() >= 0)
        rootNode->setIsAwake();
    m_contactCount = 0;
    m_averageNormal.x = m_averageNormal.y = m_averageNormal.z = 0.0f;
    m_averageSpeed.x = m_averageSpeed.y = m_averageSpeed.z = 0.0f;
    m_averagePosition.x = m_averagePosition.y = m_averagePosition.z = 0.0f;
