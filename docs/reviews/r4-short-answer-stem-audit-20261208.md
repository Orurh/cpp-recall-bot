# R4 — literal answer in short-answer stem

Base: `272ce92b9568a77fc5b58022438388d7c5b74e70`. Self-review (not independent).

CR-000268 explicitly named try_lock before requesting that very method
name. This is a confirmed recognition-task defect, unlike the mere
presence of a related term in a different question. CR-000273 asks for
owns_lock without naming it; no edit. Also inspected CR-000264, 269,
271, 275, 279, 280: no literal requested answer in prose comparable
to CR-000268. No claim of full bank certification.

Only CR-000268 text changes. The accepted answer, explanation, kind,
level, evidence, transfer, IDs and family remain unchanged. Current
revision and explicit reference/theory predecessors checked; append-only
successors preserve all article contents.

The earlier heuristic audit skipped every non-single-choice task. It now
reports exact, case-sensitive ASCII identifier-like accepted answers of
at least four characters that occur as complete tokens in short-answer
prose. It deliberately excludes code fields, numeric answers, substrings
and expression answers. It is a review queue, not proof of answer leakage;
legitimate mentions and English terminology can be flagged. Matching and
multiple-choice quality are not covered by this new heuristic.

The local baseline audit tests passed (6/6). The new tests reproduced the
missing short-answer count and the leaking old stem before the patch;
all nine tests passed after it. Exact original and final Python file
SHA-256 values matched the fetched and published bytes. The local test
uses synthetic catalogs and the actual CR-000268 question; the full bank
scan and C++ integration are for CI. No runtime, grading, XP, mastery,
production activation or Linux changes.
