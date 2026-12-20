# Documentation cleanup plan — 2026-12-20

**Mode:** DOCUMENTATION-ONLY / NO IMPLEMENTATION

## Phase 0 — Preserve and inspect

- [x] Confirm target branch and exact source HEAD.
- [x] Create backup branch before edits.
- [x] Inspect recursive repository tree and the main README/documentation indexes.
- [x] Inspect current firmware motion/session runtime and corresponding Android USB/control path.
- [x] Inspect the protocol index and confirm versioned protocol/golden-vector paths remain canonical.

## Phase 1 — Buffer superseded documents

- [x] Move 23 stale/overlapping status and architecture documents to docs/_buffer_2026-12-20/ without editing their contents.
- [ ] Review the buffered set against the new canonical contracts.
- [ ] Map every inbound Markdown/path reference and update canonical links.
- [ ] Move reviewed historical originals from the buffer to Old/ while preserving their relative repository structure.
- [ ] Keep historical documents intact; use explicit supersession markers/index rather than deletion.

## Phase 2 — Establish canonical contracts and records

- [x] Create contracts/README.md and five dated system/hardware contracts.
- [x] Create CURRENT_STATE_2026-12-20.md.
- [x] Create REPOSITORY_AUDIT_2026-12-20.md.
- [x] Create TEST_EVIDENCE.md and WORK_LOG.md.
- [ ] Reconcile README and protocol index against canonical structure.
- [ ] Correct BENCH_CONTROL_V1 implementation/safety wording without changing any wire fields or golden vectors.
- [ ] Add a dated decision index and record unresolved/contradictory items.

## Phase 3 — Validate documentation-only commit

- [ ] Verify all new files exist and old docs exist under Old/.
- [ ] Verify no executable source, generated code, protocol byte layout or hardware config changed.
- [ ] Search for broken references to moved paths.
- [ ] Check CI for exact resulting HEAD; do not infer from prior commits.
- [ ] Record commit hashes and validation results in WORK_LOG and TEST_EVIDENCE.

## Phase 4 — Later cleanup (not authorized by this documentation-only phase)

- [ ] Any code or protocol implementation changes require a separate scoped task.
- [ ] Physical tests require a documented setup, measured evidence and explicit acceptance limits.
- [ ] Do not modify STM32, Android, protocol codecs, generated CubeMX files or physical configuration during this phase.

## Archive rule

Move a document to Old/ only after the replacement contract/status record exists and references have been reconciled. Protocol specifications and golden vectors under protocol/ are excluded from bulk archival.
