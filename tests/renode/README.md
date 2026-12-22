# Renode test targets

## STM32F405 L298N output-register probe

Path: `tests/renode/l298n_output_probe/`

This is the first isolated Renode target for the vacuum-platform motion-output boundary. It does not boot the complete STM32 application.

The target is a small Cortex-M4F ELF that uses the STM32F4 memory map and writes the same output register groups selected by the current CubeMX configuration:

- PB12..PB15: L298N direction outputs.
- PA8 / TIM1_CH1: left-wheel PWM output.
- PA7 / TIM3_CH2: right-wheel PWM output.
- TIM1/TIM3 compare, channel-enable and timer-enable registers.
- RCC clock-enable registers needed to make the register sequence representative.

Robot Framework sends commands through a mailbox in SRAM and inspects peripheral registers after each command. The scenario covers safe initialization, forward output, reverse output and STOP.

The suite uses the Renode runner's `Renode Suite Setup` / `Renode Suite Teardown` lifecycle. It creates a machine with the stable name `stm32f405-probe`, loads the platform and ELF, starts emulation once, and waits until the firmware writes its boot marker to the SRAM mailbox. Machine-scoped `Execute Command` calls pass `stm32f405-probe` explicitly through the Robot keyword's optional `machine` argument; they do not depend on whichever machine the monitor happens to have selected. Only after the boot marker is observed does the test pause the machine. This avoids pausing the CPU before its first instruction and makes boot synchronization depend on firmware state rather than a guessed wall-clock delay. Subsequent mailbox commands are processed in bounded `emulation RunFor` steps while the emulation is paused; the test verifies `emulation IsStarted` remains false between steps. `RunFor` is not valid while the emulator is running continuously.

### What this proves

When the workflow passes, it demonstrates that:
- the Cortex-M4F test ELF builds and executes in Renode;
- the selected STM32F4 GPIO and timer register addresses are accessible in the selected Renode platform model;
- the test program's register sequence produces the expected GPIO ODR and timer compare/channel-enable register values;
- the STOP sequence clears the modeled direction and PWM state.

### What this does not prove

This initial probe is deliberately a model-validation target, not yet an execution test of `robot_l298n_drive.c`, `robot_stm32_pwm_output.c`, the platform adapter or the motion controller.

It does not prove:
- an analog PWM waveform at PA7/PA8;
- exact STM32F405RGT6 silicon behavior (the Renode platform is the generic STM32F4 model);
- real timer clock frequency or PWM frequency, because the STM32F4 RCC model has limitations;
- electrical levels, L298N response, motor torque, encoder response or physical stopping.

Renode's generic STM32F4 timer model is documented by upstream as a limited/stub model. Treat register assertions as MMIO-state checks only. Do not promote them to pin-waveform evidence.

### Next integration gate

Only after this target passes on GitHub Actions:
1. Confirm Renode's observed GPIO/timer register semantics and pin alternate-function mapping.
2. Build a thin test seam around the production L298N/PWM output modules, without duplicating their control logic.
3. Replace the probe's hand-written output sequence with calls into the production modules where the HAL/MMIO boundary can be represented faithfully.
4. Add encoder input injection and traction STARTUP/STOP scenarios in a separate target.

Keep this target separate from the full firmware build. A Renode model limitation must be reported as a model limitation, not misclassified as a firmware defect.
