# R3 — STL and sorting theory gaps

Base: `da0fa0c24fa3fb48ba80827f2995070e14222050`. Self-review (not independent).

PR CI #1170 confirmed 301 C++ questions and 22 without effective theory.
Nine articles cover fourteen existing cards in six skills. All current
card hashes were computed from canonical source JSON before selecting families.
The old materials and original questions/reference bindings are unchanged.

| Article | Cards |
| --- | --- |
| Flat storage and reference safety | CR-000033 |
| Binary-search boundary | CR-000048, 162, 163, 164 |
| Transparent lookup | CR-000053 |
| Sort iterator requirements | CR-000113 |
| Classical sorting tradeoffs | CR-000128 |
| Algorithm pipeline and find guard | CR-000135, 175 |
| Span alias and const | CR-000165, 166 |
| Comparator equivalence | CR-000167 |
| Ranges projection | CR-000168 |

Sources: N4950 algorithm, associative container, flat_map, span and
list contracts. CR-000128 additionally uses its existing source,
[P. Ganapathi, Algorithms (Sorting), p. 3](https://www3.cs.stonybrook.edu/~pramod.ganapathi/doc/algorithms/Algo-Sorting.pdf#page=3),
for classic algorithm estimates. The retrieved text was available; PDF
page rendering could not be retrieved. The material distinguishes these
estimates from standard-library guarantees and retains the current
cpp_standard source-kind allowlist for the standard-library parts.
The flat_map example deliberately uses vector storage as a model; the
local GCC 14.2 standard library does not supply the flat_map header.
No undefined-behavior example is executed, and the model is not a
claim that flat_map itself was compiled locally. Existing conditional
flat_map preparation tests remain unchanged.

All nine exact article examples compiled and executed locally with
GCC 14.2.0 and Clang 17.0.0, -std=c++23 -Wall -Wextra -Werror
-pedantic-errors (18/18). Verified SHA-256:

- `r3.flat_storage_reference_safety.theory`: `8bc8806ddd412bdd93ccefcae8314448fa2a918446279d09db0f5c15813f1751`
- `r3.binary_search_partition_boundary.theory`: `3877a0f0bd5fe1030500c75dc32bf331f6f930e6e957b154458d7de0599306b5`
- `r3.transparent_lookup_contract.theory`: `39af5561108e358b563cbb5644e6d328200281f6bccabebaac9e70655f6a0500`
- `r3.sort_iterator_requirements.theory`: `bf6555ac0b814e01c60553c5626ba4e8800e05d8834a4d7cafb41e70628af653`
- `r3.sort_algorithm_tradeoffs.theory`: `5b28b6010c58cb746021a534b45fbac58c4e135e3efe3fe51d43a4dc0ddd0eac`
- `r3.algorithm_pipeline_contract.theory`: `65f1703544b4cdff5460c2799be999adbf4feb6a0ed0b52e4448e95f17e0f03a`
- `r3.span_alias_and_element_const.theory`: `4a4a3d324371248317f09293ea9edd22121c86e1ee504212ab438ca3cbb351fa`
- `r3.order_equivalence_contract.theory`: `cb27df35341a2a54b89f37843fb15212b4ada38be21277a6bff46e35536efcab`
- `r3.ranges_projection_order.theory`: `83a19bfb694085ed14907f60aa12c6285356074fac3b79c9b5dd281c282a9316`

Updated core_tests: transparent lookup was explicitly expected to
lack help. It now requires the exact new non-primary article and
retains unrelated-family/no-default isolation checks. Clang-format-20
is unavailable locally; CI preflight must validate formatting.
The real no-theory/no-reference integration fixture still needs to
pass; other gaps remain. Expected remaining gaps: 8. No question,
reference, runtime, grading, scheduling, Linux or deployment policy
changes. Coverage does not establish educational effect.
