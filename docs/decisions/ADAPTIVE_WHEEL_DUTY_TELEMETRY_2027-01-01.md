# Supervised vacuum tuning and paired UART trace — 2027-01-01

Owner physical observations: strong launch, mild straight-line drift in both
directions, right wheel appears faster. RDL1 physical CSV capture contained
3768 contiguous events over about 61.45 s; 42 recorded startup outputs at
400 permille magnitude. No scheduler-overrun event observed in that capture;
sparse 100 ms event sampling is insufficient to establish the drift cause.

- Change compiled startup default and USB session rollover default to 350
  permille per wheel (-50 permille). Runtime idle-only overrides remain.
- Normal new-edge period tolerance 5% -> 2%; keep ±25 permille correction,
  minimum 10 ms window, startup +50/30 ms, first edge/period timeouts
  100/50 ms and overdue recovery +50/20%/max(5 ms,2T) unchanged.
- Add independent RDS1 pair snapshots at nominal 100 Hz; mirror RDL1 events
  unchanged. See UART contract and wire protocol for fields and validity.
- Host tests cover tolerance boundaries, correction counters, overflow and
  mixed frame CRC. The actual firmware timing and mechanical performance are
  not proven by host tests. Record before/after forward/reverse at 50, 120,
  and 208 or 240 mm/s on a clear bench with the working section disabled.
  Check pulse-count increments over same signed direction epochs, speed
  difference, correction rates, startup duration, both queues and fault events.
  Check scheduler lateness with IMU/USB/LCD concurrently. If timing margin
  degrades, disable RDS1 before changing control timing or fault policy.
- USB diagnostic reduction and IMU/classifier event expansion remain later,
  separate changes. No change to motor safety authority or blade behavior.
