# Product safety policy decisions — 2026-12-19

## Purpose and status

This note records owner-provided product and hardware decisions for the shared robot-motion project. It is a design-decision record, **not** an AS-BUILT description and not evidence that the policy is implemented or hardware-validated.

The current audit branch is `audit/traction-as-built-2026-12-19`. The source branch remains `work/traction-bringup-contract-2026-12-18`.

## 1. Product variants and test-platform role

Two product profiles are required:

- **Vacuum/test platform**: an indoor platform used to validate control logic, ARM/DISARM, STOP/E-STOP event handling, motion behavior, communication and safety-policy decisions before mower integration.
- **Mower**: the target product with its own actuator and safety requirements.

The vacuum platform is intentionally a practical logic-test rig. Its hardware is not intended to represent a mower-grade certified safety architecture. Do not assess it as though it were a finished outdoor mower or require a safety-relay/module architecture merely to validate software policy indoors.

Keep the common control/software core shared. Product-specific event responses belong in explicit product profiles/policy, not duplicated implementations.

## 2. Actual actuator hardware distinction

This distinction is mandatory and must not be blurred:

- **Current vacuum/test platform traction motors are brushed DC motors driven by L298N. They are not BLDC.**
- **BLDC motors belong to the planned mower configuration**: BLDC wheel motors and a BLDC blade motor.
- The vacuum/test platform's working actuator discussed in the current policy is the main brush.
- The mower's working actuator discussed in the current policy is the blade.

Any future current-sensing design or driver interface must be described separately for these two hardware configurations.

## 3. Current measurement

- The currently fitted INA226 and 0.1 ohm shunt are used only for current observation/visualization on the test platform.
- INA226 is **not** the intended fast protection path and must not be described as the primary overcurrent safety mechanism.
- The project owner selected INA226 for visibility because precision shunts/resistors and ceramic components intended for the other implementation were not available at the time.
- The intended mower implementation is based on the STM32F405 fast ADC capability and shunt current sensing for each BLDC wheel motor and the BLDC blade motor.
- Existing BLDC controller modules may provide shunt-derived current signals that could be connected to the STM32 ADC inputs. The exact electrical interface, scaling, reference, bandwidth, filtering and protection compatibility must be verified against the actual module documentation and circuit before connection. This is a future integration item, not a confirmed wiring fact.
- No current trip thresholds are set in this note. Thresholds and timing require measured normal/startup/load/blockage behavior for the relevant actuator and driver.

## 4. Control-state terminology

Keep these three concepts separate in contracts, code, UI and tests:

- **STOP**: controlled stop request for the relevant motion/working actuator. STOP is not synonymous with DISARM or E-STOP.
- **DISARM**: revoke the permission to operate. The PC1 relay-permit request belongs to this authorization/power-enable policy and must be considered together with the active product profile.
- **E-STOP**: safety-triggered emergency power-cut event for the relevant power section, with a latched safety state. Do not silently implement E-STOP as an ordinary STOP command.

Exact reset/re-arm conditions and sequencing must be specified in the product safety contract before implementation. This note does not invent them.

## 5. Owner-defined safety-event responses

| Event | Vacuum/test platform | Mower |
|---|---|---|
| Z-axis lift / raised working head | Stop the working section and safely cut power to the relevant power section | Stop the blade and safely cut power to the relevant power section |
| Working actuator blockage / overcurrent | Apply current protection to the main brush using its own measured channel and policy | Apply current protection to the blade using its own measured channel and policy |
| Side tilt | Controlled STOP | E-STOP / DISARM policy |

Notes:
- The Z-axis lift response applies to both product variants.
- Side-tilt response is intentionally different between variants.
- No numerical current thresholds, debounce times, retry counts or reset conditions are established here.
- The detailed relationship between a Z-lift event, E-STOP latching and subsequent reset must be made explicit in the safety contract. The owner has specified safe power cutoff in both variants; do not infer unspecified reset behavior.

## 6. Relay test hardware and feedback

- The present relay is part of the indoor logic-test platform. Its role is to exercise the software power-permit/DISARM behavior, not to claim mower-grade safety certification.
- The owner intends to use the relay's NO and NC contacts as complementary state feedback: if a mechanically linked contact mechanism is prevented from changing state by a stuck/welded contact, the complementary contact should fail to show the expected transition.
- The exact relay/contact construction and datasheet must be checked before classifying this as guaranteed welded-contact detection. Record what the selected relay actually guarantees; do not generalize from the SPDT symbol alone.
- The planned mower power-cut implementation is different: the owner intends ADC-based monitoring and N-channel/P-channel MOSFET power cutoff for E-STOP. This is a planned architecture, not current test-platform hardware and not yet electrically validated.

## 7. Implementation boundary

This note records design intent only. It does not change:
- current firmware behavior or PC1 handling;
- current L298N/DC traction implementation;
- current INA226 observation wiring;
- ARM/DISARM/STOP protocol or state machine;
- any motor-current threshold or safety timing;
- YOLO11 modules.

Before implementation, compare this decision record with the existing ARM/DISARM/relay code and contracts, identify conflicts, then define the product-profile policy and tests. Preserve AS-BUILT findings separately from these design decisions.
