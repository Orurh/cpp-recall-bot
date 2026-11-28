"""Check real generated C++ data against authoring JSON and frozen legacy bytes."""
import importlib.util
import json
import re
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


# Historical help expectations remain pinned until cross-catalog replay is migrated.
REVIEWED_HELP_SELECTIONS = {
    'compilation_vs_linking': {
        'id': 'compilation_vs_linking', 'references': [],
        'theory': None,
    },
    'header_guard_purpose': {
        'id': 'header_guard_purpose', 'references': [],
        'theory': None,
    },
    'undefined_behavior_definition': {
        'id': 'undefined_behavior_definition', 'references': [],
        'theory': None,
    },
    'throwing_destructor_during_unwinding': {
        'id': 'throwing_destructor_during_unwinding', 'references': [],
        'theory': 'raii.scope_cleanup',
    },

    'oop_nonvirtual_static_binding': {
        'id': 'oop_nonvirtual_static_binding', 'references': ['qa20261126.call_context_trace'], 'theory': None,
    },
    'oop_virtual_dispatch_basic': {
        'id': 'oop_virtual_dispatch_basic', 'references': ['qa20261126.call_context_trace'], 'theory': None,
    },
    'oop_virtual_function_definition': {
        'id': 'oop_virtual_function_definition', 'references': ['qa20261126.call_context_trace'], 'theory': None,
    },
    'oop_pure_virtual_destructor_definition': {
        'id': 'oop_pure_virtual_destructor_definition', 'references': ['qa20261126.destructor_definition_trace'], 'theory': None,
    },
    'oop_virtual_destructor_reason': {
        'id': 'oop_virtual_destructor_reason', 'references': ['qa20261126.delete_sequence_trace'], 'theory': None,
    },
    'srp_actor_not_method_count': {
        'id': 'srp_actor_not_method_count', 'references': ['qa20261126.actor_change_trace'], 'theory': 'srp.change_boundary',
    },
    'srp_grading_and_public_ranking': {
        'id': 'srp_grading_and_public_ranking', 'references': ['qa20261126.actor_change_trace'], 'theory': 'srp.change_boundary',
    },
    'srp_related_operations_one_actor': {
        'id': 'srp_related_operations_one_actor', 'references': ['qa20261126.actor_change_trace'], 'theory': 'srp.change_boundary',
    },
    'ocp_extend_selected_variation': {
        'id': 'ocp_extend_selected_variation', 'references': ['qa20261126.extension_trace'], 'theory': None,
    },
    'lsp_override_does_not_prove_contract': {
        'id': 'lsp_override_does_not_prove_contract', 'references': ['qa20261126.contract_trace'], 'theory': None,
    },
    'isp_read_client_narrow_contract': {
        'id': 'isp_read_client_narrow_contract', 'references': ['qa20261126.client_needs_trace'], 'theory': None,
    },
    'dip_injection_is_not_abstraction': {
        'id': 'dip_injection_is_not_abstraction', 'references': ['qa20261126.dependency_trace'], 'theory': None,
    },
    'oop_object_slicing_definition': {
        'id': 'oop_object_slicing_definition', 'references': ['qa20261126.object_identity_trace'], 'theory': None,
    },
    'oop_slicing_value_vs_reference': {
        'id': 'oop_slicing_value_vs_reference', 'references': ['qa20261126.object_identity_trace'], 'theory': None,
    },
    'oop_vector_base_slices_derived': {
        'id': 'oop_vector_base_slices_derived', 'references': ['qa20261126.object_identity_trace'], 'theory': None,
    },
    'sfinae_enable_if_integral_condition': {
        'id': 'sfinae_enable_if_integral_condition',
        'references': ['qa20261125.trait_selection'], 'theory': 'sfinae.substitution_boundary',
    },
    'sfinae_body_error_is_hard_error': {
        'id': 'sfinae_body_error_is_hard_error',
        'references': ['qa20261125.overload_phase_trace'], 'theory': 'sfinae.substitution_boundary',
    },
    'erase_remove_vector_size': {
        'id': 'erase_remove_vector_size', 'references': ['audit20261126.logical_range_trace'], 'theory': None,
    },
    'vector_invalidation_multiple_choice': {
        'id': 'vector_invalidation_multiple_choice', 'references': ['audit20261126.iterator_position_trace'], 'theory': None,
    },
    'vector_reserve_does_not_change_size': {
        'id': 'vector_reserve_does_not_change_size', 'references': ['audit20261126.vector_storage_trace'], 'theory': None,
    },
    'raii_closes_file_on_early_exit': {
        'id': 'raii_closes_file_on_early_exit', 'references': ['qa20261125.file_exit_trace'],
        'theory': 'raii.scope_cleanup',
    },
    'raii_definition': {
        'id': 'raii_definition', 'references': ['qa20261125.raii_concept_trace'],
        'theory': 'qa20261125.raii_lifetime_principle',
    },
    'raii_lock_guard_unlocks_during_unwinding': {
        'id': 'raii_lock_guard_unlocks_during_unwinding', 'references': ['qa20261125.mutex_unwind_trace'],
        'theory': 'qa20261125.raii_lifetime_principle',
    },
    'raii_member_destruction_dependency': {
        'id': 'raii_member_destruction_dependency', 'references': ['qa20261125.member_order_trace'],
        'theory': 'qa20261125.raii_dependency_principle',
    },
    'raii_move_assignment_releases_old_resource': {
        'id': 'raii_move_assignment_releases_old_resource', 'references': ['qa20261125.resource_assignment_trace'],
        'theory': 'qa20261125.raii_special_members_principle',
    },
    'raii_partial_construction_cleanup': {
        'id': 'raii_partial_construction_cleanup', 'references': ['qa20261125.partial_init_trace'],
        'theory': 'qa20261125.raii_dependency_principle',
    },
    'raii_raw_owner_copy_double_delete': {
        'id': 'raii_raw_owner_copy_double_delete', 'references': ['qa20261125.raw_owner_special_members'],
        'theory': 'qa20261125.raii_special_members_principle',
    },
    'raii_reverse_local_destruction_order': {
        'id': 'raii_reverse_local_destruction_order', 'references': ['qa20261125.local_cleanup_trace'],
        'theory': 'qa20261125.raii_dependency_principle',
    },
    'raii_state_rollback_commit': {
        'id': 'raii_state_rollback_commit', 'references': ['scope_cleanup'],
        'theory': 'raii.scope_cleanup',
    },
    'raii_unique_ptr_caught_exception': {
        'id': 'raii_unique_ptr_caught_exception', 'references': ['qa20261125.exception_owner_trace'],
        'theory': 'qa20261125.raii_lifetime_principle',
    },
    'block_scope_destruction_order': {
        'id': 'block_scope_destruction_order', 'references': ['qa20261125.local_cleanup_trace'],
        'theory': 'storage_duration.basics',
    },
    'shared_ptr_alias_keeps_owner_alive': {
        'id': 'shared_ptr_alias_keeps_owner_alive', 'references': ['qa20261125.alias_owner_trace'],
        'theory': 'qa20261125.shared_group_principle',
    },
    'shared_ptr_copy_use_count': {
        'id': 'shared_ptr_copy_use_count', 'references': ['qa20261125.shared_count_trace'],
        'theory': 'qa20261125.shared_group_principle',
    },
    'shared_ptr_cycle_requires_weak_back_reference': {
        'id': 'shared_ptr_cycle_requires_weak_back_reference', 'references': ['qa20261125.ownership_graph_trace'],
        'theory': 'qa20261125.shared_group_principle',
    },
    'shared_ptr_duplicate_control_blocks': {
        'id': 'shared_ptr_duplicate_control_blocks', 'references': ['qa20261125.shared_group_trace'],
        'theory': 'qa20261125.shared_group_principle',
    },
    'shared_ptr_same_instance_data_race': {
        'id': 'shared_ptr_same_instance_data_race', 'references': ['qa20261125.shared_concurrency_trace'],
        'theory': 'qa20261125.concurrent_owner_principle',
    },
    'smart_pointers_matching': {
        'id': 'smart_pointers_matching', 'references': ['smart_pointer_roles'],
        'theory': 'qa20261125.shared_group_principle',
    },
    'unique_ptr_borrow_across_owner_move': {
        'id': 'unique_ptr_borrow_across_owner_move', 'references': ['qa20261125.unique_owner_transition'],
        'theory': 'qa20261125.unique_resource_principle',
    },
    'unique_ptr_borrow_without_transfer': {
        'id': 'unique_ptr_borrow_without_transfer', 'references': ['qa20261125.borrow_api_trace'],
        'theory': 'qa20261125.unique_resource_principle',
    },
    'unique_ptr_make_get_observe': {
        'id': 'unique_ptr_make_get_observe', 'references': ['unique_ptr_access'],
        'theory': 'qa20261125.unique_resource_principle',
    },
    'unique_ptr_move_transfers_ownership': {
        'id': 'unique_ptr_move_transfers_ownership', 'references': ['qa20261125.unique_move_trace'],
        'theory': 'qa20261125.unique_resource_principle',
    },
    'unique_ptr_reset_destroys_now': {
        'id': 'unique_ptr_reset_destroys_now', 'references': ['unique_ptr_reset'],
        'theory': 'qa20261125.unique_resource_principle',
    },
    'unique_ptr_scope_deletes_object': {
        'id': 'unique_ptr_scope_deletes_object', 'references': ['qa20261125.owner_scope_trace'],
        'theory': 'qa20261125.unique_resource_principle',
    },
    'weak_ptr_lock_is_atomic_access': {
        'id': 'weak_ptr_lock_is_atomic_access', 'references': ['qa20261125.weak_lifetime_trace'],
        'theory': 'qa20261125.concurrent_owner_principle',
    },
    'aggregate_reference_paren_vs_brace': {
        'id': 'aggregate_reference_paren_vs_brace', 'references': ['qa20261125.aggregate_initializer_trace'],
        'theory': 'qa20261125.temporary_timeline_principle',
    },
    'c_str_from_temporary_dangles': {
        'id': 'c_str_from_temporary_dangles', 'references': ['qa20261125.cstr_access', 'qa20261125.string_owner_trace'],
        'theory': 'qa20261125.temporary_timeline_principle',
    },
    'const_reference_extends_temporary': {
        'id': 'const_reference_extends_temporary', 'references': ['qa20261125.temporary_binding_trace'],
        'theory': 'qa20261125.temporary_timeline_principle',
    },
    'lifetime_definition': {
        'id': 'lifetime_definition', 'references': [],
        'theory': 'qa20261125.storage_object_principle',
    },
    'optional_emplace_starts_object_lifetime': {
        'id': 'optional_emplace_starts_object_lifetime', 'references': ['qa20261125.object_storage_trace'],
        'theory': 'qa20261125.storage_object_principle',
    },
    'placement_new_starts_new_lifetime': {
        'id': 'placement_new_starts_new_lifetime', 'references': ['qa20261125.object_storage_trace'],
        'theory': 'qa20261125.storage_object_principle',
    },
    'pointer_after_local_lifetime': {
        'id': 'pointer_after_local_lifetime', 'references': ['qa20261125.local_scope_trace'],
        'theory': 'qa20261125.live_access_principle',
    },
    'pointer_reference_share_object': {
        'id': 'pointer_reference_share_object', 'references': ['qa20261125.live_alias_trace'],
        'theory': 'qa20261125.live_access_principle',
    },
    'return_reference_does_not_extend_temporary': {
        'id': 'return_reference_does_not_extend_temporary', 'references': ['qa20261125.returned_owner_trace'],
        'theory': 'qa20261125.temporary_timeline_principle',
    },
    'return_rvalue_reference_to_local': {
        'id': 'return_rvalue_reference_to_local', 'references': ['qa20261125.returned_owner_trace'],
        'theory': 'qa20261125.temporary_timeline_principle',
    },
    'const_reference_observes_changes': {
        'id': 'const_reference_observes_changes', 'references': ['qa20261125.reference_const_trace'],
        'theory': 'qa20261125.reference_access_principle',
    },
    'reference_alias_and_copy': {
        'id': 'reference_alias_and_copy', 'references': ['qa20261125.reference_identity_trace'],
        'theory': 'qa20261125.reference_access_principle',
    },
    'reference_definition': {
        'id': 'reference_definition', 'references': ['qa20261125.reference_identity_trace'],
        'theory': 'qa20261125.reference_access_principle',
    },
    'reference_member_assignment': {
        'id': 'reference_member_assignment', 'references': ['qa20261125.reference_identity_trace'],
        'theory': 'qa20261125.reference_access_principle',
    },
    'reference_parameter_updates_argument': {
        'id': 'reference_parameter_updates_argument', 'references': ['qa20261125.reference_parameter_trace'],
        'theory': 'qa20261125.reference_access_principle',
    },
    'reference_return_existing_member': {
        'id': 'reference_return_existing_member', 'references': ['qa20261125.reference_result_trace'],
        'theory': 'qa20261125.returned_access_principle',
    },
    'invoke_const_member_function': {
        'id': 'invoke_const_member_function', 'references': ['qa20261125.invoke_method_trace'], 'theory': None,
    },
    'invoke_member_data_write': {
        'id': 'invoke_member_data_write', 'references': ['qa20261125.invoke_member_trace'], 'theory': None,
    },
    'const_span_mutable_elements': {
        'id': 'const_span_mutable_elements', 'references': ['qa20261125.span_const_trace'],
        'theory': None,
    },
    'span_observes_owner_changes': {
        'id': 'span_observes_owner_changes', 'references': ['qa20261125.span_alias_trace'],
        'theory': None,
    },
    'string_view_from_temporary_string': {
        'id': 'string_view_from_temporary_string', 'references': ['qa20261125.string_owner_trace'],
        'theory': 'qa20261125.temporary_timeline_principle',
    },
    'lower_bound_partition_precondition': {
        'id': 'lower_bound_partition_precondition', 'references': ['qa20261125.boundary_trace'], 'theory': None,
    },
    'lower_bound_first_equal_position': {
        'id': 'lower_bound_first_equal_position', 'references': ['qa20261125.boundary_trace'], 'theory': None,
    },
    'lower_bound_descending_boundary': {
        'id': 'lower_bound_descending_boundary', 'references': ['qa20261125.boundary_trace'], 'theory': None,
    },
    'lower_bound_candidate_not_match': {
        'id': 'lower_bound_candidate_not_match', 'references': ['qa20261125.boundary_trace'], 'theory': None,
    },
    'comparator_equivalence_not_equality': {
        'id': 'comparator_equivalence_not_equality', 'references': ['qa20261125.order_pair_trace'], 'theory': None,
    },
    'ranges_sort_member_projection': {
        'id': 'ranges_sort_member_projection', 'references': ['qa20261125.projection_trace'], 'theory': None,
    },
    'stl_algorithms_matching': {
        'id': 'stl_algorithms_matching', 'references': ['qa20261125.algorithm_contract_check'], 'theory': None,
    },
    # CONTENT-QA 02: narrow help before and after an error.
    'map_find_iterator_completion': {
        'id': 'map_find_iterator_completion', 'references': ['qa20261124.map_lookup_checklist'],
        'theory': 'qa20261124.map_contract_checklist',
    },
    'map_contains_completion': {
        'id': 'map_contains_completion', 'references': ['qa20261124.map_lookup_checklist'],
        'theory': 'qa20261124.map_contract_checklist',
    },
    'map_try_emplace_completion': {
        'id': 'map_try_emplace_completion', 'references': ['qa20261124.map_mutation_checklist'],
        'theory': 'qa20261124.map_contract_checklist',
    },
    'map_insert_or_assign_completion': {
        'id': 'map_insert_or_assign_completion', 'references': ['qa20261124.map_mutation_checklist'],
        'theory': 'qa20261124.map_contract_checklist',
    },
    'review_cache_read_contract': {
        'id': 'review_cache_read_contract', 'references': ['qa20261124.map_lookup_checklist'],
        'theory': 'qa20261124.map_contract_checklist',
    },
    'review_mark_existing_contract': {
        'id': 'review_mark_existing_contract', 'references': ['qa20261124.map_mutation_checklist'],
        'theory': 'qa20261124.map_contract_checklist',
    },
    'map_lookup_methods_matching': {
        'id': 'map_lookup_methods_matching', 'references': ['qa20261124.map_lookup_checklist'],
        'theory': 'qa20261124.map_contract_checklist',
    },
    'map_subscript_inserts_default_value': {
        'id': 'map_subscript_inserts_default_value', 'references': ['qa20261124.map_lookup_checklist'],
        'theory': 'qa20261124.map_contract_checklist',
    },
    'map_find_without_insertion': {
        'id': 'map_find_without_insertion', 'references': ['qa20261124.map_lookup_checklist'],
        'theory': 'qa20261124.map_contract_checklist',
    },
    'map_insert_or_assign_vs_try_emplace': {
        'id': 'map_insert_or_assign_vs_try_emplace', 'references': ['qa20261124.map_mutation_checklist'],
        'theory': 'qa20261124.map_contract_checklist',
    },
    'map_update_existing_stock': {
        'id': 'map_update_existing_stock', 'references': ['qa20261124.map_mutation_checklist'],
        'theory': 'qa20261124.map_contract_checklist',
    },
    # MOVE-01: reviewed new primary theory for the existing move fundamentals skill.
    # No historical question content/answer revision changes.
    'const_move_001': {
        'id': 'const_move_001', 'references': [], 'theory': 'move_semantics.cast_and_resource_transfer',
    },
    'move_semantics_definition': {
        'id': 'move_semantics_definition', 'references': [],
        'theory': 'move_semantics.cast_and_resource_transfer',
    },
    # These three unchanged cards reuse families newly covered by CONTENT-02.
    # Their question SHA and ordered references remain pinned to the legacy
    # fixtures below; CONTENT-02 added theory and the separately dated
    # preparation supplement adds exact before-answer articles without edits.
    'map_node_handle_change_key': {
        'id': 'map_node_handle_change_key',
        'references': ['qa20261125.node_detached_trace'],
        'theory': 'qa20261125.node_ownership_principle',
    },
    'ranges_find_rvalue_vector_result': {
        'id': 'ranges_find_rvalue_vector_result',
        'references': ['qa20261125.borrowed_result_trace'],
        'theory': 'qa20261125.range_owner_principle',
    },
    'span_after_vector_reallocation': {
        'id': 'span_after_vector_reallocation',
        'references': ['qa20261125.span_address_trace'],
        'theory': 'qa20261125.view_validity_principle',
    },
    'stable_sort_equivalent_order': {
        'id': 'stable_sort_equivalent_order',
        'references': ['qa20261125.stable_order_trace'],
        'theory': 'qa20261125.stable_order_principle',
    },
    'flat_map_min_dangling_reference': {
        'id': 'flat_map_min_dangling_reference',
        'references': ['content02.preparation.flat_map_storage'], 'theory': None,
    },
    'map_transparent_lookup': {
        'id': 'map_transparent_lookup',
        'references': ['qa20261124.map_probe_contract'], 'theory': None,
    },
    'ranges_sort_list_constraints': {
        'id': 'ranges_sort_list_constraints',
        'references': ['qa20261124.algorithm_constraints'], 'theory': None,
    },
    'vector_raii_early_return': {
        'id': 'vector_raii_early_return',
        'references': ['qa20261124.automatic_scope_check'], 'theory': 'raii.scope_cleanup',
    },
    'optional_value_or_eager_argument': {
        'id': 'optional_value_or_eager_argument',
        'references': ['content02.preparation.argument_or_action'], 'theory': None,
    },
    'unordered_map_iterator_member_address_completion': {
        'id': 'unordered_map_iterator_member_address_completion',
        'references': ['qa20261124.unordered_member_path'], 'theory': None,
    },
    'unordered_map_reserve_vs_rehash': {
        'id': 'unordered_map_reserve_vs_rehash',
        'references': ['content02.preparation.hash_table_units'], 'theory': None,
    },
    'vector_reserve_bug_line': {
        'id': 'vector_reserve_bug_line',
        'references': ['audit20261126.index_precondition_trace'], 'theory': None,
    },
}


