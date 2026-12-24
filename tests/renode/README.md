# Renode test targets

## STM32F405 L298N output-register probe

Path: `tests/renode/l298n_output_probe/`

This is an isolated Renode target for the vacuum-platform motion-output boundary. It does not boot the complete STM32 application.

The ELF compiles and executes the repository's production sources unchanged. The probe supplies a test-only freestanding C runtime shim for the production modules' C-library dependency, `memset`. The production duty calculation also requires the GCC ARM EABI helper `__aeabi_uldivmod`, so the link explicitly includes the compiler's `libgcc` support library. It does not pull Newlib or alter the production source:
- `robot_l298n_drive.c`
- `robot_stm32_pwm_output.c`
- `robot_pwm_duty.c`

A test-only, MMIO-backed HAL compatibility shim supplies the small subset used by those modules: GPIO WritePin, timer autoreload/compare access and PWM start/stop. Its GPIO/TIM register layouts and the non-callback `TIM_HandleTypeDef` layout (including the complete `TIM_Base_InitTypeDef` and per-channel state fields) are kept ABI-compatible with the STM32CubeF4 headers in this repository and guarded by compile-time offset assertions. The mocked PWM start/stop functions validate channel state and update it using the HAL READY/BUSY transitions while mapping register effects to Renode MMIO. The shim is still not the ST vendor HAL implementation: it does not execute the vendor HAL code or model every peripheral/HAL side effect. The test harness configures the GPIO alternate-function and timer PWM mode registers before calling the production driver.

The test covers safe initialization, PWM start at zero, prepared forward/reverse direction, signed duty application, invalid duty rejection, electrical brake output and coast stop. The probe startup implements the freestanding C runtime steps required by this ELF: it copies `.data` from its Flash load address (`_sidata`) into SRAM (`_sdata.._edata`) and clears `.bss` (`_sbss.._ebss`) before calling `main()`. This is required because the test startup does not use the vendor startup object or C runtime. The INIT command publishes raw TIM1/TIM3 ARR values and the independent `RobotStm32PwmOutput_Init()` statuses. Robot Framework asserts both PWM init statuses equal `ROBOT_STM32_PWM_OUTPUT_OK` (numeric value 0) before checking the enclosing drive init marker or issuing any motion command. A failed INIT therefore terminates the test before later commands can produce misleading register evidence. The test no longer contains a second hand-written L298N control sequence.

The target uses the STM32F4 memory map and checks the same output register groups selected by the current CubeMX configuration:

- PB12..PB15: L298N direction outputs.
- PA8 / TIM1_CH1: left-wheel PWM output.
- PA7 / TIM3_CH2: right-wheel PWM output.
- TIM1/TIM3 compare, channel-enable and timer-enable registers.
- RCC clock-enable registers needed to make the register sequence representative.

Robot Framework sends commands through a fixed mailbox at SRAM 0x20000000 and inspects peripheral registers after each command. The linker script reserves the first 0x100 bytes as a dedicated MAILBOX region and places all firmware .data/.bss in the separate RAM region beginning at 0x20000100. This prevents mailbox words from aliasing initialized objects such as the production TIM_HandleTypeDef instances. Linker ASSERTs guard the mailbox reservation and the upper bound of .bss. Robot Framework mailbox addresses remain unchanged. The scenario covers safe initialization, forward output, reverse output and STOP.

The suite uses the Renode runner's standard `Renode Suite Setup` / `Renode Suite Teardown` and `Renode Test Setup` / `Renode Test Teardown` lifecycle. The test setup runs `Renode Test Setup` first, which resets the previous emulation, and only then creates the machine `stm32f405-probe`, loads the platform and ELF, starts emulation once, and waits until the firmware writes its boot marker to the SRAM mailbox. Machine-scoped `Execute Command` calls pass `stm32f405-probe` explicitly through the Robot keyword's optional `machine` argument; they do not depend on whichever machine the monitor happens to have selected. This placement is intentional: the Renode runner injects `Renode Test Setup` by default when a test does not declare one, and that setup calls `Reset Emulation`; creating the probe in `Suite Setup` would therefore create a machine that is destroyed before the test body. Only after the boot marker is observed does the test pause the machine. This avoids pausing the CPU before its first instruction and makes boot synchronization depend on firmware state rather than a guessed wall-clock delay. Subsequent mailbox commands are processed in bounded `emulation RunFor` steps while the emulation is paused; the test verifies `emulation IsStarted` remains false between steps. `RunFor` is not valid while the emulator is running continuously.

