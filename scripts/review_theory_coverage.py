"""Replay explicit reviews of non-primary family theory.

Historical coverage files fill an absent selection. Successor files can add
or replace a family binding and re-review its exact card scope. Authoring data
is never used to infer editorial approval.
"""
import re
from collections import defaultdict

from generate_learning_content import read_json


FILENAME = re.compile(r"[0-9]{4}-[0-9]{2}-[0-9]{2}-help-coverage[0-9]{2}\.json")
SUCCESSOR = re.compile(r"[0-9]{4}-[0-9]{2}-[0-9]{2}-theory-successor[0-9]{2}\.json")
SHA = re.compile(r"[0-9a-f]{64}")


def require(condition, message):
    if not condition:
        raise ValueError(message)


def nonblank(value):
    return isinstance(value, str) and bool(value.strip())


def reviewed_scope(items, family, members, path):
    require(isinstance(items, list) and items, f"{path}: empty family scope {family}")
    result = {}
    for item in items:
        qid, revision = item["id"], item["content_revision"]
        require(qid in members[family] and qid not in result
                and isinstance(revision, str) and SHA.fullmatch(revision),
                f"{path}: unknown, duplicate or invalid family card {qid}")
        result[qid] = revision
    return result


def replay_theory_coverage(directory, baseline, questions, theory, bindings):
    """Return final reviewed question -> theory selections, without changing baseline.

    First successor: previous_theory_id is the pinned historical effective
    selection for known cards, or null for a family not yet in the history.
    Later successors also name the exact previous reviewed card scope.
    Only terminal scope must match the current revisions and family members.
    """
    blocks = {block["id"]: block for block in theory}
    targets = {(item["skill_id"], item["question_family_id"]): item["theory_id"]
               for item in bindings}
    require(len(blocks) == len(theory) and len(targets) == len(bindings),
            "duplicate compiled theory article or binding")
    members = defaultdict(dict)
    for qid, card in questions.items():
        members[card["skill_id"], card["question_family_id"]][qid] = card["content_revision"]

    paths = sorted(path for path in directory.iterdir()
                   if path.suffix == ".json" and
                   ("-help-coverage" in path.name or "-theory-successor" in path.name))
    require(any(FILENAME.fullmatch(path.name) for path in paths),
            "missing theory coverage review history")
    history = {}
    for path in paths:
        coverage = FILENAME.fullmatch(path.name) is not None
        require((coverage or SUCCESSOR.fullmatch(path.name))
                and path.is_file() and not path.is_symlink(),
                f"{path}: invalid review filename or file type")
        review = read_json(path)
        reviewer = review["reviewer"]
        standard = review["standard_document"]
        require(type(review["schema_version"]) is int and review["schema_version"] == 1
                and review["reviewed_at"] == path.name[:10]
                and standard in ("N4950", "Primary design sources")
                and (not coverage or standard == "N4950")
                and nonblank(review["scope"]) and nonblank(reviewer["name"])
                and reviewer["mode"] == "self_review" and reviewer["independent"] is False,
                f"{path}: invalid provenance")
        require(isinstance(review["articles"], list) and review["articles"]
                and isinstance(review["families"], list) and review["families"],
                f"{path}: empty theory review")
        articles = {}
        source_kind = "cpp_standard" if standard == "N4950" else "design_principle"
        for article in review["articles"]:
            tid = article["id"]
            require(tid not in articles and blocks.get(tid) == article
                    and article["primary"] is False
                    and article["source_kind"] == source_kind,
                    f"{path}: duplicate, stale, unknown, primary or wrong-domain theory {tid}")
            articles[tid] = article

        used = set()
        seen = set()
        for record in review["families"]:
            family = (record["skill_id"], record["question_family_id"])
            tid = record["theory_id"]
            previous_id = record["previous_theory_id"]
            require(family not in seen and nonblank(record["rationale"])
                    and family in members and tid in articles
                    and articles[tid]["skill_id"] == family[0],
                    f"{path}: invalid family binding {family}")
            seen.add(family)
            reviewed = reviewed_scope(record["questions"], family, members, path)
            previous = history.get(family)
            if coverage:
                require(previous is None and previous_id is None
                        and "previous_questions" not in record
                        and all(qid in baseline and baseline[qid]["theory"] is None
                                for qid in reviewed),
                        f"{path}: invalid coverage predecessor {family}")
            elif previous is None:
                # The migration baseline pins effective selections only.
                # An untracked family starts its review history explicitly;
                # null here is not a claim about its former runtime selection.
                known = {qid: baseline[qid]["theory"] for qid in members[family]
                         if qid in baseline}
                require("previous_questions" not in record
                        and (all(value == previous_id for value in known.values())
                             if known else previous_id is None)
                        and set(known) <= set(reviewed)
                        and (not known or previous_id != tid),
                        f"{path}: invalid initial theory successor {family}")
            else:
                prior_id, prior_scope = previous
                require("previous_questions" in record and previous_id == prior_id
                        and reviewed_scope(record["previous_questions"], family, members, path)
                        == prior_scope and set(prior_scope) <= set(reviewed)
                        and (tid != prior_id or reviewed != prior_scope),
                        f"{path}: stale, incomplete or no-op theory successor {family}")
            history[family] = (tid, reviewed)
            used.add(tid)
        require(used == set(articles), f"{path}: unused reviewed theory article")

    result = {}
    for family, (tid, reviewed) in history.items():
        require(reviewed == members[family],
                f"stale or incomplete final family scope {family}")
        require(targets.get(family) == tid, f"unreviewed final family binding {family}")
        result.update({qid: tid for qid in reviewed})
    return result
