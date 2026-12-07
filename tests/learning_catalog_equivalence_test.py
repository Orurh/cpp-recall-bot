"""Check real generated C++ data against authoring JSON and frozen legacy bytes."""
import hashlib
import importlib.util
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
EXECUTABLE = Path(sys.argv.pop(1)).resolve()
spec = importlib.util.spec_from_file_location('learning_generator', ROOT / 'scripts/generate_learning_content.py')
generator = importlib.util.module_from_spec(spec)
spec.loader.exec_module(generator)
sys.path.insert(0, str(ROOT / 'scripts'))
from review_theory_coverage import replay_theory_coverage
from review_card_history import replay_card_history
from review_reference_history import replay_reference_history
from legacy_material_snapshot import normalized_material_prefixes


# Historical theory changes predating the family review journals. Do not extend
# this migration-only map for new reference or theory coverage reviews.
HISTORICAL_THEORY_SELECTIONS = {
    'raii_definition': 'qa20261125.raii_lifetime_principle',
    'raii_lock_guard_unlocks_during_unwinding': 'qa20261125.raii_lifetime_principle',
    'raii_member_destruction_dependency': 'qa20261125.raii_dependency_principle',
    'raii_move_assignment_releases_old_resource': 'qa20261125.raii_special_members_principle',
    'raii_partial_construction_cleanup': 'qa20261125.raii_dependency_principle',
    'raii_raw_owner_copy_double_delete': 'qa20261125.raii_special_members_principle',
    'raii_reverse_local_destruction_order': 'qa20261125.raii_dependency_principle',
    'raii_unique_ptr_caught_exception': 'qa20261125.raii_lifetime_principle',
    'shared_ptr_alias_keeps_owner_alive': 'qa20261125.shared_group_principle',
    'shared_ptr_copy_use_count': 'qa20261125.shared_group_principle',
    'shared_ptr_cycle_requires_weak_back_reference': 'qa20261125.shared_group_principle',
    'shared_ptr_duplicate_control_blocks': 'qa20261125.shared_group_principle',
    'shared_ptr_same_instance_data_race': 'qa20261125.concurrent_owner_principle',
    'smart_pointers_matching': 'qa20261125.shared_group_principle',
    'unique_ptr_borrow_across_owner_move': 'qa20261125.unique_resource_principle',
    'unique_ptr_borrow_without_transfer': 'qa20261125.unique_resource_principle',
    'unique_ptr_make_get_observe': 'qa20261125.unique_resource_principle',
    'unique_ptr_move_transfers_ownership': 'qa20261125.unique_resource_principle',
    'unique_ptr_reset_destroys_now': 'qa20261125.unique_resource_principle',
    'unique_ptr_scope_deletes_object': 'qa20261125.unique_resource_principle',
    'weak_ptr_lock_is_atomic_access': 'qa20261125.concurrent_owner_principle',
    'aggregate_reference_paren_vs_brace': 'qa20261125.temporary_timeline_principle',
    'c_str_from_temporary_dangles': 'qa20261125.temporary_timeline_principle',
    'const_reference_extends_temporary': 'qa20261125.temporary_timeline_principle',
    'lifetime_definition': 'qa20261125.storage_object_principle',
    'optional_emplace_starts_object_lifetime': 'qa20261125.storage_object_principle',
    'placement_new_starts_new_lifetime': 'qa20261125.storage_object_principle',
    'pointer_after_local_lifetime': 'qa20261125.live_access_principle',
    'pointer_reference_share_object': 'qa20261125.live_access_principle',
    'return_reference_does_not_extend_temporary': 'qa20261125.temporary_timeline_principle',
    'return_rvalue_reference_to_local': 'qa20261125.temporary_timeline_principle',
    'const_reference_observes_changes': 'qa20261125.reference_access_principle',
    'reference_alias_and_copy': 'qa20261125.reference_access_principle',
    'reference_definition': 'qa20261125.reference_access_principle',
    'reference_member_assignment': 'qa20261125.reference_access_principle',
    'reference_parameter_updates_argument': 'qa20261125.reference_access_principle',
    'reference_return_existing_member': 'qa20261125.returned_access_principle',
    'string_view_from_temporary_string': 'qa20261125.temporary_timeline_principle',
    'map_find_iterator_completion': 'qa20261124.map_contract_checklist',
    'map_contains_completion': 'qa20261124.map_contract_checklist',
    'map_try_emplace_completion': 'qa20261124.map_contract_checklist',
    'map_insert_or_assign_completion': 'qa20261124.map_contract_checklist',
    'review_cache_read_contract': 'qa20261124.map_contract_checklist',
    'review_mark_existing_contract': 'qa20261124.map_contract_checklist',
    'map_lookup_methods_matching': 'qa20261124.map_contract_checklist',
    'map_subscript_inserts_default_value': 'qa20261124.map_contract_checklist',
    'map_find_without_insertion': 'qa20261124.map_contract_checklist',
    'map_insert_or_assign_vs_try_emplace': 'qa20261124.map_contract_checklist',
    'map_update_existing_stock': 'qa20261124.map_contract_checklist',
    'const_move_001': 'move_semantics.cast_and_resource_transfer',
    'move_semantics_definition': 'move_semantics.cast_and_resource_transfer',
    'map_node_handle_change_key': 'qa20261125.node_ownership_principle',
    'ranges_find_rvalue_vector_result': 'qa20261125.range_owner_principle',
    'span_after_vector_reallocation': 'qa20261125.view_validity_principle',
    'stable_sort_equivalent_order': 'qa20261125.stable_order_principle',
}


