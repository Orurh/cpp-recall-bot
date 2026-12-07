# R5 — recommendation consistency for sparse review banks

Base: `078e2d514b02b3736b2138621e5d8d6bbe9ff96f`. Reviewer: ChatGPT, self_review, independent=false.

Observed contract mismatch: the mixed planner allows previously attempted cards
up to the unlocked maximum, independent of the current topic ceiling or current
prerequisite mastery. The single recommendation fallback applied the *new-card*
gates to all candidates. Bootstrap and recommended-session start invoke the single
recommendation before building the mixed plan. When only early known cards remain,
the single recommendation could throw NoTrainingQuestion although the mixed plan
was nonempty.

Fix the fallback eligibility, not the selection priorities. Previously attempted
cards (review state present) stay available up to the unlocked maximum; new cards
still need current topic difficulty and prerequisites. Due reviews keep their
existing priority. No new evidence, extra review budget or schedule changes are
introduced by selecting a card. Existing recovery/missing-evidence selection rules,
explicit filters, saved plans, XP, mastery and Linux rollout are unchanged.

Regression cases: sparse early-only bank after demotion; prerequisite unassessed
or needing recovery; new candidate blocked by either gate; eligible fresh
practice priority; due review priority; locked known review rejection; untouched
review state. Existing backlog, family uniqueness and saved-session regressions
remain in the suite. No independent review or learner-outcome measurement;
full CI is required.
