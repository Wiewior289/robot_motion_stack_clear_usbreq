# Motion diagnostic resource audit — 2026-12-21

**Branch:** `feature/motion-diagnostic-csv-2026-12-20`  
**Scope:** STM32 RAM/FLASH baseline and low-risk removal of redundant diagnostic traffic/storage.  
**Status:** post-change linker map measured from the final implementation CI artifact; STM32 and Android CI PASS.

## Baseline evidence

The baseline was measured from the STM32F405 firmware artifact produced by GitHub Actions run `50794970652`, commit `52e979e8d11f4a36752b1f54b2c3fd0efb11760d`. The artifact included the ELF and linker map.

Linker regions:
- SRAM: 128 KiB at `0x20000000`.
- CCMRAM: 64 KiB at `0x10000000`.
- FLASH: 1 MiB at `0x08000000`.

Baseline section sizes from `arm-none-eabi-size -A`:
- `.text`: 72,336 B.
- `.rodata`: 1,108 B.
- `.data`: 332 B.
- `.bss`: 37,128 B.
- `._user_heap_stack`: 1,536 B reserved by linker script.

The two SWD-visible trace arrays account for exactly 10,240 B of `.bss`:
- `motion_trace_log[512]`: 8,192 B (16-byte records).
- `czar_trace_log[128]`: 2,048 B (16-byte records).

These arrays are not the USB TX queue and are not read by the application runtime. Their purpose is debugger/SWD inspection.

## Changes

1. **Periodic V2 diagnostic snapshots disabled.** Ordinary IMU batches now return the compact V2 result. The larger V2 diagnostic payload remains available on an actual detector event. This removes the every-eight-batches snapshot traffic and its interval counter; detector processing, event generation, IMU input and event-triggered diagnostic detail remain unchanged.
2. **SWD trace rings made opt-in.** The two arrays and their writes are compiled only when `ROBOT_FIRMWARE_ENABLE_SWD_TRACE=1`. Default firmware builds do not reserve their 10,240 B. The detector-to-LCD event publication remains active and is not gated.
3. **Build switch added.** Use `ROBOT_FIRMWARE_ENABLE_SWD_TRACE=1 tools/build_stm32f405.sh` to include the SWD trace rings in a diagnostic build. Default build leaves them out.

## Post-change measurement

Measured from the final STM32F405 CI artifact:
- Workflow run: `50889289125`.
- Commit: `05513633abd019603764380366a29fd1328536ef`.
- Artifact: `STM32F405_USB_CDC-firmware` (includes ELF, BIN, HEX and linker map).
- Artifact ID: `17474668938`.

Linker map / final section sizes:
- `.text`: 74,832 B.
- `.rodata`: 1,108 B.
- `.data`: 336 B.
- `.bss`: 32,968 B.
- `._user_heap_stack`: 1,536 B reserved.
- CCMRAM: 0 B used.

Comparison with the measured baseline:
- SRAM `.bss` decreased from 37,128 B to 32,968 B: **4,160 B net reduction**.
- FLASH load image (`.text + .rodata + .data`) increased from 73,776 B to 76,276 B: **2,500 B increase**.
- The final map contains no `motion_trace_log` or `czar_trace_log` symbols.
- `motion_bench` occupies 12,808 B, including the 128 × 32 B event ring and expanded application response storage.
- The 128 KiB SRAM region retains approximately 96,232 B after `.data`, `.bss` and the 1,536 B linker heap/stack reservation.

The 4,160 B net SRAM reduction is the actual post-change result. It is not the gross 10,240 B removed from the SWD trace arrays: the new event ring and larger response storage consume part of that reclaimed space.

## Expected resource effect

- Default firmware: the final linker map confirms a 4,160 B net reduction in `.bss` against baseline.
- Diagnostic firmware with `ROBOT_FIRMWARE_ENABLE_SWD_TRACE=1`: retains the previous SWD trace capacity and is a separate build profile.
- The periodic snapshot change reduces normal diagnostic response traffic. Exact bandwidth savings depend on IMU batch cadence and actual encoded payload size; no fixed throughput claim is made.

## Explicitly retained

No changes were made to:
- CZAR V1 framing, CRC, ACK/retry or transaction ownership;
- STOP/P0, HEARTBEAT/P1, ARM/DISARM, session and watchdog behavior;
- motion controller, traction adapter, encoder feedback or output sequencing;
- IMU sensor profile, detector baseline/window/latch/rearm or event semantics;
- existing protocol message IDs or wire layouts.

No duplicate counters or control state were removed. The new motion diagnostic event ring is implemented as a separate additive channel and is included in the post-change linker measurement.

## Validation boundary

Static observer contract, STM32 host tests/build/link and Android unit tests/APK assembly passed for final HEAD `05513633abd019603764380366a29fd1328536ef`. The post-change map is measured evidence from the matching STM32 CI artifact. No physical target test is implied; USB detach/reconnect, response retry/ACK exhaustion, sustained IMU load, ring overflow on hardware, and oscilloscope checks of PC1/ENA/ENB/IN1..IN4/PWM remain pending.
