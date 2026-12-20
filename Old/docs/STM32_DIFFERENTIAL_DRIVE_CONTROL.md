# Differential-drive kinematics and integer PI primitive

Status: portable kinematics/PI primitive implemented and consumed by the vacuum-platform adapter source. The adapter is not initialized in firmware, so this is not an active runtime control loop and is not commissioned.

## Kinematics

Inputs are body linear velocity (mm/s), body angular velocity (mrad/s) and measured track width (mm).

`left = v - omega * track_width / 2000`

`right = v + omega * track_width / 2000`

Positive angular velocity is left/CCW. If either wheel target exceeds the configured maximum, both targets are scaled by the same ratio to preserve curvature.

The module contains no GPIO, HAL, timer channel, motor polarity or chassis pin mapping.

## Wheel PI

The integer PI uses Q8 gains:
- KP: output permille per mm/s error, Q8;
- KI: output permille per (mm/s * second) integrated error, Q8.

It returns signed duty in permille and uses conditional integration to limit windup during saturation. Zero target resets the integrator and commands zero duty. Invalid or overlong update intervals are rejected and return zero output.

The gains and maximum update interval must be commissioned for the real motor, supply voltage, gearbox and load. Host test values are illustrative only.

## Safety boundary

This module does not perform reversal sequencing. The L298N driver now refuses direct nonzero sign reversal: it first coasts and returns `ROBOT_L298N_DIRECTION_CHANGE_REQUIRED`. A higher-level adapter must wait for encoder quiet/deadtime before submitting the opposite sign.

This math module does not start PWM or command GPIO. The adapter source calls these calculations, but the firmware does not initialize the adapter or attach/start the L298N/PWM outputs.
