# Historical documentation archive

**Archived:** 2026-12-20  
**Source branch:** audit/traction-as-built-2026-12-19  
**Source snapshot:** 8b012205c1c51dac2d5b4b6b99ec1f1ec1e8d5b2  
**Pre-cleanup backup:** backup/audit-traction-as-built-2026-12-20-before-doc-cleanup

These files preserve earlier architectural proposals, hardware notes, integration handoffs, source audits and implementation snapshots. They are kept for provenance and historical reasoning. They are not current implementation status and must not override contracts/ or docs/CURRENT_STATE_2026-12-20.md.

## Archive layout

- docs/PROJECT_STATE_AND_HANDOFF.md — long-form project chronology and older handoff snapshot.
- docs/REPOSITORY_AUDIT_2026-12-17.md — source audit for the earlier December 17 snapshot.
- docs/audit/AS_BUILT_CODE_AUDIT_2026-12-19.md — detailed 19 December as-built audit; retained as historical evidence with its original source snapshot.
- docs/architecture/ — prior architecture, data-path, safety, operator-console and hardware documents.
- docs/STM32*.md — prior STM32 firmware, traction, encoder, timing and integration notes.
- docs/STM32_INTEGRATIONS/ — prior integration handoff and test/build index.

## Use rules

1. Read the dated current contract before using any historical proposal.
2. Read docs/CURRENT_STATE_2026-12-20.md for source status and docs/TEST_EVIDENCE.md for evidence status.
3. Historical implementation statements are valid only for the commit/date they name.
4. Protocol specifications and golden vectors remain canonical under protocol/ and were not archived here.
5. The files are retained, not deleted. Their contents were moved from docs/_buffer_2026-12-20/ after the new contract set and current-state report were established.

One archived relative link was adjusted so that the old motion-data-path document continues to reach the still-current Android IMU pipeline document. No historical technical assertions were otherwise reconciled or rewritten.
