"""Replay explicit accepted card revisions against frozen and compiled snapshots.

This verifies review traceability, not the correctness of a C++ explanation.
The existing content review and runtime validators remain independent gates.
"""
import re

from generate_learning_content import read_json


SHA = re.compile(r"[0-9a-f]{64}")
METADATA = ("public_id", "skill_id", "question_family_id", "standard")

# The first stable-sort review was amended on 2026-11-23 in the original
# 2026-10-25 batch, before append-only successor reviews became the convention.
# Preserve the immutable migration SHA and the exact known transition.
LEGACY_STABLE_SORT = (
    "stable_sort_equivalent_order",
    "f062d1d3430f946899e90873906d1a14832c066f1ae78e8e610907e9dd98bd95",
    "0e72214fbf2c347db9fcb2602c4308658b32638080016e1e56cd0df140023e50",
    "2026-10-25-batch05-remaining-60.json",
)


def require(condition, message):
    if not condition:
        raise ValueError(message)


def nonblank(value):
    return isinstance(value, str) and bool(value.strip())


def valid_sha(value):
    return isinstance(value, str) and SHA.fullmatch(value) is not None


def replay_card_history(directory, frozen, questions):
    """Return the final reviewed revision of every compiled question."""
    anchors = {}
    for item in frozen:
        qid, revision = item["id"], item["revision"]
        require(qid in questions and qid not in anchors and valid_sha(revision),
                f"invalid or missing frozen card: {qid}")
        anchors[qid] = revision

    paths = sorted(directory.glob("*.json"))
    require(bool(paths), "missing card review history")
    histories = {}
    for path in paths:
        require(path.is_file() and not path.is_symlink(), f"{path}: invalid review file")
        document = read_json(path)
        reviewer = document["reviewer"]
        mode = reviewer["mode"]
        subject = document.get("review_subject", "cpp_language")
        design = subject == "software_design"
        require(type(document["schema_version"]) is int and document["schema_version"] == 1
                and subject in ("cpp_language", "software_design")
                and document["standard_document"] == ("Primary design sources" if design else "N4950")
                and nonblank(document["reviewed_at"]) and nonblank(reviewer["name"])
                and mode in ("self_review", "assisted_review", "independent_review")
                and reviewer["independent"] is (mode == "independent_review"),
                f"{path}: invalid card review provenance")
        records = document["reviews"]
        replacements = document.get("replaces_card_revisions", {})
        require(isinstance(records, list) and records and isinstance(replacements, dict)
                and all(valid_sha(value) for value in replacements.values()),
                f"{path}: invalid records or predecessor map")
        seen = set()
        consumed = set()
        for record in records:
            qid = record["question_id"]
            require(qid in questions and qid not in seen, f"{path}: unknown or duplicate card {qid}")
            seen.add(qid)
            question = questions[qid]
            revision = record["content_revision"]
            valid_standards = ("Принципы проектирования",) if design else ("C++17", "C++20", "C++23")
            require(valid_sha(revision) and record["decision"] == "accepted"
                    and nonblank(record["rationale"])
                    and isinstance(record["sources"], list) and record["sources"]
                    and all(nonblank(source) for source in record["sources"])
                    and all(record[key] == question[key] for key in METADATA)
                    and record["standard"] in valid_standards,
                    f"{path}: invalid or unaccepted review for {qid}")
            history = histories.setdefault(qid, [])
            if history:
                require(replacements.get(qid) == history[-1] and revision not in history,
                        f"{path}: stale, repeated or forked revision for {qid}")
                consumed.add(qid)
            else:
                require(qid not in replacements, f"{path}: missing predecessor for {qid}")
                if qid in anchors and anchors[qid] != revision:
                    require((qid, anchors[qid], revision, path.name) == LEGACY_STABLE_SORT,
                            f"{path}: first review does not anchor frozen revision for {qid}")
                    history.append(anchors[qid])
            history.append(revision)
        require(consumed == set(replacements), f"{path}: unused predecessor declaration")

    require(set(histories) == set(questions), "missing accepted review for a compiled question")
    result = {qid: history[-1] for qid, history in histories.items()}
    for qid, revision in result.items():
        require(revision == questions[qid]["content_revision"],
                f"{qid}: compiled revision is not the final accepted review")
    return result
