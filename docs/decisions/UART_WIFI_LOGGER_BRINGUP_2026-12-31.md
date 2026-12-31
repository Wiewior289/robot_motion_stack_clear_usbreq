# USART1 logger bring-up — 2026-12-31

Base HEAD dae70f37c8957af1a0f7c1a97fb66e2d9e65281c.
Prior traction stage remains unchanged. The uploaded bridge used 115200 baud
and two bidirectional channels; the logger revision intentionally uses only UART1
RX on TCP 2324, no inbound commands. If the uploaded credentials were real, rotate
them: removal from current source does not erase Git history.

## Hardware confirmation

Repo .ioc at base has no USART1/DMA enabled or PA9/PA10 assignments. User confirms
local CubeMX assignment. RM0090 DMA2 request mapping: Stream7 Channel4 USART1_TX;
DS8626 alternate function map: PA9 USART1_TX AF7, PA10 USART1_RX AF7.
PCLK2 = 84 MHz, clock unchanged. With oversampling 16, BRR = 91 (0x005B),
actual ~923077 baud (+0.16% nominal). 921600 8N1 theoretical payload
92,160 bytes/s (2304 40-byte frames/s), not measured throughput.

## CubeMX (generate peripheral .c/.h files, keep user code)

1. Connectivity > USART1 > Asynchronous. PA9 TX; data direction Transmit Only
   (PA10 may be released, not wired); baud 921600; 8 Bits, parity None, stop bits 1;
   hardware flow control None, oversampling 16. AF7, push-pull, no pull, high speed.
2. USART1 > DMA Settings > Add USART1_TX. DMA2 Stream7 / Channel4,
   memory-to-peripheral, priority Low, Mode Normal. Peripheral increment disabled;
   memory increment enabled. Peripheral and memory alignment Byte. FIFO disabled
   (direct mode), single bursts if displayed. No USART1_RX DMA.
3. NVIC: enable DMA2 Stream7 global IRQ AND USART1 global IRQ, preemption
   priority 10, subpriority 0. Existing USB=6, TIM5=7, I2C2=8; do not promote
   logger above these. HAL normal-mode DMA TX completes via USART TC IRQ,
   not only DMA TC. CubeMX must generate both handlers and HAL link hdmatx.
4. Project Manager: keep user code, generate peripheral initialization as .c/.h
   pairs (already enabled in base). Verify MX_DMA_Init() before MX_USART1_UART_Init(),
   both before RobotFirmwareApp_Init(). Check generated HAL_UART_MODULE_ENABLED,
   stm32f4xx_hal_uart.c, usart.c/.h, dma.c/.h, generated MSP and IRQs.
   Do not overwrite or regenerate motion code. Review diff before committing.
5. Wire PA9 -> ESP32 GPIO16, GND -> GND; no PA10 or ESP TX connection; no 5 V signaling.

## First-stage implementation / enable switch

The current repository does not yet include generated CubeMX UART files.
The HAL adapter is deliberately opt-in (default 0); after committing verified
CubeMX output, compile with:
```sh
ROBOT_UART_TRACE_ENABLE=1 tools/build_stm32f405.sh
```
For CubeIDE set the corresponding C preprocessor symbol.
Do not enable on an unconfigured build. The adapter checks baud, TX mode,
DMA instance and channel; invalid runtime configuration disables the logger.
The 64-record RAM queue (2048 B record payload plus counters) is separate
from the USB ring. Single 40-byte static DMA staging frame. One frame prepared
per admitted service iteration. No new high-frequency periodic producer yet.

ESP32: copy wifi_secrets.example.h to wifi_secrets.h next to sketch (Arduino
sketch folder name may need to match .ino). Fill locally. Build for the actual
ESP32 board; check GPIO16 availability. UART1 RX=GPIO16, target TX unconnected.
Linux: `python3 tools/uart_trace_capture.py ESP32_IP trace.csv`.
CSV path must not exist to prevent accidental overwrite.

## Acceptance sequence (no physical mower blade installed/energized)

1. Build normal firmware and run host/CI tests; after regenerating CubeMX also
   build with logger enabled.
2. On bench, verify PA9 bit timing on oscilloscope, idle high, 3.3 V, decode
   8N1. Start receiver before ARM; compare sequence / values with USB logs.
3. No motion first; induce diagnostic events via existing UI in a safe test setup.
   Test no TCP receiver, receiver stall, Wi-Fi disconnect and reconnect.
4. Repeat established 50 and 240 mm/s traction tests with safe clearance,
   IMU off/on, compare scheduler service timing / overrun counters and trace gaps
   against same firmware with logger disabled. No new overrun, unchanged control
   behavior, observed timestamps and loss counters documented.
5. If timing margin is insufficient, measure CRC/DMA launch cost and adjust
   queue/batch/guard only after measurements; do not relax motion scheduler limit.

Stage 1 covers only already-emitted diagnostic events. IMU baseline adaptation,
classifier-driven actuation, ADC current fusion and YOLO are later stages;
no claim of hardware commissioning or product-grade safety.

## CubeMX regeneration follow-up

Generated USART1/DMA setup was verified at 454c04e. Regeneration reintroduced blocking I2C BUSY waits; see [CubeMX regeneration guard](CUBEMX_REGENERATION_GUARD_2026-12-31.md). Use the post-generation hook before building. The UART-enabled profile is now included in CI separately; physical qualification remains pending.