def coverage_reference_expectations(directory, baseline):
    """Replay explicit append-only coverage reviews; never derive approval from authoring data."""
    pattern = re.compile(r"[0-9]{4}-[0-9]{2}-[0-9]{2}-help-coverage[0-9]{2}\.json")
    paths = sorted(path for path in directory.iterdir()
                   if path.suffix == ".json" and "-help-coverage" in path.name)
    if not paths:
        raise ValueError("missing coverage review history")
    result = {}
    for path in paths:
        if not pattern.fullmatch(path.name) or path.is_symlink() or not path.is_file():
            raise ValueError("invalid coverage review filename or file type")
        review = generator.read_json(path)
        if review["reviewed_at"] != path.name[:10] or not review["cards"]:
            raise ValueError("invalid coverage review date or empty cards")
        for record in review["cards"]:
            qid = record["question_id"]
            refs = record["reference_ids"]
            if (qid in result or record["previous_reference_ids"] != []
                    or record["content_revision"] != record["previous_content_revision"]
                    or not isinstance(refs, list) or not refs
                    or not all(isinstance(ref, str) and ref for ref in refs)
                    or len(refs) != len(set(refs))
                    or (qid in baseline and baseline[qid]["references"] != [])):
                raise ValueError("invalid coverage predecessor or selection: " + qid)
            result[qid] = refs
    return result