class ReferenceHistoryReplayTest(unittest.TestCase):
    def test_automatic_successors_and_strict_predecessors(self):
        a, b = "a" * 64, "b" * 64

        def document(date, cards, references=()):
            return {"schema_version": 1, "reviewed_at": date, "standard_document": "N4950",
                    "reviewer": {"name": "Test", "mode": "self_review", "independent": False},
                    "scope": "Test", "cards": cards, "references": list(references)}

        def card(qid, revision, refs, **fields):
            return dict(question_id=qid, public_id="CR-" + qid, content_revision=revision,
                        reference_ids=refs, rationale="Reviewed", **fields)

        def article(aid):
            return {"id": aid, "content_revision": a}

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            reviews = root / "reviews"
            reviews.mkdir()
            initial = reviews / "2026-10-26-bindings.json"
            manifest = root / "manifest.json"
            # A pinned initial snapshot can contain earlier re-review fields.
            # Those fields remain forbidden for newly introduced future cards.
            original = document("2026-10-26", [
                card("old", a, [], previous_content_revision=b),
                card("other", a, ["existing"], previous_reference_ids=[]),
            ], [article("existing")])
            initial.write_text(json.dumps(original), encoding="utf-8")
            manifest.write_text(json.dumps({"schema_version": 1, "reviews": [
                {"file": initial.name, "sha256": hashlib.sha256(initial.read_bytes()).hexdigest()}
            ]}), encoding="utf-8")
            coverage = reviews / "2026-11-28-help-coverage01.json"
            successor = reviews / "2026-11-29-successor.json"
            fill = card("old", a, ["first"], previous_content_revision=a, previous_reference_ids=[])
            coverage.write_text(json.dumps(document("2026-11-28", [fill], [article("first")])),
                                encoding="utf-8")
            replacement = card("old", b, ["first", "existing"],
                               previous_content_revision=a, previous_reference_ids=["first"])
            new = card("new", a, ["existing"])

            def write(records, references=(), **fields):
                value = document("2026-11-29", records, references)
                value.update(fields)
                successor.write_text(json.dumps(value), encoding="utf-8")

            def replay():
                return replay_reference_history(reviews, manifest)

            write([replacement, new])
            actual = replay()
            self.assertEqual(actual["old"], {"public_id": "CR-old", "content_revision": b,
                                             "reference_ids": ["first", "existing"]})
            self.assertEqual(actual["new"]["reference_ids"], ["existing"])
            self.assertEqual(actual["other"]["reference_ids"], ["existing"])
            for invalid in (
                dict(replacement, previous_content_revision=b),
                dict(replacement, previous_reference_ids=[]),
                dict(replacement, public_id="CR-changed"),
                dict(replacement, reference_ids=["missing"]),
                dict(replacement, reference_ids=["first", "first"]),
                dict(replacement, content_revision=a, reference_ids=["first"]),
                {k: v for k, v in replacement.items() if k != "previous_reference_ids"},
                dict(new, previous_content_revision=a),
            ):
                with self.subTest(invalid=invalid):
                    write([invalid])
                    with self.assertRaises(ValueError):
                        replay()
            for records, references, fields in (
                ([replacement, replacement], [], {}),
                ([replacement], [article("existing")], {}),
                ([replacement], [article("unused")], {}),
                ([replacement], [], {"replaces_card_revisions": {"old": a}}),
                ([replacement], [], {"reviewer": {"name": "Test", "mode": "self_review",
                                                   "independent": True}}),
            ):
                write(records, references, **fields)
                with self.assertRaises(ValueError):
                    replay()
            write([replacement, new])
            successor.rename(reviews / "2026-10-01-early.json")
            with self.assertRaises(ValueError):
                replay()
            (reviews / "2026-10-01-early.json").rename(successor)

            for invalid in (
                dict(fill, previous_reference_ids=["existing"]),
                dict(fill, content_revision=b),
                dict(fill, reference_ids=[]),
            ):
                coverage.write_text(json.dumps(document("2026-11-28", [invalid], [article("first")])),
                                    encoding="utf-8")
                with self.assertRaises(ValueError):
                    replay()
            coverage.write_text(json.dumps(document("2026-11-28", [fill], [article("first")])),
                                encoding="utf-8")
            original_bytes = initial.read_bytes()
            initial.write_bytes(original_bytes + b"\n")
            with self.assertRaisesRegex(ValueError, "historical review changed"):
                replay()
            initial.write_bytes(original_bytes)
            self.assertEqual(replay(), actual)
            initial.unlink()
            with self.assertRaises(ValueError):
                replay()


