# Linux pilot — preview only

This directory is reserved for the Linux process/file-I/O pilot. It does not
enable Linux in production. Existing startup still calls `LoadQuestions` for
`content/questions`; existing C++ JSON and CR identifiers are unchanged.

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
editorial approval. Until there is a reviewed bank, this command must fail on
the absent Linux package. Public API, editor/review tooling, theory/reference
binding and UI activation are separate gates.
