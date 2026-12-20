# Control authority and safety contract

**Revision:** 2026-12-20  
**Scope:** Android requests, STM32 authority, STOP, DISARM, E-STOP, relay permit and session loss

## 1. Authority

Android is an operator/perception/observation host. It may submit bounded requests and timestamped observations. STM32 is authoritative for local command acceptance, motion state, leases, watchdogs, feedback checks, actuator outputs and local stop behavior.

A valid CZAR transport frame or ACK is not proof that an application command was accepted. An application ACCEPTED response is not proof that motion began or stopped physically.

## 2. Distinct states and actions

- **STOP:** controlled stop request for the relevant motion or working actuator. STOP does not inherently mean DISARM or E-STOP.
- **DISARM:** revoke motion authority and apply the product's power-permit policy. The local stop sequence remains responsible for controlled deceleration/coast and stop confirmation.

A P0 STOP while ARMED preserves the existing ARM authority and dispatcher readiness. The controller enters STOPPING, then STOPPED only after feedback-qualified completion; a new bounded motion command is required to move again. STOP while disarmed ends in SAFE_STANDBY. DISARM, session rollover, watchdog expiry and FAULT revoke authority through their separate paths.
- **E-STOP:** safety-triggered emergency isolation of the relevant power section with latched safety semantics. It is not an ordinary STOP command or a software alias for DISARM.

These terms must remain distinct in firmware, protocol, UI, logs and tests.

## 3. Priority and lease rules

- P0 STOP is accepted independently of dispatcher motion readiness and cancels queued motion/lease state.
- HEARTBEAT refreshes link-watchdog freshness only. It does not extend the active motion-command lease.
- Motion commands are bounded by command validity and configured velocity limits.
- On link watchdog expiry or command-lease expiry, STM32 initiates the local stop sequence.
- No automatic ARM or motion restoration follows USB reconnect, MCU reset, E-STOP, watchdog expiry or FAULT. STOP does not auto-resume motion; when it completes while still ARMED, only a new explicit motion command may start movement.

## 4. ARM and relay-permit boundary

ARM is an explicit bench operator request. STM32 checks controller initialization/configuration, session-change state, feedback callback validity, software platform readiness, interlock predicate, fault flags, stopped feedback (except the explicitly configured initial zero-output bench exception) and link watchdog.

The initial zero-output bench exception is one-shot, not a reusable stopped-feedback bypass. It is consumed by the first accepted ARM, a local STOP sequence, DISARM or any session rollover. It cannot be reused after a stop cycle or reconnect/session change.

When ARM is accepted, the current firmware invokes the relay-permit policy, which requests PC1 through RobotEstopRelay_RequestPermit(). PC1 is a logic request, not relay-contact feedback. DISARM and FAULT use their defined relay policy paths.

The current adapter's interlocks_ok is software-derived from drive attachment/start state and absence of adapter/traction output faults. The firmware relay-enable callback currently supplies constant true arguments to RobotEstopRelay_RequestPermit(1,1). The inspected code does not establish a physical E-STOP/contact feedback chain in this callback. Do not describe this software predicate as verified physical interlock status.
The board's PC13 LOCAL_ARM_BTN is assigned as a GPIO input in the hardware map, but the inspected application runtime has no PC13 sampling/debounce/ARM state-machine path. Android BENCH_CONTROL is the implemented bench ARM/DISARM interface; PC13 must not be presented as an implemented local ARM path.

The physical normally-closed E-STOP path is independent of Android command handling and firmware control. The exact physical contact/load behavior and any complementary feedback must be verified against the actual relay/module and wiring. PC1 HIGH must never be treated as proof that the relay contact changed state or that MAINBOARD power is present/absent.

## 5. Stop confirmation

The current vacuum adapter derives its software stopped indication from per-wheel output history and encoder quiet qualification. If a wheel has never had output applied, the adapter treats that wheel as initially stopped for the bench zero-output state. After output has been applied, quiet qualification requires the adapter's configured no-pulse interval while coast is confirmed.

This is not independent rotor sensing. A single-channel encoder can miss motion, and encoder quiet alone is not a certified or redundant stop channel. Loss of a usable snapshot must not be converted to a valid zero-speed result.

## 6. Product profiles

The vacuum/test platform and mower use different event responses and power architecture. Follow [system and product profile boundaries](SYSTEM_BOUNDARIES_AND_PRODUCT_PROFILES_2026-12-20.md) and the [owner decision record](../docs/decisions/PRODUCT_SAFETY_POLICY_DECISIONS_2026-12-19.md). Do not import mower E-STOP policy into the indoor test rig without the explicit product-profile decision, or export the test-rig relay implementation as mower safety architecture.

## 7. Open safety gates

Before claiming the safety system is commissioned, evidence is required for:
- physical NC E-STOP interruption under the actual battery/load path;
- relay module activation and de-energized behavior at real supply conditions;
- any intended NO/NC complementary feedback and its guarantees from the actual relay datasheet;
- independent interlock sensing and its electrical polarity/failure behavior;
- relay contact/load rating, backfeed and power-domain behavior;
- encoder-derived stop qualifier versus independent physical measurement;
- actual stop time/distance and failure-to-stop response;
- recovery/reset/re-arm behavior after E-STOP and latched faults.

No thresholds or reset policy are invented here. Where no implementation/evidence exists, status is UNVERIFIED or UNDEFINED, not PASS.
