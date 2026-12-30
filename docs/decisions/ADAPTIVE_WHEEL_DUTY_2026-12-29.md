# Adaptive wheel duty — owner intent and implementation plan (2026-12-29)

Status: owner design accepted; new controller source implemented and host/STM32 CI validated on commit db222398; physical testing pending. Normative contract Section 3a supersedes the shared-gate behavior.

Base: 56dd97a1dfb3ddc2435fb917d61cee69c28ff191.

## Goals
- Preserve independent startup: 500 permille, +75 every 30 ms until first edge; hold until qualified second edge.
- Independently hand off each wheel to closed-loop duty control from actual applied duty, not a linear feed-forward baseline.
- Correct duty incrementally in either direction over the permitted 0–1000 permille range, subject to existing safety and hardware limits.
- Derive expected edge period from wheel geometry and requested speed. Use measured period and overdue edge age for correction before feedback timeout.
- Separate scheduler tick, PWM carrier, per-wheel correction window and absolute feedback timeout. A duty correction must never reset the feedback timeout.
- Preserve STOP, DISARM, E-STOP, lease/session, reversal and scheduler fault behavior. Missing edges cannot distinguish stall from encoder failure.
- Keep Android protocol unchanged; use existing per-wheel live monitor for initial physical tests. ESP32 UART logging is deferred.

## Open tuning decisions
The implementation uses provisional +75 permille, 20% period tolerance and a 3000 us minimum correction interval. These are engineering trial values, not verified dynamic or thermal limits. Validate motor current, saturation, low-speed feasibility and mechanical response on the vacuum platform. No claim of stability or safe stall current without measurement.

## Order
1. Audit current contracts, service, estimator, controller, monitor and CI.
2. Update normative traction contract and reconcile dependent contracts.
3. Implement independent handoff and bounded window-based duty correction, retaining raw measurement for odometry.
4. Add host and integration regressions: independent startup, unequal loads, late/missing edges, overspeed, saturation, reversal, stop, timeout and scheduler wrap.
5. Run host and target builds and Android APK workflow; verify exact commit and artifacts.
6. Physical test with wheels lifted first, then straight motion, asymmetric surface load and recovery; compare pulse deltas and monitor values.
7. Only then add UART DMA / ESP32 diagnostic transport.

Evidence: STM32 run 52604980304 PASS and Android run 52604980176 PASS on commit db222398. Later commits (Android display label and documentation) require exact-HEAD CI confirmation. No physical hardware validation has yet been performed.

## 2026-12-30 owner update
Superseded tuning values: normal new-edge correction ±25 permille, ±5% period tolerance, minimum 10 ms; missing-edge recovery retains +75 permille, +20% expected-period threshold, minimum 3 ms. Both windows also respect their upper expected-period bound and share the correction timestamp. Startup and absolute 100 ms closed-loop edge-age limit unchanged. Physical test first, UART/ESP32 bridge second. See ADAPTIVE_WHEEL_DUTY_TUNING_2026-12-30.md.
