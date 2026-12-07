# HELP-ECONOMY-01: controlled rollout (not enabled)

Parent: `1421a44355e8d48d0317d48e78cde407570bce8e`. Self-review (not independent).

The server accepts MINI_APP_HELP_ECONOMY_ENABLED=0/1, defaults to 0 and
rejects invalid nonempty values. The actual HTTP service receives the setting.
Runtime smoke launches an enabled process, opens a real archived answer
after an error, checks the persisted ledger, restarts disabled, verifies
the same disclosed answer remains available without a second debit, and stops
without a credit. The flag is not an environment mutation or deployment.

## Policy gate before enabling

The contract in issue #111 rewards completed training, not empty starts,
abandonment or duplicate completion receipts. Those cases are protected.
It does not specify whether special daily, generated, shared challenge or
delayed one-card tasks count as a normal training for credit. Current
implementation would reward any fully solved Mini App plan. Repeated generated
one-card sessions are an obvious route to farming. Even normal short plans
can be deliberately repeated. A free disclosure per new training also allows
abandon/restart abuse by design; preventing it would change the owner's
explicit one-free-per-training contract.

Proposed boundary for owner review: award a credit for ordinary completed
training (recommended, filtered, route and curriculum practice, including
legitimate short plans); do not award for explicitly repeatable generated
or shared one-card challenges. Daily and delayed practices can be considered
separately because they already have durable assignment constraints.
Avoid inventing an XP threshold, minimum length, daily cap or forcing an
independent correct answer for every credit; those could punish legitimate
learners. Observe frequency of repeated starts and reveals, then decide if
additional rules are necessary. No exam endpoint exists in the inspected
Mini App training modes; the separate coding/System Design services are
unchanged. An exam must not be routed through this reveal endpoint.

No production activation, no historical credits, no claim of educational
effect or complete prevention of farming. The rollout gate stays closed
until the owner approves the eligibility policy and full CI passes.

## Successor

Owner accepted exclusion of repeatable generated and shared challenges.
See [credit eligibility](help-economy-eligibility-20261207.md) for the actual
implementation and remaining policy limitations. Deployment still requires
explicit operational authorization and successful full CI.
