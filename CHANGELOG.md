# Changelog

## 2026.12.21-Mortoize-RC5 — 2026-12-21

- Restore Fairbanks Fear/Sleep and hostile-player Dispel while preserving existing healing, shield and Ashbringer RP.
- Restore Omor's missing Orbital Strike/Shadow Whip spell chain and its spell-script bindings.
- Select three distinct Vile Gas targets in 25-player Festergut encounters, retaining the existing ranged thresholds and fallback.
- Stop Volkhan forging after the first Shattering Stomp, including late movement/Temper callbacks and reset cleanup.
- Add native Festergut and Omor targeting regressions. Fairbanks and Omor port timers remain reference values, not retail-measured timing claims.
- RC: complete companion validation is recorded in Deployment; normal-client encounter acceptance remains separate.

## 2026.12.21-Mortoize-RC4 â€” 2026-12-21

- Merge the reviewed AzerothCore history while preserving own policies, hooks and upstream author history.
- Coordinate native character identity writes, commit outcomes, postcommit cache publication and absolute Auth recounts; document uncertain-writer recovery.
- Expose acknowledged whole-operation completion for synchronous bootstrap callers, including the requested Auth count write.
- Expose deterministic complete spawn candidates and world-phase invalidation for paired modules.
- Clear mailbox refill state before retained tracked logout; preserve IP security inputs while applying database storage redaction.
- Add deterministic and private native-MySQL transaction, spawn lifecycle, privacy and cooldown regressions.
- Fix sanitizer findings in empty DBC index growth, packed spell-name array copies and the G3D null-free path without changing the DBC layout.
- Read unaligned packet scalars through byte copies; retain wire values, endian conversion, bounds checks and cursor behavior.
- Exclude companion Git internals from Docker module copy layers while retaining the core revision bind mount.

## 2026.12.21-Mortoize-RC3 â€” 2026-12-21

- Preserve the latest accepted own Dark Nucleus lifecycle fix (previously published as the independent RC2).
- Standardize the established Mortoize identity, current product overview and separate version history.
- Document independent maintenance, original authors and the unconditional upstream PR prohibition.
- Route complete companion build, tests and Docker publication through WotLK Deployment.
- Add factual repository checks and own support/security navigation; preserve code, data and licence history.
- RC: full integrated validation is recorded by the matching Deployment release; no new client acceptance or deployment is implied.

Earlier implementation and release history is preserved in [historical notes](docs/history/CHANGELOG.before-maintenance.md).
