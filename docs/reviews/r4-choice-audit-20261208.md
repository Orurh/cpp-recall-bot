# R4 — dispositions for the CI answer-quality report

Base: `f16b9345089e7bbc332d78061d2b63132decff41`. Self-review (not independent).
Source: PR #139 pull CI #1188, run 47943134629, artifact
16113539743 (cpp-recall-answer-quality-audit, answer-quality.json).
The report has 301 C++ cards, 221 single_choice, 65 short_answer,
22 heuristic findings on 21 distinct cards. Counts: 6 asymmetric_rationale,
14 rationales_in_choices, 1 help_high_overlap, 1 result_with_rationale.
No short_answer_identifier_in_stem findings. 87 missing separate references,
0 missing effective theory, 0 missing explanation. The absence of this
particular heuristic signal is not proof of no answer leakage.

## Manual dispositions

| Cards | Disposition |
| --- | --- |
| CR-000142 | Revise choices: correct outcome no longer includes a unique detailed causal explanation; all choices state an outcome. Preserve option IDs and code. |
| CR-000005, 007, 078, 087 | Retain: contrasting two categories or guarantees is part of the assessed distinction. Dash/contrast punctuation alone is not evidence of answer leakage. |
| CR-000062 | Retain: the concrete code asks for the named covariance rule; the other options are competing mechanisms. The detailed accessibility and qualification rules remain in feedback. |
| CR-000116 | Retain with caveat: optional publication reference names happens-before and the release/acquire check, but asks the learner to trace a four-event graph, without completing the exact trace. Opening it is assisted, not clean evidence. No claim that it is independent transfer. |
| CR-000229, 212, 213 | Retain: reasons are part of the alternatives in contract/code review; stripping them would collapse distinct alternatives or remove the assessed diagnosis. |
| CR-000149 | Retain: both fields (reserve and rehash) are contrasted in every option. Two lexical heuristic signals, not two defects. |
| CR-000214 | Retain: line number and code are a consistent option format; colon is not a rationale. |
| CR-000001, 202, 060 | Retain: parallel descriptions, paired categories, or paired relationships are the actual answers. |
| CR-000106 | Retain: the alternatives distinguish mutex lifetime, ownership and why cleanup occurs. Reasons are part of the tested mechanisms. |
| CR-000197, 195, 193 | Retain: yes/no alone would make alternatives indistinguishable; contract and design reasons are the assessed content. |
| CR-000117, 201 | Retain: alternatives pair validity with a different semantic explanation; not a unique explanatory key. |

This reviews all current findings, not all possible content defects. The
heuristic does not assess correctness or adequacy of all distractors or
evidence/transfer tags. Do not tune the scanner simply to reach zero findings.

## CR-000142 verification

Current canonical card revision `1f51e32304c9a394409b96d8c0191284d2e08ec14063c2147a2064c62ca78111` matched the latest content review
and reference binding. New revision `09b4aeb4c2d976617e2225d687c3726e4ef1ccd36e36c4459564d983bd698b46`; only option texts changed.
Primary theory fallback raii.scope_cleanup remains unchanged; there is no
explicit family theory successor to replace. Existing reference article and
its selection preserved through append-only review records. Source bytes
SHA-256 `a5ff1b10bec3cbc2440efffbf42b8b55a954161cd2b2fbf56a0d014d05265cef` matched the tested card source.

Local GCC 14.2 and Clang 17 compile/run probes with -std=c++23 -Wall -Wextra
-Werror -pedantic-errors passed (6/6). Install the same terminate handler
as the existing reviewed-example test, to print "terminated" and exit
without abort/core dump. Unwinding with escaping destructor exception:
terminated; ordinary destruction: caught; exception handled within the
destructor during unwinding: caught. The original code is unchanged.
The existing CI test also retains its non-throwing destructor mutation.
Add regression assertions for the outcome-only choices and the
caught-inside mutation. Full project CI not run locally.

## Remaining scope

87 separate reference gaps are not 87 theory gaps and not necessarily
87 defects. Review demand for task-specific hints, not blanket
duplication of theory or exact solution disclosure. In particular,
independent application/transfer and implementation tasks deserve
priority. R4 evidence-tag and grading review still needs completion.
The original LQ-001–023 matrix has not been recovered in full. Follow
issue #140, keep Linux deferred, AI Inference #141 after the prioritized
technical audit. No runtime, scoring, scheduling, deployment or Linux
changes. No educational effect claimed.
