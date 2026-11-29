"""Reconstruct legacy material prefixes after current review validation.

The original fixture hashes, prefix identity/order and article bytes remain
unchanged. Only reviewed binding values are projected back to their original
values. The caller must validate complete current review histories first.
"""


def require(condition, message):
    if not condition:
        raise ValueError(message)


def indexed(records, key):
    result = {record[key]: record for record in records}
    require(len(result) == len(records), f"duplicate {key} in snapshot")
    return result


def normalized_material_prefixes(actual, frozen, questions, references, theory):
    """Return original material prefixes for hashing by the C++ snapshot tool.

    references: final validated review records by question ID.
    theory: final validated effective theory IDs by reviewed question ID.
    New bindings may be appended; deletion/reordering of legacy entries is
    still rejected by count, identity and original prefix SHA-256 checks.
    """
    groups = frozen["material_groups"]
    require(set(groups) == {"reference_bindings", "references", "theory", "theory_bindings"},
            "unexpected legacy material groups")
    legacy_cards = indexed(frozen["questions"], "id")
    selections = indexed(frozen["selections"], "id")
    require(set(legacy_cards) == set(selections) and set(legacy_cards) <= set(questions),
            "missing legacy card or selection")

    result = {}
    for name, expected in groups.items():
        count = expected["count"]
        require(type(count) is int and count >= 0 and len(actual[name]) >= count,
                f"missing legacy material: {name}")
        result[name] = [dict(entry) for entry in actual[name][:count]]

    for binding in result["reference_bindings"]:
        qid = binding["question_id"]
        require(qid in legacy_cards and qid in references and selections[qid]["references"],
                f"unexpected legacy reference binding: {qid}")
        reviewed = references[qid]
        require(binding == {"question_id": qid, "content_revision": reviewed["content_revision"],
                            "reference_ids": reviewed["reference_ids"]},
                f"unreviewed current reference binding: {qid}")
        binding["content_revision"] = legacy_cards[qid]["revision"]
        binding["reference_ids"] = selections[qid]["references"]

    family_members = {}
    for qid in legacy_cards:
        card = questions[qid]
        family = (card["skill_id"], card["question_family_id"])
        family_members.setdefault(family, []).append(qid)
    for binding in result["theory_bindings"]:
        family = (binding["skill_id"], binding["question_family_id"])
        members = family_members.get(family, [])
        require(members and all(qid in theory for qid in members),
                f"unexpected legacy theory binding: {family}")
        original = {selections[qid]["theory"] for qid in members}
        reviewed = {theory[qid] for qid in members}
        require(len(original) == 1 and None not in original
                and reviewed == {binding["theory_id"]},
                f"unreviewed or inconsistent legacy theory binding: {family}")
        binding["theory_id"] = next(iter(original))
    return result
