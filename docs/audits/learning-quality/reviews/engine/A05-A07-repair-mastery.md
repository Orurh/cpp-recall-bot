# A05–A07: repair, matching, mastery (source review)
Baseline be6632f1aa69e2b5a9ee3596e8cb9fa721f2dea7. Static source inspection, not new runtime tests.

## Verified
- LearningQueue: primary before repairs; failure appends same ID to repair tail, success removes active entry. 1000 tracked attempts cap. No attempt-sensitive escalation in queue itself.
- MatchingRound: same-side selection is not a mistake; mismatch increments mistakes and clears selections; pair matches retained during round. MiniAppService 2838–2851 submits only when all pairs matched, with correct flag mistakes == 0. No immediate explanation in mismatch response path; UI review pending.
- SkillMastery: encountered for >=1 successful family; applying for >=1 clean application family; demonstrated for >=2 clean families including application; retained requires delayed retention event and clean application; due failure can initiate recovery.
- AttemptRepository 2854–2933: clean_success requires correct, attempt 1 and !assisted. SQL aggregates distinct family rows and clean application separately. Assisted success can contribute successful family, not clean evidence. 3026–3045 XP gated by correct and !assisted; second try may receive 6 XP for new family; due review and other awards have separate gates.
- MiniAppService 636–638 and 1263–1278: assistance is session question reference/theory viewed; adaptive evidence is applied only on completed unassisted submissions. Reveal marks theory viewed. AdaptiveLevel promotes after three distinct families at current level with at least one application, and demotes on accumulated negative completion evidence.
## Remaining
Trace review scheduling, retention/recovery window provenance, fresh session after disclosure, generated content and family independence, selection fallbacks, matching UI, Telegram path, and integration tests. Do not equate assisted completion with independent mastery. No evidence yet of XP awarded for same-session disclosed answer.
