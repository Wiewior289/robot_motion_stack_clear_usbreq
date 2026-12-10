# CZAR response acknowledgement and retry

## Wire behavior

The outer CZAR V1 frame remains unchanged. Android sends a REQUEST with the same
SESSION_ID and SEQUENCE as the RESPONSE being acknowledged. The ACK payload is the
four-byte marker:

```
FF 41 43 4B
```

The STM32 parser validates the normal REQUEST envelope and CRC. main.c intercepts
this marker before RobotMotionBench_Accept(), so it is never passed to the IMU
application decoder or motion detector.

## Retry state machine

- First RESPONSE is serialized once into czar_tx_buffer.
- CDC_Transmit_FS() submits the buffer. RESPONSE_SUBMITTED records submission only.
- CDC_TxReady() indicates that the asynchronous CDC IN transfer has completed.
  RESPONSE_TX_COMPLETE is recorded at that point and starts the 100 ms ACK timer.
- On timeout, the same czar_tx_buffer and czar_tx_length are submitted again.
  RobotMotionBench_Process() is not called again.
- Three retransmissions are permitted after the initial send.
- A matching ACK releases RobotMotionBench and the cached response.
- A distinct subsequent REQUEST is copied into a one-entry pending-request slot.
  It does not acknowledge or overwrite the cached RESPONSE. After matching ACK or
  retry exhaustion, the queued request is promoted and processed exactly once.
- A duplicate REQUEST with the same session and sequence schedules the cached
  RESPONSE for replay, without rerunning analysis.
- On retry exhaustion, the slot is released and a trace event is recorded.

The timeout uses unsigned TIM2 delta arithmetic, so the 32-bit microsecond timer
wrap does not break the 100 ms interval.

## STM32 event inspection

USB CDC carries only CZAR frames. No printf/debug text is injected into the data
stream. Firmware events are kept in a SWD-visible volatile RAM ring:

- czar_trace_log[128]
- czar_trace_write_index

Each record contains timestamp_us, session_id, sequence, event_code and attempt.
The ring wraps; slot = write_index % 128. Read write_index before and after a test,
then inspect the most recent 128 records in the debugger.

Event codes:

| Code | Event |
|---:|---|
| 1 | REQUEST_ACCEPTED |
| 2 | REQUEST_REJECTED_BUSY |
| 3 | RESPONSE_SUBMITTED |
| 4 | RESPONSE_TX_COMPLETE |
| 5 | RESPONSE_RETRY_SUBMITTED |
| 6 | ACK_TIMEOUT |
| 7 | ACK_RECEIVED |
| 8 | ACK_STALE |
| 9 | REQUEST_QUEUED_WAIT_ACK |
| 10 | DUPLICATE_REQUEST |
| 11 | RETRY_EXHAUSTED |
| 12 | TX_SUBMIT_FAILURE |

Cumulative debugger-visible counters:

- czar_diag_requests_accepted
- czar_diag_requests_rejected_busy
- czar_diag_responses_submitted
- czar_diag_responses_tx_complete
- czar_diag_response_retries
- czar_diag_ack_timeouts
- czar_diag_acks_received
- czar_diag_requests_queued
- czar_diag_retry_exhausted
- czar_diag_tx_submit_failures

These symbols are intended for SWD/GDB inspection. They are not streamed over CDC.

## Android session CSV events

Android writes the following TRACE events into the existing motion_link CSV:

- RESPONSE_VALIDATED
- ACK_TX_BEGIN / ACK_TX_END / ACK_TX_ERROR
- ACK_TX_SKIPPED
- RESPONSE_DUPLICATE_REACK_QUEUED

The existing USB_TX_BEGIN/END, WAIT_RESPONSE_* and MOTION_RESULT rows remain
unchanged. ACK uses the existing tx worker; a queued re-ACK is drained between
transactions, preserving a single application-level TX writer.

## Test interpretation

- STM32 REQUEST_ACCEPTED absent: request did not reach the CZAR parser callback.
- REQUEST_ACCEPTED + RESPONSE_SUBMITTED but no RESPONSE_TX_COMPLETE: CDC IN
  submission did not complete.
- RESPONSE_TX_COMPLETE + ACK_TIMEOUT + RESPONSE_RETRY_SUBMITTED: response was
  not acknowledged within 100 ms.
- ACK_RECEIVED: Android's ACK reached STM32 and matched session/sequence.
- REQUEST_QUEUED_WAIT_ACK: Android sent the next request while the previous
  response was still awaiting ACK. STM32 copied it into the one-entry queue.
- RETRY_EXHAUSTED: initial response plus three retransmissions received no ACK.
  The active slot is released, then the queued request (if any) is promoted.

A RESPONSE_TX_COMPLETE event does not prove that Android application code
validated the response. ACK_RECEIVED is the application-level confirmation.
