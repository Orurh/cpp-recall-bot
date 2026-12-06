# Control review — initial reconciliation
Status: REWORK / NEED_DATA. Not independent; no production edits.
Baseline: be6632f1aa69e2b5a9ee3596e8cb9fa721f2dea7.

| Gate | Result | Evidence / remaining work |
|---|---|---|
| Exact ID coverage | PASS | 331 unique IDs in 18 files, no missing/unknown/duplicate |
| Populated metadata consistency | PASS | No mismatches in populated revision/identity/binding fields |
| Original review provenance | UNKNOWN | 98 missing revision fields, 58 missing explicit material fields, 9 missing internal question IDs; CONTROL_INDEX joins inventory, does not retroactively prove inspection |
| Finding IDs and counts | PASS | 22 unique findings; LQ-018 corrected to 38 cards / 19 articles; C++ coverage partitions sum 301 |
| Technical correctness | UNKNOWN | 322 provisional static, eight source-and-trace, one normative source unavailable; normative and compile verification pending |
| Pedagogical role and level | UNKNOWN | All 331 preliminary observations; consistent shared article/level/family control incomplete |
| Runtime scenarios | UNKNOWN | Source-supported counterexamples; no targeted integration runs |
| Full route reachability | UNKNOWN | Static local ceilings established; mode/route simulations pending |
| Mobile and Telegram UX | UNKNOWN | Source inspection only; interactive state tests pending |
| Measurement and privacy | UNKNOWN | Existing contact source inspected; denominators and privacy verification pending |
| Independent review | BLOCKED | No independent agent available; sequential self-review only |
| Remediation proposal | PASS | REMEDIATION_PLAN.md contains dependencies and acceptance criteria; implementation not approved |

## Targeted test matrix (not executed)
T01 static single-choice wrong/reveal/retry same session; assert assisted and zero XP, no clean mastery.
T02 wrong/reveal/leave/new eligible session same card immediate correct; inspect clean_success, family XP, adaptive evidence; reproduce or refute LQ-011 before patch.
T03 demonstrated skill, due review, disclosure and immediate replay; fixture clock and recovery state; separate retention from recovery; LQ-012.
T04 guided stem CR-000181/182 first correct without help; check application evidence and mastery prerequisites, LQ-022.
T05 each ordinary task type first/second/third failure, 17 no-help IDs, generated exception, restoration and missing revision; record availability and feedback, no automatic submission.
T06 matching mismatch then all pairs matched; inspect mistake count, completion status, help availability and retry queue.
T07 local level 3 references and level 5 special members; simulate all admissible families and global/manual selection, verify ceiling only for intended mode.
T08 UI open reference/theory/reveal, native BackButton, resume and stale feedback; assert idempotent API state.
T09 contact metric reconciliation: correct vs revealed, actual theory open vs assisted reveal; inspect durable event semantics and privacy.
T10 technical source checks: CPP05 unique contract, allocator equality, empty equal_range, actual unordered load factor; C++23 IFNDR, temporary return/reference exceptions, parameter lifetime, atomic memory order and wait; Linux pinned man pages. Safe compilable examples only, no execution of UB/data race. Compiler observations cannot prove IFNDR or unspecified outcome.

## Disposition
Full control gate remains open. Initial structural checks pass, but report must not imply final technical, educational or runtime acceptance. No independent reviewer claim. Do not implement remediation until owner has reviewed the unresolved gates.
