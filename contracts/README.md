# Canonical engineering contracts

**Revision:** 2026-12-20  
**Repository:** robot_motion_stack_clear_usbreq

This directory contains the current system and hardware behavior contracts. It is normative for requirements and ownership. It is not a statement that every requirement is implemented or physically verified.

## Source hierarchy

1. **Wire format:** protocol/*.md remains the sole authority for message IDs, byte layouts, versions, reserved fields and literal golden vectors. Existing CZAR V1 and application V1/V2 wire formats are frozen unless a separately reviewed version is introduced.
2. **System behavior and hardware requirements:** the documents in this directory define platform boundaries, control ownership, traction behavior, safety semantics and hardware assumptions.
3. **Owner decisions:** docs/audit/PRODUCT_SAFETY_POLICY_DECISIONS_2026-12-19.md records product-owner decisions. It is design intent, not implementation evidence.
4. **As-built state:** docs/CURRENT_STATE_2026-12-20.md records what the current source actually does.
5. **Evidence:** docs/TEST_EVIDENCE.md records test runs, physical measurements and remaining verification gaps.
6. **History:** Old/ retains superseded source documents. Historical claims must not be used as current runtime facts.

## Current contracts

- SYSTEM_BOUNDARIES_AND_PRODUCT_PROFILES_2026-12-20.md
- MOTION_CONTROL_AND_TRACTION_2026-12-20.md
- CONTROL_AUTHORITY_AND_SAFETY_2026-12-20.md
- ANDROID_STM32_TRANSPORT_AND_SESSION_2026-12-20.md
- VACUUM_TEST_PLATFORM_HARDWARE_2026-12-20.md
- UART_WIFI_DIAGNOSTIC_LOGGER_2026-12-31.md

Subsystem module contracts remain beside their modules. Protocol wire contracts remain under protocol/. This avoids copying byte-level definitions into system documents.

## Status vocabulary

Use these labels consistently:

- **REQUIRED** — normative behavior or constraint.
- **IMPLEMENTED** — source implementation exists; this label alone does not imply tests or hardware validation.
- **HOST_TESTED** — host test exists and a matching test run passed.
- **CI_CONFIRMED** — a named CI run passed for the exact stated commit.
- **ON_TARGET_MEASURED** — physical measurement exists, with setup and scope recorded.
- **COMMISSIONED** — acceptance criteria for the relevant physical subsystem were met.
- **PARTIAL** — only part of the requirement is implemented or evidenced.
- **CONTRADICTION** — current source/document sources disagree.
- **UNVERIFIED** — evidence is insufficient or absent.
- **NOT_IMPLEMENTED** — no implementation was found in the inspected scope.
- **SUPERSEDED** — retained for history; not a current authority.

Never promote HOST_TESTED or CI_CONFIRMED to ON_TARGET_MEASURED. Never promote software feedback to proof of physical interlock/contact state.

## Change rule

For any change: READ → VERIFY → CLASSIFY → CHANGE → VALIDATE → RECORD. A contract mismatch is recorded as CONTRADICTION; the requirement must not be silently weakened to match code. A capability found in code without a requirement is not automatically a new requirement.
