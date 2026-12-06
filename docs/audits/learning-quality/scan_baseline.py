#!/usr/bin/env python3
"""Read-only inventory and similarity candidates for a pinned Git snapshot.

Usage: python3 docs/audits/learning-quality/scan_baseline.py --output /tmp/learning-audit.json
Python 3.12+ (safe tar extraction). No production files or review ledgers changed.
"""
import argparse
from collections import Counter
import hashlib
import importlib
import json
from pathlib import Path
import re
import subprocess
import sys
import tarfile
import tempfile

BASELINE = "be6632f1aa69e2b5a9ee3596e8cb9fa721f2dea7"
FIELDS = ("title", "principle", "mechanism", "example", "common_mistake")
PROSE = ("principle", "mechanism", "common_mistake")
sys.dont_write_bytecode = True


def digest(value):
    return hashlib.sha256(json.dumps(value, ensure_ascii=False, sort_keys=True,
                                     separators=(",", ":"), allow_nan=False).encode()).hexdigest()


def normalize(value):
    return " ".join(value.casefold().split())


def similarity(left, right):
    a, b = set(re.findall(r"\w+", left.casefold())), set(re.findall(r"\w+", right.casefold()))
    return round(len(a & b) / len(a | b), 3) if a and b else None


def prose(article):
    return " ".join(article[f] for f in PROSE)


def compare(reference, theory, explanation):
    return {
        "equal_fields": [f for f in FIELDS if reference[f] == theory[f]],
        "normalized_equal_fields": [f for f in FIELDS if normalize(reference[f]) == normalize(theory[f])],
        "mechanism_prefix": bool(reference["mechanism"]) and theory["mechanism"].startswith(reference["mechanism"]),
        "reference_theory_word_jaccard": similarity(prose(reference), prose(theory)),
        "reference_explanation_word_jaccard": similarity(prose(reference), explanation),
        "theory_explanation_word_jaccard": similarity(prose(theory), explanation),
    }


