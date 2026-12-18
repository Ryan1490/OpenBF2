# Vehicle Critical Damage Implementation Plan

> Executed natively in one session (Ryan's standing rule: plans run directly in the session).

**Goal:** server-owned functional damage with critical hits on parts, simple sounds and switches.

**Architecture:** `FunctionalDamage.h` holds the rules, `FunctionalNet.h` the wire format (both
engine-free and tested). `FunctionalRuntime.inl` runs the rules on the server and applies received
states on clients. `OpenBF2Channel` carries the messages.

**Tech Stack:** C++14, MSVC x64, CMake/Ninja; Linux dedicated through the existing `#if` branches.

**Spec:** `docs/superpowers/specs/2026-12-18-vehicle-critical-damage-design.md`

## Global Constraints

- Nothing written = retail behaviour; no `Error`; no object assumed present.
- `[CHOSEN, not recovered]` and `Ryan1490/OpenBF2#4` on every addition; no EA or AIX file in the repository.
- Short insertions in files the bot session also edits (`WeaponObject.cpp`, `GenericFireArm.cpp`,
  `GameLogicExplosion.cpp`, `GameClient.cpp`, `GameServer.cpp`).
- Port 16567 is reserved.

## Review Focus

- A malformed or foreign network payload changes nothing (test: `functional_net`).
- A network id reused by another vehicle does not inherit the old state (test: model hash).
- A part broken by a hit and then self repaired restarts an engine whose health is below
  `damageEngineRestartHealth` (test: `functional_damage`).
- A `.tweak` run twice does not double parts, sounds or hit filters (test: `addPart` resets).
- Very large burst windows do not grow memory without bound (test: window cap).

## Tasks

- [x] **1. Rules.** `FunctionalDamage.h`: `Part`, `PartState`, `Runtime::hit/mend/advance`,
  `rampUp(elapsed, delay, ramp)`. Tests first in `Code/Tests/functional_damage.cpp`: hit threshold and
  chance, burst window and expiry, self repair against mandatory repair, each switch, restart after a part failure.
- [x] **2. Wire format.** `FunctionalNet.h`: `State`, `encode`, `decode`, `modelHash`. Test
  `Code/Tests/functional_net.cpp`: round trip, every truncated or altered header refused, stage/factor consistency.
- [x] **3. Channel and runtime.** Port `OpenBF2Channel`; server publishes, client applies, pending
  states wait for their object; full state after a hello; reset on disconnect.
- [x] **4. Tank.** Stop sequence, power delay and ramp, first alert, 2D interior alerts, `damageSound`,
  Linux rotor and propeller branches, one log line per refused value.
- [x] **5. Critical hits.** Impact scope in both collision paths and the explosion queue; weapon refusal
  in `GenericFireArm`; part repair through `heal`.
- [x] **6. Bots.** `WeaponObject::getAmmo`, partial mobility, Linux bridge.
- [ ] **7. Proof.** Tests, client and dedicated builds, syntax list, documentation.
