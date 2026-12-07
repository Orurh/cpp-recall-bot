# R4 — implementation grading: physical newline boundaries

Base: `9bac95d15d32090dd57653d79483eda4a06d9dfa`. Reviewer: ChatGPT, self_review, independent=false.

Confirmed defect: `TokenizeCpp` already treated both CR and LF as whitespace, and
rejected line splicing for both, but its // comment scanner ended only at LF.
Thus `return 1; // comment\rreturn 2;` matched `return 1;`, even though the
second statement is outside the comment; a valid answer preceded by a CR-only
comment was rejected. The same issue could hide preprocessing directives.

Change: terminate // at the first CR or LF. The existing whitespace loop handles
the remaining LF of a CRLF pair. All other tokenization and grading policies
remain unchanged. Tests cover LF, CRLF and CR for accepted ordinary/trailing
comments, extra statements, both directive spellings and the actual
map_find_iterator_completion card. No content revisions, scoring rules, Linux
grading, database or production changes.

Local compiler probe: GCC C++23 rejects an undeclared name on line 2 after a
// comment for all three physical newline representations. The probe checks the
language premise; full project test execution is left to CI. This is not a full
C++ parser and the patch does not attempt to validate arbitrary code.
