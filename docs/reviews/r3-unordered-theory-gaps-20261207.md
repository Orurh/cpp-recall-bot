# R3 — remaining effective theory gaps

Base: `3fd450c7b836411a3cceab22dea248e40f3e7fc4`. Self-review (not independent).

Two confirmed gaps in the current C++ bank: CR-000148 (const iterator,
mapped subobject and borrowed address) and CR-000149 (element capacity
versus bucket count). Neither family has a selected theory or a primary
skill fallback in the inspected authoring data. The existing card sources,
keys, revisions, metadata, optional pre-answer help and other family
bindings are unchanged. Add separate post-answer principles and examples
with explicit family bindings and an append-only theory successor.

Examples cover const qualification, successful lookup, address validity
across rehash without using the old iterator, and reserve/rehash lower
bounds without assuming a specific bucket count or maximum load factor.
The erased element is not accessed. Locally both examples compiled and
ran with GCC 14.2 and Clang 17, C++23, -Wall -Wextra -pedantic-errors.
Full CI and compiled catalog equivalence are required.

The CI coverage step prints the effective selection from content_check
(FindTheoryForQuestion, including primary fallback), not the count of
family-specific articles. A missing selection is a structural gap;
presence does not certify the quality of the material. The original
five-item priority list could not be reconstructed in full; do not
declare R3 closed until the complete current report has been inspected.
Linux remains deferred. No runtime, progress, economy, scheduling or
production changes.
