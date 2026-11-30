# Linux pilot

This directory contains the Linux process/file-I/O pilot. Runtime startup loads
both C++ and Linux packages. Linux discovery and new training starts are enabled
by default; `MINI_APP_LINUX_ENABLED=0` disables new starts without erasing saved
sessions or progress. Existing C++ JSON and CR identifiers are unchanged.

## Package format

Place reviewed cards under `content/linux/questions/`. The shared registry is
`content/question_registry.json`; do not reuse retired identifiers or maintain
a separate Linux CR sequence. The package path is trusted ownership, and each
Linux JSON card must explicitly declare `"subject_id": "linux"`. The field is
part of its canonical JSON revision. Legacy C++ cards need no new field.

Required additional Linux metadata:

- `standard`: `Linux man-pages 6.15`. The pinned upstream release is
  https://www.kernel.org/pub/linux/docs/man-pages/man-pages-6.15.tar.xz.
- `source`: the matching man7.org man2 page for open, close, read, write,
  dup, fcntl, fork or execve. `source_section`: DESCRIPTION, NOTES,
  RETURN VALUE or ERRORS. The online HTML is a convenient reading link,
  not the pinned version; verify claims against the archive during review.
- `sample_language`: c, shell or text if and only if code is present.
- Short answers require `task.grading: "literal"`. Comparison trims surrounding
  ASCII whitespace and preserves internal characters. No shell, compiler or
  SQL execution; no implementation exercises or C++ generator tags in this pilot.

## Preview

```sh
content_check --linux-preview content
```

This explicit command loads C++ and Linux together, validates both packages and
the global registry. Each of the three pilot skills needs at least two distinct
families reachable at initial levels 1–3, including at least one application
family. The validator checks metadata and structural coverage, not factual
accuracy, independence of question wording, source-section existence or
editorial approval. CI now requires the nonempty pilot package. To validate an individual draft
without requiring a full bank or creating a review, use:

```sh
content_check --linux-draft /path/to/question.json
```

The draft check uses the production parser and per-card validator. It does not
check registry membership, package coverage, pinned archive sections or editorial
acceptance; those remain separate release gates. Literal answer keys must be
nonempty with no surrounding ASCII whitespace; internal whitespace is significant. The subject API and Mini App selector are available; Linux-specific theory/reference
binding and further educational coverage remain separate work.

## Pinned source and editorial gate

Download the release archive once, then validate without network access:

```sh
curl -fL https://www.kernel.org/pub/linux/docs/man-pages/man-pages-6.15.tar.xz -o /tmp/man-pages-6.15.tar.xz
python3 scripts/validate_linux_sources.py --archive /tmp/man-pages-6.15.tar.xz
```

The SHA-256 is pinned to the value published in
https://www.kernel.org/pub/linux/docs/man-pages/sha256sums.asc
(the PGP signature was not independently verified). The checker reads only
the eight approved regular man-page members without extracting or executing
the archive. It indexes actual top-level roff sections, not live HTML.
CI validates the archive and runs the C++/Linux preview when cards exist.
Use `--require-cards` for an explicit nonempty release candidate gate.

For each Linux card, record a current editorial decision in a JSON file
under `docs/reviews/linux/`, with a top-level `reviews` array. Each record
requires `question_id`, `public_id`, `skill_id`, `question_family_id`,
`standard`, `source`, `source_section`, `archive_sha256`,
`content_revision` (the existing canonical JSON SHA-256),
`decision: accepted`, `reviewer_mode` (self_review, assisted_review or
independent_review), and a nonempty `rationale`. These are current review
records, not the C++ append-only history; do not duplicate question IDs.
Before accepting, read the pinned section, check the question, all options,
answer, explanation, assumptions and independent family assignment. Record
the specific technical reasoning in rationale; never just recompute SHA
after changing a card. Self-review is not independent approval.
The checker verifies section existence and review integrity, not truth or
quality of the rationale. No Linux card or review is created by this gate.
