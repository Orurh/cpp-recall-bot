"""Validate reviewed additions of previously absent family theory.

No editorial approvals are inferred from authoring data. Only explicit,
same-revision reviews for cards in the frozen migration baseline are supported.
"""
import re
from collections import defaultdict

from generate_learning_content import read_json


FILENAME = re.compile(r"[0-9]{4}-[0-9]{2}-[0-9]{2}-help-coverage[0-9]{2}\.json")
SHA = re.compile(r"[0-9a-f]{64}")


def require(condition, message):
    if not condition:
        raise ValueError(message)


def nonblank(value):
    return isinstance(value, str) and bool(value.strip())


def replay_theory_coverage(directory, baseline, questions, theory, bindings):
    """Return reviewed question -> theory selections, without changing baseline."""
    blocks = {block["id"]: block for block in theory}
    targets = {(item["skill_id"], item["question_family_id"]): item["theory_id"]
               for item in bindings}
    members = defaultdict(dict)
    for qid, card in questions.items():
        members[card["skill_id"], card["question_family_id"]][qid] = card["content_revision"]

    paths = sorted(path for path in directory.iterdir()
                   if path.suffix == ".json" and "-help-coverage" in path.name)
    require(bool(paths), "missing theory coverage review history")
    result = {}
    seen_families = set()
    for path in paths:
        require(FILENAME.fullmatch(path.name) and path.is_file() and not path.is_symlink(),
                f"{path}: invalid review filename or file type")
        review = read_json(path)
        reviewer = review["reviewer"]
        require(type(review["schema_version"]) is int and review["schema_version"] == 1
                and review["reviewed_at"] == path.name[:10]
                and review["standard_document"] == "N4950"
                and nonblank(review["scope"]) and nonblank(reviewer["name"])
                and reviewer["mode"] == "self_review" and reviewer["independent"] is False,
                f"{path}: invalid provenance")
        require(isinstance(review["articles"], list) and review["articles"]
                and isinstance(review["families"], list) and review["families"],
                f"{path}: empty theory coverage review")
        articles = {}
        for article in review["articles"]:
            tid = article["id"]
            require(tid not in articles and blocks.get(tid) == article
                    and article["primary"] is False,
                    f"{path}: duplicate, stale, unknown or primary theory {tid}")
            articles[tid] = article
        used = set()
        for record in review["families"]:
            family = (record["skill_id"], record["question_family_id"])
            tid = record["theory_id"]
            require(family not in seen_families and record["previous_theory_id"] is None
                    and nonblank(record["rationale"]) and family in members
                    and tid in articles and articles[tid]["skill_id"] == family[0]
                    and targets.get(family) == tid,
                    f"{path}: invalid theory predecessor or family binding {family}")
            reviewed = {}
            require(isinstance(record["questions"], list) and record["questions"],
                    f"{path}: empty family scope {family}")
            for item in record["questions"]:
                qid, revision = item["id"], item["content_revision"]
                require(qid not in reviewed and isinstance(revision, str)
                        and SHA.fullmatch(revision) and qid in baseline
                        and baseline[qid]["theory"] is None,
                        f"{path}: duplicate or nonempty theory predecessor {qid}")
                reviewed[qid] = revision
            require(reviewed == members[family], f"{path}: stale or incomplete family scope {family}")
            seen_families.add(family)
            used.add(tid)
            result.update({qid: tid for qid in reviewed})
        require(used == set(articles), f"{path}: unused reviewed theory article")
    return result
