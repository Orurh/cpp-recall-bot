# R3 — scope, compilation, linkage, ODR and ABI theory gaps

Base: `037f650498dcc5be645d973998b5353f42b985ff`. Reviewer: ChatGPT, self_review, independent=false.

Main CI #1147: 301 C++ questions, 93 missing effective theory.
This batch fills eleven of those gaps, across six skills and six articles.
Existing questions, keys, levels, families, optional references,
runtime, XP, mastery, scheduling and Linux content are unchanged.

| Article | Cards |
| --- | --- |
| Scope and object lifetime | CR-000044 |
| Entity identity and linkage | CR-000032, 046, 132 |
| ODR and inline identity | CR-000041, 056 |
| Translation-unit boundaries | CR-000143 |
| Object symbols and resolution | CR-000047 |
| Language linkage and ABI | CR-000001, 031, 055 |

All current card revisions were recomputed from canonical source JSON
and checked against the pinned review values. CR-000044 uses its
2026-11-25-storage-qa-batch12 successor rather than its older revision.
New family bindings and an append-only successor preserve prior history.

Standard contracts reviewed against N4950: basic.scope.scope, basic.link,
basic.def.odr, dcl.inline, dcl.link and lex.separate. Implementation-specific
illustrations were checked separately against the
[Itanium C++ ABI](https://itanium-cxx-abi.github.io/cxx-abi/abi.html)
(chapters 2, 3, 5.1) and [ELF format documentation](https://man7.org/linux/man-pages/man5/elf.5.html).
Article source fields retain the existing cpp_standard validation contract;
this report records the additional ABI/ELF sources rather than widening
the source-kind allowlist. Neither object symbol spellings nor object
file formats are asserted as portable C++ rules.

All six exact examples compiled each .cc separately, linked and executed
locally with GCC 14.2 and Clang 17 in C++23 mode, -Wall -Wextra
-pedantic-errors (12/12). Local Clang ELF observations from nm -C:
main.o has U measure(int), worker.o has T measure(int); raw nm on
the ABI example has read_sample, _ZN3api11read_sampleEi and
_ZN3api11read_sampleEd. These observations are implementation-specific.
SHA-256 of exact locally tested example text:

- `r3.scope_and_lifetime.theory`: `cec660fbef802e30f0b768bc72c20ebf9756a9c2bf2049bc6e497916de728154`
- `r3.linkage_entity_identity.theory`: `c582045231893297ec7b4910b4dba90842c0cf0a789b68112ef2e29a31c22598`
- `r3.odr_inline_identity.theory`: `105fbf97e32026397a478c9068633f0f19ec6916643f822124c0b4d7bfb02651`
- `r3.translation_unit_boundaries.theory`: `79f07e59364dcb23098d00b2a53cb26305a67285ab4973f18e428019d3ae0530`
- `r3.object_symbols_and_resolution.theory`: `fdf971502fca24acbbc632125c0ddbe5ff0f5e33e60ff395162d02fc9f803247`
- `r3.language_linkage_and_abi.theory`: `85900600150517da008b8141224af140d6068bea85f0cb4afbf0678f1caef7fc`

CI test reads actual article examples, writes their named file sections,
compiles the source files separately, links and runs. It checks valid
examples, not every possible ODR or ABI violation. Expected remaining
gaps: 82, pending compiled catalog CI confirmation. No production activation.