class TheoryCoverageReplayTest(unittest.TestCase):
    def test_exact_family_and_reviewed_content(self):
        revision = "a" * 64
        skill = "demo.skill"
        family = "demo.skill.family"
        baseline = {qid: {"theory": None} for qid in ("first", "second")}
        questions = {qid: {"skill_id": skill, "question_family_id": family,
                           "content_revision": revision} for qid in baseline}
        block = {"id": "demo.help", "skill_id": skill, "primary": False,
                 "title": "Reviewed", "principle": "Rule", "mechanism": "Mechanism",
                 "example": "Example", "common_mistake": "Mistake",
                 "source_kind": "cpp_standard",
                 "sources": ["https://timsong-cpp.github.io/cppwp/n4950/basic.life"]}
        binding = {"skill_id": skill, "question_family_id": family,
                   "theory_id": block["id"]}
        record = dict(binding, previous_theory_id=None, rationale="Review",
                      questions=[{"id": qid, "content_revision": revision} for qid in baseline])
        review = {"schema_version": 1, "reviewed_at": "2026-11-28",
                  "standard_document": "N4950", "scope": "Test",
                  "reviewer": {"name": "Test", "mode": "self_review", "independent": False},
                  "articles": [block], "families": [record]}
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            path = root / "2026-11-28-help-coverage01.json"

            def replay(candidate=review, blocks=None, cards=None, prior=None, bindings=None):
                path.write_text(json.dumps(candidate), encoding="utf-8")
                return replay_theory_coverage(
                    root, baseline if prior is None else prior,
                    questions if cards is None else cards,
                    [block] if blocks is None else blocks,
                    [binding] if bindings is None else bindings)

            self.assertEqual(replay(), {"first": "demo.help", "second": "demo.help"})
            self.assertIsNone(baseline["first"]["theory"])
            for candidate in (
                dict(review, families=[dict(record, questions=record["questions"][:1])]),
                dict(review, families=[dict(record, previous_theory_id="old")]),
                dict(review, families=[record, record]),
                dict(review, reviewer=dict(review["reviewer"], independent=True)),
                dict(review, articles=[dict(block, title="Unreviewed")]),
            ):
                with self.subTest(candidate=candidate):
                    with self.assertRaises(ValueError):
                        replay(candidate)
            with self.assertRaises(ValueError):
                replay(cards=dict(questions, first=dict(questions["first"], content_revision="b" * 64)))
            with self.assertRaises(ValueError):
                replay(blocks=[dict(block, skill_id="other.skill")])
            with self.assertRaises(ValueError):
                replay(blocks=[dict(block, primary=True)])
            with self.assertRaises(ValueError):
                replay(prior=dict(baseline, first={"theory": "already-present"}))
            with self.assertRaises(ValueError):
                replay(bindings=[])
            replay()
            (root / "2026-11-29-help-coverage02.json").write_text(
                json.dumps(dict(review, reviewed_at="2026-11-29")), encoding="utf-8")
            with self.assertRaises(ValueError):
                replay()



