#!/usr/bin/env python3
"""Editorial inspection, revision preview and explicit local drafts for C++ Recall."""
import argparse
import difflib
import json
from pathlib import Path
import re
import sys

# Inspection must not leave generated files in the working tree.
sys.dont_write_bytecode = True

from content_editor_drafts import prepare, apply
from content_editor_reviews import prepare_review, record_review
from generate_learning_content import identifier, load_materials, read_json
from report_content_coverage import load_reviews, review_state
from review_card_history import replay_card_history
from review_reference_history import replay_reference_history
from validate_content_reviews import canonical_digest


ROOT = Path(__file__).resolve().parents[1]
PUBLIC_ID = re.compile(r"CR-[0-9]{6}")
IDENTITY = ("id", "public_id", "topic", "skill_id", "question_family_id", "standard")
REQUIRED = set(IDENTITY) | {
    "evidence_type", "transfer", "kind", "level", "tags", "text", "task", "explanation"
}


def require(condition, message):
    if not condition:
        raise ValueError(message)


def public_id(value):
    return isinstance(value, str) and PUBLIC_ID.fullmatch(value) and value != "CR-000000"


def display_json(value):
    return json.dumps(value, ensure_ascii=False, indent=2, sort_keys=True, allow_nan=False)


class Bank:
    def __init__(self, root):
        self.root = root.resolve()
        content = self.root / "content"
        self.review_root = self.root / "docs/reviews"
        self.fixtures = self.root / "tests/fixtures"
        registry = read_json(content / "question_registry.json")
        require(isinstance(registry, dict) and registry, "invalid question registry")
        require(all(public_id(value) for value in registry.values())
                and len(set(registry.values())) == len(registry), "invalid or duplicate public ID")
        self.cards = {}
        self.paths = {}
        self.by_public = {}
        for path in sorted((content / "questions").rglob("*.json")):
            require(path.is_file() and not path.is_symlink(), f"invalid question file: {path}")
            card = read_json(path)
            require(isinstance(card, dict) and REQUIRED <= set(card)
                    and "content_revision" not in card, f"invalid card fields: {path}")
            qid = identifier(card["id"], str(path))
            require(qid not in self.cards and registry.get(qid) == card["public_id"],
                    f"duplicate or unregistered question: {qid}")
            self.cards[qid] = card
            self.paths[qid] = str(path.relative_to(self.root))
            self.by_public[card["public_id"]] = qid
        require(bool(self.cards), "no questions found")
        self.revisions = {qid: canonical_digest(card) for qid, card in self.cards.items()}
        # Omit computed revisions here so a stale binding can be inspected, not
        # silently accepted. The strict check below passes the computed SHA.
        self.materials = load_materials(content / "cpp", questions=self.cards)
        self.references = {item["id"]: item for item in self.materials["references"]}
        self.theory = {item["id"]: item for item in self.materials["theory"]}
        self.ref_bindings = {item["question_id"]: item for item in self.materials["reference_bindings"]}
        self.family_bindings = {
            (item["skill_id"], item["question_family_id"]): item["theory_id"]
            for item in self.materials["theory_bindings"]
        }
        self.primary = {item["skill_id"]: item["id"] for item in self.theory.values() if item["primary"]}
        self.reviews = load_reviews(self.review_root / "content")
        self.ref_history, self.reviewed_articles = replay_reference_history(
            self.review_root / "references", self.fixtures / "reference_review_history.json",
            include_articles=True)
        self.reference_revisions = {}
        for aid, article in self.references.items():
            # Match C++ ReferenceContentSnapshot, including the legacy omission
            # of source_kind for language-standard articles.
            snapshot = {key: article[key] for key in ("id", "title", "principle", "mechanism",
                                                     "example", "common_mistake", "sources")}
            if article["source_kind"] == "design_principle":
                snapshot["source_kind"] = article["source_kind"]
            self.reference_revisions[aid] = canonical_digest(snapshot)

    def resolve(self, selector):
        qid = self.by_public.get(selector, selector)
        require(qid in self.cards, f"unknown card: {selector}")
        return qid

    def reference_status(self, qid):
        binding = self.ref_bindings.get(qid)
        refs = binding["reference_ids"] if binding else []
        reviewed = self.ref_history.get(qid)
        if reviewed is None:
            return "missing", refs
        if (reviewed["public_id"] != self.cards[qid]["public_id"]
                or reviewed["content_revision"] != self.revisions[qid]
                or (binding and binding["content_revision"] != self.revisions[qid])
                or reviewed["reference_ids"] != refs
                or any(self.reference_revisions[aid] != self.reviewed_articles.get(aid) for aid in refs)):
            return "stale", refs
        return "matched", refs

    def theory_selection(self, card):
        family = (card["skill_id"], card["question_family_id"])
        if family in self.family_bindings:
            return self.family_bindings[family], "family"
        target = self.primary.get(card["skill_id"])
        return target, "primary" if target else "none"

    def summary(self, qid):
        card = self.cards[qid]
        revision = self.revisions[qid]
        review = review_state(dict(card, content_revision=revision,
                                   family_id=card["question_family_id"]), self.reviews)
        ref_status, refs = self.reference_status(qid)
        theory, origin = self.theory_selection(card)
        return {
            **{key: card[key] for key in (*IDENTITY, "kind", "level")},
            "path": self.paths[qid], "content_revision": revision,
            "review": review, "reference_status": ref_status,
            "reference_ids": refs, "theory_id": theory, "theory_origin": origin,
        }

    def list(self, args):
        rows = []
        for qid in sorted(self.cards, key=lambda q: self.cards[q]["public_id"]):
            row = self.summary(qid)
            if any(value is not None and row[key] != value for key, value in (
                    ("topic", args.topic), ("skill_id", args.skill),
                    ("question_family_id", args.family))):
                continue
            if args.missing_reference and row["reference_ids"]:
                continue
            if args.stale and (row["review"]["status"] == "accepted_revision"
                               and row["reference_status"] == "matched"):
                continue
            if args.query and args.query.casefold() not in (
                    qid + " " + row["public_id"] + " " + self.cards[qid]["text"]).casefold():
                continue
            rows.append(row)
        return rows

    def review_history(self, qid):
        card_paths = sorted((self.review_root / "content").glob("*.json"))
        reference_root = self.review_root / "references"
        manifest = read_json(self.fixtures / "reference_review_history.json")
        frozen_paths = [reference_root / item["file"] for item in manifest["reviews"]]
        reference_paths = frozen_paths + sorted(set(reference_root.glob("*.json")) - set(frozen_paths))
        result = {}
        for kind, paths, field in (("card", card_paths, "reviews"),
                                   ("reference", reference_paths, "cards")):
            entries = []
            for path in paths:
                document = read_json(path)
                for record in document[field]:
                    if record["question_id"] == qid:
                        entries.append({
                            "path": str(path.relative_to(self.root)),
                            "reviewed_at": document["reviewed_at"],
                            "reviewer": document["reviewer"],
                            "record": record,
                        })
            result[kind] = entries
        return result

    def show(self, selector):
        qid = self.resolve(selector)
        row = self.summary(qid)
        return {
            "summary": row,
            "card": self.cards[qid],
            "card_review": self.reviews.get(qid),
            "review_history": self.review_history(qid),
            "reference_review": self.ref_history.get(qid),
            "reference_binding": self.ref_bindings.get(qid),
            "references": [self.references[aid] for aid in row["reference_ids"]],
            "theory": self.theory.get(row["theory_id"]),
            "family_cards": [self.cards[other]["public_id"] for other in sorted(self.cards)
                             if other != qid and all(self.cards[other][key] == row[key]
                                                    for key in ("skill_id", "question_family_id"))],
            "limitations": ["Authoring selection, not compiled runtime behavior.",
                            "Revision match is not proof of technical or pedagogical correctness."],
        }

    def check(self):
        # Strict structural and review-chain checks. This is a subset of the
        # full C++ and theory validation, not a replacement for CI.
        questions = {qid: dict(card, content_revision=self.revisions[qid])
                     for qid, card in self.cards.items()}
        load_materials(self.root / "content/cpp", questions=questions)
        frozen = read_json(self.fixtures / "learning_materials_legacy.json")
        replay_card_history(self.review_root / "content", frozen["questions"], questions)
        require(self.reference_revisions == self.reviewed_articles,
                "reference article revisions differ from reviewed history")
        require(set(self.ref_history) == set(self.cards), "reference review scope differs from bank")
        stale = [qid for qid in self.cards if self.reference_status(qid)[0] != "matched"]
        require(not stale, "missing or stale reference reviews: " + ", ".join(stale))
        return {"cards": len(self.cards), "status": "matched",
                "scope": "authoring structure, accepted card revisions and reference selections",
                "limitations": "Run content-check, content-audit, compiled theory checks and full CI separately."}

    def plan_edit(self, selector, candidate_path):
        qid = self.resolve(selector)
        original = self.cards[qid]
        candidate = read_json(candidate_path)
        require(isinstance(candidate, dict) and REQUIRED <= set(candidate)
                and "content_revision" not in candidate, "invalid candidate card fields")
        for key in IDENTITY:
            require(candidate[key] == original[key], f"candidate changes protected identity: {key}")
        revision = canonical_digest(candidate)
        previous = self.revisions[qid]
        row = self.summary(qid)
        return {
            "public_id": original["public_id"], "question_id": qid,
            "path": self.paths[qid], "previous_content_revision": previous,
            "candidate_content_revision": revision,
            "changed": previous != revision,
            "diff": "\n".join(difflib.unified_diff(
                display_json(original).splitlines(), display_json(candidate).splitlines(),
                fromfile="current", tofile="candidate", lineterm="")),
            "current_card_review": row["review"],
            "reviewed_card_revision": self.reviews.get(qid, {}).get("content_revision"),
            "current_reference_status": row["reference_status"],
            "reviewed_reference_revision": self.ref_history.get(qid, {}).get("content_revision"),
            "reviewed_reference_ids": self.ref_history.get(qid, {}).get("reference_ids"),
            "current_reference_ids": row["reference_ids"],
            "current_theory_id": row["theory_id"],
            "next_steps": [
                "Review the new answer, rationale, source and related family cards.",
                "If changed, prepare accepted card and reference successor reviews only after review.",
                "Recheck the family theory scope and any pinned shared challenge.",
                "Run the full content checks and CI before publication.",
            ] if previous != revision else [],
            "applied": False,
        }


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo", type=Path, default=ROOT, help="repository root")
    commands = parser.add_subparsers(dest="command", required=True)
    listing = commands.add_parser("list", help="filter card inventory")
    listing.add_argument("--topic")
    listing.add_argument("--skill")
    listing.add_argument("--family")
    listing.add_argument("--query")
    listing.add_argument("--missing-reference", action="store_true")
    listing.add_argument("--stale", action="store_true", help="missing/stale card or reference review")
    show = commands.add_parser("show", help="inspect a card and its material")
    show.add_argument("selector", help="CR-ID or internal ID")
    commands.add_parser("check", help="check authoring structure and card/reference review integrity")
    edit = commands.add_parser("plan-edit", help="preview a candidate card JSON without applying it")
    edit.add_argument("selector")
    edit.add_argument("candidate", type=Path)
    for name in ("prepare-new", "prepare-edit"):
        draft = commands.add_parser(name, help="prepare an unreviewed single-card draft as JSON")
        if name == "prepare-edit":
            draft.add_argument("selector")
        draft.add_argument("candidate", type=Path)
        refs = draft.add_mutually_exclusive_group()
        refs.add_argument("--reference", action="append", help="existing reference ID; repeat in desired order")
        refs.add_argument("--no-reference", action="store_true")
    application = commands.add_parser("apply-draft", help="apply an exact draft locally without accepting reviews")
    application.add_argument("plan", type=Path)
    application.add_argument("--accept-unreviewed", required=True, action="store_true")
    review = commands.add_parser("prepare-review", help="prepare an explicit pending review for a draft")
    review.add_argument("selector")
    recording = commands.add_parser("record-review", help="record a completed self-review locally")
    recording.add_argument("review", type=Path)
    recording.add_argument("--confirm-reviewed", required=True, action="store_true")
    recording.add_argument("--content-check", type=Path, help="path to built native content_check")
    args = parser.parse_args(argv)
    try:
        bank = Bank(args.repo)
        if args.command == "list":
            result = bank.list(args)
        elif args.command == "show":
            result = bank.show(args.selector)
        elif args.command == "check":
            result = bank.check()
        elif args.command == "plan-edit":
            result = bank.plan_edit(args.selector, args.candidate)
        elif args.command in ("prepare-new", "prepare-edit"):
            operation = "new" if args.command == "prepare-new" else "edit"
            result = prepare(bank, operation, getattr(args, "selector", None),
                             read_json(args.candidate), [] if args.no_reference else args.reference,
                             REQUIRED, IDENTITY, canonical_digest)
        elif args.command == "apply-draft":
            result = apply(bank, read_json(args.plan), REQUIRED, IDENTITY, canonical_digest, display_json)
        elif args.command == "prepare-review":
            result = prepare_review(bank, args.selector)
        else:
            validator = args.content_check or bank.root / "build/content_check"
            result = record_review(bank, read_json(args.review), display_json, validator.resolve())
        print(display_json(result))
    except (ValueError, OSError, KeyError, TypeError) as error:
        print(f"content-editor: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