### What this proves

When the workflow passes, it demonstrates that:
- the Cortex-M4F test ELF builds and executes in Renode;
- the selected STM32F4 GPIO and timer register addresses are accessible in the selected Renode platform model;
- the test program's register sequence produces the expected GPIO ODR and timer compare/channel-enable register values;
- the STOP sequence clears the modeled direction and PWM state.

### What this does not prove

This target executes the production L298N and PWM output modules through the test HAL shim. It does not execute the vacuum platform adapter, traction service, motion controller or the full firmware startup/runtime.

It does not prove:
- an analog PWM waveform at PA7/PA8;
- exact STM32F405RGT6 silicon behavior (the Renode platform is the generic STM32F4 model);
- real timer clock frequency or PWM frequency, because the STM32F4 RCC model has limitations;
- electrical levels, L298N response, motor torque, encoder response or physical stopping.

The generic STM32F4 model has limited silicon and clock-tree fidelity. This output probe checks MMIO state only and does not establish analog PWM waveforms. The separate TIM5 target below exercises the model's GPIO alternate-function input-capture and NVIC route, but it still does not establish exact STM32F405 silicon timing or board electrical behavior.

### Next integration gate

Only after this target passes on GitHub Actions:
1. Confirm Renode's observed GPIO/timer register semantics and pin alternate-function mapping.
2. Add the production vacuum platform adapter and traction service only after their timer/encoder dependencies have a faithful Renode seam.
3. Add encoder input injection and traction STARTUP/STOP scenarios in a separate target.

Keep this target separate from the full firmware build. A Renode model limitation must be reported as a model limitation, not misclassified as a firmware defect.

## GitHub Actions workflow

The Renode workflow is split into two jobs so the target compiler is not installed in the Renode test job:

1. `build-l298n-probe` installs the pinned `gcc-arm-none-eabi` package, builds the ELF/MAP and uploads them as a short-lived workflow artifact.
2. `run-renode-probe` downloads that exact artifact and runs Robot Framework/Renode. It does not install or invoke the ARM cross-toolchain.

The build job uses `--no-install-recommends`. The probe is freestanding C and is linked with `-nostdlib`, a test-only `memset` implementation and GCC's `libgcc` compiler-support routines. It therefore does not need the recommended bare-metal Newlib/C++ runtime packages. The package archive cache is keyed to Ubuntu 22.04 and the pinned GCC package version; a cache hit avoids downloading the compiler archives again. GitHub-hosted runners are ephemeral, so the build job still performs the local package installation on each workflow run. The separate Renode action also has its own cache keyed by the resolved Renode revision.

Timeouts are scoped by stage: 40 minutes for toolchain/build and 90 minutes for Renode. The APT index refresh and toolchain installation have shorter command-level limits, retries and timestamped start/end markers. A timeout in the build job is therefore distinguishable from a Renode test failure.


## STM32F405 production wheel-encoder callback probe

Path: `tests/renode/wheel_encoder_probe/`

This is a separate Cortex-M4 Renode target that compiles the production `robot_wheel_encoder.c` unchanged. The test HAL shim supplies only the TIM handle, capture-start/stop calls, active-channel selection, captured-value reads and interrupt-mask primitives used by that source.

The probe exercises:
- TIM5-only initialization and rejection of a different timer instance;
- starting both capture channels and rollback when channel 2 start fails;
- dispatch of production `HAL_TIM_IC_CaptureCallback()` for left CH1 and right CH2;
- independent pulse counters, first-edge state, capture-period calculation and timestamp capture;
- unsigned 32-bit capture-counter wrap;
- atomic left+right snapshot copying and preservation of an already-masked PRIMASK state;
- deinitialization and stopping both capture channels.

**Evidence boundary:** capture events are injected by the test harness by setting the modeled CCR value and HAL active-channel value, then calling the production callback. This verifies production callback/snapshot logic and its HAL-facing contract. It does not prove that the Renode TIM5 model generates physical input-capture events, that NVIC dispatch works for TIM5, that PA0/PA1 electrical edges are captured, or that the configured timer clock/prescaler yields the expected real microsecond scale. Those require a faithful peripheral model and on-target measurement.

