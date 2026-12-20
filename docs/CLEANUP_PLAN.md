# Documentation cleanup plan — 2026-12-20

**Mode:** DOCUMENTATION-ONLY / NO IMPLEMENTATION

## Phase 0 — Preserve and inspect

- [x] Confirm target branch and exact source HEAD.
- [x] Create backup branch before edits.
- [x] Inspect recursive repository tree and main README/documentation indexes.
- [x] Inspect current firmware motion/session runtime and corresponding Android USB/control path.
- [x] Inspect protocol index and confirm versioned protocol/golden-vector paths remain canonical.

## Phase 1 — Buffer superseded documents

- [x] Move 23 stale/overlapping status and architecture documents to docs/_buffer_2026-12-20/ without editing their contents.
- [x] Add the 2026-12-19 as-built audit to the buffer as a historical snapshot.
- [x] Review buffered documents against the new canonical contracts.
- [x] Reconcile active inbound links and identified internal relative links.
- [x] Move reviewed historical originals from the buffer to Old/ while preserving their relative repository structure.
- [x] Keep historical documents intact; add Old/README.md as archive index.

## Phase 2 — Establish canonical contracts and records

- [x] Create contracts/README.md and five dated system/hardware contracts.
- [x] Create CURRENT_STATE_2026-12-20.md and REPOSITORY_AUDIT_2026-12-20.md.
- [x] Create TEST_EVIDENCE.md, WORK_LOG.md and CLEANUP_PLAN.md.
- [x] Move owner decisions to docs/decisions/ and distinguish them from as-built reports.
- [x] Reconcile README and protocol index against canonical structure.
- [x] Correct BENCH_CONTROL_V1 implementation/safety wording without changing any wire fields or golden vectors.

## Phase 3 — Validate documentation-only commit

- [x] Verify all new files exist and all archived docs exist under Old/.
- [x] Verify buffer is absent and no executable source/generated code/hardware configuration changed.
- [x] Verify protocol byte layouts and literal golden-vector files are unchanged (all five golden-vector blobs retain their original SHA).
- [x] Search active README/contracts/current-state/protocol links and archived relative links to moved paths; no broken targets found in the reviewed set.
- [ ] Check CI for exact resulting HEAD; do not infer from prior commits.
- [ ] Record final commit hashes and validation results in WORK_LOG and TEST_EVIDENCE.

## Phase 4 — Later cleanup (not authorized by this documentation-only phase)

- [ ] Any code or protocol implementation changes require a separate scoped task.
- [ ] Physical tests require a documented setup, measured evidence and explicit acceptance limits.
- [ ] Do not modify STM32, Android, protocol codecs, generated CubeMX files or physical configuration during this phase.

## Archive rule

Move a document to Old/ only after the replacement contract/status record exists and references have been reconciled. Protocol specifications and golden vectors under protocol/ are excluded from bulk archival.
