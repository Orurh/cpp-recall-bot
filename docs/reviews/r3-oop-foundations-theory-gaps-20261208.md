# R3 — OOP foundations

Base: `d1710417e9d4ff3c92c96b9559259adc82466521`. Self-review (not independent).

PR CI #1158 confirmed 301 C++ questions and 64 without effective theory.
Six articles cover fourteen existing cards in five skills. All current
card hashes were computed from canonical source JSON; private inheritance
uses the current hash, not the older October review hash. The existing
compiled catalog history checks remain unchanged.

| Article | Cards |
| --- | --- |
| Object state and identity | CR-000072, 074, 088, 090 |
| Controlled state transition | CR-000065, 066, 070 |
| Friend access | CR-000068 |
| Interface contract | CR-000058, 059 |
| Composition | CR-000060 |
| Base subobject access | CR-000069, 081, 083 |

The language contracts use N4950 sections intro.object, class.static.data,
expr.prim.this, class.access, class.friend, class.abstract, class.derived
and related sections. Invariant preservation and substitutability are
design requirements, not automatic guarantees of access specifiers
or public inheritance.

All six exact examples compiled and executed locally with GCC 14.2
and Clang 17 using C++23, -Wall -Wextra -pedantic-errors (12/12).
Verified source hashes:

- `r3.object_state_identity.theory`: `4d5f47401732362c4d822a4565ffdd812ddfceb86ec1f4f125e29974f92a0659`
- `r3.controlled_state_transition.theory`: `d1dc5b1a9952792601f57a424a74390ee8cd21841f44a1fbacb1e6f924c48ada`
- `r3.friend_access_scope.theory`: `f08ba1a7a34beb419d2df2b9c39d68ae43e3fcbfac18433b38bcf2cc4169757b`
- `r3.interface_behavior_contract.theory`: `cda95eb37f83883e6e7c6a772154b78b9b75179e77afaa4a3d62b85c35bbde68`
- `r3.composition_relationship.theory`: `6dfcc901c1a1027c20e0cf884fe82bb9491d780b1147803398ab965d589b8c6d`
- `r3.base_subobject_access.theory`: `92a3c949259ef1d915d7e97b1d706fd9cd08f7d4c861ab784b8126ca21a80d5a`

No C++ test source edits, question edits, reference edits, scheduler
changes, grading changes, deployment changes or production activation.
Existing core_tests explicit empty-family assertions concern other
skills. The remaining no-theory/no-reference fixture is still subject
to the full integration suite. Expected remaining gaps: 50; confirm
with compiled catalog CI. Theory presence does not prove learning effect.
