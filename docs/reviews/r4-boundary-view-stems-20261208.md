# R4 — boundary and view application prompts

Base: `c4924fbd6903ce9bc213553bc89186493b16391e`. Self-review (not independent).

PR #137: push CI #1179 and pull request CI #1180 succeeded.
The latter reported CPP_THEORY_COVERAGE total=301 missing=0 and 46/46
CTest passes before the merge. The compiled catalog regression gate
now requires effective theory for all C++ cards.

Earlier R4 work removed compulsory scaffolding from ten introductory
stems and two reference prompts. CR-000162 still gave the lower_bound
boundary rule before asking for its index; CR-000165 supplied the
const-view access rule, partially scaffolding the aliasing question.
These were legitimate introductory scaffolds in the earlier review,
not incorrect answer keys. In ordinary clean application practice
the learner should retrieve the rule or explicitly open help.
Adjacent CR-000163, 164, 166, 167, 168 already ask the learner to reason
from code; no change.

CR-000045 (recognition: object lifetime definition) and CR-000181
(application: pointer/reference access) were also checked: distinct
families, different targeted theory, and CR-000181 already has a
neutral stem. No further edit justified by this comparison.

Both exact card programs compiled and executed locally with GCC 14.2.0
and Clang 17.0.0, -std=c++23 -Wall -Wextra -Werror -pedantic-errors:
CR-000162 -> 1; CR-000165 -> 18 (4/4). Exact source SHA-256:
- CR-000162: `d4e458d1001f0753846efb9e77537c8d7ea09e52fe8e8cd1294d34d152b971fa`
- CR-000165: `788ad11d6ae2c677519cc94cb4c1e4d944bd3b14c0548b63d4df64a14e598ff3`

Only the two question texts change. Current predecessor hashes match
the frozen baseline, current reference bindings, and R3 theory scopes.
Content and reference successors retain the previous reference
selection; the theory successor re-reviews unchanged articles for
the new revisions. Existing executable tests cover these exact outputs,
and the neutral-stem regression now covers these two cards.
No C++ test source edits, grading, XP, mastery, scheduling, production
activation or Linux changes. Full CI is required.

This is a focused R4 correction, not certification of the entire bank.
The original 23-point audit has not been recovered in full. R6 still
requires real delayed-learning data, and the help economy flag must
remain opt-in until operational authorization. The effect of removing
introductory scaffolds on novice error/abandonment rates and delayed
retention is unmeasured.