class TheorySuccessorReplayTest(unittest.TestCase):
    def test_successor_chain_and_new_family(self):
        a, b = "a" * 64, "b" * 64
        skill = "demo.skill"
        family = "demo.skill.family"
        new_family = "demo.skill.new_family"
        baseline = {"old": {"theory": None}, "legacy": {"theory": "legacy.help"}}
        legacy_family = "demo.skill.legacy_family"
        questions = {
            "old": {"skill_id": skill, "question_family_id": family, "content_revision": b},
            "added": {"skill_id": skill, "question_family_id": family, "content_revision": a},
            "fresh": {"skill_id": skill, "question_family_id": new_family, "content_revision": a},
            "legacy": {"skill_id": skill, "question_family_id": legacy_family, "content_revision": a},
        }

        def block(tid):
            return {"id": tid, "skill_id": skill, "primary": False, "title": tid,
                    "principle": "Rule", "mechanism": "Mechanism", "example": "Example",
                    "common_mistake": "Mistake", "source_kind": "cpp_standard",
                    "sources": ["https://timsong-cpp.github.io/cppwp/n4950/basic.life"]}

        first, second, third, fourth = map(block, ("first", "second", "third", "fourth"))
        blocks = [first, second, third, fourth]

        def scope(qid, revision):
            return {"id": qid, "content_revision": revision}

        def record(fid, previous, target, cards, **fields):
            return dict(skill_id=skill, question_family_id=fid, previous_theory_id=previous,
                        theory_id=target, rationale="Review", questions=cards, **fields)

        def doc(date, articles, families):
            return {"schema_version": 1, "reviewed_at": date, "standard_document": "N4950",
                    "scope": "Test", "reviewer": {"name": "Test", "mode": "self_review",
                                                 "independent": False},
                    "articles": articles, "families": families}

        initial = record(family, None, "first", [scope("old", a)])
        replacement = record(family, "first", "second", [scope("old", b), scope("added", a)],
                             previous_questions=[scope("old", a)])
        fresh = record(new_family, None, "third", [scope("fresh", a)])
        legacy = record(legacy_family, "legacy.help", "fourth", [scope("legacy", a)])
        final_bindings = [{k: item[k] for k in ("skill_id", "question_family_id", "theory_id")}
                          for item in (replacement, fresh, legacy)]

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            coverage_path = root / "2026-11-28-help-coverage01.json"
            successor_path = root / "2026-11-29-theory-successor01.json"
            coverage_path.write_text(json.dumps(doc("2026-11-28", [first], [initial])),
                                     encoding="utf-8")

            def replay(records=None, articles=None, bindings=None, catalog=None):
                successor_path.write_text(json.dumps(doc(
                    "2026-11-29", [second, third, fourth] if articles is None else articles,
                    [replacement, fresh, legacy] if records is None else records)), encoding="utf-8")
                return replay_theory_coverage(root, baseline, questions,
                    blocks if catalog is None else catalog,
                    final_bindings if bindings is None else bindings)

            expected = {"old": "second", "added": "second", "fresh": "third", "legacy": "fourth"}
            self.assertEqual(replay(), expected)
            self.assertEqual(baseline["old"]["theory"], None)
            for invalid in (
                dict(replacement, previous_theory_id="stale"),
                dict(replacement, previous_questions=[scope("old", b)]),
                {k: v for k, v in replacement.items() if k != "previous_questions"},
                dict(replacement, questions=[scope("added", a)]),
                dict(replacement, questions=[scope("old", a), scope("added", a)]),
                dict(replacement, questions=[scope("old", b)]),
                dict(replacement, questions=[scope("old", b), scope("added", a), scope("fresh", a)]),
                dict(replacement, questions=[scope("old", b), scope("added", a), scope("added", a)]),
            ):
                with self.subTest(invalid=invalid):
                    with self.assertRaises(ValueError):
                        replay([invalid, fresh, legacy])
            for records in (
                [replacement, fresh, legacy, replacement],
                [replacement, dict(fresh, previous_theory_id="unknown"), legacy],
                [replacement, fresh, dict(legacy, previous_theory_id=None)],
            ):
                with self.assertRaises(ValueError):
                    replay(records)
            with self.assertRaises(ValueError):
                replay(articles=[second, third, fourth, first])
            with self.assertRaises(ValueError):
                replay(bindings=final_bindings[:2])
            with self.assertRaises(ValueError):
                replay(catalog=[dict(first, title="changed"), second, third, fourth])

            replay()
            # An explicit second successor can re-review changed scope while
            # keeping the exact same immutable article.
            later = root / "2026-11-30-theory-successor01.json"
            update = dict(replacement, previous_theory_id="second",
                          previous_questions=replacement["questions"])
            later.write_text(json.dumps(doc("2026-11-30", [second], [update])),
                             encoding="utf-8")
            with self.assertRaises(ValueError):
                replay()
            questions["old"]["content_revision"] = a
            update["questions"] = [scope("old", a), scope("added", a)]
            later.write_text(json.dumps(doc("2026-11-30", [second], [update])),
                             encoding="utf-8")
            self.assertEqual(replay(), expected)