The target intentionally does not include the vacuum platform adapter or traction service. The existing host adapter suite already exercises those higher-level state transitions with a controlled snapshot seam. The next integration step is to connect a verified encoder event source to the adapter test boundary, not to infer capture IRQ behavior from a callback-only test.


### Wheel-encoder probe failure diagnosis and regression guard

The probe's HAL start stub uses `fail_start_channel` to inject channel-start failures. `TIM_CHANNEL_1` is numerically zero, so a zero-initialized failure selector unintentionally failed the first CH1 start in every normal run. The selector is now explicitly initialized to `UINT32_MAX` (no injected failure), and CH1 and CH2 failure paths are tested independently. The Robot Framework setup waits for either terminal mailbox marker, pauses only after the probe finishes, and reports the failure counter plus start/stop/IRQ-mask operation counts when the firmware-side assertions fail. The snapshot test also checks that a caller entering with PRIMASK already set leaves interrupts masked; the expected total disable+enable operations is five across the two snapshot calls.

This is a test-harness correction and expanded regression coverage. It does not change the production encoder module or extend the evidence boundary: capture edges are still injected directly into the production callback, not generated by Renode TIM5/NVIC hardware.


### Wheel-encoder initialization and teardown callback gating

The production callback now requires both `initialized` and `capture_active`. Initialization keeps callback admission closed while TIM5 CH1 and CH2 are started, then opens it only after both starts succeed. If CH2 start fails, admission remains closed while CH1 is rolled back. Deinitialization closes callback admission before stopping either channel. The Renode probe injects callback invocations from inside the HAL start/stop stubs to verify that edges arriving during partial initialization or teardown are ignored. It also checks stop-call deltas per test instead of comparing a cumulative counter with a per-scenario expectation. Robot Framework reports mailbox counters through a direct assertion message without embedding a quoted expression in `Run Keyword If`.

This test still injects capture values and calls the production callback directly. It validates callback admission/state handling, not real TIM5 capture generation, NVIC dispatch or PA0/PA1 electrical behavior.


### Wheel-encoder callback admission regression correction

Source inspection of the prior probe commit found that the documented callback gate had not actually been present in the production source. The earlier Renode failures therefore exposed a production defect, not merely a test-harness issue.

The production correction now:
- requires `capture_active != 0` in `HAL_TIM_IC_CaptureCallback()`;
- keeps `capture_active` clear while CH1 and CH2 are started;
- opens callback admission only after both channel starts succeed;
- keeps admission closed during CH1 rollback when CH2 start fails;
- closes admission before either channel is stopped during DeInit.

The probe injects callback invocations during CH1 start, normal DeInit and CH1 rollback after CH2 start failure. It asserts that none of those injected edges are counted. The ordinary pulse, period, wrap, channel-isolation and PRIMASK snapshot checks remain in place.

This is source-level plus callback-harness coverage. It does not demonstrate actual NVIC interrupt timing or physical TIM5 input capture. CI results must be recorded against the exact correction commit after both the ARM build and Renode Robot Framework assertions complete.


## STM32F405 TIM5 GPIO-to-NVIC input-capture probe

Path: `tests/renode/tim5_irq_probe/`

This target extends the callback-only encoder probe with Renode's modeled peripheral input path:
- PA0 configured as AF2 drives TIM5_CH1; PA1 configured as AF2 drives TIM5_CH2.
- The STM32F4 platform's TIM5 input-capture model latches CNT into CCR1/CCR2 on the configured falling edge and asserts CC1IF/CC2IF.
- TIM5's modeled IRQ output is connected to NVIC external interrupt 50.
- The startup vector table places the unmodified production `TIM5_IRQHandler()` from `Core/Src/stm32f4xx_it.c` at external IRQ 50.
- The production `robot_wheel_encoder.c` callback consumes the captured CCR values. The test verifies independent pulse counts and nonzero inter-edge periods for both wheels.

The test drives PA0/PA1 through Renode's GPIO input API; it does not write CCR or SR directly and does not call `HAL_TIM_IC_CaptureCallback()` from the test harness. It verifies the configured GPIO AF, vendor-HAL-controlled timer PSC/CCMR1/CCER/DIER/CEN state and NVIC ISER1 enable for IRQ 50. It also checks the vendor HAL channel state transitions BUSY → READY during production encoder init and teardown.

