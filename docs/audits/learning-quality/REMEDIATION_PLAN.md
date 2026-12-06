# Remediation plan — proposal, not implementation authorization
Baseline: be6632f1aa69e2b5a9ee3596e8cb9fa721f2dea7.
Dependencies: control review and owner approval. Do not merge this branch or rewrite historical revisions.

## R0 — control and regression baselines
Reconcile 331 IDs/revisions/bindings with CONTROL_INDEX.json; validate original missing metadata against pinned files, record normative sources for uncertain claims and safe compiler results. Reproduce LQ-011/012/022 before changing policy. Run existing CI plus new scenarios. No UB execution used as correctness proof. Exit: every failed/unknown gate has an explicit disposition; no claims of independent review.

## R1 — error recovery and assistance (P1; LQ-003/004/007/008/009/010)
Implement voluntary canonical answer reveal from first incorrect answer for supported static short/multiple-choice formats; retain archived revision checks and idempotence; matching requires separate design. Add subject-aware Linux learning support; prioritize 17 cards lacking both post-error paths. No automatic answer reveal or forced three failures. First error offer principle and retry; repeated errors increase prominence of solution and independent follow-up, not forced guessing.
Acceptance: all 84 ordinary static short/multiple-choice cards have explicit reveal eligibility decision; all 17 dead ends have functioning help; all 30 Linux cards route only to subject-correct content; existing 239 single-choice and generated vector paths preserved. Verify first/second/third error, missing theory, restoration, exit/reentry, stale archived revision, double click, unauthorized session, matching mismatch. No answer disclosure prior to submission through these endpoints. Opening help/reveal does not submit or award XP.

## R2 — independent evidence and scheduling (P1 investigation; LQ-011/012/016/022)
Define durable answer-bearing exposure separately from same-session assistance and practice. Use recent exposure to gate independent evidence; avoid permanent penalties. Distinguish guided application, recognition, independent application, independent transfer and delayed retrieval. Reuse existing contact history where sufficient, not new persistence by default. Choose delay after control tests and owner review; no arbitrary threshold claimed effective.
Acceptance: fail/reveal/leave/new session/same answer immediately cannot produce clean evidence or inappropriate XP/mastery; same-session assisted completion remains protected; legitimate delayed independent retrieval and new-family transfer can qualify; due failure and recovery work; archive changes and legacy sessions handled; idempotent and transactional. Test guided stems against evidence labels, preserve valid guided practice. Clarify encountered versus demonstrated UI.

## R3 — material role pilot (P2/P1 candidates; LQ-001/002/004/005/017/018/020/021)
Update methodology and tests before editorial changes. Reference: concise retrieval aid, no answer replay. Theory: teaches mechanism using independent worked example, limits and counterexamples as useful. Explanation: exact task trace and misconception. Repeated definitions allowed. Remove example-equality assertion only with replacement correctness/binding tests. Pilot 17 dead-end cards plus representative CAS, RAII/lifetime, node handle, forwarding, matching, Linux, and a positive exemplar. Reuse shared theory and preserve source/version/revision provenance.
Acceptance: every pilot card has explicit support decision; no unresolved technical defect; source/trace or safe execution evidence; distinct roles judged semantically, not by length or arbitrary similarity; no exact-answer leakage in pre-answer aid; test archive compatibility and UI mobile display. Owner accepts pilot before scaling.

## R4 — systematic bank revision (P2; LQ-006/019/020/021/022)
Apply approved rubric to remaining cards and material bindings. Prioritize 38 generic-suffix bindings, 118 C++ theory gaps, 73 C++ missing both, Linux 30; overlapping sets must not be summed. Do not require 331 unique articles or mandatory reference for every card. Fix CR-000268 stem; review guided examples and other distractor cues; preserve good theory and stable public IDs. Normalize sources to applicable language standard. Update revision and review ledgers, keep historical archives.
Acceptance: exact per-card decisions and binding checks, no unsupported norms, no unreviewed content or accidental answer leakage, controlled CI and regression comparison.

## R5 — curriculum and progression (LQ-013/014/015)
Investigate local promotion reachability and route/manual/recommended modes before choosing threshold or adding content. Review 13 single-family skills and seven initial pilot gaps. Add independent families at meaningful levels where educationally justified, or revise transitions after simulation; never clone questions merely to meet numeric thresholds.
Acceptance: explicit intended maximum per topic and reachable paths; verify local and global level interactions, prerequisites, downward recovery, no empty-level recommendation; independent family coverage and transfer assessed by semantics, not IDs alone.

## R6 — validation and rollout
Use small pilot, test on mobile and actual learning sessions. Report first independent accuracy, error→theory→independent transfer, disclosure frequency, retry loops, delayed independent recall, exits and denominator/sample size. Avoid conflating answer-revealed with correct feedback or theory-opened; review data minimization. Compare to baseline with fixed definitions; no causal claims without controlled comparison. Roll out only after owner review and passing tests; repeat audit.