class CardHistoryReplayTest(unittest.TestCase):
    def test_accepted_successor_chain_and_new_card(self):
        a, b, c = (letter * 64 for letter in 'abc')
        metadata = {'public_id': 'CR-000001', 'skill_id': 'demo.skill',
                    'question_family_id': 'demo.skill.family', 'standard': 'C++23'}
        source = 'https://timsong-cpp.github.io/cppwp/n4950/basic.life'
        question = dict(metadata, source=source, content_revision=c)
        second = dict(question, public_id='CR-000002', content_revision=a, standard='C++17')
        cards = {'first': question, 'second': second}
        frozen = [{'id': 'first', 'revision': a}]

        def record(qid, rev, **changes):
            return dict(metadata, question_id=qid, content_revision=rev,
                        decision='accepted', rationale='Reviewed rule', sources=[source]) | changes

        def document(records, replacements=None):
            return {'schema_version': 1, 'standard_document': 'N4950',
                    'reviewed_at': '2026-11-28',
                    'reviewer': {'name': 'Test', 'mode': 'self_review', 'independent': False},
                    'reviews': records, 'replaces_card_revisions': replacements or {}}

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)

            def write(index, value):
                (root / f'2026-11-28-{index:02}.json').write_text(
                    json.dumps(value), encoding='utf-8')

            write(1, document([record('first', a),
                               record('second', a, public_id='CR-000002', standard='C++17')]))
            write(2, document([record('first', b)], {'first': a}))
            write(3, document([record('first', c)], {'first': b}))
            self.assertEqual(replay_card_history(root, frozen, cards), {'first': c, 'second': a})
            self.assertEqual(frozen, [{'id': 'first', 'revision': a}])
            # A legacy language-version review is valid, but its version must
            # still match the exact card metadata; C++17 is not C++23.
            with self.assertRaises(ValueError):
                replay_card_history(root, frozen, dict(cards, second=dict(second, standard='C++23')))
            for invalid in (
                document([record('first', c)], {'first': a}),
                document([record('first', a)], {'first': b}),
                document([record('first', c), record('first', c)], {'first': b}),
                document([record('first', c)], {'first': b, 'second': a}),
                document([record('first', c, decision='pending')], {'first': b}),
                document([record('first', c, public_id='CR-999999')], {'first': b}),
                document([record('first', c)], {}),
                document([record('unknown', c)], {'unknown': b}),
            ):
                write(3, invalid)
                with self.subTest(invalid=invalid):
                    with self.assertRaises(ValueError):
                        replay_card_history(root, frozen, cards)
            write(3, document([record('first', c)], {'first': b}))
            for changed in (
                [{'id': 'first', 'revision': 'd' * 64}],
                frozen + [{'id': 'first', 'revision': a}],
                frozen + [{'id': 'missing', 'revision': a}],
            ):
                with self.assertRaises(ValueError):
                    replay_card_history(root, changed, cards)
            with self.assertRaises(ValueError):
                replay_card_history(root, frozen, dict(cards, third=second))
            with self.assertRaises(ValueError):
                replay_card_history(root, frozen, dict(cards, first=dict(question, content_revision=b)))
            path = root / '2026-11-28-04.json'
            path.write_text('{"reviews": [], "reviews": []}', encoding='utf-8')
            with self.assertRaises(ValueError):
                replay_card_history(root, frozen, cards)


