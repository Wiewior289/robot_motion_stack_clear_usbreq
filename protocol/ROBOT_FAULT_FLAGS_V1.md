# ROBOT FAULT FLAGS V1

Status: ADDITIVE SEMANTIC CONTRACT FOR THE EXISTING u32 FAULT_FLAGS FIELD.
Applies to:
- MOTION_STATUS (ROBOT_CONTROL_LINK_V1, type 0x03)
- PLATFORM_TELEMETRY (PLATFORM_TELEMETRY_V1, type 0x16)

This document defines the shared 32-bit aggregate fault mask. It does not change either
message body or any existing golden vector.

## 1. Bit allocation

A set bit means the corresponding fault is present in the reported aggregate fault state.

| Bit | Mask | Name | Owner | Meaning |
|---:|---:|---|---|---|
| 31 | 0x80000000 | CONTROLLER_FAULT_UNSPECIFIED | Motion Controller | Controller entered FAULT without a nonzero platform-specific fault code |
| 30 | 0x40000000 | STOP_REQUEST_FAILED | Motion Controller | Platform `request_stop()` returned a non-OK result |
| 29 | 0x20000000 | APPLY_BODY_VELOCITY_FAILED | Motion Controller | Platform `apply_body_velocity()` returned a non-OK result |
| 28 | 0x10000000 | FEEDBACK_READ_FAILED | Motion Controller | Platform feedback could not be read or was reported invalid while armed |
| 27 | 0x08000000 | STOP_COMPLETION_TIMEOUT | Motion Controller | Platform did not report the commissioned stopped condition before the configured stop timeout |
| 26 | 0x04000000 | INVALID_INTERNAL_COMMAND | Motion Controller | A dequeued internal command/preset could not be resolved to a valid body-velocity target |
| 25..24 | 0x03000000 | Reserved | — | Must be zero |
| 23..0 | 0x00FFFFFF | PLATFORM_FAULTS | Platform adapter | Adapter-defined local hardware/feedback faults; each platform contract must allocate these bits before use |

The controller-owned assignments match the current `robot_motion_controller.c` fault paths.
The adapter namespace is intentionally limited to bits 0..23 so platform flags cannot collide
with controller-owned fault bits.

Until a concrete platform adapter defines its fault bits, bits 0..23 must remain zero.
Do not invent meanings for an unset or reserved bit.

## 2. Aggregation and clearing

- MOTION_STATUS.FAULT_FLAGS and PLATFORM_TELEMETRY.FAULT_FLAGS expose the same aggregate
  controller/platform fault mask.
- The Motion Controller ORs platform feedback fault bits into its aggregate fault state.
- A zero platform fault code supplied when entering FAULT is represented by
  CONTROLLER_FAULT_UNSPECIFIED.
- FAULT is latched. The current controller API rejects ARM while in FAULT and exposes no
  in-place fault-clear operation. Reinitialization currently clears the controller state;
  the approved operator reset/re-arm procedure must remain local and must not automatically
  resume motion.
- STOP, E-STOP, watchdog expiry, link loss or a cleared event candidate must never silently
  clear a latched fault or restore a previous motion command.

## 3. Consumer rules

- Android may map the controller-owned bits above to labels.
- Android must display platform bits 0..23 as raw hexadecimal/binary until the active
  platform-adapter contract defines their meanings.
- Reserved bits 27, 25 and 24 being set indicate a protocol/implementation fault; do not
  silently discard them.
- A fault mask is diagnostic state. It is not a substitute for the independent physical
  E-STOP chain or a hardware over-current protection device.
