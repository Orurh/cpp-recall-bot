# R3 — final theory coverage

Base: `afcd6a7d0226c14167a42bcd094fade0adb604c4`. Self-review (not independent).

PR CI #1176 confirmed 301 C++ questions and eight without effective theory.
Eight new articles cover those exact eight cards. Current revisions were
recomputed from canonical source JSON; no question or reference edit.

| Card | Material |
| --- | --- |
| CR-000016 | Const access vs const object |
| CR-000023 | Copy and value semantics |
| CR-000025 | Default argument evaluation and lambda local static |
| CR-000100 | Eager fallback evaluation |
| CR-000194 | OCP selected extension boundary |
| CR-000195 | LSP behavioral contract |
| CR-000196 | ISP client role interface |
| CR-000197 | DIP dependency direction |

N4950 [dcl.type.cv], [class.copy.ctor], [class.copy.assign],
[dcl.fct.default], [expr.call] and [optional] distinguish language and
library contracts. The SOLID articles use the existing Robert C. Martin
primary-source articles and the Liskov/Wing behavioral-subtyping abstract,
not C++ language rules. Separate successor ledgers distinguish the
two source domains. The examples demonstrate particular scenarios, not
general proofs of architectural quality.

All eight exact examples compiled and executed locally with GCC 14.2.0
and Clang 17.0.0, -std=c++23 -Wall -Wextra -Werror -pedantic-errors
(16/16). No undefined-behavior example executed. Verified SHA-256:

- `r3.const_access_contract.theory`: `6031e8875e49427453b2ad600e5092ff7a111350817e7257c248e31576ff4870`
- `r3.copy_value_contract.theory`: `f9e69edbed35e017f66851ab461a73cfe5306a6600aec0956b1bd8a41cf9be11`
- `r3.default_expression_static_state.theory`: `b6ef06087e41948f38ab758117b3cdad6de55fe65ebcc3623d9fd7608f9f609e`
- `r3.eager_fallback_contract.theory`: `5db5263062a6ebd2ab8086dc8e8a6ae52de8ed5ea18d7c0a83e6507fb6ec450e`
- `r3.selected_extension_boundary.theory`: `c3a92037c38164e9a029977b286b3e02c8961f66af2c9f8b9e7ecee5dde87bd9`
- `r3.behavioral_substitution_contract.theory`: `f94091f662fce5e5dc82384b2abc80125935e5799216f0f635066b60a87e0772`
- `r3.client_role_interface.theory`: `9e5c3775dc966c52a7b937650f461481ed83b4dc2259a650a2806611388316fe`
- `r3.dependency_direction_contract.theory`: `263ba92450ea02aba1fd7c6b2d957908d6e08e951f3944b16ea1cb8c3b888223`

The no-theory/no-reference wrong-answer integration scenario previously
required a real uncovered code-reading card. It now uses a synthetic
revision of the actual find_missing_end_guard card, with a deliberately
unbound family within the same skill and its recomputed content revision.
The bank is local to the test and the public content is untouched.
Explicit preconditions assert that neither theory nor references exist;
the original missing-help rejection, state, disclosure, restart, repair
and XP assertions remain. Full integration CI is necessary.
Clang-format-20 is not installed locally; preflight must check formatting.

Added a zero-missing-theory regression gate to the compiled C++ catalog
equivalence test, using effective selections rather than counts of files.
The gate will reject future C++ questions lacking effective theory.
Expected 301/301; full CI must confirm. No grading, scheduling, production
activation, Linux coverage or deployment policy changes. Presence and
tested examples are not evidence of durable learning or independent review.
