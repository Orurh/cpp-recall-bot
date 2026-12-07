# HELP-ECONOMY-01: storage slice (not active)

Base: `c82ea5c2c8f907de3ec07d47a6ea407eab9f52e9`. Self-review, not independent.

Issue #111 remains the product contract. This slice introduces a session-owned
completion-credit table and exact-revision disclosure ledger. The balance is
derived from grants minus paid disclosures, so there is no second mutable
counter to reconcile. The partial unique index enforces one free disclosure.
All debit decisions and the new assisted feedback snapshot and disclosure
contact are written under the existing user lock in a single transaction.
A stale cursor, unowned session, missing archive, or insufficient budget does
not commit help. Reopening the same session/question/revision costs nothing.

No endpoint calls the new methods yet. No existing assistance, XP, mastery,
review or reward behavior changes. No historical credits are synthesized.
The fixture credit is synthetic, not a completion-policy implementation.
Before activation the completion award must be committed with the completion
receipt, legacy openings must be handled without a second charge, and the UI
must show the free opportunity/balance and unavailable state. Eligibility for
short/special trainings and anti-farming policy must be explicitly resolved
against #111; this slice deliberately does not choose those rules.

Integration coverage uses actual C++ cards and the existing disposable test DB:
free first even with a token, same-revision repeat, concurrent same-cursor
paid opening, zero balance denial, ownership and persisted exposure.
Full CI is pending; no independent review or production migration was run.
