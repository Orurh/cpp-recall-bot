# R3 — remaining OOP theory gaps

Base: `a2bf6a76457be98a512e8c311fe98e5249ce4f21`. Self-review (not independent).

PR CI #1166 confirmed 301 C++ questions and 34 without effective theory.
Seven new articles cover twelve existing cards in five skills. All current
card hashes were computed from canonical source JSON before selecting families.
The existing materials are untouched; new files extend their bindings.

| Article | Cards |
| --- | --- |
| Static interface | CR-000061, 089 |
| CRTP | CR-000063 |
| Overload conversion ranks | CR-000075 |
| Polymorphic operation paths | CR-000079, 080, 087 |
| Checked downcast | CR-000064 |
| Object slicing and identity | CR-000073, 086, 092 |
| Virtual base identity | CR-000096 |

Reviewed N4950 sections expr.static.cast, expr.dynamic.cast, class.mi,
class.base.init, class.copy.ctor and expr.prim.req. The examples distinguish
static interface requirements from runtime dispatch, pointer and reference
cast failure, independent sliced values and owned polymorphic objects,
and shared virtual versus separate nonvirtual bases. The matching family
uses a worked scenario instead of a copy of the answer table.

All seven examples compiled and executed locally with GCC 14.2.0 and
Clang 17.0.0, -std=c++23 -Wall -Wextra -Werror -pedantic-errors (14/14).
SHA-256 of exact tested source bytes:

- `r3.static_interface_contract.theory`: `5d883271bf3406c232d4382cebe4d3b734d6faa2f622525e3a08a5c7001966a9`
- `r3.crtp_receiver_contract.theory`: `9426a5f74519fa36058d88e2a765cea1f4ff605b2c1b519d227cf4a7c8f404ae`
- `r3.overload_conversion_rank.theory`: `346d363612ea20935d54a273a78806f4d345f08a4f9b14bca37a45f4fd9f50a4`
- `r3.polymorphic_operation_paths.theory`: `32edef7020f629561c562897d405ed27970f7cd70958b35953ac3a8abef79ef5`
- `r3.checked_downcast.theory`: `a2fef03411a65f0c0d40d2ea233600ab46cc9ca8fb631ad6e4cf99f85b5b9795`
- `r3.slicing_and_object_identity.theory`: `c876b50be48b813748e782e1bb91da1d72a26d9c14cf25e6ad74515dfc8f16cc`
- `r3.virtual_base_identity.theory`: `1a466e60d948c6c1984c52ed0cba6c34b423c740c8e4a7e7a02880c36c3c7d3d`

No question, reference, C++ test source, grading, scheduling, Linux or
deployment policy edits. Reviewed core_tests negative family assertions:
they concern other skills. The real no-theory/no-reference integration
fixture still needs to pass; other gaps remain. Expected remaining gaps:
22, with no remaining OOP foundation/polymorphism gaps. The four SOLID
families remain separate work. Confirm actual coverage in compiled catalog
CI. Coverage does not establish educational effect. No production activation.
