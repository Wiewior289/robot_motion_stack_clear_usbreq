# ROBOT CONTROL LINK V1 golden vectors

All vectors are complete application payloads, excluding the enclosing CZAR frame.
All multibyte values are little-endian. The common application header is 12 bytes.

## MOTION_COMMAND / SET_MOTION

- MESSAGE_ID: 0x11223344
- COMMAND_ID: 0x55667788
- COMMAND_CODE: SET_MOTION (0x01)
- COMMAND_FLAGS: 0xA5 (opaque; bit semantics are not defined yet)
- VALID_FOR_MS: 1000
- LINEAR_VELOCITY_MM_S: +250
- ANGULAR_VELOCITY_MRAD_S: -500
- Total length: 28 bytes

```
01 11 00 00 10 00 00 00 44 33 22 11
88 77 66 55 01 A5 E8 03 FA 00 00 00 0C FE FF FF
```

## MOTION_COMMAND / STOP

- MESSAGE_ID: 0x00000022
- COMMAND_ID: 0x01020304
- COMMAND_CODE: STOP (0x02)
- VALID_FOR_MS and both velocities: zero
- Total length: 28 bytes

```
01 11 00 00 10 00 00 00 22 00 00 00
04 03 02 01 02 00 00 00 00 00 00 00 00 00 00 00
```

## MOTION_STATUS

- MESSAGE_ID: 0xAABBCCDD
- IN_REPLY_TO_MESSAGE_ID: 0x11223344
- COMMAND_ID: 0x55667788
- COMMAND_RESULT: ACCEPTED (0x01)
- MOTION_STATE: MOVING (0x02)
- STATUS_FLAGS: 0x0003 (opaque; bit semantics are not defined yet)
- ACTIVE_COMMAND_ID: 0x55667788
- FAULT_FLAGS: 0x00000010
- Total length: 32 bytes

```
01 03 00 00 14 00 00 00 DD CC BB AA
44 33 22 11 88 77 66 55 01 02 03 00
88 77 66 55 10 00 00 00
```

## HEARTBEAT

- MESSAGE_ID: 0x01020304
- HEARTBEAT_COUNTER: 0x11223344
- ANDROID_STATE: 0x02
- FLAGS: 0xA5 (opaque; bit semantics are not defined yet)
- RESERVED: zero
- Total length: 20 bytes

```
01 10 00 00 08 00 00 00 04 03 02 01
44 33 22 11 02 A5 00 00
```


## DRIVE_PRESET / FORWARD

- MESSAGE_ID: 0x11223344
- COMMAND_ID: 0x55667788
- PRESET_ID: FORWARD (0x01)
- RESERVED: zero
- VALID_FOR_MS: 500
- Total length: 20 bytes

```
01 14 00 00 08 00 00 00 44 33 22 11
88 77 66 55 01 00 F4 01
```

These fixtures are literal references. Do not regenerate them from the codecs under test.