class CoverageReplayTest(unittest.TestCase):
    def test_new_review_is_discovered_without_changing_expected_selection_code(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            baseline = {"old": {"references": [], "theory": "original"}}
            record = {"question_id": "old", "content_revision": "revision",
                      "previous_content_revision": "revision",
                      "previous_reference_ids": [], "reference_ids": ["new-help"]}
            path = root / "2026-11-28-help-coverage01.json"
            def write(records):
                path.write_text(json.dumps({"reviewed_at": "2026-11-28", "cards": records}),
                                encoding="utf-8")
            write([record])
            self.assertEqual(coverage_reference_expectations(root, baseline), {"old": ["new-help"]})
            self.assertEqual(baseline["old"], {"references": [], "theory": "original"})
            for invalid in (
                dict(record, previous_content_revision="stale"),
                dict(record, previous_reference_ids=["old-help"]),
                dict(record, reference_ids=[]),
                dict(record, reference_ids=["new-help", "new-help"]),
            ):
                write([invalid])
                with self.assertRaises(ValueError):
                    coverage_reference_expectations(root, baseline)
            write([record, record])
            with self.assertRaises(ValueError):
                coverage_reference_expectations(root, baseline)
            write([record])
            with self.assertRaises(ValueError):
                coverage_reference_expectations(root, {"old": {"references": ["already-present"]}})
            path.rename(root / "2026-11-28-help-coverage-invalid.json")
            with self.assertRaises(ValueError):
                coverage_reference_expectations(root, baseline)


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


class CompiledCatalogTest(unittest.TestCase):
    def test_legacy_bytes_and_all_authoring_records_match_compiled_catalog(self):
        fixture = ROOT / 'tests/fixtures/learning_catalog_legacy.json'
        material_fixture = ROOT / 'tests/fixtures/learning_materials_legacy.json'
        result = subprocess.run([str(EXECUTABLE), str(material_fixture)], cwd=ROOT,
                                check=False, capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stderr)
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
        baseline = {item['id']: REVIEWED_HELP_SELECTIONS.get(item['id'], item)
                    for item in frozen['selections']}
        coverage = coverage_reference_expectations(ROOT / 'docs/reviews/references', baseline)
        theory_coverage = replay_theory_coverage(
            ROOT / 'docs/reviews/theory', baseline, questions,
            actual['theory'], actual['theory_bindings'])
        for qid, expected in baseline.items():
            reviewed = dict(expected, references=coverage.get(qid, expected['references']),
                            theory=theory_coverage.get(qid, expected['theory']))
            self.assertEqual(selections[qid], reviewed, qid)
        # Newly added cards may not be in the migration fixture. Their precise
        # predecessor and article digests are independently checked by core_tests.
        for qid, refs in coverage.items():
            self.assertIn(qid, selections)
            self.assertEqual(selections[qid]['references'], refs, qid)


if __name__ == '__main__':
    unittest.main()
