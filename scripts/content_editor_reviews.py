"""Record explicit self-review decisions for the current single-card draft.

No review decision is inferred from a draft, source URL or passing test.
Preflight replays both histories in a temporary directory before any write.
"""
from datetime import date
from pathlib import Path
import shutil
import subprocess
import tempfile

from content_editor_drafts import checked_path, replace_file, require
from generate_learning_content import DESIGN_SOURCES, load_materials, read_json
from review_card_history import replay_card_history
from review_reference_history import replay_reference_history


def nonblank(value):
    return isinstance(value, str) and bool(value.strip())


def prepare_review(bank, selector):
    qid = bank.resolve(selector)
    card = bank.cards[qid]
    row = bank.summary(qid)
    prior_card = bank.reviews.get(qid)
    prior_ref = bank.ref_history.get(qid)
    selected_revisions = {aid: bank.reference_revisions[aid] for aid in row["reference_ids"]}
    require(all(revision == bank.reviewed_articles.get(aid)
                for aid, revision in selected_revisions.items()),
            "selected reference article differs from reviewed revision; review new article separately")
    card_needed = row["review"]["status"] != "accepted_revision"
    ref_needed = row["reference_status"] != "matched"
    require(card_needed or ref_needed, "card and reference selection already reviewed")
    require(not card_needed or prior_card is None
            or prior_card["content_revision"] != row["content_revision"],
            "same-revision review replacement is not supported")
    return {
        "schema_version": 1,
        "question_id": qid,
        "public_id": card["public_id"],
        "content_revision": row["content_revision"],
        "reference_ids": row["reference_ids"],
        "reference_revisions": selected_revisions,
        "previous_card_revision": prior_card["content_revision"] if prior_card else None,
        "previous_reference": prior_ref,
        "reviewed_at": None,
        "reviewer": "",
        "scope": "",
        "card_review": {"decision": "pending", "rationale": "", "sources": []}
                       if card_needed else None,
        "reference_review": {"decision": "pending", "rationale": ""}
                            if ref_needed else None,
    }


def next_path(directory, day):
    # A date-prefixed monotonic suffix works for several reviews on one day.
    existing = sorted(path.name for path in directory.glob("*.json"))
    for index in range(1, 10000):
        name = f"{day}-zz-editor-{index:04d}.json"
        if not existing or name > existing[-1]:
            return name
    raise ValueError("review date or sequence precedes existing history")


def documents(bank, review):
    require(isinstance(review, dict), "review must be a JSON object")
    pending = prepare_review(bank, review["question_id"])
    require(set(review) == set(pending), "unexpected review fields")
    for key in pending:
        if key not in ("reviewed_at", "reviewer", "scope", "card_review", "reference_review"):
            require(review[key] == pending[key], f"stale review input: {key}")
    day = review["reviewed_at"]
    require(isinstance(day, str) and date.fromisoformat(day).isoformat() == day,
            "review date must be YYYY-MM-DD")
    require(nonblank(review["reviewer"]) and nonblank(review["scope"]), "reviewer and scope required")
    qid = pending["question_id"]
    card = bank.cards[qid]
    design = card["standard"] == "Принципы проектирования"
    provenance = {
        "schema_version": 1, "reviewed_at": day,
        "standard_document": "Primary design sources" if design else "N4950",
        "reviewer": {"name": review["reviewer"], "mode": "self_review", "independent": False},
        "scope": review["scope"],
    }
    result = {}
    for key in ("card_review", "reference_review"):
        record = review[key]
        template = pending[key]
        if template is None:
            require(record is None, f"unexpected {key}")
            continue
        require(isinstance(record, dict) and set(record) == set(template)
                and record["decision"] == "accepted" and nonblank(record["rationale"]),
                f"{key}: explicit accepted decision and rationale required")
        if key == "card_review":
            sources = record["sources"]
            require(isinstance(sources, list) and sources and all(nonblank(s) for s in sources),
                    "review sources required")
            require(all(s in DESIGN_SOURCES if design else
                        s.startswith("https://timsong-cpp.github.io/cppwp/n4950/") for s in sources),
                    "review source does not match subject")
            source = card["source"]
            require(any(s == source or (not design and "#" not in source
                        and s.startswith(source + "#") and len(s) > len(source) + 1)
                        for s in sources), "card source missing from review")
            item = {k: card[k] for k in ("public_id", "skill_id", "question_family_id", "standard")}
            item.update(question_id=qid, content_revision=pending["content_revision"], **record)
            previous = pending["previous_card_revision"]
            document = dict(provenance, reviews=[item],
                            replaces_card_revisions={qid: previous} if previous else {})
            if design:
                document["review_subject"] = "software_design"
            result["content"] = document
        else:
            item = {k: pending[k] for k in ("question_id", "public_id", "content_revision", "reference_ids")}
            item["rationale"] = record["rationale"]
            prior = pending["previous_reference"]
            if prior is not None:
                item.update(previous_content_revision=prior["content_revision"],
                            previous_reference_ids=prior["reference_ids"])
            result["references"] = dict(provenance, references=[], cards=[item])
    return result


