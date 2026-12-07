# R3 — templates, type transformations and callable invocation

Base: `64aa7d3aebd04d61e265a6b2804c9c688b76e4e0`. Reviewer: ChatGPT, self_review, independent=false.

CI #1149: 301 C++ questions, 82 without selected theory. This batch
adds nine articles across six skills and fifteen families for eighteen
existing cards. The current question revisions were recomputed from
canonical source JSON before adding the bindings. No question content,
answer keys, difficulty, families, reference bindings, learning runtime,
XP, mastery, scheduling, Linux content, or deployment policy changed.

| Article | Cards |
| --- | --- |
| Constraints and requirements | CR-000019, 117 |
| Deduced value/reference | CR-000024, 138 |
| Dependent-name syntax | CR-000027, 028 |
| Specialization versus overload | CR-000037 |
| Instantiation on demand | CR-000139, 150 |
| Discarded statements | CR-000040 |
| cv/ref type layers | CR-000160, 161 |
| Projected result type | CR-000159, 173, 189, 190 |
| Callable member contract | CR-000157, 158 |

Standard basis N4950: temp.res.general, temp.inst, expr.prim.req,
temp.func.order, dcl.spec.auto, dcl.type.decltype, temp.deduct.call,
temp.names, stmt.if, meta.trans, func.invoke, and related sections.
The original question source links and current review history are
preserved. The constexpr example exercises two valid specializations,
not an IFNDR program. The instantiation example deliberately supplies
a valid alternative type for dependent member bodies. The projection
example uses distinct types and a staged alias, not a copied card key.

All nine exact article examples compiled and executed locally with
GCC 14.2.0 and Clang 17.0.0, -std=c++23 -Wall -Wextra -pedantic-errors
(18/18). Source hashes verified before commit:

- `r3.constraint_viability.theory`: `32808aa360370aea7ff256915ed9e195631b5762839b5bac44a95cf199a8cd7e`
- `r3.deduced_value_and_reference.theory`: `843df8682a3786cb974a11d53c956ca098b63d96db3e58fd6656921a104dc3af`
- `r3.dependent_name_disambiguation.theory`: `52dfa07cc7988e82b87892ff940d4442fc8ce3af40962183429a6df6933fe53d`
- `r3.specialization_vs_overload.theory`: `70b7f7e923c72d30e468e6ea061de118d029496b39bc64b5a989728be3297236`
- `r3.instantiation_demand.theory`: `796a7243cc62541e5e41ec70abd6e25b203fee745a4fd0009fb8bb5d54b3121c`
- `r3.constexpr_discarded_statement.theory`: `c0894271a8ac2e09a6c66db5b88bd4679adb08744ab7ef5881fdbf9f2f040ce9`
- `r3.cvref_type_layers.theory`: `5ee2cc717fdf12ec975fc56d41640dbc8dfb2587e60b9e7be753b3169145b1fe`
- `r3.projected_result_type.theory`: `311416dbd2529e29a3b0193e68f0f4beaa7ec574f67c3c0a5bab75fbbef71a0c`
- `r3.invoke_member_contract.theory`: `fc8f25768a74e7a7a42063ec6d29b547d492e6eaccf6d713ce10b1e33d0fb6b8`

CI test reads actual article examples rather than duplicated fixtures.
Expected remaining coverage gaps: 64; actual coverage must be verified
by compiled catalog CI. Availability of theory does not establish
educational effectiveness. No production activation.
