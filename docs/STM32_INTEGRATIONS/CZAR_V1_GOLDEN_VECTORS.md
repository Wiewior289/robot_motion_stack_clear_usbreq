# CZAR V1 golden wire vectors

These fixtures are byte-identical to the shared vectors in `docs/CZAR_V1.md`,
mirrored from Android's `stm32_usb_probe/CZAR_V1.md`. They are normative for
the STM32 host-side serializer tests and the Android decoder/serializer tests.

All multi-byte values and CRC fields are little-endian.

## CRC check value

- Algorithm: CRC-32/ISO-HDLC
- Input ASCII: `123456789`
- CRC numeric value: `0xCBF43926`
- Wire bytes: `26 39 F4 CB`

## Shared request fixture

- VERSION: `0x01`
- TYPE: `0x01` (REQUEST)
- SESSION_ID: `0x78563412`
- SEQUENCE: `0x0C0B0A09`
- PAYLOAD_LEN: `2`
- ANDROID_TX_NS: `0x0807060504030201`
- Payload: `29 3A`

Complete request frame (30 bytes), including CRC:

```
43 5A 41 52 01 01 12 34 56 78 09 0A 0B 0C
02 00 01 02 03 04 05 06 07 08 29 3A B9 9E B1 38
```

CRC numeric value: `0x38B19EB9`.

## Shared response fixture

- VERSION: `0x01`
- TYPE: `0x02` (RESPONSE)
- SESSION_ID: `0x78563412`
- SEQUENCE: `0x0C0B0A09`
- PAYLOAD_LEN: `2`
- STM32_RX_US: `0x11223344`
- STM32_TX_US: `0x11223399`
- STATUS: `0x00` (OK)
- PAYLOAD: `29 3A`

Complete response frame (31 bytes), including CRC:

```
43 5A 41 52 01 02 12 34 56 78 09 0A 0B 0C
02 00 44 33 22 11 99 33 22 11 00 29 3A 07 DA 90 10
```

CRC numeric value: `0x1090DA07`.
