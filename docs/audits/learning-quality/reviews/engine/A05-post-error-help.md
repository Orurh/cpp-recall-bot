# A05: Post-error help (static source review)
Baseline be6632f1aa69e2b5a9ee3596e8cb9fa721f2dea7. Scope: Mini App ordinary question flow; matching round and Telegram bot separately pending. Not a new live integration test.

## Verified paths
- src/miniapp/miniapp_service.cc:722–735: AnswerHelp accepts SingleChoiceAnswerHelp or generated vector-size short_answer with one accepted answer.
- 1108–1116, 1131–1151, 1281–1282, 2970–2974: reference/principle only for C++.
- 1340–1355: availability not attempt-count gated; explanation on completed submission.
- 2860–2943: current wrong feedback, session/revision checks, archived content, idempotent reveal, persists assistance before return, no submission.
- tests/answer_help_checks.cc:28–70 and tests/wrong_answer_help_checks.cc: existing targeted tests. Baseline CI success, not rerun here.

## Review verdict
Preserve archive identity, session concurrency checks and atomic assistance accounting. Do not equate reveal with completion. Reuse generated short-answer precedent where applicable, but static short answers may have multiple accepted forms; canonical presentation needs explicit design. Multiple-choice reveal should present a set, not pretend a single option. Matching needs its own round review. Linux requires subject-aware help and literal grading compatibility. A three-attempt recommendation is a UX hypothesis, not a hard gate.

## Known scope
65 C++ static short_answer + 7 multiple_choice + 12 Linux short_answer lack ordinary exact reveal. All 30 Linux cards lack reference and principle; 12 therefore have no such built-in help before or after an error. C++ intersection pending scan 580aee4. Generated practice excluded from static count. No production changes.
