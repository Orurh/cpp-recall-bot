# HELP-ECONOMY-01: credit eligibility

Parent: `5e3285b4f8ba1af174d6e56df329026ecce049dd`. Self-review (not independent).

Owner accepted the previous proposal to exclude repeatable generated variants
and shared challenges from completion credits. The service uses persisted
session origin, not number of questions, selected difficulty, XP, or mistakes.
The storage transaction independently rejects an explicit credit request for
those origins. Both modes can still be finished normally, retain the free
reveal, and use existing token balance. Their completion receipt reports false.
Related ordinary training after a shared challenge remains eligible.

Daily assignment (one durable session per server day) and delayed practice
(existing 72/336-hour eligibility) retain the existing completion award.
This is a retained policy, not a new special reward or a new daily bonus.
No minimum length, time limit or XP threshold. Ordinary early repeat and
abandon/restart abuse remain possible under the explicit owner contract.
Do not claim complete anti-farming protection.

Integration coverage: repeat actual generated exercises and shared challenges
with the economy enabled, reject direct credit attempts, ensure normal
completion/replay and unchanged balance. A genuine ordinary one-card bank
earns one credit. Full CI required; production flag remains disabled.
