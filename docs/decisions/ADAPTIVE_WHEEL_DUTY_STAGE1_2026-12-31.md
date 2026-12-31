# Stage 1 owner decision — 2026-12-31

Supersedes tuning values in the 2026-12-30 decision; preserves historical evidence. Owner reports improved physical driving with preceding firmware, 3100 diagnostic IDs and no observed 0x10000000 fault; low-speed overshoot and abrupt startup remain. Carpet entry depends on angle and brush contact; mechanical cause not established.

Startup 400‰, +50‰ every 30 ms; 100 ms first-edge and 50 ms period deadlines unchanged. Normal correction ±25‰, ±5%, max(10 ms, upper normal period). Missing-edge recovery +50‰ when age >1.2T; shared correction timestamp, repeat max(5 ms, 2T), no catch-up. Absolute edge-age limit 100 ms unchanged. Body linear limit ±250 mm/s; manual range 50–250, initial selection 120; wheel limit 500, angular 600 unchanged. No wire or safety changes. Supervised bench only. New CI and physical test pending. Brush PC2 and INA226 0x41 owner-confirmed wiring, implementation deferred; UART bridge deferred.