def scan(root):
    sys.path.insert(0, str(root / "scripts"))
    generator = importlib.import_module("generate_learning_content")
    existing_audit = importlib.import_module("audit_answer_quality")
    read_json = generator.read_json
    registry = read_json(root / "content/question_registry.json")
    cards, paths, subjects = {}, {}, {}
    for subject, directory in (("cpp", "content/questions"), ("linux", "content/linux/questions")):
        for path in sorted((root / directory).rglob("*.json")):
            card = read_json(path)
            qid = card["id"]
            if qid in cards or registry.get(qid) != card["public_id"]:
                raise ValueError(f"duplicate or mismatched registry entry: {qid}")
            if card.get("subject_id", "cpp") != subject:
                raise ValueError(f"subject mismatch: {path}")
            cards[qid] = card
            paths[qid] = str(path.relative_to(root))
            subjects[qid] = subject
    if set(cards) != set(registry) or len(set(registry.values())) != len(registry):
        raise ValueError("registry/file mismatch or duplicate public ID")
    cpp = {qid: dict(c, content_revision=digest(c)) for qid, c in cards.items() if subjects[qid] == "cpp"}
    materials = generator.load_materials(root / "content/cpp", questions=cpp)
    refs = {a["id"]: a for a in materials["references"]}
    theory = {a["id"]: a for a in materials["theory"]}
    bindings = {a["question_id"]: a["reference_ids"] for a in materials["reference_bindings"]}
    family = {(a["skill_id"], a["question_family_id"]): a["theory_id"] for a in materials["theory_bindings"]}
    primary = {a["skill_id"]: a["id"] for a in theory.values() if a["primary"]}
    rows, comparisons = [], []
    for qid, card in sorted(cards.items(), key=lambda item: item[1]["public_id"]):
        subject = subjects[qid]
        explanation = card.get("explanation") or ""
        t = family.get((card["skill_id"], card["question_family_id"]))
        origin = "family" if t else "primary" if card["skill_id"] in primary else "none"
        if not t:
            t = primary.get(card["skill_id"])
        # These are C++ authoring catalog bindings. Linux has a separate package;
        # do not infer actual help UI availability from absence in this catalog.
        rids = bindings.get(qid, []) if subject == "cpp" else []
        if subject != "cpp":
            t, origin = None, "linux_runtime_not_assessed"
        rows.append({
            "question_id": qid, "public_id": card["public_id"], "subject": subject,
            "path": paths[qid], "content_revision": digest(card),
            "topic": card["topic"], "skill_id": card["skill_id"],
            "family_id": card["question_family_id"], "task_type": card["task"]["type"],
            "kind": card["kind"], "level": card["level"], "standard": card["standard"],
            "evidence_type": card["evidence_type"], "transfer": card["transfer"],
            "source": card.get("source"), "explanation_chars": len(explanation.strip()),
            "reference_ids": rids, "theory_id": t, "theory_origin": origin,
            "technical": "not_reviewed", "pedagogy": "not_reviewed",
        })
        if t:
            for rid in rids:
                comparisons.append({
                    "question_id": qid, "public_id": card["public_id"],
                    "reference_id": rid, "theory_id": t,
                    **compare(refs[rid], theory[t], explanation),
                })
    cpp_rows = [row for row in rows if row["subject"] == "cpp"]
    summary = {
        "cards": len(rows),
        "subjects": dict(Counter(row["subject"] for row in rows)),
        "task_types_by_subject": {s: dict(Counter(row["task_type"] for row in rows if row["subject"] == s))
                                  for s in sorted(set(subjects.values()))},
        "cpp_reference_articles": len(refs), "cpp_theory_articles": len(theory),
        "cpp_reference_bindings": len(bindings), "cpp_family_bindings": len(family),
        "cpp_without_reference": sum(not row["reference_ids"] for row in cpp_rows),
        "cpp_without_theory": sum(not row["theory_id"] for row in cpp_rows),
        "without_explanation_by_subject": {s: sum(not row["explanation_chars"] for row in rows if row["subject"] == s)
                                            for s in sorted(set(subjects.values()))},
        "compared_card_reference_theory_triples": len(comparisons),
        "unique_reference_theory_pairs": len({(c["reference_id"], c["theory_id"]) for c in comparisons}),
        "cards_with_equal_example": len({c["question_id"] for c in comparisons if "example" in c["equal_fields"]}),
        "cards_with_equal_principle": len({c["question_id"] for c in comparisons if "principle" in c["equal_fields"]}),
        "cards_with_equal_common_mistake": len({c["question_id"] for c in comparisons if "common_mistake" in c["equal_fields"]}),
        "cards_with_mechanism_prefix": len({c["question_id"] for c in comparisons if c["mechanism_prefix"]}),
    }
    # Ordinary static cards only. Generated vector exercises have their own
    # reveal path. Matching has a separate round flow, so report it separately.
    blocked = [row for row in rows
               if row["task_type"] in ("short_answer", "multiple_choice")
               and not row["theory_id"]]
    summary["static_without_principle_or_reveal"] = dict(Counter(row["subject"] for row in blocked))
    summary["static_without_any_builtin_help"] = dict(Counter(
        row["subject"] for row in blocked if not row["reference_ids"]))
    summary["static_blocked_public_ids"] = [row["public_id"] for row in blocked]
    summary["matching_without_theory"] = sum(row["task_type"] == "matching" and not row["theory_id"] for row in rows)
    catalog = (root / "src/learning/skill_catalog.cc").read_text(encoding="utf-8")
    definitions = {}
    pilots = set()
    for subject, skills_name, pilot_name in (
        ("cpp", "kSkills", "kMasteryPilotSkills"), ("linux", "kLinuxSkills", "kLinuxMastery")
    ):
        section = catalog.split(skills_name + "{", 1)[1].split("};", 1)[0]
        for sid, topic, title, raw in re.findall(r'\{\s*"([^"]+)",\s*"([^"]+)",\s*"([^"]+)",\s*\{([^}]*)\}\s*\}', section):
            definitions[sid] = {"subject": subject, "topic": topic, "title": title,
                                "prerequisites": re.findall(r'"([^"]+)"', raw)}
        section = catalog.split(pilot_name + "{", 1)[1].split("};", 1)[0]
        pilots.update(re.findall(r'"([^"]+)"', section))
    if set(definitions) != {row["skill_id"] for row in rows} or not pilots <= set(definitions):
        raise ValueError("catalog extraction did not reconcile with card skills; inspect source")
    def counts(group):
        return {"cards": len(group), "families": len({r["family_id"] for r in group}),
                "application_families": len({r["family_id"] for r in group if r["evidence_type"] == "application"}),
                "transfer_families": len({r["family_id"] for r in group if r["transfer"]})}
    skills = []
    for sid, definition in sorted(definitions.items()):
        group = [r for r in rows if r["skill_id"] == sid]
        skills.append({"skill_id": sid, **definition, "pilot": sid in pilots,
                       **counts(group), "initial_L1_L3": counts([r for r in group if r["level"] <= 3]),
                       "levels": {str(level): counts([r for r in group if r["level"] == level]) for level in range(1,11)}})
    levels = []
    for subject in sorted(set(subjects.values())):
        for topic in sorted({r["topic"] for r in rows if r["subject"] == subject}):
            for level in range(1,11):
                group = [r for r in rows if r["subject"] == subject and r["topic"] == topic and r["level"] == level]
                levels.append({"subject": subject, "topic": topic, "level": level, **counts(group)})
    curriculum = {"skills": skills, "topic_levels": levels,
                  "pilot_initial_insufficient": [r for r in skills if r["pilot"] and (r["initial_L1_L3"]["families"] < 2 or r["initial_L1_L3"]["application_families"] < 1)],
                  "topic_level_promotion_insufficient": [r for r in levels if r["level"] < 10 and (r["families"] < 3 or r["application_families"] < 1)]}
    summary["curriculum_skill_count"] = len(skills)
    summary["curriculum_pilot_count"] = len(pilots)
    summary["curriculum_single_family_skills"] = [r["skill_id"] for r in skills if r["families"] < 2]
    summary["curriculum_pilot_initial_insufficient"] = [r["skill_id"] for r in curriculum["pilot_initial_insufficient"]]
    summary["curriculum_topic_level_promotion_insufficient"] = curriculum["topic_level_promotion_insufficient"]
    return {
        "curriculum": curriculum,
        "schema_version": 1, "baseline": BASELINE, "summary": summary,
        "cards": rows, "comparisons": comparisons,
        "existing_cpp_answer_quality_audit": existing_audit.audit(root),
        "limitations": [
            "Structural and lexical evidence, not semantic verdicts.",
            "Shared articles may occur in multiple triples; counts explicitly distinguish cards and pairs.",
            "Linux material selection is not assessed by the C++ catalog scan.",
            "Token similarity does not establish leakage, quality, correctness or actual learning effect.",
            "Runtime selection and other engine paths require independent verification.",
        ],
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo", type=Path, default=Path.cwd())
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="learning-audit-") as directory:
        root = Path(directory)
        archive = root / "baseline.tar"
        with archive.open("wb") as stream:
            subprocess.run(["git", "-C", str(args.repo), "archive", BASELINE, "content", "scripts", "src/learning/skill_catalog.cc"],
                           stdout=stream, check=True)
        with tarfile.open(archive) as tar:
            tar.extractall(root, filter="data")
        report = scan(root)
    args.output.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    for row in report["cards"]:
        print("LEARNING_AUDIT_CARD " + json.dumps(row, ensure_ascii=False, separators=(",", ":")))
    print("LEARNING_AUDIT_SUMMARY " + json.dumps(report["summary"], ensure_ascii=False, sort_keys=True))
    print("LEARNING_AUDIT_EXISTING_COUNTS " + json.dumps(report["existing_cpp_answer_quality_audit"]["counts"], sort_keys=True))
    print("LEARNING_AUDIT_SUPPORT " + json.dumps(report["existing_cpp_answer_quality_audit"]["learning_support"]["counts"], sort_keys=True))


if __name__ == "__main__":
    main()