**HAL boundary:** the target compiles the repository's actual STM32CubeF4 `stm32f4xx_hal_tim.c` and `stm32f4xx_hal_tim_ex.c`. The ELF contains the real vendor implementations of `HAL_TIM_IC_Start_IT()`, `HAL_TIM_IC_Stop_IT()`, `HAL_TIM_IRQHandler()`, `HAL_TIM_GetActiveChannel()` and `HAL_TIM_ReadCapturedValue()`. It also links the unchanged production `TIM5_IRQHandler()` from `Core/Src/stm32f4xx_it.c` and the unchanged production `robot_wheel_encoder.c`. No test implementation of the TIM HAL start/stop or IRQ dispatcher remains.

The fixture deliberately preconfigures the RCC/GPIO/TIM registers and seeds the real `TIM_HandleTypeDef` channel states to `HAL_TIM_CHANNEL_STATE_READY`. It does **not** call the complete CubeMX `MX_TIM5_Init()` / MSP startup path. The tested path is the runtime capture lifecycle: vendor HAL start enables DIER/CCER/CEN, Renode GPIO edges drive the modeled timer capture, TIM5 asserts IRQ 50, the Cortex-M vector enters the production ISR, vendor HAL dispatches CCxIF and reads CCR through the production callback, and production encoder teardown calls vendor HAL stop for both channels. The test asserts that stop returns the HAL channel state to READY and clears the modeled interrupt/capture enables and CEN.

The probe overrides the Renode timer model frequency to 84 MHz and programs PSC=83, giving a modeled 1 MHz timer tick. This is a controlled test clock, not a validation of the board's live RCC clock tree. The production CubeMX configuration uses APB1 timer clock 84 MHz and PSC=83. Physical PA0/PA1 voltage thresholds, input filtering/noise, silicon timing, exact board clock tolerance and encoder electrical integrity remain on-target measurement items.

The existing callback-only probe remains separate and continues to test init/rollback/deinit admission races, counter wrap and atomic snapshot behavior. Neither Renode target proves physical wheel motion or direction; the encoder is single-channel pulse/period feedback and direction remains inferred from the applied H-bridge epoch.


## Production vacuum traction integration probe

Path: `tests/renode/traction_integration_probe/`

This target compiles the production wheel encoder, speed estimator, direction tracker, startup acquisition, stop qualifier, output sequencer, differential-drive controller, PWM output, L298N driver, vacuum platform adapter and traction service. The production `TIM5_IRQHandler()` and `HAL_TIM_IC_CaptureCallback()` are also linked unchanged.

The test HAL seam implements the required GPIO write, TIM input-capture start/stop and PWM start/stop calls. It does not link the ST vendor HAL. The Robot Framework test drives PA0/PA1 through Renode GPIO input, so capture events are not synthesized by writing CCR/SR or calling the production callback from the test. The modeled TIM5 IRQ reaches the production vector handler; the test HAL dispatcher services CCx flags and invokes the production callback.

The probe uses a 1 MHz modeled TIM2/TIM5 timebase (84 MHz / PSC 83) and calls the production traction service at a modeled 1 kHz cadence. It uses the vacuum bench geometry/configuration recorded in the motion contract, solely as a test fixture. It initializes TIM1_CH1 and TIM3_CH2 PWM channels at zero, attaches the production L298N driver, applies a bounded body velocity target and verifies the adapter's actual startup and control state.

Scenarios:
- Both PWM compare values are zero at initial boot.
- Direction is prepared before startup PWM is applied.
- Left wheel capture is qualified while right wheel remains without valid feedback; shared PI handoff must remain closed.
- Right wheel capture is then qualified; both active wheels must enter CLOSED_LOOP together.
- Left feedback is allowed to age beyond the configured 100 ms edge freshness. The production traction service must latch a common fault, command coast on both wheels and clear both PWM compare values.

**HAL boundary:** the probe's `HAL_TIM_IRQHandler()` and PWM/GPIO calls are test implementations. They reproduce the register-level behavior required by the production modules but are not the ST vendor HAL. The test verifies production adapter/traction algorithms and the production encoder ISR/callback against Renode's modeled peripherals plus this HAL seam. It does not establish analog PWM waveforms, actual F405 RCC clock accuracy, L298N electrical response, motor rotation/current or physical stop.

This is deliberately a separate integration target. The lower-level TIM5 IRQ probe and L298N output-register probe remain independent. Do not treat this target as full-firmware commissioning or as proof of hardware safety.


