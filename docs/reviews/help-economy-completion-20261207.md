# HELP-ECONOMY-01: transactional completion credit (inactive)

Parent: `617408fb50cf857ff43d3e62ea859fc06b6ebc2c`. Self-review; not an independent audit.

An opt-in server-side completion credit is now written in the same transaction
as the immutable completion receipt. The default is false: the existing Mini
App does not activate this policy before the balance UI is shipped. A request
to enable the credit requires the persisted v2 Mini App session, exact cursor,
positive goal, empty queues, all goal cards solved, and durable correct answers
for exactly the completed card set. This deliberately distinguishes an actual
completed training from a direct repository call that marks an empty or
unfinished session complete. The unique session grant and existing receipt
replay prevent duplicate credits; any rollback cancels both.

The test uses three actual C++ cards, verifies empty/partial rejection, receipt
builder failure rollback, concurrent duplicate completion, replay and stop
without a reward. Credit is not linked to XP or clean-first-answer criteria:
assisted but ultimately solved practice remains eligible for normal completion.

Before activation: use the same policy for existing short normal sessions, decide
how to handle a legitimate shortened session after a bank change and special
single-card modes, and ensure the UI receives a consistent current balance.
Repeated genuinely solved easy practice remains a product-level farming risk;
no arbitrary time cap, daily quota or clean-answer requirement has been added.
No historical backfill, production deployment, or independent review.
