"""Replay reviewed reference selections independently of the generated catalog.

Use the same immutable migration manifest and successor format as the C++
reference binding checks. This checks traceability, not technical correctness.
"""
import hashlib
import json
import re

from generate_learning_content import read_json, unique_object


FILENAME = re.compile(r"[0-9]{4}-[0-9]{2}-[0-9]{2}-[a-z0-9-]+\.json")
COVERAGE = re.compile(r"[0-9]{4}-[0-9]{2}-[0-9]{2}-help-coverage[0-9]{2}\.json")
SHA = re.compile(r"[0-9a-f]{64}")
INITIAL = "2026-10-26-bindings.json"


def require(condition, message):
    if not condition:
        raise ValueError(message)


def nonblank(value):
    return isinstance(value, str) and bool(value.strip())


def valid_sha(value):
    return isinstance(value, str) and SHA.fullmatch(value) is not None


def load_review(path, digest=None):
    require(path.is_file() and not path.is_symlink(), f"{path}: invalid review file")
    raw = path.read_bytes()
    if digest is not None:
        require(hashlib.sha256(raw).hexdigest() == digest, f"{path}: historical review changed")

    def invalid_constant(value):
        raise ValueError(f"{path}: invalid JSON constant {value}")

    return json.loads(raw.decode("utf-8"), object_pairs_hook=unique_object,
                      parse_constant=invalid_constant)


def apply_review(cards, articles, document, name, historical=False, initial=False):
    reviewer = document["reviewer"]
    standard = document["standard_document"]
    design = standard == "Primary design sources"
    coverage = "-help-coverage" in name
    require(not coverage or COVERAGE.fullmatch(name), f"{name}: invalid coverage filename")
    require(type(document["schema_version"]) is int and document["schema_version"] == 1
            and (initial or document["reviewed_at"] == name[:10])
            and standard in ("N4950", "Primary design sources")
            and (not coverage or standard == "N4950")
            and reviewer["mode"] == "self_review" and reviewer["independent"] is False
            and nonblank(reviewer["name"]) and nonblank(document["scope"]),
            f"{name}: invalid review provenance")
    require(isinstance(document["references"], list)
            and isinstance(document["cards"], list) and document["cards"],
            f"{name}: invalid review scope")
    new_articles = set()
    for article in document["references"]:
        aid = article["id"]
        require(nonblank(aid) and aid not in articles and valid_sha(article["content_revision"]),
                f"{name}: duplicate or invalid article {aid}")
        if not initial and not coverage:
            require(("source_kind" in article) == design
                    and (not design or article["source_kind"] == "design_principle"),
                    f"{name}: mixed article source subjects")
        articles[aid] = article["content_revision"]
        new_articles.add(aid)

    legacy_map = document.get("replaces_card_revisions", {})
    require(isinstance(legacy_map, dict)
            and ("replaces_card_revisions" not in document
                 or (historical and name == "2026-11-23-content02-containers.json")),
            f"{name}: legacy predecessor map outside frozen history")
    consumed = set()
    seen = set()
    for record in document["cards"]:
        qid = record["question_id"]
        revision = record["content_revision"]
        refs = record["reference_ids"]
        require(nonblank(qid) and qid not in seen and valid_sha(revision)
                and nonblank(record["public_id"]) and nonblank(record["rationale"])
                and isinstance(refs, list) and all(nonblank(ref) and ref in articles for ref in refs)
                and len(refs) == len(set(refs)), f"{name}: invalid selection for {qid}")
        seen.add(qid)
        previous = cards.get(qid)
        has_revision = "previous_content_revision" in record
        has_refs = "previous_reference_ids" in record
        if previous is None:
            # The hash-pinned initial matrix already includes historical
            # re-review metadata. It is a snapshot, not a successor journal.
            # All later first appearances must have no predecessor fields.
            require(not coverage and qid not in legacy_map
                    and ((initial and historical and name == INITIAL)
                         or (not has_revision and not has_refs)),
                    f"{name}: missing predecessor for {qid}")
        else:
            require(record["public_id"] == previous["public_id"], f"{name}: changed public ID {qid}")
            if qid in legacy_map:
                require(not has_revision and not has_refs
                        and legacy_map[qid] == previous["content_revision"],
                        f"{name}: invalid legacy predecessor {qid}")
                consumed.add(qid)
            elif historical and name == "2026-11-24-containers-preparation.json":
                require(not has_revision and has_refs and record["previous_reference_ids"] == []
                        and previous["reference_ids"] == [] and refs
                        and revision == previous["content_revision"],
                        f"{name}: invalid historical preparation {qid}")
            else:
                require(has_revision and has_refs
                        and record["previous_content_revision"] == previous["content_revision"]
                        and record["previous_reference_ids"] == previous["reference_ids"],
                        f"{name}: stale predecessor for {qid}")
                require(historical or revision != previous["content_revision"]
                        or refs != previous["reference_ids"], f"{name}: no-op successor {qid}")
            if coverage:
                require(previous["reference_ids"] == [] and refs
                        and revision == previous["content_revision"],
                        f"{name}: coverage must fill empty selection at same revision {qid}")
        cards[qid] = {"public_id": record["public_id"], "content_revision": revision,
                      "reference_ids": list(refs)}
        new_articles.difference_update(refs)
    require(consumed == set(legacy_map), f"{name}: unused legacy predecessor")
    require((historical and not coverage) or not new_articles,
            f"{name}: unused new articles")


def replay_reference_history(directory, manifest_path, *, include_articles=False):
    """Return reviewed selections and optionally the immutable article revisions."""
    manifest = read_json(manifest_path)
    frozen = manifest["reviews"]
    require(type(manifest["schema_version"]) is int and manifest["schema_version"] == 1
            and isinstance(frozen, list) and frozen and frozen[0]["file"] == INITIAL,
            "invalid reference review history")
    cards = {}
    articles = {}
    seen = set()
    for index, record in enumerate(frozen):
        name, digest = record["file"], record["sha256"]
        require(isinstance(name, str) and FILENAME.fullmatch(name)
                and name not in seen and valid_sha(digest), "invalid historical review record")
        seen.add(name)
        document = load_review(directory / name, digest)
        apply_review(cards, articles, document, name, historical=True, initial=index == 0)

    last = frozen[-1]["file"]
    for path in sorted(directory.glob("*.json")):
        if path.name in seen:
            continue
        require(FILENAME.fullmatch(path.name) and path.name > last,
                f"{path}: new review precedes frozen history or invalid filename")
        apply_review(cards, articles, load_review(path), path.name)
    return (cards, articles) if include_articles else cards
