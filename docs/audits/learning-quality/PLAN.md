# Learning Quality Audit v1.1
Approved for execution in chat, 2026-12-06. Baseline: `be6632f1aa69e2b5a9ee3596e8cb9fa721f2dea7`.
Goal: improve acquisition, understanding, independent retrieval, transfer and retention, not merely correct answer counts.

## Scope and guardrails
Audit the complete baseline bank (including Linux), learning materials, engine, UI and tests before remediation. Freeze expansion; no changes to main, content, identifiers, history, scoring or engine during audit. Critical confirmed misinformation or progress corruption may be proposed separately. Preserve historical revisions. Separate evidence, inference, hypotheses and blocked checks. Use audit/learning-quality, no automatic merge.

## Work packages
| ID | Work | Acceptance |
|---|---|---|
| A01 | Inventory cards, types, skills, families, references, theory, explanations, sources, revisions and bindings | Every baseline object accounted for; missing/unavailable distinguished |
| A02 | Technical correctness of answers AND all teaching text; C++ applicable standard, UB, lifetime, preconditions; Linux API/POSIX/version context | Per-card evidence-backed verdict, compile/run where applicable, normative proof where required; unknown explicit |
| A03 | Pedagogical quality of three materials | Assess every card/material relation and shared article once; identify unsupported assumptions, leakage, duplication without added value, unclear terminology and weak examples |
| A04 | Question quality | Ambiguity, plausible distractors, cognitive skill, level L1–L10 justified, accepted answers and boundaries |
| A05 | Learning from errors | All task types, first/repeated errors, help, reveal, no-theory case, restoration, exit from difficulty |
| A06 | Adaptivity | XP/mastery/level, family selection, assisted vs independent evidence, guessing, transitions and prerequisites |
| A07 | Retention and transfer | Repair queue, spaced retrieval, independent related tasks, avoid treating memorized revealed answer as mastery |
| A08 | Curriculum coverage | Skills, families, prerequisites, levels and gaps; distinguish legitimate coverage from duplicate exercises |
| A09 | UX | Actual interface states, mobile readability, help accessibility, navigation and error recovery; distinguish static inspection from live tests |
| A10 | Architecture and tests | Content/revision contracts, persistence, API and UI invariants, regression coverage; find tests enforcing bad pedagogy |
| A11 | Measurement | Existing events, independent first attempt, assisted practice, transfer, delayed retrieval, dropout; privacy and denominator limits; no causal claims without experiment |
| A12 | Synthesis | Full coverage report, deduplicated findings, dependencies, remediation plan and explicit unresolved items |

## Pedagogical rubric
Reference before answer: compact useful rule, independent example, no exact answer or disguised replay. Principle after error: coherent mini-lesson, causal model, understandable terminology, independent scenario, boundaries/counterexamples where useful, no exact solution. Explanation: concrete task trace, why correct, likely misconception(s), no invented user reasoning. Repetition of key rules is allowed; verbatim reuse is a review signal, not automatically failure. Judge added understanding, not length or mandatory diagrams. Preserve distinct roles for learning and assessment. For reveal after error, evaluate all types with canonical answers, voluntary early help vs escalating recommendations; three failures is a UX hypothesis, not a requirement. Preserve assistance accounting, no XP/mastery for assisted completion. Evaluate transfer and delayed retrieval separately.

## Workflow
1. Freeze baseline, enumerate objects and hashes, check baseline CI.
2. Run reproducible automated structural checks and similarity candidates; do not treat scores as semantic verdicts.
3. Review content in finite packages and shared articles once; validate applicability per binding. Parallel logical track for engine, UX and metrics.
4. Save evidence, affected IDs, exact paths, priority, impact, proposed remedy, acceptance check and uncertainty in findings. Track each dimension separately as not reviewed / pass / defect / uncertain / blocked / not applicable.
5. Produce FINAL_REPORT.md and REMEDIATION_PLAN.md before changing production. Fix architecture only when required; revise rules/tests, pilot small package, verify technical and educational quality, then scale and re-audit. Comparative user experiment is a post-audit validation, not a claim of existing efficacy.

## Priorities
P0 confirmed misinformation or corrupted progress; P1 substantial learning blocker; P2 reduced learning effectiveness; P3 localized presentation. Do not equate lack of visual diagram with P1 automatically.
## Completion gate
Inventory reconciled to baseline; every card technical and pedagogical verdict; all shared material bindings assessed; scenarios, adaptivity, retention, curriculum, UI and tests reviewed; evidence register and prioritized remediation complete. Explicit blockers prevent claiming full completion. No endlessly expanding scope; record follow-up research separately.
## Review of plan
Sequential self-review from RESEARCH (pin SHA), PRODUCT (quality not length), C++ EXPERT (all claims not only answer), EXPERIENCE (avoid forced guessing), BUILD (avoid premature schema changes), VALIDATE (measure transfer and delayed retrieval), CHALLENGE (bounded batches and shared article dedup), AUDIT (traceable evidence). RUNNER consolidated revisions. Independent agents unavailable; no independent approval claimed.
## Artifacts
BASELINE.md, INVENTORY.json, FINDINGS.json, PROGRESS.md, reviews/content/, reviews/methodology/, reviews/engine/, reviews/experience/, FINAL_REPORT.md, REMEDIATION_PLAN.md.

## Post-audit control review (approved 2026-12-06)
After the first full audit and draft synthesis, perform a distinct control pass before remediation: reconcile all 331 baseline IDs and revisions with per-card verdicts and all material bindings; deduplicate findings and verify exact counts; challenge technical claims against applicable normative sources and safe executable checks; test identified engine counterexamples and relevant UI flows; check priority, educational impact and acceptance criteria; record every unresolved or blocked item. Produce CONTROL_REVIEW.md with PASS/FAIL/UNKNOWN/BLOCKED per gate. Do not equate repeated self-review with independent review. No production edits or merge until the audit and control results are available for owner review.
