# Android USB CDC queueing and latency notes

Status: HISTORICAL / SUPERSEDED for transport implementation. This note records measurements and queue behavior from the earlier bulkTransfer implementation. The active USB Probe now uses UsbRequest; do not use the timeout or worker descriptions below as current runtime facts.

## Historical bulkTransfer implementation (not current)

In integrations/ANDROID_USB_CDC_PROBE/stm32_usb_probe/src/main/java/com/example/stm32usbprobe/MainActivity.java:

| Parameter / behavior | Current value |
|---|---:|
| Sample queue capacity | 512 ImuSample objects |
| Batch target | 12 records |
| Batch collection window | 25 ms |
| Idle wait for first queued sample | up to 100 ms |
| USB request timeout | 2500 ms |
| Matching response wait | up to 2500 ms |
| Outstanding CZAR requests | 1 |

Sensor callbacks enqueue immutable samples. A single TX worker owns USB writes. It collects until either 12 records have been gathered or the 25 ms collection deadline expires, sorts the records by event timestamp, sends one IMU_BATCH and waits for its matching CZAR response before starting the next transaction.

There is no explicit fixed post-transaction sleep/deadtime in the audited worker. The 25 ms batch window is an intentional collection interval. The 100 ms poll is only the idle wait for the first sample when the queue is empty; it is not appended after every transaction.

## What can create apparent deadtime or growing sample age

The worker is serial by design:

```text
sample callbacks -> bounded queue -> collect batch
                                  |
                                  v
                         send one CZAR request
                                  |
                                  v
                         wait for matching reply
                                  |
                                  v
                         decode/log result -> next batch
```

The time between two batch sends therefore includes collection time and the complete request/response transaction. While USB is in flight, sensor callbacks continue and queue new samples.

A large queue age can arise from:
- queue backlog accumulated while the TX worker is waiting for a response;
- long or variable STM32/USB response time;
- a batch collection window that is too large for the desired event-response latency;
- callback scheduling delay before a sample reaches the queue;
- repeated transaction timeouts/retries or recovery behavior elsewhere in the transport lifecycle.

Do not infer the source from RTT alone. Android event timestamp, callback timestamp, batch collection timestamps, send timestamp and response timestamp are separate measurements.

## Existing measurements to correlate

The current CSV batch diagnostics include:
- queue size before collection;
- queue size after collection;
- record count in the batch;
- age of the oldest event at batch-send start;
- batch collection duration;
- batch send start/end;
- attempted batches, TX frames, matched RX frames, decoded results, sent records and queue drops.

Interpretation:
- queue size rising over time + oldest-event age rising: TX service is falling behind production;
- queue stays small but oldest-event age is consistently near the collection interval: batching dominates;
- queue small + oldest-event age high before collection: samples are already old before queue service, inspect SensorEvent-to-callback delay;
- RTT rises while queue age rises: transport/STM32 response time may be contributing;
- queue drops > 0: the bounded queue overflowed; sample history is discontinuous.

## Historical sensor profile and transport boundary

The USB streaming app registers only:
- uncalibrated accelerometer, requested period 10 ms;
- uncalibrated gyroscope, requested period 10 ms;
- game rotation vector, requested period 20 ms.

The Android SensorManager request periods are not guaranteed output rates. Use each sample's SensorEvent timestamp to measure actual per-sensor cadence.

The earlier transport supported one outstanding request. The active transport still uses one outstanding CZAR transaction, but USB endpoint requests are now owned through UsbRequest and a shared completion dispatcher; see the USB Probe README and ROBOT CONTROL LINK V1 contract. Increasing the queue capacity does not improve service rate; it only allows more stale data to accumulate before overflow. Increasing the batch size may improve transaction amortization but increases event age and must respect the 2048-byte CZAR payload limit. Changing to multiple outstanding requests requires an explicit STM32 response-scheduling design and is not a local Android-only tweak.

## Documentation/source discrepancy

The architecture note previously described a 20 ms initial batch window. The audited Android implementation currently uses 25 ms. The implementation value is the current runtime behavior; the protocol does not freeze this value.

## Next measurement before changing batching policy

Capture a run long enough to show whether the queue is stable. Plot against elapsed time:
1. queue size before/after batch;
2. oldest event age at send start;
3. batch record count;
4. batch collection duration;
5. Android RTT and STM32 processing duration;
6. actual event timestamp cadence per sensor;
7. queue drops and callback delivery delay.

Only then change batch target/window or the stop-and-wait policy. Do not add a guessed deadtime and do not increase queue capacity as a substitute for throughput.