# System boundaries and product profiles

**Revision:** 2026-12-20  
**Status:** REQUIRED architecture boundary  
**Supersedes:** selected target-architecture and repository-boundary descriptions archived under Old/docs/.

## 1. Shared software core

The project maintains one reusable motion/control core with hardware-specific platform adapters and explicit product profiles. Android is an operator, perception and observation host. STM32 is the deterministic owner of local motion execution and actuator-facing safety behavior.

The shared core must not encode assumptions that are true only for the indoor test chassis. Product-specific motor topology, working actuator, event response and power-cut mechanism belong in explicit platform/product profiles.

## 2. Vacuum/test platform

The current vacuum chassis is an indoor logic-validation platform. It is used to validate communication, command authority, traction-control logic, STOP behavior, event policy and operator workflow before mower integration.

Current traction hardware:
- brushed DC wheel motors;
- L298N dual H-bridge;
- one single-channel optical pulse input per wheel;
- direction is inferred from the commanded/applied H-bridge direction epoch, not measured by quadrature feedback.

The test platform is not a mower-equivalent certified safety architecture. Test results on this platform do not establish mower safety qualification.

The current working actuator discussed in product policy is the main brush. The side-brush pair is one shared logical actuator where the hardware is wired in parallel. The vacuum motor is a separate actuator.

## 3. Mower profile

The planned mower uses a different actuator topology:
- BLDC wheel motors;
- a BLDC blade motor;
- motor-driver/ESC-specific commutation and feedback;
- mower-specific safety and power-isolation behavior.

A generic two-stage control pattern may be reusable if a selected BLDC driver exposes a bounded PWM/throttle command plus direction and supplies suitable speed/ready feedback: a driver-specific breakaway/startup phase may acquire reliable feedback, followed by a bumpless handoff to the outer speed controller. This is a design hypothesis only, not an approved mower requirement or an assertion about the modules under consideration. Some BLDC modules perform their own commutation and speed/current loops; their input semantics, minimum throttle, arming sequence, startup behavior, feedback source, fault handling and safety interface must be verified from the exact module documentation and bench measurements before adapting this mechanism.

The mower adapter must not reuse L298N/DC electrical assumptions. Blade control is a separate safety-controlled actuator and is not part of the differential traction controller API unless a separate contract explicitly defines such coupling.

## 4. Current sensing boundary

For the indoor test platform, the fitted INA226 and 0.1 ohm shunt are observation/visualization instruments. INA226 is not the fast primary overcurrent protection path.

The planned mower current path uses STM32F405 fast ADC inputs and shunt-derived current signals for the BLDC wheel and blade channels. Candidate signals from BLDC controller modules are not approved for direct connection until their voltage range, reference, scaling, bandwidth, filtering and protection compatibility are verified against the actual module schematic/datasheet.

No current-trip threshold, debounce, retry count or protection time is defined by this contract.

## 5. Product-specific event policy

The current owner decisions are recorded in [Product safety policy decisions](../docs/decisions/PRODUCT_SAFETY_POLICY_DECISIONS_2026-12-19.md). The following distinction is normative:

| Event | Vacuum/test platform | Mower |
|---|---|---|
| Z-axis lift / raised working head | Stop the working section and safely cut power to the relevant power section | Stop the blade and safely cut power to the relevant power section |
| Working actuator blockage / overcurrent | Apply the main-brush channel's own measured-current policy | Apply the blade channel's own measured-current policy |
| Side tilt | Controlled STOP | E-STOP / DISARM policy |

The event responses are product-profile decisions, not proof that event detection, current sensing or power isolation has been implemented. Numerical thresholds and reset conditions remain undefined until separately specified and tested.

## 6. Prohibited cross-profile assumptions

- Do not call the vacuum platform's DC/L298N traction BLDC.
- Do not infer BLDC Hall/ESC behavior from the optical encoder implementation.
- Do not treat INA226 telemetry as fast overcurrent protection.
- Do not infer mower safety qualification from indoor test-platform results.
- Do not duplicate shared control logic merely to represent different actuators; use explicit adapters and product policy.
