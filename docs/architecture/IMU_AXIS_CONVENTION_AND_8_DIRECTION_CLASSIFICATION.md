# IMU axis convention and eight-direction impact classification

Status: coordinate convention for the current bench mounting; eight-sector XY classification is a design target, not yet an implemented event type.

## 1. Android device coordinate system

For a phone in its natural portrait orientation, viewed while looking at the screen:
- +X points to the right edge of the phone.
- +Y points to the top edge of the phone.
- +Z points out through the screen/front face.
- Negative axes point in the opposite directions.

This is the Android sensor coordinate convention. It is device-relative, not robot-relative until the phone mounting is fixed.

## 2. Current proposed robot mounting

Assumption from the bench discussion:
- phone lies flat, with its back against the robot's upper mounting plate;
- screen faces upward;
- the phone's top edge (SIM-tray end) points toward the robot front.

Under this mounting:

| Android axis | Robot-relative direction |
|---|---|
| +X | robot right |
| -X | robot left |
| +Y | robot front |
| -Y | robot rear |
| +Z | upward, away from the mounting plate |
| -Z | downward, toward the mounting plate |

Top view, screen facing up, phone top edge toward robot front:

```text
                         ROBOT FRONT
                         phone top edge
                              +Y
                               ^
                               |
                    (-X,+Y)    |    (+X,+Y)
                         \     |     /
                          \    |    /
       ROBOT LEFT  -X <----- [PHONE] -----> +X  ROBOT RIGHT
                          /    |    \
                         /     |     \
                    (-X,-Y)    |    (+X,-Y)
                               |
                               v
                              -Y
                         ROBOT REAR

             +Z = out of screen / upward
             -Z = into screen / downward
```

This mapping must be checked against the actual PCB/phone mounting before assigning robot-side labels. A 90-degree phone rotation changes the X/Y mapping; a screen-down mounting reverses Z.

## 3. Signed axial result currently defined by the STM32 protocol

The current V2 result uses axis_id:

| axis_id | Signed Android axis | Under the mounting above |
|---:|---|---|
| 0 | none | none |
| 1 | +X | right |
| 2 | +Y | front |
| 3 | +Z | up |
| 4 | -X | left |
| 5 | -Y | rear |
| 6 | -Z | down |

The sign is retained by the current axial classifier. This is not yet the eight-sector XY classifier.

Important distinction: the signed accelerometer vector is the measured specific-acceleration direction. It is not automatically the direction from which an external object struck the robot. During a collision, chassis acceleration and incoming contact direction can be opposite. Validate this with controlled pushes on the mounted phone/chassis before naming an event FRONT_IMPACT or REAR_IMPACT.

## 4. Proposed eight sectors in the XY plane

Use the signed XY vector after the selected preprocessing stage:

```text
theta = atan2(aY, aX)
rXY   = sqrt(aX*aX + aY*aY)
```

Normalize X and Y using calibrated axis scales/thresholds before sector assignment. Do not use a fixed 70/20/10 split without measurements.

Sector centers, with +X at 0 degrees and +Y at 90 degrees:

| Sector | Approx. angle | Signed profile | Robot-relative label |
|---|---:|---|---|
| E | 0° | +X dominant | right |
| NE | 45° | +X, +Y | front-right |
| N | 90° | +Y dominant | front |
| NW | 135° | -X, +Y | front-left |
| W | 180° | -X dominant | left |
| SW | 225° | -X, -Y | rear-left |
| S | 270° | -Y dominant | rear |
| SE | 315° | +X, -Y | rear-right |

The sector is valid only when XY magnitude exceeds a minimum event threshold. Near-zero XY must not be assigned a direction. Z remains an independent feature and must not be discarded: it can distinguish a predominantly horizontal impact from a lift/drop or compound event.

## 5. Classification design constraints

1. Keep event candidate detection separate from window classification.
2. Keep the complete signed XYZ window; do not reduce it to squared axis energy before directional classification.
3. Derive direction from a robust window statistic (for example signed peak/impulse or weighted vector), not a single noisy sample.
4. Preserve peak magnitude, duration, and cross-axis ratios as features.
5. Keep Z/lift classification independent of the XY sector result.
6. Do not infer the physical contact side from accelerometer sign until bench pushes establish the mapping.
7. Test all six signed axial cases and all eight XY sectors with host-side synthetic vectors. Synthetic tests validate math and boundaries, not chassis mechanics.

## 6. Bench validation still required

With the phone mounted in the stated orientation, record controlled pushes in these directions: front, rear, left, right and four diagonals. Mark the physical push direction in the log. Compare signed XYZ profiles and gyro response. This establishes whether the event vector points with or against the incoming contact direction and provides measured sector boundaries.

Also verify the mounting orientation visually: phone top edge toward robot front, screen upward. If either condition changes, update the mapping table before using robot-relative labels.