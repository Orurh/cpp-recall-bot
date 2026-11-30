#!/usr/bin/env python3
"""Offline Linux source and review gate; never execute card or roff content."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import sys
import tarfile

from validate_content_reviews import canonical_digest

ROOT = Path(__file__).resolve().parents[1]
RELEASE = "Linux man-pages 6.15"
ARCHIVE_SHA256 = "03d8ebf618bd5df57cb4bf355efa3f4cd3a00b771efd623d4fd042b5dceb4465"
PAGES = ("open", "close", "read", "write", "dup", "fcntl", "fork", "execve")
SECTIONS = {"DESCRIPTION", "NOTES", "RETURN VALUE", "ERRORS"}
SOURCE_PREFIX = "https://man7.org/linux/man-pages/man2/"


def require(condition, message):
    if not condition:
        raise ValueError(message)


def sections_from_roff(text):
    return {
        match.group(1) or match.group(2)
        for match in re.finditer(r'^\.SH[ \t]+(?:"([^"\n]+)"|([^\n]+?))[ \t]*$', text, re.M)
    }


def index_pages(archive):
    """Read only explicit regular page members; no extraction or includes."""
    index = {}
    with tarfile.open(archive, "r:xz") as tar:
        for member in tar:
            for page in PAGES:
                paths = {
                    f"man-pages-6.15/man2/{page}.2",
                    f"man-pages-6.15/man/man2/{page}.2",
                }
                if member.name not in paths:
                    continue
                require(page not in index, f"duplicate page: {page}")
                require(member.isfile() and 0 < member.size <= 2_000_000,
                        f"invalid page member: {page}")
                with tar.extractfile(member) as stream:
                    index[page] = sections_from_roff(stream.read().decode("utf-8"))
    for page in PAGES:
        require(page in index and "DESCRIPTION" in index[page], f"missing page/description: {page}")
    return index


def checked_index(archive):
    with archive.open("rb") as stream:
        digest = hashlib.file_digest(stream, "sha256").hexdigest()
    require(digest == ARCHIVE_SHA256, "Linux man-pages archive SHA-256 mismatch")
    return index_pages(archive)


def validate_cards(cards, reviews, index):
    """Require one current accepted review per card, bound to its source and SHA."""
    seen = set()
    for card in cards:
        qid = card["id"]
        require(isinstance(qid, str) and qid not in seen, f"duplicate/invalid ID: {qid}")
        seen.add(qid)
        require(card.get("subject_id") == "linux" and card.get("standard") == RELEASE,
                f"{qid}: wrong subject or release")
        source = card.get("source")
        page = next((p for p in PAGES if source == SOURCE_PREFIX + p + ".2.html"), None)
        section = card.get("source_section")
        require(page is not None and section in SECTIONS and section in index.get(page, set()),
                f"{qid}: source page/section absent from pinned release")
        review = reviews.get(qid)
        require(isinstance(review, dict), f"{qid}: missing review")
        require(review.get("decision") == "accepted", f"{qid}: review not accepted")
        require(review.get("content_revision") == canonical_digest(card), f"{qid}: stale review")
        for key in ("public_id", "standard", "source", "source_section", "skill_id", "question_family_id"):
            require(key in card and review.get(key) == card[key], f"{qid}: review mismatch: {key}")
        require(review.get("archive_sha256") == ARCHIVE_SHA256, f"{qid}: wrong review archive")
        require(review.get("reviewer_mode") in ("self_review", "assisted_review", "independent_review"),
                f"{qid}: missing reviewer mode")
        require(isinstance(review.get("rationale"), str) and review["rationale"].strip(),
                f"{qid}: missing review rationale")
    require(set(reviews) == seen, "orphan Linux reviews")
    return len(seen)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--archive", type=Path, required=True)
    parser.add_argument("--root", type=Path, default=ROOT)
    parser.add_argument("--require-cards", action="store_true")
    args = parser.parse_args()
    try:
        index = checked_index(args.archive)
        cards = [json.loads(p.read_text(encoding="utf-8"))
                 for p in sorted((args.root / "content/linux/questions").rglob("*.json"))]
        reviews = {}
        for path in sorted((args.root / "docs/reviews/linux").glob("*.json")):
            for record in json.loads(path.read_text(encoding="utf-8"))["reviews"]:
                qid = record["question_id"]
                require(qid not in reviews, f"duplicate Linux review: {qid}")
                reviews[qid] = record
        count = validate_cards(cards, reviews, index)
        require(count or not args.require_cards, "Linux cards required but absent")
        print(f"Linux sources: verified pinned archive, {len(index)} pages, {count} reviewed cards")
        if not count:
            print("Preview only: no Linux cards; publication gate remains closed.")
        print("NOTE: source existence and review integrity do not prove factual correctness.")
        return 0
    except (OSError, ValueError, KeyError, TypeError, tarfile.TarError) as error:
        print(f"Linux sources: FAIL: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
