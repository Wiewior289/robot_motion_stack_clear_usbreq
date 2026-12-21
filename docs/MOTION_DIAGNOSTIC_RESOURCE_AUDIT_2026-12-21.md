# Motion diagnostic resource audit — 2026-12-21

**Branch:** `feature/motion-diagnostic-csv-2026-12-20`  
**Scope:** STM32 RAM/FLASH baseline and low-risk removal of redundant diagnostic traffic/storage.  
**Status:** source changes staged on this branch; final post-change map and CI status must be recorded from the matching workflow artifact.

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

## Expected resource effect

- Default firmware: approximately 10,240 B less static SRAM use than the measured baseline, subject to final linker-map confirmation.
- Diagnostic firmware with the environment flag enabled: retains the previous SWD trace capacity.
- The periodic snapshot change reduces normal diagnostic response payload traffic. Exact bandwidth savings depend on IMU batch cadence and actual encoded diagnostic payload size; no fixed throughput claim is made.

## Explicitly retained

No changes were made to:
- CZAR V1 framing, CRC, ACK/retry or transaction ownership;
- STOP/P0, HEARTBEAT/P1, ARM/DISARM, session and watchdog behavior;
- motion controller, traction adapter, encoder feedback or output sequencing;
- IMU sensor profile, detector baseline/window/latch/rearm or event semantics;
- existing protocol message IDs or wire layouts.

No duplicate counters or control state were removed. The new motion diagnostic event ring is not implemented by this resource-cleanup change.

## Validation boundary

The baseline map is measured evidence. The expected 10,240 B saving is arithmetic from the exact symbol sizes and is not marked as post-change measured until the matching CI artifact map is inspected. CI results must be recorded against the exact final source commit. No physical target test is implied.
