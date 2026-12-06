# Learning Quality Audit — interim report
Status: INCOMPLETE; not a release acceptance or independent review.
Baseline: be6632f1aa69e2b5a9ee3596e8cb9fa721f2dea7.

## Executive summary
The bank contains 331 reconciled static cards (301 C++, 30 Linux). The automated C++ material scan and structural curriculum scan succeeded. Current pedagogical defects center on incomplete support, duplication, unavailable reveal, and evidence provenance; the local promotion rule also has structural upper bounds. No production edits have been made.

## Verified baseline measurements
- 87 C++ cards lack reference; 118 lack principle; all 331 have nonempty explanation. 69 C++ cards share identical reference/theory examples; 73 share principle/common mistake. These are structural observations, not proof of ineffective teaching.
- 17 ordinary static cards lack both post-error principle and reveal (5 C++, 12 Linux); the five C++ cards have pre-answer reference. Linux subject gates exclude reference and principle for all 30 cards. Generated vector-size reveal is an exception.
- 66 skills, 23 mastery pilot skills, 13 single-family nonpilot skills; seven pilot skills lack sufficient initial L1–L3 evidence.
- 38/81 C++ topic-level cells L1–L9 lack the static family/application threshold. Under ordinary static transitions from L3, optimistic local ceilings: references 3, special members 5, lifetime/move 6, concurrency/language core/templates 7, OOP 8, containers 10. Linux pilot ceiling 4, with no L4 cards. This is not a global deadlock proof.
- Baseline CI: 46/46 tests passed. New scanner runs succeeded; no new DB/UI integration verification of the identified counterexamples.

## Findings grouped by remediation concern (not final priority)
| Concern | IDs | Evidence / status |
|---|---|---|
| Distinct learning materials | LQ-001,002,004,005 | Structural reuse, test equality contract and missing material verified; educational impact to review |
| Error recovery and help | LQ-003,007,008,009,010 | Static server/catalog restrictions verified; escalation and matching UX review incomplete |
| Question quality | LQ-006 | Heuristic candidates only |
| Independent evidence and retention | LQ-011,012 | Source-supported counterexamples/candidates; integration tests needed |
| Curriculum and progression | LQ-013,014,015 | Structural gaps and local upper bounds; full mode/route reachability and semantic quality pending |

## Coverage and unfinished work
A01: registry/files and authoring catalog reconciled, baseline CI evidence saved; full per-card artifact exists, not yet imported into Git. A02: fresh normative/technical review pending. A03: automated scan done, preliminary semantic review 9/331. A04: automated candidates, semantic review pending. A05–A07: source review partial; matching/Telegram/UI, cross-session and retention integration tests pending. A08: static coverage and optimistic local bounds done; semantic independence, route reachability pending. A09–A11 pending. A12 interim synthesis only.

## Evidence map
BASELINE_CI.json, SCAN_SUMMARY.json, CURRICULUM_SCAN.json, REACHABILITY.json, FINDINGS.json, PROGRESS.md, reviews/engine/. Full scan artifacts: Actions 47652107791, 47672711080, 47674165730. All refer to pinned baseline, not latest main.

## Next steps
1. Inspect remaining engine/UI and metrics paths; record reproducible test scenarios.
2. Perform systematic per-card technical and pedagogical review, deduplicate shared article review while preserving binding assessment.
3. Reconcile all findings and coverage against PLAN.md acceptance gates.
4. Only then finalize FINAL_REPORT.md and REMEDIATION_PLAN.md, with priorities, dependencies, verification criteria and blockers.
