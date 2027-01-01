# Independent UART/Wi-Fi diagnostic logger

**Revision:** 2027-01-01  
**Status:** REQUIRED / RDL1 physically captured; RDS1 timing and loss qualification pending.

## Ownership and scope

- STM32 remains the sole motion/safety authority. Existing CZAR USB CDC command,
  heartbeat, lease, STOP/DISARM/E-STOP and IMU transport contracts remain unchanged.
- USART1 is a TX-only, best-effort diagnostic observer. No network bytes may enter
  the STM32 command or safety paths. ESP32 is a transparent one-way byte relay;
  Linux is the recording/analysis endpoint. Wi-Fi or receiver loss cannot stop,
  arm, delay or resume the STM32 motion controller.
- Observe existing motion diagnostic events at the common sequence allocation
  point, before USB ring admission. USB and UART use independent queues and drops;
  never consume a USB record to transmit it over UART. Preserve the USB critical
  reserve and existing ACK/retry semantics.
- Producer runs only in the main loop, copies one event record or bounded paired snapshot, never waits or allocates.
  DMA transport runs as bounded background work, subject to the 250 us scheduler
  guard; fault-stop maintenance retains priority. No printf or UART polling writes.
- On UART overflow drop newest and increment a local counter. A missing sequence
  is evidence of missing data, not evidence that an event did not occur. Fault
  records are not guaranteed over a best-effort channel; USB retains its reserve.
- UART DMA staging storage must be in DMA-accessible SRAM, not CCM. Storage is
  immutable until transfer completion. No concurrent HAL UART TX owner.
- No Wi-Fi credentials in tracked files; use ignored local wifi_secrets.h. TCP is
  unauthenticated, for test LAN only, never expose directly to the internet.

## Initial hardware/profile

STM32F405 USART1 PA9 AF7 TX, PA10 not connected; 3.3 V logic and common ground.
ESP32 UART1 GPIO16 RX (verify board does not reserve this pin for PSRAM).
921600 baud, 8N1, no flow control. TCP port 2324. DMA2 Stream7 Channel4,
memory-to-peripheral, byte/byte, memory increment, normal mode, low priority.
See hardware note for CubeMX settings and commissioning.

## Implementation stages

1. Mirror existing 32-byte diagnostic records with shared sequence and STM32 TIM2
   timestamps; independent bounded queue, CRC-framed UART, one-way ESP32 and CSV capture.
2. RDS1 paired wheel snapshots nominally at 100 Hz, dedicated 8-slot drop-newest queue and sequence. Existing RDL1 events have DMA submission priority. Never enqueue RDS1 into USB. IMU/classifier telemetry is a separate later extension; preserve Android sensor timestamp domain and use correlation identifiers rather than subtracting clocks.
3. Separately review the IMU classifier and event registry/procedure architecture
   (docs/architecture/MOTION_OPERATION_AND_EVENT_GLUE_DESIGN.md). No classifier
   actuation or YOLO safety clearance is introduced in stage 1. Vision can add
   context, not independently authorize restarting a blade after a safety event.

Wire: protocol/UART_DIAGNOSTIC_TRACE_V1.md.

Capture from the Linux checkout: `python3 tools/uart_trace_capture.py <ESP32_IP> motion_trace.csv`.
RDL1 event CSV remains unchanged; paired snapshots go to `motion_trace_wheels.csv`.
To isolate timing issues, build with `ROBOT_UART_TRACE_ENABLE=1 ROBOT_UART_SNAPSHOT_ENABLE=0`.
