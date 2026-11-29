"""Prepare and explicitly apply single-card, unreviewed editorial drafts.

No review is accepted or written by this module. Plans are reproducible
against the current bank; concurrent edits invalidate them. Work in a
dedicated authoring branch, not a production checkout.
"""
import hashlib
import os
from pathlib import Path
import tempfile

from generate_learning_content import identifier, read_json


def require(condition, message):
    if not condition:
        raise ValueError(message)


def digest_bytes(value):
    return hashlib.sha256(value).hexdigest()


def checked_path(root, relative):
    relative = Path(relative)
    require(not relative.is_absolute() and ".." not in relative.parts, "invalid draft path")
    path = root
    for part in relative.parts:
        path = path / part
        require(not path.is_symlink(), f"symlink in draft path: {path}")
    return path


def file_state(root, relative):
    path = checked_path(root, relative)
    if not path.exists():
        return None
    require(path.is_file(), f"not a regular file: {path}")
    return path.read_bytes()


def validate_candidate(card, required, identity):
    require(isinstance(card, dict) and required <= set(card)
            and "content_revision" not in card, "invalid candidate fields")
    for key in ("id", "topic", "skill_id", "question_family_id"):
        identifier(card[key], key)
    for key in ("text", "explanation", "source", "kind"):
        require(isinstance(card.get(key), str) and bool(card[key].strip()), f"missing {key}")
    require(type(card["level"]) is int and 1 <= card["level"] <= 10, "invalid level")
    require(card["standard"] in ("C++17", "C++20", "C++23", "Принципы проектирования"),
            "unsupported standard")
    require(type(card["transfer"]) is bool
            and card["evidence_type"] in ("recognition", "application")
            and (not card["transfer"] or card["evidence_type"] == "application"),
            "invalid evidence metadata")
    require(isinstance(card["task"], dict) and isinstance(card["tags"], list)
            and card["tags"] and all(isinstance(tag, str) and tag.strip() for tag in card["tags"]),
            "invalid task or tags")


def prepare(bank, operation, selector, candidate, references, required, identity, canonical_digest):
    """Return a reproducible plan; does not reserve an ID or modify any file."""
    bank.check()
    require(isinstance(candidate, dict), "candidate must be a JSON object")
    original_candidate = dict(candidate)
    candidate = dict(candidate)
    registry_path = "content/question_registry.json"
    registry = read_json(checked_path(bank.root, registry_path))
    changes = []

    def change(relative, value):
        before = file_state(bank.root, relative)
        changes.append({"path": str(relative), "before_sha256": digest_bytes(before)
                        if before is not None else None, "after": value})

    if operation == "new":
        require(selector is None, "new draft must not select an existing card")
        require(candidate.get("public_id") is None, "new candidate must omit public_id or set it to null")
        qid = identifier(candidate.get("id"), "id")
        require(qid not in registry and qid not in bank.cards, "question ID already reserved")
        next_number = max(int(value[3:]) for value in registry.values()) + 1
        require(next_number <= 999999, "public ID space exhausted")
        candidate["public_id"] = f"CR-{next_number:06d}"
        validate_candidate(candidate, required, identity)
        known_owner = (candidate["skill_id"], candidate["topic"]) in bank.materials["owners"]
        known_card = any(all(card[key] == candidate[key] for key in ("topic", "skill_id"))
                         for card in bank.cards.values())
        require(known_owner or known_card, "new draft requires an existing topic and skill")
        card_path = f'content/questions/{candidate["topic"]}/{qid}.json'
        require(file_state(bank.root, card_path) is None, "new card path already exists")
        change(registry_path, dict(registry, **{qid: candidate["public_id"]}))
        previous = None
        old_refs = []
    else:
        require(operation == "edit", "unknown draft operation")
        qid = bank.resolve(selector)
        previous = bank.cards[qid]
        validate_candidate(candidate, required, identity)
        for key in identity:
            require(candidate[key] == previous[key], f"candidate changes protected identity: {key}")
        card_path = bank.paths[qid]
        old_refs = bank.reference_status(qid)[1]

    selected = list(old_refs if references is None else references)
    require(all(isinstance(ref, str) and ref in bank.references for ref in selected)
            and len(selected) == len(set(selected)), "unknown or duplicate reference")
    require(not old_refs or selected, "removal of an existing binding is not supported")
    revision = canonical_digest(candidate)
    old_revision = bank.revisions.get(qid)
    require(previous is None or revision != old_revision or selected != old_refs, "draft changes nothing")

    if previous is None or revision != old_revision:
        change(card_path, candidate)
    binding = bank.ref_bindings.get(qid)
    if selected and (binding is None or revision != old_revision or selected != old_refs):
        skill = candidate["skill_id"]
        owner_dir = f'content/cpp/topics/{candidate["topic"]}/skills/{skill}'
        directory = checked_path(bank.root, owner_dir)
        owner_path = None
        owner = None
        for path in sorted(directory.glob("materials*.json")):
            relative = str(path.relative_to(bank.root))
            document = read_json(checked_path(bank.root, relative))
            if any(item["question_id"] == qid for item in document["reference_bindings"]):
                require(owner_path is None, "duplicate source binding")
                owner_path, owner = relative, document
        if binding is not None:
            require(owner_path is not None, "source binding not found")
        else:
            require(owner_path is None, "unexpected source binding")
            owner_path = owner_dir + "/materials-editor.json"
            path = checked_path(bank.root, owner_path)
            owner = read_json(path) if path.exists() else {
                "schema_version": 1, "skill_id": skill, "theory": [], "references": [],
                "theory_bindings": [], "reference_bindings": [],
            }
        new_binding = {
            "catalog_order": binding["catalog_order"] if binding is not None else
            len(bank.materials["reference_bindings"]),
            "question_id": qid, "content_revision": revision, "reference_ids": selected,
        }
        if binding is not None:
            owner["reference_bindings"] = [new_binding if item["question_id"] == qid else item
                                           for item in owner["reference_bindings"]]
        else:
            owner["reference_bindings"].append(new_binding)
        change(owner_path, owner)

    design = candidate["standard"] == "Принципы проектирования"
    provenance = {
        "schema_version": 1, "reviewed_at": None,
        "standard_document": "Primary design sources" if design else "N4950",
        "scope": "", "reviewer": {"name": "", "mode": "self_review", "independent": False},
    }
    card_record = {key: candidate[key] for key in ("public_id", "skill_id", "question_family_id", "standard")}
    card_record.update(question_id=qid, content_revision=revision, decision="pending", rationale="", sources=[])
    card_review = dict(provenance, reviews=[card_record],
                       replaces_card_revisions={qid: old_revision} if previous is not None else {})
    if design:
        card_review["review_subject"] = "software_design"
    ref_record = {"question_id": qid, "public_id": candidate["public_id"],
                  "content_revision": revision, "reference_ids": selected, "rationale": ""}
    if previous is not None:
        ref_record.update(previous_content_revision=old_revision, previous_reference_ids=old_refs)
    ref_review = dict(provenance, references=[], cards=[ref_record])
    return {
        "schema_version": 1, "status": "unreviewed_draft", "operation": operation,
        "selector": qid if previous is not None else None, "candidate": original_candidate,
        "reference_ids": selected, "question_id": qid, "public_id": candidate["public_id"],
        "previous_content_revision": old_revision, "candidate_content_revision": revision,
        "changes": changes,
        "review_templates": {
            "card": card_review if previous is None or revision != old_revision else None,
            "reference": ref_review,
        },
        "limitations": [
            "Draft only: review templates must be completed by a reviewer, not copied as accepted.",
            "Recheck family theory scope and any shared challenge before publication.",
            "Existing reference articles only; new articles and theory changes are separate edits.",
            "Full content checks and CI remain mandatory. Never publish an unreviewed draft.",
        ],
    }


