# Android–STM32 transport and session contract

**Revision:** 2026-12-20  
**Scope:** Android USB CDC lifetime, CZAR session, RX/TX ownership and reconnect

## 1. Protocol boundary

CZAR V1 is the frozen transport envelope. It frames one opaque application payload and owns transport session ID, frame sequence, timestamps, CRC and response ACK/retry. Application message IDs and command IDs are separate namespaces. This contract does not alter CZAR bytes or golden vectors.

Android uses one USB service/transport owner and one application TX owner. Sensor callbacks, heartbeat producers, manual control and telemetry producers enqueue bounded work; they do not write USB directly.

## 2. Two independent identities

- **transportGeneration:** local monotonic Android identity for one USB transport lifetime. It is created when a transport is opened and invalidated on disconnect/close.
- **CZAR SESSION_ID:** on-wire protocol session identity. It is not a physical USB object identity or an authentication token.

Never substitute one for the other. A new USB generation requires a new application transport lifetime; the old generation must not become current again.

## 3. Disconnect behavior

On detach, fatal request error or transport close:
1. Invalidate the current transportGeneration before releasing transport resources.
2. Mark the link disconnected/unknown; do not display the previous controller state as current.
3. Stop producers belonging to the old generation, including IMU batching, heartbeat, synthetic tests and manual motion.
4. Abort pending application transactions, clear old queued TX and ACK retry state.
5. Reset the stream decoder and response correlation at the generation boundary.
6. Reject late RX callbacks from older generations before parsing.
7. Do not pretend that USB OUT timeout or disconnect rolls back a transfer already submitted. Its delivery to STM32 may be ambiguous.
8. Do not rely on sending STOP over a link that has already been lost. The local STM32 watchdog/lease path is responsible for local stop behavior.

A user STOP immediately before link loss remains unconfirmed until a later correlated STM32 application response establishes the controller state. OUT completion alone is not a STOPPED result.

## 4. Reconnect behavior

A reconnect begins a strictly newer transportGeneration. The decoder, pending transactions, response ACK/retry correlation and producer state are fresh for that generation.

The new session must not replay old SET_MOTION, ARM, or other stale queued commands. It must not automatically ARM or resume movement. Until a current STM32 response reports the relevant controller state, the Android view is UNKNOWN rather than STOPPED.

Fresh control requires explicit operator action and current-session responses.

## 5. STM32 session rollover

On a change of CZAR SESSION_ID, the dispatcher:
- marks session_change_pending;
- clears old command slots, lease and replay state;
- prevents the new session from inheriting motion readiness.

The firmware motion tick consumes the pending event and calls RobotMotionController_StopForSessionChange(). The controller revokes armed/readiness state and requests a local stop for READY/MOVING; an already active STOPPING sequence is assigned SAFE_STANDBY as its terminal state. A HEARTBEAT in the new session does not restore old motion authority. PC1 relay permit is not dropped solely because of session change under the current bench policy; FAULT follows its separate relay policy.

The on-wire CZAR V1 format is unchanged.

## 6. Acknowledgement levels

Logs and UI must distinguish:
- TX queued locally;
- USB OUT completion;
- validated CZAR response / transport ACK;
- application command ACCEPTED or REJECTED;
- controller state STOPPING / STOPPED / FAULT.

These levels are not interchangeable. STOPPED must come from the STM32 controller's feedback-qualified state.

## 7. As-built status and evidence boundary

The inspected Android service uses UsbTransportGeneration, tags RX callbacks with the generation, rejects stale generation callbacks, invalidates the generation on disconnect and checks the expected generation on USB OUT submission. MainActivity resets the decoder at transport-state changes and clears queues/producers/pending transaction state on disconnect.

STM32 session rollover is connected to the firmware's fixed-phase motion tick and calls StopForSessionChange(). The host integration test `docs/STM32_INTEGRATIONS/test_robot_firmware_session_rollover.c` feeds complete CZAR frames through the stubbed CDC_Read() boundary and executes the real RobotFirmwareApp_Service(), parser, RobotMotionBench, dispatcher, 1 ms scheduler and Motion Controller. It covers session change while MOVING, readiness/ARM revocation, heartbeat not restoring authority, P0 STOP handling during an active stop, a second session change while STOPPING, delayed old-session SET_MOTION rejection, feedback-qualified SAFE_STANDBY and the one-shot initial ARM exception. The test and complete STM32F405 build/link passed CI run 50630268598 for commit 6bfd3b907eec446e81a4b225e2a3618b846741d4.

The host platform is a fake: its stopped feedback is controlled by the test. The result is HOST_TESTED/CI_CONFIRMED software behavior, not proof of physical rotor stop or relay/contact behavior.

Still unverified: physical Android detach/reconnect on the target device, an OUT transfer in flight during detach, late callbacks under real UsbRequest behavior, actual motor stop after a session change, and loaded service timing on the target hardware.
