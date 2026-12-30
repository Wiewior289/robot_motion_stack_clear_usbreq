# Adaptive wheel duty tuning — 2026-12-30

Owner accepted split normal/recovery tuning after physical driving observations (gentle zigzag, asymmetric carpet entry). Prior aggressive correction was intentional to recover motion before encoder timeout.

Normal: new edge, ±5% period tolerance, ±25 permille, minimum 10 ms. Recovery: no new edge, age above +20% expected period, +75 permille, minimum 3 ms. Each window is max(minimum, corresponding upper period); shared last correction timestamp, one step per eligible call. Existing 1..1000 permille active bounds, startup, reversal, common fault and 100 ms edge-age limit unchanged. No timeout reset. Threshold choice preserves previous recovery qualification.

Status: source change and regression updates; CI and physical validation pending. Test lifted wheels first, then short straight runs and carpet entry; observe speed, duty, faults, current and temperature. UART DMA/ESP32 bridge deferred until after physical test. No protocol change.