class LegacyMaterialProjectionTest(unittest.TestCase):
    def test_reviewed_replacements_preserve_original_prefix(self):
        a, b, c = "a" * 64, "b" * 64, "c" * 64
        questions = {
            "one": {"skill_id": "skill", "question_family_id": "family1"},
            "two": {"skill_id": "skill", "question_family_id": "family2"},
            "new": {"skill_id": "skill", "question_family_id": "family1"},
        }
        def ref(qid, revision, ids):
            return {"question_id": qid, "content_revision": revision, "reference_ids": ids}

        def binding(family, tid):
            return {"skill_id": "skill", "question_family_id": family, "theory_id": tid}

        original = {
            "reference_bindings": [ref("two", a, ["r2"]), ref("one", a, ["r1"])],
            "theory_bindings": [binding("family1", "t1")],
            "references": [{"id": "r1"}, {"id": "r2"}],
            "theory": [{"id": "t1"}],
        }
        def digest(value):
            return hashlib.sha256(json.dumps(value, sort_keys=True, ensure_ascii=False,
                                             separators=(",", ":")).encode()).hexdigest()

        frozen = {
            "material_groups": {key: {"count": len(value), "sha256": digest(value)}
                                for key, value in original.items()},
            "questions": [{"id": qid, "revision": a} for qid in ("one", "two")],
            "selections": [
                {"id": "one", "references": ["r1"], "theory": "t1"},
                {"id": "two", "references": ["r2"], "theory": None},
            ],
        }
        current = {
            "reference_bindings": [
                ref("two", b, ["r2", "r3"]), ref("one", c, ["r3"]),
                ref("new", a, ["r1"]),
            ],
            "theory_bindings": [binding("family1", "t2"), binding("family2", "t3")],
            "references": original["references"] + [{"id": "r3"}],
            "theory": original["theory"] + [{"id": "t2"}, {"id": "t3"}],
        }
        reviewed_refs = {r["question_id"]: dict(r) for r in current["reference_bindings"]}
        reviewed_theory = {"one": "t2", "two": "t3", "new": "t2"}

        def project(snapshot=current, refs=reviewed_refs, theory=reviewed_theory):
            return normalized_material_prefixes(snapshot, frozen, questions, refs, theory)

        self.assertEqual(project(), original)
        self.assertEqual(current["reference_bindings"][1], ref("one", c, ["r3"]))
        self.assertEqual(current["theory_bindings"][0], binding("family1", "t2"))
        for key, entries in (
            ("reference_bindings", [ref("two", b, ["r3"]), current["reference_bindings"][1]]),
            ("reference_bindings", [ref("two", b, ["r2", "r3"])]),
            ("reference_bindings", [current["reference_bindings"][0], ref("new", a, ["r1"])]),
            ("theory_bindings", [binding("family1", "unreviewed")]),
            ("theory_bindings", [binding("family2", "t3")]),
        ):
            with self.subTest(key=key, entries=entries):
                with self.assertRaises(ValueError):
                    project(dict(current, **{key: entries}))
        with self.assertRaises(ValueError):
            project(theory={"two": "t3"})
        with self.assertRaises(ValueError):
            project(refs={"one": reviewed_refs["one"]})

        # Projection never normalizes order or immutable article text.
        for changed in (
            dict(current, reference_bindings=list(reversed(current["reference_bindings"][:2]))),
            dict(current, references=[{"id": "r1", "title": "changed"}, {"id": "r2"}]),
            dict(current, theory=[{"id": "t1", "title": "changed"}]),
        ):
            normalized = project(changed)
            self.assertTrue(any(digest(normalized[key]) != group["sha256"]
                                for key, group in frozen["material_groups"].items()))


