# A09–A11 partial source review
Baseline be6632f1aa69e2b5a9ee3596e8cb9fa721f2dea7.
- app.js 2600–2660 renders ordinary feedback and help flags. No attempt-specific escalation. Matching board 2405–2420 reports mistakes and pair progress; mismatch haptic 2589–2591, no explanatory pair feedback. Supports LQ-009/010.
- Shared renderTheory 2674–2693 supports the existing distinct roles without requiring a new schema/UI for textual differentiation. Actual readability requires visual testing.
- LQ-016: assisted feedback wording should distinguish familiarization from independent evidence.
- openTheory/revealAnswer lack the extra stale-response guard of openReference; however API 369–403 serializes requests and setBusy 347–360 disables buttons. Ordinary rapid next-click race not established; native Telegram navigation remains to test. No confirmed concurrency defect recorded.
- AttemptRepository LoadDelayedPracticeState 1751–1843 already uses archived skill identity, bounded contact/answer history, latest activity, coverage timestamps, clean prerequisite and delay checks. This is a more conservative specialized RAII path, not general retention policy. Consider reuse after testing, without claiming it is a drop-in solution.
- No new browser or database tests performed; actual metrics and complete user flows pending.
