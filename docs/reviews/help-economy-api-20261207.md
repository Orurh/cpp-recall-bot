# HELP-ECONOMY-01: opt-in API integration

Parent: `274a9355bc6b63210684c0a948917dd30df545a1`. Self-review (not independent).

The new constructor option defaults to false. It is exercised only by integration
tests; no production activation path is added yet. The session API now offers an
answer_reveal_budget object with balance, free opportunity, exact-revision
prior opening, eligibility and nullable token cost. Wrong-answer opening uses
the existing atomic ledger; a completion receipt reports whether a token was
granted. Correct feedback, reference and principle help use their prior paths.

Previously observed wrong-answer disclosures in the same session and exact
revision are grandfathered via study_contacts joined to the incorrect attempt.
They are not charged retroactively; an existing disclosure uses up the session's
free opportunity. Correct feedback contacts are not early reveals. No historical
credits are invented. The budget is read after the durable contact is recorded.

The opt-in test exercises free opening, zero-balance denial, normal repair,
completion and receipt replay, paid opening and pre-rollout disclosure.
The award requires the whole saved goal; a shortened legacy session can finish
without a credit rather than failing completion. Eligibility of special
one-card modes and repeat-farming policy remain unresolved; the default remains
disabled until UI, policy and rollout review. No production changes.
