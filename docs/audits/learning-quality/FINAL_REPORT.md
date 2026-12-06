# Learning Quality Audit — consolidated report
Status: REWORK / control gate open. All baseline cards preliminarily inspected; NOT final technical or release acceptance.
Baseline: be6632f1aa69e2b5a9ee3596e8cb9fa721f2dea7.

## Executive summary
The bank has 301 C++ and 30 Linux cards. All 331 appear exactly once in 18 review files; no missing or unknown IDs or mismatch among populated identity fields. 322 static provisional passes, eight source-and-trace passes, one provisional pass with normative source unavailable. No wrong expected answer established. This is not a proof of universal correctness.
The primary remediation concern is learning after error, not increasing the card count. Distinct reference, principle and task explanation roles are not consistently implemented. Evidence provenance and local curriculum reachability require control tests.

## Verified counts
| Metric | Count |
|---|---:|
| C++ cards with both reference and theory | 169 |
| C++ reference only | 45 |
| C++ theory only | 14 |
| C++ neither | 73 |
| C++ no reference | 87 |
| C++ no theory | 118 |
| Linux no runtime reference/theory | 30 |
| All cards without explanation | 0 |
| Ordinary static short_answer/multiple_choice without explicit reveal | 84 |
| Of those without bound theory | 17 (5 C++, 12 Linux) |
| Matching cards | 8 (6 without theory) |
| Equal reference/theory examples (C++ cards) | 69 |
| Equal principle/common mistake (C++ cards) | 73 |
| Generic-suffix theory | 38 cards / 19 articles (35 short_answer) |
| C++ reference catalog / distinct bound IDs | 196 / 157 |
| C++ theory catalog / distinct bound IDs | 107 / 92 |

Unbound articles are not necessarily unused elsewhere; no deletion recommendation follows. Equality counts are signals, not semantic defects. A reference is optional where justified; the primary requirement is meaningful error recovery.

## Findings grouped without double-counting
- Help availability: LQ-003/004/007/008 (P1; LQ-004 priority candidate). 17 dead ends are a subset of 84, not an additional 17. Generated vector-size short answer exception. Preserve archive and assistance semantics.
- Material roles: LQ-001/002/005/018/020/021. Repeated definitions can be useful; generic checklists cannot substitute for knowledge. Tests enforce some example equality. Preserve good existing theory (CR-000014/020/054, copy lifecycle CR-000021/022).
- Error recovery: LQ-009/010. Repeated wrong answer and matching mismatch paths lack escalation/explanatory payload in inspected source. Actual user incidence unknown.
- Evidence provenance: LQ-011/012/022. Fresh-session answer replay and guided stems may qualify as independent evidence under observed source predicates; runtime counterexamples not reproduced. Treat as high priority investigation, not proven production corruption.
- Curriculum: LQ-013/014/015. 13 single-family nonpilot skills; seven pilots lack initial L1–L3 evidence; 38/81 C++ L1–L9 cells insufficient under local threshold. Optimistic local ceilings: references 3, special members 5, lifetime/move 6, concurrency/language core/templates 7, OOP 8, containers 10; Linux 4. Not a global deadlock proof.
- Question/wording quality: LQ-006/016/017/019. Heuristic signals require judgment; CR-000268 stem contains answer; three CPP05 technical qualifications require precision. No established wrong expected answer.

## Method and evidence
Pinned baseline CI 46/46 passing, structural scanners successful. See BASELINE_CI.json, SCAN_SUMMARY.json, CURRICULUM_SCAN.json, REACHABILITY.json, INVENTORY.json, PRELIMINARY_RECONCILIATION.json, FINDINGS.json and reviews/. Every content batch records static traces and pedagogical observations; exact revision fields missing in 98 original records and explicit material binding fields missing in 58. These are audit documentation gaps, not product defects. Control index must link inventory provenance without pretending the original reviews contained these fields.
 
## Gate status
A01 inventory reconciled; article inventory/binding review coverage must be distinguished from proof of each unused article.
A02 all card answers preliminarily reviewed; fresh normative and executable verification incomplete.
A03 per-card material inspections complete at preliminary level; semantic rubric and shared article coverage need control.
A04 per-card observations, automated cues and curriculum counts; consistent per-card level and family judgment incomplete.
A05–A07 source inspection and scenario hypotheses; integration reproduction pending.
A08 structural analysis complete; full mode/route reachability and semantic independence incomplete.
A09 static UI inspection; interactive scenarios pending.
A10 source/tests inspected, baseline CI passes; targeted regressions not executed.
A11 contact/assistance source inspected; event denominator/privacy and outcome validation incomplete.
A12 consolidated report and remediation proposal; control gate remains open.

## Decision
Do not merge or modify production under this audit. Prioritize testable help dead ends, evidence integrity, then shared lesson design and curriculum. No claim that learning improves until measured. No independent reviewers available. See CONTROL_REVIEW.md and REMEDIATION_PLAN.md for explicit pending gates and acceptance criteria.
