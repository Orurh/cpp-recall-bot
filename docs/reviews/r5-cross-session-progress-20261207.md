# R5 — cross-session progress and sparse API regression

Base: `b30aa7c3fe15ebb61a6ed2d1eb724653e4cc9837`. Reviewer: ChatGPT, self_review, independent=false.

The service already rebases global and topic progress on resume and before
submission, and the repository rejects stale expected progress transactionally.
The existing tests cover process restarts and stale database writes separately.
Add a service-level scenario using actual L3 application families: park a
training after a wrong answer, complete a different training to unlock L4,
resume the parked training, keep its deferred repair, verify its original
attempt count and idempotent answer receipts, and ensure the old L3 answers
cannot replace the newer global/topic adaptive state or unlocked maximum.

Also exercise the preceding sparse recommendation fix with an actual previously
learned L5 card, L3 working difficulty, a future review date and no eligible
new material: bootstrap and recommended start must work, the stored plan must
classify the card as early practice, and starting must not change its due state.

These are synthetic accounts in the existing integration database suite.
No runtime behavior, database schema, content, Linux rollout, scheduling
thresholds or mastery rules are changed. Full CI is required; this self-review
does not measure educational effect.