def replace_file(path, data, previous):
    """Replace one file, without clobbering an existing file on creation."""
    path.parent.mkdir(parents=True, exist_ok=True)
    fd, name = tempfile.mkstemp(prefix=".content-editor-", dir=path.parent)
    try:
        with os.fdopen(fd, "wb") as output:
            output.write(data)
        if previous is None:
            os.chmod(name, 0o644)
            os.link(name, path)
        else:
            os.chmod(name, path.stat().st_mode & 0o777)
            require(path.read_bytes() == previous, f"draft target changed: {path}")
            os.replace(name, path)
    finally:
        Path(name).unlink(missing_ok=True)


def apply(bank, plan, required, identity, canonical_digest, display_json):
    """Apply only a freshly recomputed plan; never write review templates."""
    require(isinstance(plan, dict) and plan.get("status") == "unreviewed_draft", "invalid draft plan")
    fresh = prepare(bank, plan["operation"], plan["selector"], plan["candidate"],
                    plan["reference_ids"], required, identity, canonical_digest)
    require(fresh == plan, "draft plan changed or stale; prepare again")
    staged = []
    for change in fresh["changes"]:
        relative = change["path"]
        path = checked_path(bank.root, relative)
        before = file_state(bank.root, relative)
        expected = digest_bytes(before) if before is not None else None
        require(expected == change["before_sha256"], f"stale draft target: {relative}")
        after = (display_json(change["after"]) + "\n").encode("utf-8")
        staged.append((path, before, after))
    written = []
    try:
        for path, before, after in staged:
            relative = path.relative_to(bank.root)
            require(file_state(bank.root, relative) == before, f"draft target changed: {relative}")
            replace_file(path, after, before)
            written.append((path, before, after))
    except (OSError, ValueError):
        # Best-effort rollback for ordinary I/O failures; never overwrite a
        # concurrently modified file. A process crash is not transactional.
        for path, before, after in reversed(written):
            if file_state(bank.root, path.relative_to(bank.root)) != after:
                continue
            if before is None:
                path.unlink()
            else:
                replace_file(path, before, after)
        raise
    return {"status": "applied_unreviewed_draft", "question_id": fresh["question_id"],
            "public_id": fresh["public_id"], "changed_paths": [str(p.relative_to(bank.root))
                                                              for p, _, _ in written],
            "review_templates": fresh["review_templates"],
            "publication_ready": False}
