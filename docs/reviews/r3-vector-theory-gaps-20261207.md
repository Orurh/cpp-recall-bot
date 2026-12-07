# R3 — vector and iterator theory gap batch

Base: `804bbc6e2952594571b22f680a7e708fe4642ffa`. Self-review (not independent).

CI #1133 produced the effective coverage report: 301 C++ questions, 110
without a selected theory. This batch addresses nine confirmed gaps
(CR-000030, 151, 152, 153, 155, 174, 176, 177, 214), including two
matching tasks without the archived answer-disclosure path. The earlier
reviewed matching references remain optional; the new articles explain
mechanisms with separate examples rather than providing an answer table.

| Article | Cards |
| --- | --- |
| Storage and lifetime | CR-000153, 155, 174, 214 |
| Access and work | CR-000151 |
| Logical/physical range | CR-000030 |
| Iterator boundaries | CR-000152 |
| Erase continuation | CR-000176, 177 |

Checked N4950 [vector.capacity], [vector.modifiers], [vector.overview],
[sequence.reqmts] and [alg.remove]. Examples exercise only defined
behavior; they do not prove asymptotic complexity or standard guarantees.
GCC 14.2 and Clang 17 compiled and executed all five examples with
C++23, -Wall -Wextra -pedantic-errors (10/10). Example source SHA-256
matched the locally compiled bytes:

- `r3.vector_storage_lifetime.theory`: `74d2e109cc0efa1f179f195bd45497f363619c59eb31231777d1e322a422fab7`
- `r3.vector_access_and_work.theory`: `508e6f0a1b8d9eea6006558f36e157a98da3818405e7363f30f42d2155a43f30`
- `r3.vector_logical_physical_range.theory`: `0470cedad31bb90e1ea55fe0c15d9ad789cb4ec9c1bfb5dc3c72c29bc6793c19`
- `r3.vector_iterator_boundaries.theory`: `f084f0a1904a340324898f852397a9078b55caf502a970f4d76dfedafadbbe90`
- `r3.vector_erase_continuation.theory`: `071ed4f77601c82064017c8850f9436f5e8b0c7c5e1296db044b0a6a9e099f9f`

Exact current card revisions are taken from the previously validated
reference bindings. Existing card content, levels, families, answer keys,
and optional reference bindings are unchanged. Additive family theory
bindings and successor review only; the original reviews are untouched.
Expected remaining coverage gaps: 101, to be verified in CI. This is
structural coverage, not certification or learner-outcome evidence.
No runtime, deployment, economy, scheduling, or Linux changes.