def validate_questions(bank, validator):
    require(validator.is_file(), "build content_check first: cmake --build build --target content_check")
    try:
        result = subprocess.run([str(validator), "--questions-only", str(bank.root / "content/questions")],
                                cwd=bank.root, capture_output=True, text=True, encoding="utf-8", timeout=60)
    except subprocess.TimeoutExpired as error:
        raise ValueError("native question validation timed out") from error
    require(result.returncode == 0, "native question validation failed: " + result.stderr.strip())


def record_review(bank, review, display_json, validator):
    docs = documents(bank, review)
    require(bank.reference_revisions == bank.reviewed_articles,
            "reference article revisions differ from reviewed history")
    validate_questions(bank, validator)
    questions = {qid: dict(card, content_revision=bank.revisions[qid])
                 for qid, card in bank.cards.items()}
    load_materials(bank.root / "content/cpp", questions=questions)
    frozen = read_json(bank.fixtures / "learning_materials_legacy.json")
    additions = {}
    for kind, document in docs.items():
        directory = checked_path(bank.root, f"docs/reviews/{kind}")
        name = next_path(directory, review["reviewed_at"])
        path = checked_path(bank.root, f"docs/reviews/{kind}/{name}")
        require(not path.exists(), f"review already exists: {path}")
        additions[path] = (display_json(document) + "\n").encode("utf-8")

    # Replay the entire candidate history, not just the selected record.
    with tempfile.TemporaryDirectory() as temp:
        root = Path(temp)
        for kind in ("content", "references"):
            shutil.copytree(bank.review_root / kind, root / kind, symlinks=True)
        for path, data in additions.items():
            (root / path.parent.name / path.name).write_bytes(data)
        replay_card_history(root / "content", frozen["questions"], questions)
        refs = replay_reference_history(root / "references",
                                        bank.fixtures / "reference_review_history.json")
        require(set(refs) == set(questions), "reference review scope differs from bank")
        for qid, card in questions.items():
            record = refs[qid]
            binding = bank.ref_bindings.get(qid)
            require(record["public_id"] == card["public_id"]
                    and record["content_revision"] == card["content_revision"]
                    and record["reference_ids"] == (binding["reference_ids"] if binding else []),
                    f"stale reference review: {qid}")

    written = []
    try:
        for path, data in additions.items():
            require(not path.exists(), f"review already exists: {path}")
            replace_file(path, data, None)
            written.append((path, data))
    except (ValueError, OSError):
        for path, data in reversed(written):
            if path.is_file() and not path.is_symlink() and path.read_bytes() == data:
                path.unlink()
        raise
    return {"status": "self_review_recorded", "question_id": review["question_id"],
            "paths": [str(path.relative_to(bank.root)) for path, _ in written],
            "independent": False, "publication_ready": False,
            "next_steps": ["Review family theory scope and shared challenge pins.",
                           "Run full content-check, content-audit, tests and CI."]}
