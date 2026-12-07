# R4 — advanced container contract review, 2026-12-07

Base: `f828963211719510a3b9dc784664033b4e377e3d`. Reviewer: ChatGPT, self_review, independent=false.

Reviewed eight advanced container questions against their actual source and explanations.
The answer keys and reviewed revisions are retained; no new question, reference, theory,
runtime behavior or historical checksum is introduced.

| Card | Contract | New executable check |
| --- | --- | --- |
| CR-000223 | Stable multi-key ordering | Both valid repairs on all 24 permutations of four records; original counterexample |
| CR-000224 | Rehash vs erase lifetime | Read only the live object after rehash; no use after erase |
| CR-000226 | Transactional filter | Throw after a successful write, original vs staged repair |
| CR-000227 | Half-open map interval | Original counterexample and repaired boundaries across 144 interval combinations; empty input |
| CR-000228 | Owning snapshot | Mutation while source is live, then independent owned result after clearing source |
| CR-000229 | LRU failure atomicity | Controlled failure at each insertion boundary, consistency and rollback, existing key, successful eviction |
| CR-000230 | Transactional append | Original-size vs growing-size index, false rollback, repeated indices, limit boundaries, injected second-step failure |
| CR-000231 | First-seen deduplication | Both valid repairs on 27 key sequences; deterministic payload/no-group counterexamples |

Controlled exceptions are injected before the relevant operations, not claims about
a particular allocator's failure schedule. No invalid pointer is read and no assumption
is made about the relative ordering of equivalent elements under unstable sort.
Tests use the displayed card sources and explicitly constructed repair variants.
The existing CI suite runs them through review_api_examples_tests. Full CI is required;
passing these tests does not establish all possible C++ behavior or learner outcomes.