class CompiledCatalogTest(unittest.TestCase):
    def test_legacy_bytes_and_all_authoring_records_match_compiled_catalog(self):
        fixture = ROOT / 'tests/fixtures/learning_catalog_legacy.json'
        material_fixture = ROOT / 'tests/fixtures/learning_materials_legacy.json'
        actual = json.loads(subprocess.check_output([str(EXECUTABLE), '--dump'], cwd=ROOT))
        questions = {item['id']: dict(json.loads(item['snapshot']), content_revision=item['revision'])
                     for item in actual['questions']}
        authoring = generator.load_materials(ROOT / 'content/cpp', questions=questions)
        for section in generator.SECTIONS:
            expected = []
            for item in authoring[section]:
                record = {key: value for key, value in item.items() if key != 'catalog_order'}
                if section in ('references', 'reference_bindings'):
                    record.pop('skill_id')
                expected.append(record)
            compiled = [{key: value for key, value in item.items() if key not in ('snapshot', 'revision')}
                        for item in actual[section]]
            self.assertEqual(compiled, expected, section + ' diverged between authoring and C++')
        legacy = json.loads(fixture.read_text(encoding='utf-8'))
        frozen = json.loads(material_fixture.read_text(encoding='utf-8'))
        self.assertEqual(frozen['legacy_aggregate_sha256'], legacy['catalog_sha256'])
        self.assertEqual(legacy['reference_revisions'],
                         [{'id': item['id'], 'revision': item['revision']}
                          for item in actual['references'][:legacy['counts']['references']]])
        self.assertEqual(len(questions), len(actual['questions']), 'duplicate compiled question ID')
        revisions = replay_card_history(ROOT / 'docs/reviews/content', frozen['questions'], questions)
        self.assertEqual(revisions, {qid: card['content_revision'] for qid, card in questions.items()})
        selections = {item['id']: item for item in actual['selections']}
        self.assertEqual(len(selections), len(actual['selections']), 'duplicate compiled selection')
        self.assertEqual(set(selections), set(questions), 'missing or unknown compiled selection')
        missing_theory = sorted(qid for qid, selection in selections.items()
                                if selection['theory'] is None)
        self.assertEqual(missing_theory, [], 'C++ cards without effective theory')
        reference_manifest = ROOT / 'tests/fixtures/reference_review_history.json'
        self.assertEqual(len(generator.read_json(reference_manifest)['reviews']), 29)
        reference_history = replay_reference_history(ROOT / 'docs/reviews/references', reference_manifest)
        self.assertEqual(set(reference_history), set(questions), 'unreviewed card reference selection')
        for qid, reviewed in reference_history.items():
            self.assertEqual(reviewed['public_id'], questions[qid]['public_id'], qid)
            self.assertEqual(reviewed['content_revision'], revisions[qid], qid)
            self.assertEqual(selections[qid]['references'], reviewed['reference_ids'], qid)

        baseline = {item['id']: dict(item, theory=HISTORICAL_THEORY_SELECTIONS.get(
                    item['id'], item['theory'])) for item in frozen['selections']}
        self.assertTrue(set(HISTORICAL_THEORY_SELECTIONS) <= set(baseline))
        theory_coverage = replay_theory_coverage(
            ROOT / 'docs/reviews/theory', baseline, questions,
            actual['theory'], actual['theory_bindings'])
        for qid, expected in baseline.items():
            self.assertEqual(selections[qid]['theory'],
                             theory_coverage.get(qid, expected['theory']), qid)
        for qid, theory_id in theory_coverage.items():
            self.assertEqual(selections[qid]['theory'], theory_id, qid)

        # Validate current selections before projecting any historical values.
        reviewed_theory = {qid: expected['theory'] for qid, expected in baseline.items()}
        reviewed_theory.update(theory_coverage)
        normalized = normalized_material_prefixes(
            actual, frozen, questions, reference_history, reviewed_theory)
        result = subprocess.run(
            [str(EXECUTABLE), '--check-materials', str(material_fixture)], cwd=ROOT,
            input=json.dumps(normalized, ensure_ascii=False),
            check=False, capture_output=True, text=True, encoding='utf-8')
        self.assertEqual(result.returncode, 0, result.stderr)


if __name__ == '__main__':
    unittest.main()