## STM32F405 diagnostic scheduler and pre-recorder ring-overflow reproduction

Path: `tests/renode/diagnostic_scheduler_probe/`

This target compiles the production `robot_control_scheduler.c` and
`robot_motion_diagnostic_v1.c` unchanged into a Cortex-M4 ELF and executes it
in the pinned Renode STM32F4 model.

The probe reproduces two numeric observations from
`motion_diagnostic_23122026.csv`:

- Scheduler initialized with a 1,000 us period and 250 us maximum start
  lateness; first service poll occurs at 1,442 us. The production scheduler
  must return OVERRUN, latch the fault and increment missed deadlines once.
  The measured lateness is 442 us.
- The production diagnostic ring receives 183 records before any consumer
  poll. With capacity 128 and drop-newest semantics, 128 are retained and
  55 are dropped. After the first 8-record response is drained, the next
  accepted record has sequence 184, reproducing the CSV's 128 -> 184 gap.

This is a **reproduction test**, not a fix. It proves the production scheduler
and ring algorithms produce the observed outcomes under the CSV-derived
inputs. It does not yet execute the complete `RobotFirmwareApp_Service()`
loop, prove why the first service call was delayed on the physical board, or
test a diagnostic START command because the current V1 diagnostic contract
has no STM32 capture-enable command and explicitly has no destructive reset.
The next integration test must add a contract-defined diagnostic session
activation path and exercise it through the production application/bench path.


## STM32F405 dual diagnostic recorder and production-ring comparison

Path: `tests/renode/dual_diagnostic_probe/`

This target compiles the production `robot_motion_bench.c`,
`robot_motion_diagnostic_v1.c`, `robot_control_scheduler.c` and their
application/codec dependencies unchanged.

The test uses GNU ld `--wrap` only at the link boundary:

- `__wrap_RobotMotionDiagnosticRing_Push()` records every attempted production
  ring write, then calls `__real_RobotMotionDiagnosticRing_Push()` exactly once
  and records its actual return value plus ring count/drop counters before/after.
- Scheduler wrappers record calls to the production `Init`, `Poll` and
  `Complete`, including deadline, lateness/execution time, result, missed
  deadlines and fault latch.

The production 128-record ring and V1 wire contract are not modified. The
external recorder uses the STM32F4 model's existing FSMC bank at
`0x60000000`, a Renode-only virtual memory window. It reserves 1 MiB and
holds 16,384 fixed 60-byte records plus a 64-byte header. It is not allocated
from the STM32F405's 128 KiB internal SRAM and is not included in production
firmware.

The probe drives the real `RobotMotionBench_Init/A ppend/A ccept/Process/
GetResponse/Complete` path for HEARTBEAT, session rollover, MOTION_COMMAND and
the real V1 diagnostic poll. It then uses the production bench diagnostic
entry point to create the pre-recorder burst. After the first eight-record V1
poll it drives the production scheduler through a healthy cycle and a 442 us
late poll, then emits the same `SCHEDULER_OVERRUN` event used by the firmware
application. Every attempt is captured externally, including attempts rejected
by the production ring.

The Robot test exports three artifacts:
- `dual_diagnostic_capture.csv`: ordered event timeline, full event payload,
  production ring acceptance/drop result and ring state around every push,
  plus scheduler calls.
- `dual_diagnostic_capture.bin`: exact raw virtual-FMC recorder image.
- `dual_diagnostic_capture_manifest.txt`: recorder capacity, number of rows,
  producer calls, production accepted/dropped counts and recorder overflow.

The test asserts that all 184 diagnostic push attempts are present externally:
129 accepted by the production ring and 55 rejected; the first V1 poll drains
eight records; the post-gap `SCHEDULER_OVERRUN` is sequence 184; the production
ring ends with 121 records and 55 drops; and the 16,384-record external recorder
has no overflow.

**Evidence boundary:** this verifies the production bench/ring/scheduler
software paths and the link-time capture wrapper in the Renode STM32F4 model.
The burst after the initial real HEARTBEAT/session/command paths is generated
through the public production `RobotMotionBench_DiagnosticPush()` API to
reproduce the measured ring pressure. It does not execute the complete
`RobotFirmwareApp_Service()` runtime or establish why the physical device
experienced the 442 us lateness. It also does not model Android USB scheduling.
The external recorder is test-only and does not change production memory use,
ring behavior, sequence handling or protocol bytes.
