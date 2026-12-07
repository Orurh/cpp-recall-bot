# R3 — concurrency theory gap batch

Base: `7be49013a6569c14dea076cd6962e732be777928`. Self-review (not independent).

CI #1139 confirmed 301 C++ questions, 101 without an effective theory.
This batch fills the eight confirmed concurrency gaps:

| Article | Cards |
| --- | --- |
| Launch and wait contracts | CR-000003, 026 |
| Shared result ownership | CR-000038, 120, 121 |
| Result or exception | CR-000103 |
| Thread identity and join | CR-000141 |
| Synchronization roles | CR-000015 |

N4950 futures.async, futures.unique.future, futures.shared.future,
futures.state, futures.promise, intro.multithread.general,
thread.condition.condvar and thread.jthread.cons underpin the review.
The examples avoid asserting default async policy selection, using
invalid futures, unsynchronized conflicting accesses, or requiring
a particular scheduling order. The condition-variable example publishes
the predicate before leaving the jthread scope; it does not depend on
stop requests waking an ordinary condition_variable.

All five examples compiled and executed locally with GCC 14.2 and
Clang 17 in C++23 mode, -Wall -Wextra -pedantic-errors -pthread (10/10).
The published example bytes match the locally tested SHA-256 values:

- `r3.async_launch_and_wait.theory`: `9d961ef3ab3d3176be311df02bd17d3a865926f2f6c9d6f9c6f2751ab2fecf5b`
- `r3.future_result_ownership.theory`: `f50c4543ff1150b5027efb5f9056fe69e5cdac5ac4962ab6edef26578c35a5b9`
- `r3.promise_result_or_exception.theory`: `a835575ba5ba89c4360b08919ebd642297e8e8c1fdcac6fde44f704fe5efc883`
- `r3.thread_execution_identity.theory`: `af5310d792f5a808e59050ecfe3cd188cc61413df41f429c234bb664163d2301`
- `r3.synchronization_roles.theory`: `69e4c2cfa61cd0e3d73c06ea9fe0c62eacb3194ecafbdc454fde4a9aa810cf9d`

Exact card revisions were recomputed from canonical source JSON and
matched the current review history. Historical materials and all
question content, answer keys, levels, family identifiers and existing
references are preserved. Additive family bindings and successor review
only. Expected remaining gap count: 93, pending CI confirmation.
Theory availability is not a guarantee of learning quality. No runtime,
deployment, economy, scheduling or Linux changes.
