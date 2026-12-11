# LCD2004 + PCF8574T (HM-style) — validated hardware module

**Status:** HARDWARE VALIDATED — reference implementation frozen  
**Board:** WeAct Studio STM32F405RGT6 CoreBoard V1.1 (64-pin)  
**Display:** LCD2004, HD44780-compatible, 20 columns × 4 rows  
**Backpack:** HM-style PCF8574T, I²C address 7-bit `0x27`  
**Validation record:** 2026-12-11, physical display photographs supplied with the project conversation.

## 1. Frozen backpack pinout

This is the mapping identified from the supplied PCB trace inspection and confirmed by successful operation of the assembled display:

| PCF8574T | LCD / function | Bit mask | Frozen setting |
|---|---|---:|---|
| P0 | RS | `0x01` | HIGH/LOW per command/data |
| P1 | RW | `0x02` | held LOW (write-only driver) |
| P2 | EN | `0x04` | pulse |
| P3 | BL | `0x08` | HIGH = backlight ON |
| P4 | D4 | `0x10` | data bit 0 |
| P5 | D5 | `0x20` | data bit 1 |
| P6 | D6 | `0x40` | data bit 2 |
| P7 | D7 | `0x80` | data bit 3 |

Backlight circuit: P3 drives the base of the J3Y / S8050 NPN transistor through R7 (4.7 kΩ). The transistor switches the LCD LED cathode (K, pin 16) to GND. The LED anode (A, pin 15) is supplied from +5 V through the board's LED jumper and R10 (1 kΩ). Therefore P3 HIGH turns the backlight ON; do not invert this polarity for this backpack revision.

The board has A0/A1/A2 strapped HIGH, giving 7-bit address `0x27`. STM32 HAL's 8-bit address argument is formed by shifting this value left once: `0x27 << 1` = `0x4E`. Application/configuration APIs keep the unshifted 7-bit address.

## 2. STM32 connection

- I²C instance: I2C2
- PB10: I2C2_SCL, AF4, Alternate Function Open Drain, No Pull
- PB11: I2C2_SDA, AF4, Alternate Function Open Drain, No Pull
- Bus speed: 100 kHz, Standard Mode, 7-bit addressing
- Backpack supply: +5 V; common ground with STM32
- Backpack SDA/SCL pull-ups: 4.7 kΩ to +5 V (present on the adapter)

**Electrical integration check:** the STM32F405 I/O pins are not 5-V tolerant in every mode. Before connecting a 5-V-pulled I²C bus directly, verify the exact MCU pin tolerance for the selected alternate-function mode and the actual SDA/SCL high voltage. If the bus rises to 5 V and the pins are not specified as 5-V tolerant in this mode, use a bidirectional I²C level shifter or move the pull-ups to a safe 3.3-V rail. The successful display test establishes functional communication on the tested assembly, not long-term electrical margin.

## 3. Firmware module

Implementation files (kept in the firmware tree):

- `Core/Inc/lcd2004_board_config.h`
- `Core/Src/lcd2004_board_config.c`
- `Core/Inc/lcd2004_driver.h`
- `Core/Src/lcd2004_driver.c`
- `Core/Inc/lcd_renderer.h`
- `Core/Src/lcd_renderer.c`
- `Core/Inc/lcd_diagnostic.h`
- `Core/Src/lcd_diagnostic.c`
- `Core/Inc/i2c_async_transport.h`
- `Core/Src/i2c_async_transport.c`

Board configuration is centralized in `lcd2004_board_config.h`. Treat the masks, address and backlight polarity above as the frozen profile for this HM-style backpack. Do not copy the profile blindly to a different backpack PCB; verify its mapping first.

The transport uses `HAL_I2C_Master_Transmit_IT`, static buffers and HAL completion/error callbacks. LCD rendering is rate-limited to 5 Hz and the renderer updates changed cells. No LCD operation is permitted from an ISR, and no blocking delay or blocking I²C transmit belongs in the runtime path.

The LCD is a diagnostic observer only. It must not issue motion commands, change PWM, participate in detection, or gate USB/control processing. The Motion Controller value `N/A` in the validation screens is an honest unavailable state, not a fabricated controller status.

## 4. Observed hardware validation

The supplied photographs show these states on the physical LCD:

1. Main status screen: `MOTION CTRL: N/A`, `DET: NOT CONFIGURED`, `USB: CONNECTED`.
2. Detector baseline-ready state: `DET: BASELINE OK`.
3. Latched detector event with sensor ID, sample number and event type.
4. Trigger detail view with sensor ID, sample number and mask.
5. Rearmed detector state with cleared sensor/sample/rearm fields.
6. Return to the main status screen while USB remains connected.

This is evidence of successful LCD initialization, readable character output, changing diagnostic frames and live event/state rendering on the target hardware. It is not a substitute for a firmware build log or a formal electrical qualification.

## 5. Reuse checklist

When extracting this module for another STM32 project:

1. Copy the LCD2004 driver, renderer, diagnostic interface and async I²C transport sources/headers.
2. Provide the target HAL I²C handle and call `I2CAsyncTransport_Init(&hi2cX)` after the target I²C peripheral is initialized.
3. Call `LCD2004_BoardInit()` and `LCDRenderer_Init()` from application initialization, then service transport/driver/renderer from the main loop using the API sequence in the source project.
4. Connect the target HAL I²C TX-complete and error callbacks to the transport callbacks, preserving any callbacks already owned by the application.
5. Publish only copied diagnostic state/events through `lcd_diagnostic.h`; do not let the LCD inspect control/detector internals.
6. Confirm the target pin AF, bus voltage, pull-ups, I²C timing and backpack revision before powering the assembly.

For the authoritative behavior/isolation requirements, see `protocol/STM32 LCD2004 Observer Interface Contract V1.md`.

## 6. Freeze policy

The pinout, address, backlight polarity and tested LCD driver profile in this document are the known-good reference for the photographed HM-style backpack. Changes require a new hardware revision/profile and a separate validation record. Do not silently alter this known-good profile while adapting the module to another board.
