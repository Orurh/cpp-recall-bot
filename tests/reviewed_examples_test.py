"""Reproduce only reviewed, well-defined examples; execution does not prove C++ rules."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
COMPILER = sys.argv.pop(1) if len(sys.argv) > 1 else 'c++'


def theory_records():
    # Compiled equivalence tests independently check these authoring strings
    # against the actual generated C++ catalog and immutable legacy digest.
    result = {}
    for path in (ROOT / 'content/cpp/topics').glob('*/skills/*/materials*.json'):
        material = json.loads(path.read_text(encoding='utf-8'))
        for block in material['theory']:
            record = {key: value for key, value in block.items()
                      if key not in ('catalog_order', 'source_kind')}
            record['skill_id'] = material['skill_id']
            if record['id'] in result:
                raise ValueError('duplicate theory id: ' + record['id'])
            result[record['id']] = record
    return result


class ReviewedExamplesTest(unittest.TestCase):
    def test_r3_final_theory_examples(self):
        records = theory_records()
        ids = (
            'r3.const_access_contract.theory',
            'r3.copy_value_contract.theory',
            'r3.default_expression_static_state.theory',
            'r3.eager_fallback_contract.theory',
            'r3.selected_extension_boundary.theory',
            'r3.behavioral_substitution_contract.theory',
            'r3.client_role_interface.theory',
            'r3.dependency_direction_contract.theory',
        )
        with tempfile.TemporaryDirectory(prefix='cpp-recall-r3-final-') as directory:
            source = Path(directory) / 'example.cc'
            binary = Path(directory) / 'example'
            for article_id in ids:
                with self.subTest(article_id=article_id):
                    source.write_text(records[article_id]['example'], encoding='utf-8')
                    compiled = subprocess.run(
                        [COMPILER, '-std=c++23', '-Wall', '-Wextra', '-Werror', '-pedantic-errors',
                         str(source), '-o', str(binary)], capture_output=True, text=True, timeout=30)
                    self.assertEqual(compiled.returncode, 0, compiled.stderr)
                    executed = subprocess.run([str(binary)], capture_output=True, text=True, timeout=5)
                    self.assertEqual((executed.returncode, executed.stdout), (0, ''), executed.stderr)

    def test_r3_stl_theory_examples(self):
        records = theory_records()
        ids = (
            'r3.flat_storage_reference_safety.theory',
            'r3.binary_search_partition_boundary.theory',
            'r3.transparent_lookup_contract.theory',
            'r3.sort_iterator_requirements.theory',
            'r3.sort_algorithm_tradeoffs.theory',
            'r3.algorithm_pipeline_contract.theory',
            'r3.span_alias_and_element_const.theory',
            'r3.order_equivalence_contract.theory',
            'r3.ranges_projection_order.theory',
        )
        with tempfile.TemporaryDirectory(prefix='cpp-recall-r3-stl-') as directory:
            source = Path(directory) / 'example.cc'
            binary = Path(directory) / 'example'
            for article_id in ids:
                with self.subTest(article_id=article_id):
                    source.write_text(records[article_id]['example'], encoding='utf-8')
                    compiled = subprocess.run(
                        [COMPILER, '-std=c++23', '-Wall', '-Wextra', '-Werror', '-pedantic-errors',
                         str(source), '-o', str(binary)], capture_output=True, text=True, timeout=30)
                    self.assertEqual(compiled.returncode, 0, compiled.stderr)
                    executed = subprocess.run([str(binary)], capture_output=True, text=True, timeout=5)
                    self.assertEqual((executed.returncode, executed.stdout), (0, ''), executed.stderr)

    def test_r3_oop_remaining_theory_examples(self):
        records = theory_records()
        ids = (
            'r3.static_interface_contract.theory',
            'r3.crtp_receiver_contract.theory',
            'r3.overload_conversion_rank.theory',
            'r3.polymorphic_operation_paths.theory',
            'r3.checked_downcast.theory',
            'r3.slicing_and_object_identity.theory',
            'r3.virtual_base_identity.theory',
        )
        with tempfile.TemporaryDirectory(prefix='cpp-recall-r3-oop-final-') as directory:
            source = Path(directory) / 'example.cc'
            binary = Path(directory) / 'example'
            for article_id in ids:
                with self.subTest(article_id=article_id):
                    source.write_text(records[article_id]['example'], encoding='utf-8')
                    compiled = subprocess.run(
                        [COMPILER, '-std=c++23', '-Wall', '-Wextra', '-Werror', '-pedantic-errors',
                         str(source), '-o', str(binary)], capture_output=True, text=True, timeout=30)
                    self.assertEqual(compiled.returncode, 0, compiled.stderr)
                    executed = subprocess.run([str(binary)], capture_output=True, text=True, timeout=5)
                    self.assertEqual((executed.returncode, executed.stdout), (0, ''), executed.stderr)

    def test_r3_oop_virtual_theory_examples(self):
        records = theory_records()
        ids = (
            'r3.pure_virtual_contract.theory',
            'r3.override_declaration_contract.theory',
            'r3.covariant_result_contract.theory',
            'r3.static_selection_dynamic_call.theory',
            'r3.construction_dispatch_phase.theory',
            'r3.default_argument_dispatch.theory',
            'r3.lookup_overload_dispatch.theory',
            'r3.polymorphic_destruction_contract.theory',
        )
        with tempfile.TemporaryDirectory(prefix='cpp-recall-r3-virtual-') as directory:
            source = Path(directory) / 'example.cc'
            binary = Path(directory) / 'example'
            for article_id in ids:
                with self.subTest(article_id=article_id):
                    source.write_text(records[article_id]['example'], encoding='utf-8')
                    compiled = subprocess.run(
                        [COMPILER, '-std=c++23', '-Wall', '-Wextra', '-pedantic-errors',
                         str(source), '-o', str(binary)], capture_output=True, text=True, timeout=30)
                    self.assertEqual(compiled.returncode, 0, compiled.stderr)
                    executed = subprocess.run([str(binary)], capture_output=True, text=True, timeout=5)
                    self.assertEqual((executed.returncode, executed.stdout), (0, ''), executed.stderr)

    def test_r3_oop_foundation_theory_examples(self):
        records = theory_records()
        ids = (
            'r3.object_state_identity.theory',
            'r3.controlled_state_transition.theory',
            'r3.friend_access_scope.theory',
            'r3.interface_behavior_contract.theory',
            'r3.composition_relationship.theory',
            'r3.base_subobject_access.theory',
        )
        with tempfile.TemporaryDirectory(prefix='cpp-recall-r3-oop-') as directory:
            source = Path(directory) / 'example.cc'
            binary = Path(directory) / 'example'
            for article_id in ids:
                with self.subTest(article_id=article_id):
                    source.write_text(records[article_id]['example'], encoding='utf-8')
                    compiled = subprocess.run(
                        [COMPILER, '-std=c++23', '-Wall', '-Wextra', '-pedantic-errors',
                         str(source), '-o', str(binary)], capture_output=True, text=True, timeout=30)
                    self.assertEqual(compiled.returncode, 0, compiled.stderr)
                    executed = subprocess.run([str(binary)], capture_output=True, text=True, timeout=5)
                    self.assertEqual((executed.returncode, executed.stdout), (0, ''), executed.stderr)

    def test_r3_template_gap_theory_examples(self):
        records = theory_records()
        ids = (
            'r3.constraint_viability.theory',
            'r3.deduced_value_and_reference.theory',
            'r3.dependent_name_disambiguation.theory',
            'r3.specialization_vs_overload.theory',
            'r3.instantiation_demand.theory',
            'r3.constexpr_discarded_statement.theory',
            'r3.cvref_type_layers.theory',
            'r3.projected_result_type.theory',
            'r3.invoke_member_contract.theory',
        )
        with tempfile.TemporaryDirectory(prefix='cpp-recall-r3-template-') as directory:
            source = Path(directory) / 'example.cc'
            binary = Path(directory) / 'example'
            for article_id in ids:
                with self.subTest(article_id=article_id):
                    source.write_text(records[article_id]['example'], encoding='utf-8')
                    compiled = subprocess.run(
                        [COMPILER, '-std=c++23', '-Wall', '-Wextra', '-pedantic-errors',
                         str(source), '-o', str(binary)], capture_output=True, text=True, timeout=30)
                    self.assertEqual(compiled.returncode, 0, compiled.stderr)
                    executed = subprocess.run([str(binary)], capture_output=True, text=True, timeout=5)
                    self.assertEqual((executed.returncode, executed.stdout), (0, ''), executed.stderr)

    def test_r3_build_gap_theory_examples(self):
        records = theory_records()
        cases = {
            'r3.scope_and_lifetime.theory': ['main.cc'],
            'r3.linkage_entity_identity.theory': ['shared.hpp', 'worker.cc', 'main.cc'],
            'r3.odr_inline_identity.theory': ['shared.hpp', 'worker.cc', 'main.cc'],
            'r3.translation_unit_boundaries.theory': ['config.hpp', 'worker.cc', 'main.cc'],
            'r3.object_symbols_and_resolution.theory': ['worker.cc', 'main.cc'],
            'r3.language_linkage_and_abi.theory': ['main.cc'],
        }
        flags = ['-std=c++23', '-Wall', '-Wextra', '-pedantic-errors']
        for article_id, expected_names in cases.items():
            with self.subTest(article_id=article_id), tempfile.TemporaryDirectory(
                    prefix='cpp-recall-r3-build-') as directory:
                root = Path(directory)
                example = records[article_id]['example']
                if len(expected_names) == 1:
                    files = {'main.cc': example}
                else:
                    # Compile the actual article's file sections, not a second hand-written fixture.
                    files = {}
                    name = None
                    for line in example.splitlines(keepends=True):
                        if line.startswith('// file: '):
                            name = line.removeprefix('// file: ').strip()
                            self.assertIn(name, expected_names)
                            self.assertNotIn(name, files)
                            files[name] = ''
                        else:
                            self.assertIsNotNone(name)
                            files[name] += line
                    self.assertEqual(list(files), expected_names)
                for name, source in files.items():
                    self.assertTrue(source.strip())
                    (root / name).write_text(source, encoding='utf-8')
                # All file sections must exist before compiling a translation unit.
                objects = []
                for name in expected_names:
                    if not name.endswith('.cc'):
                        continue
                    source = root / name
                    obj = source.with_suffix('.o')
                    compiled = subprocess.run(
                        [COMPILER, *flags, '-c', str(source), '-o', str(obj)],
                        capture_output=True, text=True, timeout=30)
                    self.assertEqual(compiled.returncode, 0, compiled.stderr)
                    objects.append(str(obj))
                binary = root / 'example'
                linked = subprocess.run([COMPILER, *objects, '-o', str(binary)],
                                        capture_output=True, text=True, timeout=30)
                self.assertEqual(linked.returncode, 0, linked.stderr)
                executed = subprocess.run([str(binary)], capture_output=True, text=True, timeout=5)
                self.assertEqual((executed.returncode, executed.stdout), (0, ''), executed.stderr)

    def test_r3_concurrency_gap_theory_examples(self):
        records = theory_records()
        ids = ('r3.async_launch_and_wait.theory', 'r3.future_result_ownership.theory',
               'r3.promise_result_or_exception.theory', 'r3.thread_execution_identity.theory',
               'r3.synchronization_roles.theory')
        with tempfile.TemporaryDirectory(prefix='cpp-recall-r3-concurrency-') as directory:
            source = Path(directory) / 'example.cc'
            binary = Path(directory) / 'example'
            for article_id in ids:
                with self.subTest(article_id=article_id):
                    source.write_text(records[article_id]['example'], encoding='utf-8')
                    compiled = subprocess.run(
                        [COMPILER, '-std=c++23', '-Wall', '-Wextra', '-pedantic-errors',
                         '-pthread', str(source), '-o', str(binary)],
                        capture_output=True, text=True, timeout=30)
                    self.assertEqual(compiled.returncode, 0, compiled.stderr)
                    executed = subprocess.run([str(binary)], capture_output=True, text=True, timeout=5)
                    self.assertEqual((executed.returncode, executed.stdout), (0, ''), executed.stderr)

    def test_r3_vector_gap_theory_examples(self):
        records = theory_records()
        ids = ('r3.vector_storage_lifetime.theory', 'r3.vector_access_and_work.theory',
               'r3.vector_logical_physical_range.theory', 'r3.vector_iterator_boundaries.theory',
               'r3.vector_erase_continuation.theory')
        with tempfile.TemporaryDirectory(prefix='cpp-recall-r3-vector-') as directory:
            source = Path(directory) / 'example.cc'
            binary = Path(directory) / 'example'
            for article_id in ids:
                with self.subTest(article_id=article_id):
                    source.write_text(records[article_id]['example'], encoding='utf-8')
                    compiled = subprocess.run(
                        [COMPILER, '-std=c++23', '-Wall', '-Wextra', '-pedantic-errors',
                         str(source), '-o', str(binary)], capture_output=True, text=True, timeout=30)
                    self.assertEqual(compiled.returncode, 0, compiled.stderr)
                    executed = subprocess.run([str(binary)], capture_output=True, text=True, timeout=5)
                    self.assertEqual((executed.returncode, executed.stdout), (0, ''), executed.stderr)

    def test_r3_unordered_gap_theory_examples(self):
        records = theory_records()
        ids = ('r3.unordered_mapped_member.theory', 'r3.unordered_capacity_units.theory')
        with tempfile.TemporaryDirectory(prefix='cpp-recall-r3-unordered-') as directory:
            source = Path(directory) / 'example.cc'
            binary = Path(directory) / 'example'
            for article_id in ids:
                with self.subTest(article_id=article_id):
                    source.write_text(records[article_id]['example'], encoding='utf-8')
                    compiled = subprocess.run(
                        [COMPILER, '-std=c++23', '-Wall', '-Wextra', '-pedantic-errors',
                         str(source), '-o', str(binary)], capture_output=True, text=True, timeout=30)
                    self.assertEqual(compiled.returncode, 0, compiled.stderr)
                    executed = subprocess.run([str(binary)], capture_output=True, text=True, timeout=5)
                    self.assertEqual((executed.returncode, executed.stdout), (0, ''), executed.stderr)

    def test_r3_raii_theory_examples(self):
        records = theory_records()
        ids = ('r3.raii_lifetime.theory', 'r3.raii_dependency.theory',
               'r3.raii_ownership.theory')
        with tempfile.TemporaryDirectory(prefix='cpp-recall-r3-raii-') as directory:
            source = Path(directory) / 'example.cc'
            binary = Path(directory) / 'example'
            for article_id in ids:
                with self.subTest(article_id=article_id):
                    source.write_text(records[article_id]['example'], encoding='utf-8')
                    compiled = subprocess.run(
                        [COMPILER, '-std=c++23', '-Wall', '-Wextra', '-pedantic-errors',
                         str(source), '-o', str(binary)], capture_output=True, text=True, timeout=30)
                    self.assertEqual(compiled.returncode, 0, compiled.stderr)
                    executed = subprocess.run([str(binary)], capture_output=True, text=True, timeout=5)
                    self.assertEqual((executed.returncode, executed.stdout), (0, ''), executed.stderr)

    def test_cpp06_atomic_progress_example(self):
        example = theory_records()['cpp06.atomic_progress_contract.theory']['example']
        with tempfile.TemporaryDirectory(prefix='cpp-recall-atomic-progress-') as directory:
            source = Path(directory) / 'example.cc'
            binary = Path(directory) / 'example'
            source.write_text(example, encoding='utf-8')
            compiled = subprocess.run([COMPILER, '-std=c++23', '-Wall', '-Wextra',
                                       '-pedantic-errors', str(source), '-o', str(binary)],
                                      text=True, capture_output=True, timeout=30)
            self.assertEqual(compiled.returncode, 0, compiled.stderr)
            executed = subprocess.run([str(binary)], text=True, capture_output=True, timeout=5)
            self.assertEqual((executed.returncode, executed.stdout), (0, ''), executed.stderr)

    def test_cpp06_cas_retry_example(self):
        example = theory_records()['cpp06.cas_retry_contract.theory']['example']
        with tempfile.TemporaryDirectory(prefix='cpp-recall-cas-') as directory:
            source = Path(directory) / 'example.cc'
            binary = Path(directory) / 'example'
            source.write_text(example, encoding='utf-8')
            compiled = subprocess.run([COMPILER, '-std=c++23', '-Wall', '-Wextra',
                                       '-pedantic-errors', str(source), '-o', str(binary)],
                                      text=True, capture_output=True, timeout=30)
            self.assertEqual(compiled.returncode, 0, compiled.stderr)
            executed = subprocess.run([str(binary)], text=True, capture_output=True, timeout=5)
            self.assertEqual((executed.returncode, executed.stdout), (0, ''), executed.stderr)

    def test_container_preparation_examples_compile(self):
        # Compile the delivered authoring examples, not rewritten companions.
        # Exact compiled-catalog equivalence and the dated review separately pin
        # the texts. Syntax acceptance is not proof of a library guarantee.
        examples = self.container_preparation_examples()
        ordinary = {key: value for key, value in examples.items()
                    if key != 'content02.preparation.flat_map_storage'}
        self.assertEqual(len(ordinary), 8)
        for reference_id, example in ordinary.items():
            with self.subTest(reference_id=reference_id):
                result = self.compile_preparation(example)
                self.assertEqual(result.returncode, 0, result.stderr)

    def test_audit_help_articles_are_textual_and_addressed(self):
        root = ROOT / 'content/cpp/topics/containers/skills'
        expected = {
            'vector_reserve_does_not_change_size': 'audit20261126.vector_storage_trace',
            'vector_invalidation_multiple_choice': 'audit20261126.iterator_position_trace',
            'vector_reserve_bug_line': 'audit20261126.index_precondition_trace',
            'erase_remove_vector_size': 'audit20261126.logical_range_trace',
        }
        articles = {}
        bindings = {}
        for path in root.glob('*/materials*.json'):
            material = json.loads(path.read_text(encoding='utf-8'))
            for article in material['references']:
                if article['id'] in expected.values():
                    self.assertNotIn(article['id'], articles)
                    self.assertNotEqual(path.name, 'materials-preparation.json')
                    articles[article['id']] = article
            for binding in material['reference_bindings']:
                if binding['question_id'] in expected:
                    self.assertNotIn(binding['question_id'], bindings)
                    bindings[binding['question_id']] = binding['reference_ids']
        self.assertEqual(set(articles), set(expected.values()))
        self.assertEqual(bindings, {qid: [ref] for qid, ref in expected.items()})
        self.assertTrue(set(articles).isdisjoint(self.container_preparation_examples()))

    def test_feedback_cr291_addressed_help_examples(self):
        path = ROOT / 'content/cpp/topics/special_member_functions/skills/special_members.assignment/materials-qa01.json'
        material = json.loads(path.read_text(encoding='utf-8'))
        qid = 'special_members_reference_member_deletes_assignment'
        binding = next(item for item in material['reference_bindings'] if item['question_id'] == qid)
        self.assertEqual(binding['reference_ids'], ['feedback20261205.reference_member_assignment'])
        article = next(item for item in material['references'] if item['id'] == binding['reference_ids'][0])
        family = next(item for item in material['theory_bindings']
                      if item['question_family_id'] == 'special_members.assignment.reference_member_deletes_assignment')
        self.assertEqual(family['theory_id'], 'feedback20261205.reference_member_assignment.theory')
        theory = next(item for item in material['theory'] if item['id'] == family['theory_id'])
        for example in (article['example'], theory['example']):
            with tempfile.TemporaryDirectory(prefix='cpp-recall-feedback-cr291-') as directory:
                source = Path(directory) / 'example.cc'
                binary = Path(directory) / 'example'
                source.write_text(example, encoding='utf-8')
                compiled = subprocess.run([COMPILER, '-std=c++23', '-Wall', '-Wextra',
                                           '-pedantic-errors', str(source), '-o', str(binary)],
                                          text=True, capture_output=True, timeout=30)
                self.assertEqual(compiled.returncode, 0, compiled.stderr)
                result = subprocess.run([str(binary)], text=True, capture_output=True, timeout=5)
                self.assertEqual(result.returncode, 0, result.stderr)

    def test_cpp03_move_forwarding_materials(self):
        path = ROOT / 'content/cpp/topics/move_semantics/skills/move.fundamentals/materials-cpp03.json'
        material = json.loads(path.read_text(encoding='utf-8'))
        expected = {
            'move_cast_does_not_transfer_resource': 'cpp03.cast_does_not_transfer_resource',
            'move_string_reuse_after_move': 'cpp03.string_reuse_after_move',
            'move_optional_engagement_vs_payload': 'cpp03.optional_engagement_vs_payload',
            'move_forward_preserves_overload': 'cpp03.forward_preserves_overload',
            'move_forward_preserves_const': 'cpp03.forward_preserves_const',
            'move_class_template_fixed_rvalue_parameter': 'cpp03.class_template_fixed_rvalue_parameter',
            'move_const_rvalue_not_forwarding': 'cpp03.const_rvalue_not_forwarding',
            'move_reference_collapsing_alias': 'cpp03.reference_collapsing_alias',
            'move_auto_reference_deduction': 'cpp03.auto_reference_deduction',
            'move_unconditional_move_in_relay': 'cpp03.unconditional_move_in_relay',
            'move_repeat_explicit_source_contract': 'cpp03.repeat_explicit_source_contract',
            'move_return_explicit_move_disables_nrvo': 'cpp03.return_explicit_move_disables_nrvo',
        }
        self.assertEqual({item['question_id']: item['reference_ids'][0]
                          for item in material['reference_bindings']}, expected)
        self.assertEqual(len(material['theory_bindings']), len(expected))
        for article in material['references']:
            with self.subTest(reference=article['id']):
                # The actual independent help example is compiled and executed.
                with tempfile.TemporaryDirectory(prefix='cpp-recall-cpp03-') as directory:
                    source = Path(directory) / 'example.cc'
                    binary = Path(directory) / 'example'
                    source.write_text(article['example'], encoding='utf-8')
                    compiled = subprocess.run([COMPILER, '-std=c++23', '-Wall', '-Wextra',
                                               '-pedantic-errors', str(source), '-o', str(binary)],
                                              text=True, capture_output=True, timeout=30)
                    self.assertEqual(compiled.returncode, 0, compiled.stderr)
                    executed = subprocess.run([str(binary)], text=True, capture_output=True, timeout=5)
                    self.assertEqual(executed.returncode, 0, executed.stderr)

    def test_cpp04_exact_cards_and_help(self):
        cases = {
            'value_category_conditional_reference_or_value': '9 7 3',
            'value_category_builtin_increment_result': '8 5',
            'value_category_builtin_comma_assignment': '4 9',
            'value_category_member_reference_exception': 'RL',
            'value_category_array_vs_pointer_subscript': '10',
            'value_category_ref_qualified_methods': 'LCR',
            'reference_binding_converted_temporary': '8 5',
            'reference_binding_bitfield_snapshot': '2 5',
            'reference_wrapper_assignment_and_copy': '7 9',
            'reference_subobject_lifetime_direct_vs_getter': 'AD2BD1',
        }
        bank = {q['id']: q for p in (ROOT / 'content/questions').rglob('*.json')
                for q in [json.loads(p.read_text(encoding='utf-8'))]}
        articles = {}
        theories = {}
        bindings = {}
        for topic, skill in (('language_core', 'core.value_categories'),
                             ('references', 'references.fundamentals')):
            path = ROOT / 'content/cpp/topics' / topic / 'skills' / skill / 'materials-cpp04.json'
            material = json.loads(path.read_text(encoding='utf-8'))
            articles.update({a['id']: a for a in material['references']})
            bindings.update({b['question_id']: b['reference_ids'] for b in material['reference_bindings']})
            theory = {a['id']: a for a in material['theory']}
            self.assertEqual(len(theory), len(material['theory_bindings']))
            family_bindings = {b['theory_id']: b['question_family_id'] for b in material['theory_bindings']}
            self.assertEqual(set(theory), set(family_bindings))
            for article in material['references']:
                lesson = theory[article['id'] + '.theory']
                theories[article['id']] = (lesson, family_bindings[lesson['id']])
        self.assertEqual(set(cases), set(bindings))
        self.assertEqual(len(articles), len(cases))
        registry = json.loads((ROOT / 'content/question_registry.json').read_text(encoding='utf-8'))
        with tempfile.TemporaryDirectory(prefix='cpp-recall-cpp04-') as directory:
            for qid, expected in cases.items():
                card = bank[qid]
                self.assertEqual(registry[qid], card['public_id'])
                task = card['task']
                if task['type'] == 'single_choice':
                    correct = next(o['text'] for o in task['options'] if o['id'] == task['correct_option_id'])
                    self.assertEqual(correct, expected)
                else:
                    self.assertIn(expected, task['accepted_answers'])
                self.assertEqual(bindings[qid], ['cpp04.' + qid])
                example = articles[bindings[qid][0]]['example']
                self.assertNotEqual(card['code'], example)
                lesson, family = theories[bindings[qid][0]]
                self.assertEqual(family, card['question_family_id'])
                self.assertTrue(lesson['sources'])
                self.assertNotEqual(card['code'], lesson['example'])
                for name, code, stdout in (('card', card['code'], expected), ('reference', example, ''),
                                           ('theory', lesson['example'], '')):
                    with self.subTest(question=qid, example=name):
                        source = Path(directory) / 'example.cc'
                        binary = Path(directory) / 'example'
                        source.write_text(code, encoding='utf-8')
                        compiled = subprocess.run([COMPILER, '-std=c++23', '-Wall', '-Wextra',
                                                   '-pedantic-errors', str(source), '-o', str(binary)],
                                                  text=True, capture_output=True, timeout=30)
                        self.assertEqual(compiled.returncode, 0, compiled.stderr)
                        executed = subprocess.run([str(binary)], text=True, capture_output=True, timeout=5)
                        self.assertEqual((executed.returncode, executed.stdout), (0, stdout), executed.stderr)

    def test_cpp05_exact_cards_and_help(self):
        cases = {
            'vector_swap_iterator_owner': '9 7',
            'deque_push_back_reference': '7 8',
            'list_splice_iterator_owner': '2 6',
            'list_sort_element_identity': '2 9',
            'forward_list_erase_after_return': '7 7',
            'map_merge_collision_retained': '4 9 1',
            'multimap_equal_range_count': '2 3',
            'unordered_insert_reserved_iterator': '8 2',
            'unique_adjacent_runs': '121',
        }
        articles = {}
        theories = {}
        historical = {}
        bindings = {}
        for path in (ROOT / 'content/cpp/topics/containers/skills').glob('*/materials-cpp05.json'):
            material = json.loads(path.read_text(encoding='utf-8'))
            articles.update({a['id']: a for a in material['references']})
            bindings.update({b['question_id']: b for b in material['reference_bindings']})
            theory = {a['id']: a for a in material['theory']}
            self.assertEqual(len(theory), len(material['theory']))
            for binding in material['theory_bindings']:
                family = binding['question_family_id']
                self.assertNotIn(family, theories)
                theories[family] = theory[binding['theory_id']]
            active_ids = {b['theory_id'] for b in material['theory_bindings']}
            for tid in set(theory) - active_ids:
                self.assertNotIn(tid, historical)
                historical[tid] = theory[tid]
        self.assertEqual(set(cases), set(bindings))
        self.assertEqual(len(articles), len(cases))
        self.assertEqual(len(theories), len(cases))
        registry = json.loads((ROOT / 'content/question_registry.json').read_text(encoding='utf-8'))
        with tempfile.TemporaryDirectory(prefix='cpp-recall-cpp05-') as directory:
            for qid, expected in cases.items():
                path = ROOT / 'content/questions/containers' / (qid + '.json')
                card = json.loads(path.read_text(encoding='utf-8'))
                self.assertEqual(registry[qid], card['public_id'])
                canonical = json.dumps(card, ensure_ascii=False, sort_keys=True, separators=(',', ':'))
                binding = bindings[qid]
                self.assertEqual(binding['content_revision'], hashlib.sha256(canonical.encode()).hexdigest())
                task = card['task']
                correct = next(o['text'] for o in task['options'] if o['id'] == task['correct_option_id'])
                self.assertEqual(correct, expected)
                self.assertEqual(binding['reference_ids'], ['cpp05.' + qid])
                example = articles[binding['reference_ids'][0]]['example']
                self.assertNotEqual(card['code'], example)
                lesson = theories[card['question_family_id']]
                self.assertTrue(lesson['sources'])
                self.assertNotEqual(card['code'], lesson['example'])
                for name, code, stdout in (('card', card['code'], expected), ('reference', example, ''),
                                           ('theory', lesson['example'], '')):
                    with self.subTest(question=qid, example=name):
                        source = Path(directory) / 'example.cc'
                        binary = Path(directory) / 'example'
                        source.write_text(code, encoding='utf-8')
                        compiled = subprocess.run([COMPILER, '-std=c++23', '-Wall', '-Wextra',
                                                   '-pedantic-errors', str(source), '-o', str(binary)],
                                                  text=True, capture_output=True, timeout=30)
                        self.assertEqual(compiled.returncode, 0, compiled.stderr)
                        executed = subprocess.run([str(binary)], text=True, capture_output=True, timeout=5)
                        self.assertEqual((executed.returncode, executed.stdout), (0, stdout), executed.stderr)

    def test_cpp05_historical_theory_examples(self):
        # Superseded articles remain immutable and executable, even when no
        # active family points to them. The review ledger checks provenance.
        for path in (ROOT / 'content/cpp/topics/containers/skills').glob('*/materials-cpp05.json'):
            material = json.loads(path.read_text(encoding='utf-8'))
            active = {b['theory_id'] for b in material['theory_bindings']}
            for lesson in material['theory']:
                if lesson['id'] in active:
                    continue
                with self.subTest(theory=lesson['id']), tempfile.TemporaryDirectory(
                        prefix='cpp-recall-historical-theory-') as directory:
                    source = Path(directory) / 'example.cc'
                    binary = Path(directory) / 'example'
                    source.write_text(lesson['example'], encoding='utf-8')
                    compiled = subprocess.run([COMPILER, '-std=c++23', '-Wall', '-Wextra',
                                               '-pedantic-errors', str(source), '-o', str(binary)],
                                              text=True, capture_output=True, timeout=30)
                    self.assertEqual(compiled.returncode, 0, compiled.stderr)
                    executed = subprocess.run([str(binary)], text=True, capture_output=True, timeout=5)
                    self.assertEqual((executed.returncode, executed.stdout), (0, ''), executed.stderr)

    def test_move_fundamentals_primary_theory_compiles(self):
        example = theory_records()['move_semantics.cast_and_resource_transfer']['example']
        compiled = self.compile_preparation(example)
        self.assertEqual(compiled.returncode, 0, compiled.stderr)

    def test_move01_pre_answer_help_examples_compile(self):
        materials = ROOT / "content/cpp/topics/move_semantics/skills/move.fundamentals/materials.json"
        articles = json.loads(materials.read_text(encoding="utf-8"))["references"]
        self.assertEqual({article["id"] for article in articles},
                         {"move01.named_reference_category", "move01.noexcept_selection",
                          "qa20261126.move_exception_trace"})
        for article in articles:
            with self.subTest(article=article["id"]):
                compiled = self.compile_preparation(article["example"])
                self.assertEqual(compiled.returncode, 0, compiled.stderr)

    def test_move01_choices_do_not_encode_reasoning_in_the_right_option(self):
        expected = {
            "move_named_rvalue_reference_is_lvalue": ["MM", "CM", "CC", "Ошибка компиляции"],
            "move_if_noexcept_copy_fallback": ["M", "C", "CM", "Ошибка компиляции"],
        }
        for question_id, labels in expected.items():
            path = ROOT / "content/questions/move_semantics" / (question_id + ".json")
            card = json.loads(path.read_text(encoding="utf-8"))
            with self.subTest(question_id=question_id):
                self.assertEqual(card["text"], "Что выведет программа?")
                self.assertEqual([item["text"] for item in card["task"]["options"]], labels)
                self.assertIn(card["task"]["correct_option_id"],
                              {item["id"] for item in card["task"]["options"]})

    def test_question_quality_help_examples_compile(self):
        expected = {
            "qa20261124.algorithm_constraints",
            "qa20261124.automatic_scope_check",
            "qa20261124.map_probe_contract",
        }
        examples = {}
        for path in (ROOT / "content/cpp/topics").glob("*/skills/*/materials*.json"):
            for entry in json.loads(path.read_text(encoding="utf-8"))["references"]:
                if entry["id"] in expected:
                    self.assertNotIn(entry["id"], examples)
                    examples[entry["id"]] = entry["example"]
        self.assertEqual(set(examples), expected)
        for reference_id, example in examples.items():
            with self.subTest(reference_id=reference_id):
                compiled = self.compile_preparation(example)
                self.assertEqual(compiled.returncode, 0, compiled.stderr)

    def test_weak_ptr_distractors_share_cpp_form(self):
        question = json.loads((ROOT / "content/questions/lifetime/"
                               "weak_ptr_lock_is_atomic_access.json").read_text(encoding="utf-8"))
        self.assertEqual(question["task"]["correct_option_id"], "c")
        options = question["task"]["options"]
        self.assertEqual(len(options), 4)
        for option in options:
            self.assertTrue(option["text"].startswith("if ("), option["id"])
            code = ("#include <memory>\nstruct Widget { void use(); };\n"
                    "void test(const std::weak_ptr<Widget>& cached) {\n"
                    + option["text"] + "\n}\n")
            result = self.compile_preparation(code)
            self.assertEqual(result.returncode, 0, result.stderr)

    def test_ranges_owner_distractors_do_not_spoil_fix(self):
        question = json.loads((ROOT / "content/questions/containers/"
                               "ranges_search_local_owner_return.json").read_text(encoding="utf-8"))
        self.assertEqual(question["task"]["correct_option_id"], "a")
        self.assertEqual(len(question["task"]["options"]), 4)
        self.assertFalse(any("optional" in option["text"].lower() for option in question["task"]["options"]))
        result = self.compile_preparation(question["code"])
        self.assertEqual(result.returncode, 0, result.stderr)

    def test_flat_map_preparation_example_compiles_when_supported(self):
        probe = self.compile_preparation('''#include <flat_map>
#if !defined(__cpp_lib_flat_map) || __cpp_lib_flat_map < 202207L
#error flat_map feature is unavailable
#endif
std::flat_map<int, int> probe;
''')
        if probe.returncode != 0:
            self.skipTest('C++23 flat_map unavailable in selected standard library; '
                          'normative review remains required')
        example = self.container_preparation_examples()['content02.preparation.flat_map_storage']
        result = self.compile_preparation(example)
        self.assertEqual(result.returncode, 0, result.stderr)

    @staticmethod
    def container_preparation_examples():
        examples = {}
        for path in (ROOT / 'content/cpp/topics/containers/skills').glob('*/materials-preparation.json'):
            for reference in json.loads(path.read_text(encoding='utf-8'))['references']:
                if reference['id'] in examples:
                    raise ValueError('duplicate preparation reference: ' + reference['id'])
                examples[reference['id']] = reference['example']
        return examples

    @staticmethod
    def compile_preparation(example):
        # Some examples deliberately declare external functions: do not link or
        # execute them, and never execute a question's undefined-behaviour path.
        with tempfile.TemporaryDirectory(prefix='cpp-recall-preparation-example-') as directory:
            source = Path(directory) / 'example.cc'
            source.write_text(example, encoding='utf-8')
            return subprocess.run([COMPILER, '-std=c++23', '-Wall', '-Wextra',
                                   '-pedantic-errors', '-fsyntax-only', str(source)],
                                  text=True, capture_output=True, timeout=30)

    def test_slicing_value_reference_uses_complete_actual_card(self):
        card = json.loads((ROOT / 'content/questions/oop/'
                           'oop_slicing_value_vs_reference.json').read_text())
        with tempfile.TemporaryDirectory(prefix='cpp-recall-slicing-') as directory:
            source = Path(directory) / 'example.cc'
            binary = Path(directory) / 'example'
            source.write_text(card['code'], encoding='utf-8')
            compiled = subprocess.run([COMPILER, '-std=c++23', '-Wall', '-Wextra',
                                       '-pedantic-errors', str(source), '-o', str(binary)],
                                      text=True, capture_output=True, timeout=20)
            self.assertEqual(compiled.returncode, 0, compiled.stderr)
            result = subprocess.run([str(binary)], text=True, capture_output=True, timeout=5)
            self.assertEqual((result.returncode, result.stdout), (0, 'BD'), result.stderr)
        option = next(option for option in card['task']['options']
                      if option['id'] == card['task']['correct_option_id'])
        self.assertEqual(option['text'], 'BD')

    def test_raii_unique_ptr_exception_trace_uses_actual_card(self):
        card = json.loads((ROOT / 'content/questions/language_core/'
                           'raii_unique_ptr_caught_exception.json').read_text())
        with tempfile.TemporaryDirectory(prefix='cpp-recall-owner-exception-') as directory:
            source = Path(directory) / 'example.cc'
            binary = Path(directory) / 'example'
            source.write_text(card['code'], encoding='utf-8')
            compiled = subprocess.run([COMPILER, '-std=c++23', '-Wall', '-Wextra',
                                       '-pedantic-errors', str(source), '-o', str(binary)],
                                      text=True, capture_output=True, timeout=20)
            self.assertEqual(compiled.returncode, 0, compiled.stderr)
            result = subprocess.run([str(binary)], text=True, capture_output=True, timeout=5)
            self.assertEqual((result.returncode, result.stdout), (0, 'ARC'), result.stderr)
            # Supplementary execution, not proof of the N4950 unwinding rule.

    def test_raii_lock_guard_card_is_a_complete_cpp23_example(self):
        # Catches the former undeclared update_state/missing-header snippet.
        # The mutex/unwinding claim is reviewed against N4950, not inferred from
        # a compiler accepting the program.
        card = json.loads((ROOT / 'content/questions/language_core/'
                           'raii_lock_guard_unlocks_during_unwinding.json').read_text())
        with tempfile.TemporaryDirectory(prefix='cpp-recall-lock-guard-') as directory:
            source = Path(directory) / 'example.cc'
            source.write_text(card['code'], encoding='utf-8')
            result = subprocess.run([COMPILER, '-std=c++23', '-Wall', '-Wextra',
                                     '-pedantic-errors', '-fsyntax-only', str(source)],
                                    text=True, capture_output=True, timeout=20)
            self.assertEqual(result.returncode, 0, result.stderr)

    def test_map_operation_contract_review(self):
        # The example is a contract scenario, not code to execute. Pin the whole
        # reviewed text and its explicit coverage without treating SHA as proof
        # of technical correctness or independent pedagogical acceptance.
        ledger = json.loads((ROOT / 'docs/reviews/theory/2026-11-05-map-operation-contract.json').read_text())
        self.assertEqual(ledger['reviewer']['mode'], 'self_review')
        self.assertFalse(ledger['reviewer']['independent'])
        record = ledger['reviews'][0]
        snapshot = theory_records()['map_lookup.operation_contract']
        self.assertEqual({key: record[key] for key in snapshot}, snapshot)
        canonical = json.dumps(snapshot, ensure_ascii=False, sort_keys=True, separators=(',', ':'))
        self.assertEqual(record['reviewed_content_sha256'], hashlib.sha256(canonical.encode()).hexdigest())
        self.assertTrue(all(source.startswith('https://timsong-cpp.github.io/cppwp/n4950/')
                            for source in snapshot['sources']))

        reviewed = {entry['question_id']: entry for entry in ledger['card_review']}
        self.assertEqual(len(reviewed), len(ledger['card_review']))
        cards = {}
        for path in (ROOT / 'content/questions').rglob('*.json'):
            card = json.loads(path.read_text())
            # This historical review pins its original thirteen-card cohort.
            # Later cards have their own dated technical/relevance reviews.
            if card['id'] in reviewed:
                self.assertEqual(card.get('skill_id'), 'containers.map_lookup')
                cards[card['id']] = card
        self.assertEqual(set(reviewed), set(cards), 'repeat map pairing review when its card set changes')
        scope = ledger['binding_scope']
        self.assertFalse(scope['primary'])
        included = set(scope['included_families'])
        excluded = set(scope['excluded_families'])
        self.assertFalse(included & excluded)
        self.assertEqual({card['question_family_id'] for card in cards.values()}, included | excluded)
        self.assertEqual((len(cards), len(included), len(excluded)), (13, 5, 2))
        for question_id, card in cards.items():
            with self.subTest(question_id=question_id):
                entry = reviewed[question_id]
                for field in ('public_id', 'question_family_id', 'standard'):
                    self.assertEqual(entry[field], card[field])
                self.assertEqual(entry['post_error_principle'], card['question_family_id'] in included)
        self.assertEqual(sum(entry['post_error_principle'] for entry in reviewed.values()), 11)

    def test_map_qa_help_does_not_name_neighboring_answers(self):
        ledger = json.loads((ROOT / 'docs/reviews/theory/2026-11-24-map-qa-batch02.json').read_text())
        record = ledger['reviews'][0]
        snapshot = theory_records()['qa20261124.map_contract_checklist']
        self.assertEqual({key: record[key] for key in snapshot}, snapshot)
        canonical = json.dumps(snapshot, ensure_ascii=False, sort_keys=True, separators=(',', ':'))
        self.assertEqual(record['reviewed_content_sha256'], hashlib.sha256(canonical.encode()).hexdigest())
        material = json.loads((ROOT / 'content/cpp/topics/containers/skills/containers.map_lookup/materials.json').read_text())
        self.assertEqual(len(ledger['bindings']), 5)
        self.assertEqual({b['question_family_id'] for b in ledger['bindings']},
                         {b['question_family_id'] for b in material['theory_bindings']})
        self.assertTrue(all(b['theory_id'] == 'qa20261124.map_contract_checklist' for b in material['theory_bindings']))
        hints = [a for a in material['references'] if a['id'] in
                 ('qa20261124.map_lookup_checklist', 'qa20261124.map_mutation_checklist')]
        self.assertEqual(len(hints), 2)
        for article in [snapshot, *hints]:
            text = ' '.join(article[key] for key in
                            ('title', 'principle', 'mechanism', 'example', 'common_mistake'))
            for method in ('find(', 'contains(', 'try_emplace', 'insert_or_assign', 'operator[]', 'at('):
                self.assertNotIn(method, text)
        self.assertEqual(len(material['reference_bindings']), 11)
        self.assertTrue(all(b['reference_ids'] in (['qa20261124.map_lookup_checklist'], ['qa20261124.map_mutation_checklist'])
                            for b in material['reference_bindings']))

    def test_unordered_qa_exact_theory_and_help_scope(self):
        ledger = json.loads((ROOT / 'docs/reviews/theory/2026-11-24-unordered-qa-batch03.json').read_text())
        materials = ROOT / 'content/cpp/topics/containers/skills/containers.unordered/'
        main = json.loads((materials / 'materials-content02.json').read_text())
        prep = json.loads((materials / 'materials-preparation.json').read_text())
        snapshots = theory_records()
        for record in ledger['reviews']:
            snapshot = snapshots[record['id']]
            self.assertEqual({key: record[key] for key in snapshot}, snapshot)
            canonical = json.dumps(snapshot, ensure_ascii=False, sort_keys=True, separators=(',', ':'))
            self.assertEqual(record['reviewed_content_sha256'], hashlib.sha256(canonical.encode()).hexdigest())
        self.assertEqual(len(ledger['bindings']), 2)
        by_family = {b['question_family_id']: b['theory_id'] for b in main['theory_bindings']}
        for binding in ledger['bindings']:
            self.assertEqual(by_family[binding['question_family_id']], binding['theory_id'])
        by_question = {b['question_id']: b['reference_ids'] for b in
                       main['reference_bindings'] + prep['reference_bindings']}
        self.assertEqual(by_question, {"unordered_hash_equality_contract":["content02.hash_equivalence.reference"],"unordered_map_iterator_member_address_completion":["qa20261124.unordered_member_path"],"unordered_map_reserve_vs_rehash":["content02.preparation.hash_table_units"],"unordered_pointer_rehash_erase_review":["qa20261124.unordered_handle_check"],"lru_insert_failure_atomicity_review":["qa20261124.unordered_commit_check"]})
        for question_id in ('unordered_map_iterator_member_address_completion', 'unordered_map_reserve_vs_rehash', 'lru_insert_failure_atomicity_review'):
            card = json.loads((ROOT / 'content/questions/containers' / (question_id + '.json')).read_text())
            explanation = card['explanation'].lower()
            self.assertNotIn('rehash инвалидирует итераторы', explanation)
            self.assertNotIn('rehash не делает этот указатель', explanation)
        # A new method hint is not a ready-made solution to the adjacent card.
        narrow_ids = {'qa20261124.unordered_member_path', 'qa20261124.unordered_handle_check', 'qa20261124.unordered_commit_check'}
        narrow = [a for a in main['references'] if a['id'] in narrow_ids]
        self.assertEqual({a['id'] for a in narrow}, narrow_ids)
        for article in narrow:
            body = ' '.join(article[k] for k in ('principle', 'mechanism', 'example', 'common_mistake'))
            self.assertNotIn('it->second.value', body)
            self.assertNotIn('rehash инвалидирует итераторы', body.lower())

    def test_unordered_qa_safe_examples(self):
        root = ROOT / 'content/questions/containers'
        def card(name):
            return json.loads((root / (name + '.json')).read_text())
        # Only evaluate Hash/Equal directly, never create the invalid table.
        hashing = card('unordered_hash_equality_contract')['code']
        address = card('unordered_map_iterator_member_address_completion')['code'].replace(
            '/* допишите выражение */', '&it->second.value')
        safe = hashing + '\n' + address + '''
#include <cassert>
int main() {
  Key a{7, 1}, b{7, 2};
  assert(Equal{}(a, b) && Hash{}(a) != Hash{}(b));
  Cache empty;
  assert(empty.TryGet("missing") == nullptr);
  std::unordered_map<int, std::string> values{{7, "ready"}, {9, "other"}};
  const auto* saved = &values.find(7)->second;
  const auto old_count = values.bucket_count();
  values.rehash(old_count + 1);
  assert(values.bucket_count() > old_count);
  assert(saved == &values.find(7)->second && *saved == "ready");
  values.erase(9);
  assert(*saved == "ready");
  values.erase(7);
  assert(!values.contains(7)); // Never use saved after erase.
  std::unordered_map<int, int> table{{1, 1}, {2, 2}};
  table.max_load_factor(0.5f);
  table.reserve(10);
  assert(table.bucket_count() >= 20 && table.size() == 2);
  table.rehash(50);
  assert(table.bucket_count() >= 50 && table.size() == 2);
}
'''
        with tempfile.TemporaryDirectory(prefix='cpp-recall-unordered-qa-') as directory:
            source = Path(directory) / 'example.cc'
            binary = Path(directory) / 'example'
            source.write_text(safe, encoding='utf-8')
            compiled = subprocess.run([COMPILER, '-std=c++23', '-Wall', '-Wextra',
                                       '-pedantic-errors', str(source), '-o', str(binary)],
                                      text=True, capture_output=True, timeout=30)
            self.assertEqual(compiled.returncode, 0, compiled.stderr)
            result = subprocess.run([str(binary)], text=True, capture_output=True, timeout=5)
            self.assertEqual(result.returncode, 0, result.stderr)

    def test_stl_qa_help_and_theory(self):
        root = ROOT / 'content/cpp/topics/containers/skills/algorithms.stl/'
        basic = json.loads((root / 'materials.json').read_text())
        advanced = json.loads((root / 'materials-content02.json').read_text())
        bindings = {b['question_id']: b['reference_ids'] for b in
                    basic['reference_bindings'] + advanced['reference_bindings']}
        expected = {"lower_bound_partition_precondition":["qa20261125.boundary_trace"],"lower_bound_first_equal_position":["qa20261125.boundary_trace"],"lower_bound_descending_boundary":["qa20261125.boundary_trace"],"lower_bound_candidate_not_match":["qa20261125.boundary_trace"],"comparator_equivalence_not_equality":["qa20261125.order_pair_trace"],"ranges_sort_member_projection":["qa20261125.projection_trace"],"stl_algorithms_matching":["qa20261125.algorithm_contract_check"],"comparator_cycle_counterexample":["content02.ordering_contract.reference"]}
        self.assertEqual({key: bindings[key] for key in expected}, expected)
        ledger = json.loads((ROOT / 'docs/reviews/theory/2026-11-25-stl-qa-batch04.json').read_text())
        record = ledger['reviews'][0]
        snapshot = theory_records()['qa20261125.order_counterexample']
        self.assertEqual({key: record[key] for key in snapshot}, snapshot)
        canonical = json.dumps(snapshot, ensure_ascii=False, sort_keys=True, separators=(',', ':'))
        self.assertEqual(record['reviewed_content_sha256'], hashlib.sha256(canonical.encode()).hexdigest())
        actual = next(b for b in advanced['theory_bindings']
                      if b['question_family_id'] == 'algorithms.stl.strict_weak_order_validity')
        self.assertEqual(actual['theory_id'], 'qa20261125.order_counterexample')

    def test_stl_qa_partition_and_cycle(self):
        card = json.loads((ROOT / 'content/questions/containers/comparator_cycle_counterexample.json').read_text())
        example = card['code'] + '''
#include <algorithm>
#include <cassert>
#include <forward_list>
int main() {
  std::forward_list<int> values{3, 1, 8, 6};
  auto it = std::lower_bound(values.begin(), values.end(), 5);
  assert(it != values.end() && *it == 8);
  assert(!Before(0, 0) && Before(0, 1) && !Before(1, 0));
  assert(Before(2, 0) && Before(1, 2) && !Before(0, 2));
}
'''
        # The comparator is tested directly; never passed to sort.
        with tempfile.TemporaryDirectory(prefix='cpp-recall-stl-qa-') as directory:
            source = Path(directory) / 'example.cc'
            binary = Path(directory) / 'example'
            source.write_text(example, encoding='utf-8')
            compiled = subprocess.run([COMPILER, '-std=c++23', '-Wall', '-Wextra',
                                       '-pedantic-errors', str(source), '-o', str(binary)],
                                      text=True, capture_output=True, timeout=30)
            self.assertEqual(compiled.returncode, 0, compiled.stderr)
            result = subprocess.run([str(binary)], text=True, capture_output=True, timeout=5)
            self.assertEqual(result.returncode, 0, result.stderr)

    def test_composed_qa_exact_help(self):
        root = ROOT / 'content/cpp/topics/containers/skills'
        materials = [json.loads((root / skill / 'materials-content02.json').read_text())
                     for skill in ('algorithms.stl', 'containers.map_lookup')]
        bindings = {b['question_id']: b['reference_ids'] for m in materials
                    for b in m['reference_bindings']}
        expected = {
            'stable_sort_equivalent_order': ['qa20261125.stable_order_trace'],
            'stable_sort_multi_key_review': ['qa20261125.multi_key_trace'],
            'map_interval_query_review': ['qa20261125.interval_position_trace'],
            'snapshot_owns_projected_keys_review': ['qa20261125.snapshot_owner_trace'],
            'deduplicate_first_seen_contract_review': ['qa20261125.dedup_trace'],
        }
        self.assertEqual({key: bindings[key] for key in expected}, expected)
        family = {b['question_family_id']: b['theory_id'] for m in materials
                  for b in m['theory_bindings']}
        ledger = json.loads((ROOT / 'docs/reviews/theory/2026-11-25-composed-qa-batch05.json').read_text())
        snapshots = theory_records()
        self.assertEqual(len(ledger['reviews']), 4)
        self.assertEqual(len(ledger['bindings']), 4)
        for record in ledger['reviews']:
            snapshot = snapshots[record['id']]
            self.assertEqual({key: record[key] for key in snapshot}, snapshot)
            encoded = json.dumps(snapshot, ensure_ascii=False, sort_keys=True, separators=(',', ':'))
            self.assertEqual(record['reviewed_content_sha256'], hashlib.sha256(encoded.encode()).hexdigest())
        expected_theory = {
            'algorithms.stl.stable_sort_equivalent_order': 'qa20261125.stable_order_principle',
            'containers.map_lookup.interval_query': 'qa20261125.interval_position_principle',
            'algorithms.stl.owning_sorted_snapshot': 'qa20261125.snapshot_owner_principle',
            'algorithms.stl.deduplication_contract': 'qa20261125.dedup_principle',
        }
        self.assertEqual({key: family[key] for key in expected_theory}, expected_theory)
        self.assertEqual({b['question_family_id']: b['theory_id'] for b in ledger['bindings']},
                         expected_theory)

    def test_views_qa_exact_help(self):
        materials = []
        for path in (ROOT / 'content/cpp/topics').glob('*/skills/*/materials*.json'):
            materials.append(json.loads(path.read_text(encoding='utf-8')))
        bindings = {b['question_id']: b['reference_ids'] for m in materials
                    for b in m['reference_bindings']}
        expected = {
            'const_span_mutable_elements': ['qa20261125.span_const_trace'],
            'ranges_find_rvalue_vector_result': ['qa20261125.borrowed_result_trace'],
            'ranges_search_local_owner_return': ['qa20261125.local_owner_trace'],
            'ranges_sort_list_constraints': ['qa20261124.algorithm_constraints'],
            'span_after_vector_reallocation': ['qa20261125.span_address_trace'],
            'span_observes_owner_changes': ['qa20261125.span_alias_trace'],
            'span_owner_mutation_without_reallocation': ['qa20261125.span_extent_trace'],
            'string_view_from_temporary_string': ['qa20261125.string_owner_trace'],
        }
        self.assertEqual({key: bindings[key] for key in expected}, expected)
        family = {b['question_family_id']: b['theory_id'] for m in materials
                  for b in m['theory_bindings']}
        ledger = json.loads((ROOT / 'docs/reviews/theory/2026-11-25-views-qa-batch06.json').read_text())
        snapshots = theory_records()
        self.assertEqual(len(ledger['reviews']), 2)
        self.assertEqual(len(ledger['bindings']), 2)
        for record in ledger['reviews']:
            snapshot = snapshots[record['id']]
            self.assertEqual({key: record[key] for key in snapshot}, snapshot)
            encoded = json.dumps(snapshot, ensure_ascii=False, sort_keys=True, separators=(',', ':'))
            self.assertEqual(record['reviewed_content_sha256'], hashlib.sha256(encoded.encode()).hexdigest())
        expected_theory = {
            'library.non_owning_views.span_after_vector_reallocation': 'qa20261125.view_validity_principle',
            'ranges.fundamentals.ranges_find_rvalue_vector_result': 'qa20261125.range_owner_principle',
        }
        self.assertEqual({key: family[key] for key in expected_theory}, expected_theory)
        self.assertEqual({b['question_family_id']: b['theory_id'] for b in ledger['bindings']},
                         expected_theory)

    def test_final_container_qa_exact_help(self):
        materials = []
        for path in (ROOT / 'content/cpp/topics').glob('*/skills/*/materials*.json'):
            materials.append(json.loads(path.read_text(encoding='utf-8')))
        bindings = {b['question_id']: b['reference_ids'] for m in materials
                    for b in m['reference_bindings']}
        expected = {
            'map_node_collision_preserves_payload': ['qa20261125.node_collision_trace'],
            'map_node_handle_change_key': ['qa20261125.node_detached_trace'],
            'flat_map_min_dangling_reference': ['content02.preparation.flat_map_storage'],
            'vector_append_selected_transaction_review': ['qa20261125.append_contract_trace'],
            'vector_filter_transaction_review': ['qa20261125.filter_exception_trace'],
            'invoke_const_member_function': ['qa20261125.invoke_method_trace'],
            'invoke_member_data_write': ['qa20261125.invoke_member_trace'],
            'optional_value_or_eager_argument': ['content02.preparation.argument_or_action'],
        }
        self.assertEqual({key: bindings[key] for key in expected}, expected)
        family = {b['question_family_id']: b['theory_id'] for m in materials
                  for b in m['theory_bindings']}
        ledger = json.loads((ROOT / 'docs/reviews/theory/2026-11-25-container-final-qa-batch07.json').read_text())
        snapshots = theory_records()
        self.assertEqual(len(ledger['reviews']), 2)
        self.assertEqual(len(ledger['bindings']), 2)
        for record in ledger['reviews']:
            snapshot = snapshots[record['id']]
            self.assertEqual({key: record[key] for key in snapshot}, snapshot)
            encoded = json.dumps(snapshot, ensure_ascii=False, sort_keys=True, separators=(',', ':'))
            self.assertEqual(record['reviewed_content_sha256'], hashlib.sha256(encoded.encode()).hexdigest())
        expected_theory = {
            'containers.map_lookup.map_node_handle_change_key': 'qa20261125.node_ownership_principle',
            'containers.vector.transactional_transform': 'qa20261125.transaction_contract_principle',
        }
        self.assertEqual({key: family[key] for key in expected_theory}, expected_theory)
        self.assertEqual({b['question_family_id']: b['theory_id'] for b in ledger['bindings']},
                         expected_theory)

    def test_lifetime_qa_exact_help(self):
        materials = []
        for path in (ROOT / 'content/cpp/topics').glob('*/skills/*/materials*.json'):
            materials.append(json.loads(path.read_text(encoding='utf-8')))
        bindings = {b['question_id']: b['reference_ids'] for m in materials
                    for b in m['reference_bindings']}
        expected = {
            'aggregate_reference_paren_vs_brace': ['qa20261125.aggregate_initializer_trace'],
            'c_str_from_temporary_dangles': ['qa20261125.cstr_access', 'qa20261125.string_owner_trace'],
            'const_reference_extends_temporary': ['qa20261125.temporary_binding_trace'],
            'lifetime_definition': [],
            'optional_emplace_starts_object_lifetime': ['qa20261125.object_storage_trace'],
            'placement_new_starts_new_lifetime': ['qa20261125.object_storage_trace'],
            'pointer_after_local_lifetime': ['qa20261125.local_scope_trace'],
            'pointer_reference_share_object': ['qa20261125.live_alias_trace'],
            'return_reference_does_not_extend_temporary': ['qa20261125.returned_owner_trace'],
            'return_rvalue_reference_to_local': ['qa20261125.returned_owner_trace'],
            'const_reference_observes_changes': ['qa20261125.reference_const_trace'],
            'reference_alias_and_copy': ['qa20261125.reference_identity_trace'],
            'reference_definition': ['qa20261125.reference_identity_trace'],
            'reference_member_assignment': ['qa20261125.reference_identity_trace'],
            'reference_parameter_updates_argument': ['qa20261125.reference_parameter_trace'],
            'reference_return_existing_member': ['qa20261125.reference_result_trace'],
        }
        self.assertEqual({key: bindings.get(key, []) for key in expected}, expected)
        family = {b['question_family_id']: b['theory_id'] for m in materials
                  for b in m['theory_bindings']}
        ledger = json.loads((ROOT / 'docs/reviews/theory/2026-11-25-lifetime-references-qa-batch08.json').read_text())
        snapshots = theory_records()
        self.assertEqual(len(ledger['reviews']), 5)
        self.assertEqual(len(ledger['bindings']), 14)
        for record in ledger['reviews']:
            snapshot = snapshots[record['id']]
            self.assertEqual({key: record[key] for key in snapshot}, snapshot)
            encoded = json.dumps(snapshot, ensure_ascii=False, sort_keys=True, separators=(',', ':'))
            self.assertEqual(record['reviewed_content_sha256'], hashlib.sha256(encoded.encode()).hexdigest())
        expected_theory = {
            'lifetime.objects.aggregate_reference_extension': 'qa20261125.temporary_timeline_principle',
            'lifetime.objects.non_owning_temporary': 'qa20261125.temporary_timeline_principle',
            'lifetime.objects.temporary_extension': 'qa20261125.temporary_timeline_principle',
            'lifetime.objects.concept': 'qa20261125.storage_object_principle',
            'lifetime.objects.explicit_lifetime_start': 'qa20261125.storage_object_principle',
            'lifetime.objects.local_escape': 'qa20261125.live_access_principle',
            'lifetime.objects.borrow_alias': 'qa20261125.live_access_principle',
            'lifetime.objects.returned_reference': 'qa20261125.temporary_timeline_principle',
            'references.fundamentals.const_access_not_snapshot': 'qa20261125.reference_access_principle',
            'references.fundamentals.alias_and_scalar_copy': 'qa20261125.reference_access_principle',
            'references.fundamentals.reference_definition': 'qa20261125.reference_access_principle',
            'references.fundamentals.reference_member_assignment': 'qa20261125.reference_access_principle',
            'references.fundamentals.value_and_reference_parameters': 'qa20261125.reference_access_principle',
            'references.fundamentals.return_external_member': 'qa20261125.returned_access_principle',
        }
        self.assertEqual({key: family[key] for key in expected_theory}, expected_theory)
        self.assertEqual({b['question_family_id']: b['theory_id'] for b in ledger['bindings']},
                         expected_theory)

    def test_smart_pointer_qa_exact_help(self):
        materials = []
        for path in (ROOT / 'content/cpp/topics').glob('*/skills/*/materials*.json'):
            materials.append(json.loads(path.read_text(encoding='utf-8')))
        bindings = {b['question_id']: b['reference_ids'] for m in materials
                    for b in m['reference_bindings']}
        expected = {
            'shared_ptr_alias_keeps_owner_alive': ['qa20261125.alias_owner_trace'],
            'shared_ptr_copy_use_count': ['qa20261125.shared_count_trace'],
            'shared_ptr_cycle_requires_weak_back_reference': ['qa20261125.ownership_graph_trace'],
            'shared_ptr_duplicate_control_blocks': ['qa20261125.shared_group_trace'],
            'shared_ptr_same_instance_data_race': ['qa20261125.shared_concurrency_trace'],
            'smart_pointers_matching': ['qa20261125.borrow_api_trace'],
            'unique_ptr_borrow_across_owner_move': ['qa20261125.unique_owner_transition'],
            'unique_ptr_borrow_without_transfer': ['qa20261125.borrow_api_trace'],
            'unique_ptr_make_get_observe': ['unique_ptr_access'],
            'unique_ptr_move_transfers_ownership': ['qa20261125.unique_move_trace'],
            'unique_ptr_reset_destroys_now': ['unique_ptr_reset'],
            'unique_ptr_scope_deletes_object': ['qa20261125.owner_scope_trace'],
            'weak_ptr_lock_is_atomic_access': ['qa20261125.weak_lifetime_trace'],
        }
        self.assertEqual({key: bindings.get(key, []) for key in expected}, expected)
        family = {b['question_family_id']: b['theory_id'] for m in materials
                  for b in m['theory_bindings']}
        ledger = json.loads((ROOT / 'docs/reviews/theory/2026-11-25-smart-pointers-qa-batch09.json').read_text())
        snapshots = theory_records()
        self.assertEqual(len(ledger['reviews']), 3)
        self.assertEqual(len(ledger['bindings']), 13)
        for record in ledger['reviews']:
            snapshot = snapshots[record['id']]
            self.assertEqual({key: record[key] for key in snapshot}, snapshot)
            encoded = json.dumps(snapshot, ensure_ascii=False, sort_keys=True, separators=(',', ':'))
            self.assertEqual(record['reviewed_content_sha256'], hashlib.sha256(encoded.encode()).hexdigest())
        expected_theory = {
            'lifetime.smart_pointers.shared_alias': 'qa20261125.shared_group_principle',
            'lifetime.smart_pointers.shared_count': 'qa20261125.shared_group_principle',
            'lifetime.smart_pointers.shared_cycle': 'qa20261125.shared_group_principle',
            'lifetime.smart_pointers.shared_control_block': 'qa20261125.shared_group_principle',
            'lifetime.smart_pointers.shared_concurrency': 'qa20261125.concurrent_owner_principle',
            'lifetime.smart_pointers.roles': 'qa20261125.shared_group_principle',
            'lifetime.smart_pointers.borrow_after_owner_transfer': 'qa20261125.unique_resource_principle',
            'lifetime.smart_pointers.unique_borrow': 'qa20261125.unique_resource_principle',
            'lifetime.smart_pointers.unique_access': 'qa20261125.unique_resource_principle',
            'lifetime.smart_pointers.unique_transfer': 'qa20261125.unique_resource_principle',
            'lifetime.smart_pointers.unique_reset': 'qa20261125.unique_resource_principle',
            'lifetime.smart_pointers.unique_scope': 'qa20261125.unique_resource_principle',
            'lifetime.smart_pointers.weak_lock': 'qa20261125.concurrent_owner_principle',
        }
        self.assertEqual({key: family[key] for key in expected_theory}, expected_theory)
        self.assertEqual({b['question_family_id']: b['theory_id'] for b in ledger['bindings']},
                         expected_theory)

    def test_raii_qa_exact_help(self):
        materials = []
        for path in (ROOT / 'content/cpp/topics').glob('*/skills/*/materials*.json'):
            materials.append(json.loads(path.read_text(encoding='utf-8')))
        bindings = {b['question_id']: b['reference_ids'] for m in materials
                    for b in m['reference_bindings']}
        expected = {
            'raii_closes_file_on_early_exit': ['qa20261125.file_exit_trace'],
            'raii_definition': ['qa20261125.raii_concept_trace'],
            'raii_lock_guard_unlocks_during_unwinding': ['qa20261125.mutex_unwind_trace'],
            'raii_member_destruction_dependency': ['qa20261125.member_order_trace'],
            'raii_move_assignment_releases_old_resource': ['qa20261125.resource_assignment_trace'],
            'raii_partial_construction_cleanup': ['qa20261125.partial_init_trace'],
            'raii_raw_owner_copy_double_delete': ['qa20261125.raw_owner_special_members'],
            'raii_reverse_local_destruction_order': ['qa20261125.local_cleanup_trace'],
            'raii_state_rollback_commit': ['scope_cleanup'],
            'raii_unique_ptr_caught_exception': ['qa20261125.exception_owner_trace'],
            'block_scope_destruction_order': ['qa20261125.local_cleanup_trace'],
        }
        self.assertEqual({key: bindings.get(key, []) for key in expected}, expected)
        family = {b['question_family_id']: b['theory_id'] for m in materials
                  for b in m['theory_bindings']}
        ledger = json.loads((ROOT / 'docs/reviews/theory/2026-11-25-raii-qa-batch10.json').read_text())
        snapshots = theory_records()
        self.assertEqual(len(ledger['reviews']), 3)
        self.assertEqual(len(ledger['bindings']), 6)
        for record in ledger['reviews']:
            snapshot = snapshots[record['id']]
            self.assertEqual({key: record[key] for key in snapshot}, snapshot)
            encoded = json.dumps(snapshot, ensure_ascii=False, sort_keys=True, separators=(',', ':'))
            self.assertEqual(record['reviewed_content_sha256'], hashlib.sha256(encoded.encode()).hexdigest())
        expected_theory = {
            'raii.fundamentals.concept': 'qa20261125.raii_lifetime_principle',
            'raii.fundamentals.exception_cleanup': 'qa20261125.raii_lifetime_principle',
            'raii.fundamentals.reverse_destruction': 'qa20261125.raii_dependency_principle',
            'raii.fundamentals.move_assignment': 'qa20261125.raii_special_members_principle',
            'raii.fundamentals.partial_construction': 'qa20261125.raii_dependency_principle',
            'raii.fundamentals.ownership_copy': 'qa20261125.raii_special_members_principle',
        }
        # The old ledger remains pinned; the successor is checked independently.
        successor = json.loads((ROOT / 'docs/reviews/theory/2026-12-07-theory-successor05.json').read_text())
        self.assertEqual(len(successor['families']), len(expected_theory))
        self.assertEqual({b['question_family_id']: b['previous_theory_id']
                          for b in successor['families']}, expected_theory)
        current_expected = {
            'raii.fundamentals.concept': 'r3.raii_lifetime.theory',
            'raii.fundamentals.exception_cleanup': 'r3.raii_lifetime.theory',
            'raii.fundamentals.reverse_destruction': 'r3.raii_dependency.theory',
            'raii.fundamentals.move_assignment': 'r3.raii_ownership.theory',
            'raii.fundamentals.partial_construction': 'r3.raii_dependency.theory',
            'raii.fundamentals.ownership_copy': 'r3.raii_ownership.theory',
        }
        self.assertEqual({b['question_family_id']: b['theory_id']
                          for b in successor['families']}, current_expected)
        self.assertEqual({key: family[key] for key in current_expected}, current_expected)
        self.assertEqual({b['question_family_id']: b['theory_id'] for b in ledger['bindings']},
                         expected_theory)

    def test_review_revision_chain(self):
        # A second editorial revision must not erase the first review, fork,
        # repeat a revision, or accept an unreviewed final card.
        with tempfile.TemporaryDirectory(prefix='cpp-recall-review-chain-') as directory:
            root = Path(directory)
            script = root / 'scripts/validate_content_reviews.py'
            script.parent.mkdir()
            script.write_text((ROOT / 'scripts/validate_content_reviews.py').read_text(encoding='utf-8'),
                              encoding='utf-8')
            question_file = root / 'content/questions/card.json'
            question_file.parent.mkdir(parents=True)
            reviews = root / 'docs/reviews/content'
            reviews.mkdir(parents=True)
            cards = [dict(id='card', public_id='CR-test', skill_id='skill',
                          question_family_id='family', standard='C++23', source='source',
                          text=text) for text in ('first', 'second', 'third')]
            revisions = [hashlib.sha256(json.dumps(q, ensure_ascii=False, sort_keys=True,
                                                 separators=(',', ':')).encode()).hexdigest() for q in cards]

            def record(index):
                q = cards[index]
                return {**{key: q[key] for key in ('public_id', 'skill_id', 'question_family_id', 'standard')},
                        'question_id': 'card', 'content_revision': revisions[index], 'decision': 'accepted'}

            def write_review(index, previous=None, revision_index=None):
                document = {'reviews': [record(index if revision_index is None else revision_index)]}
                if previous is not None:
                    document['replaces_card_revisions'] = {'card': previous}
                (reviews / f'{index}.json').write_text(json.dumps(document), encoding='utf-8')

            def run(expected):
                result = subprocess.run([sys.executable, str(script)], capture_output=True, text=True, timeout=10)
                self.assertEqual(result.returncode, expected, result.stdout + result.stderr)

            question_file.write_text(json.dumps(cards[2]), encoding='utf-8')
            write_review(0)
            write_review(1, revisions[0])
            write_review(2, revisions[1])
            run(0)
            write_review(2, revisions[0])  # fork
            run(1)
            write_review(2, revisions[1], revision_index=0)  # cycle
            run(1)
            write_review(2, revisions[1])
            question_file.write_text(json.dumps(cards[1]), encoding='utf-8')
            run(1)

    def test_h3_reference_examples(self):
        # core_tests checks these fixtures against the compiled catalog and its
        # full content revision. Execute only the individually reviewed cases.
        ledger = json.loads((ROOT / 'docs/reviews/references/2026-10-26-bindings.json').read_text())
        examples = {record['id']: record['example'] for record in ledger['references']}
        cases = {
            'raii_automatic_owner_lifetime': ('#include <vector>\nint main() {\n', '\n}'),
            'remove_erase': ('', '\nint main() { assert(jobs.size() == 3); '
                             'assert(tail == jobs.begin() + 2); '
                             'assert(jobs[0].id == 2 && !jobs[0].done); '
                             'assert(jobs[1].id == 3 && !jobs[1].done); }'),
            'map_update': ('#include <map>\n', '\nint main() { assert(limits.size() == 1); '
                           'assert(result.second && result.first == limits.find(7)); '
                           'assert(result.first->second == 20); }'),
            'span': ('#include <span>\n', '\nint main() { assert(total == 12); '
                     'assert(readings[0] == 4 && readings[1] == 8); }'),
            'invoke_result': ('#include <type_traits>\n', '\nstatic_assert(std::is_same_v<R, double>); '
                              'int main() {}'),
            'remove_cvref': ('#include <type_traits>\n', '\nstatic_assert(std::is_same_v<A, long>); '
                             'static_assert(std::is_same_v<B, int*>); int main() {}'),
            'unique_ownership': ('#include <memory>\nint main() {\n',
                                 '\nassert(!owner && snapshot == 18); }'),
            'forwarding_reference_basics': ('#include <type_traits>\n', '''
static_assert(std::is_same_v<decltype(Relay<long>), void(long&&)>);
static_assert(std::is_same_v<decltype(Relay<long&>), void(long&)>);
static_assert(std::is_same_v<decltype(Store<long>), void(const long&&)>);
static_assert(std::is_same_v<decltype(&Box<long>::Set), void(Box<long>::*)(long&&)>);
using L = long&;
using R = long&&;
static_assert(std::is_same_v<L&, long&> && std::is_same_v<L&&, long&>);
static_assert(std::is_same_v<R&, long&> && std::is_same_v<R&&, long&&>);
int main() {}
'''),
        }
        with tempfile.TemporaryDirectory(prefix='cpp-recall-h3-') as directory:
            source = Path(directory) / 'example.cc'
            binary = Path(directory) / 'example'

            def check(code, *, standard='c++23', compiles=True):
                source.write_text('#include <cassert>\n' + code, encoding='utf-8')
                command = [COMPILER, '-std=' + standard, '-Wall', '-Wextra', '-pedantic-errors', str(source)]
                # Reject bad declarations without linking/executing them.
                command += ['-o', str(binary)] if compiles else ['-fsyntax-only']
                result = subprocess.run(command, capture_output=True, text=True, timeout=40, check=False)
                if not compiles:
                    self.assertNotEqual(result.returncode, 0, 'invalid forwarding declaration accepted')
                    return
                self.assertEqual(result.returncode, 0, result.stderr)
                executed = subprocess.run([str(binary)], capture_output=True, text=True, timeout=5, check=False)
                self.assertEqual(executed.returncode, 0, executed.stderr)
                self.assertEqual(executed.stdout, '')

            for article_id, (prefix, suffix) in cases.items():
                with self.subTest(article_id=article_id):
                    check(prefix + examples[article_id] + suffix)

            introduction = examples['forwarding_reference_basics']
            for standard in ('c++17', 'c++23'):
                with self.subTest(standard=standard):
                    check(cases['forwarding_reference_basics'][0] + introduction +
                          cases['forwarding_reference_basics'][1], standard=standard)
                    for bad_main in (
                        'int main() { long value = 1; Store(value); }',
                        'int main() { long value = 1; Box<long> box; box.Set(value); }',
                        'int main() { long value = 1; Relay<long>(value); }',
                        'int main() { long value = 1; long& & invalid = value; }',
                    ):
                        check(introduction + '\n' + bad_main, standard=standard, compiles=False)

            theory_ledger = json.loads((ROOT / 'docs/reviews/theory/2026-11-03-forwarding.json').read_text())
            snapshot = theory_records()['deduction.forwarding_reference']
            theory = snapshot['example']
            self.assertEqual(theory_ledger['reviews'][0]['example'], theory)
            # Pin the whole newly reviewed block, not just executable lines.
            record = theory_ledger['reviews'][0]
            self.assertEqual({key: record[key] for key in snapshot}, snapshot)
            canonical = json.dumps(snapshot, ensure_ascii=False, sort_keys=True, separators=(',', ':'))
            self.assertEqual(record['reviewed_content_sha256'], hashlib.sha256(canonical.encode()).hexdigest())
            check(theory)
            # Test both dispatch paths; the published example itself stays short.
            instrumented = '#include <cassert>\nint lvalues = 0, rvalues = 0;\n' + theory
            for old, new in {
                'void Handle(Parcel&) {}': 'void Handle(Parcel&) { ++lvalues; }',
                'void Handle(Parcel&&) {}': 'void Handle(Parcel&&) { ++rvalues; }',
                'Relay(parcel);': 'Relay(parcel); Relay(Parcel{}); assert(lvalues == 1 && rvalues == 1);',
            }.items():
                self.assertEqual(instrumented.count(old), 1, 'forwarding fixture instrumentation became stale')
                instrumented = instrumented.replace(old, new)
            check(instrumented, standard='c++17')
            check(instrumented)

    def test_help_principle_examples(self):
        # Compile authoring strings independently checked against compiled data.
        # Expected behavior has a separate N4950 reasoning record in the patch
        # review; a passing compiler run is not independent content acceptance.
        catalog = theory_records()

        def example(block_id):
            self.assertIn(block_id, catalog, 'missing theory example: ' + block_id)
            return catalog[block_id]['example']

        examples = {
            'storage_duration.initialization_order': ('measured\n160 240\n', ''),
            'copy_construction.object_lifecycle': (
                'new\ncopy\n4 7\nclosed 7\n4\nclosed 4\n', ''),
            'raii.scope_cleanup': ('4\n', ''),
            'lifetime.references': ('', '\nint main() { assert(prepare() == 18); }\n'),
        }
        with tempfile.TemporaryDirectory(prefix='cpp-recall-help-principles-') as directory:
            source = Path(directory) / 'example.cc'
            binary = Path(directory) / 'example'
            for block_id, (output, suffix) in examples.items():
                with self.subTest(block_id=block_id):
                    code = example(block_id)
                    if block_id == 'copy_construction.object_lifecycle':
                        code = code.replace(
                            'const Draft& view = original;',
                            'const Draft& view = original; assert(&view == &original);')
                        code = code.replace(
                            'revision.pages = 7;',
                            'revision.pages = 7; assert(&revision != &original); '
                            'assert(original.pages == 4 && view.pages == 4);')
                    source.write_text('#include <cassert>\n' + code + suffix, encoding='utf-8')
                    compiled = subprocess.run(
                        [COMPILER, '-std=c++23', '-Wall', '-Wextra', '-pedantic-errors',
                         str(source), '-o', str(binary)], capture_output=True, text=True,
                        timeout=40, check=False)
                    self.assertEqual(compiled.returncode, 0, compiled.stderr)
                    executed = subprocess.run([str(binary)], capture_output=True,
                                              text=True, timeout=5, check=False)
                    self.assertEqual(executed.returncode, 0, executed.stderr)
                    self.assertEqual(executed.stdout, output)

    def test_a12_card_examples(self):
        # Only examples established as well-defined by the N4950 review run.
        # Invalid examples are compiled but never executed; tail values after
        # remove and unspecified cross-TU initialization order are not sampled.
        bank = {q['id']: q for p in (ROOT / 'content/questions').rglob('*.json')
                for q in [json.loads(p.read_text(encoding='utf-8'))]}
        with tempfile.TemporaryDirectory(prefix='cpp-recall-a12-') as directory:
            source = Path(directory) / 'example.cc'
            binary = Path(directory) / 'example'

            def check(code, *, output='', compiles=True):
                source.write_text('#include <cassert>\n' + code, encoding='utf-8')
                result = subprocess.run(
                    [COMPILER, '-std=c++23', '-Wall', '-Wextra', '-pedantic-errors',
                     str(source), '-o', str(binary)], capture_output=True, text=True,
                    timeout=40, check=False)
                if not compiles:
                    self.assertNotEqual(result.returncode, 0, 'ill-formed example compiled')
                    return
                self.assertEqual(result.returncode, 0, result.stderr)
                executed = subprocess.run([str(binary)], capture_output=True, text=True,
                                          timeout=5, check=False)
                self.assertEqual(executed.returncode, 0, executed.stderr)
                self.assertEqual(executed.stdout, output)

            for question_id, output in {
                'block_scope_destruction_order': 'BCA',
                'constrained_overload_selection': '21',
                'copy_constructor_const_ref_non_const_source': '1233',
                'forwarding_reference_lvalue_deduction': '10',
            }.items():
                with self.subTest(question_id=question_id):
                    check(bank[question_id]['code'], output=output)

            copy_code = bank['copy_constructor_non_const_ref_const_source']['code']
            check(copy_code, compiles=False)
            # Establish that const default-initialization of empty X is not
            # itself the reason for rejecting this card's program.
            check(copy_code.replace('X(X&)', 'X(const X&)'), output='1')

            member = bank['dependent_member_template_keyword']
            factory = 'struct Factory { template <typename T> T make() { return T{7}; } };\n'
            main = '\nint main() { Factory factory; assert(make_int(factory) == 7); }'
            check(factory + member['code'] + main, compiles=False)
            answer = next(o['text'] for o in member['task']['options']
                          if o['id'] == member['task']['correct_option_id'])
            check(factory + member['code'].replace('return factory.make<int>();', answer) + main)

            dependent = bank['dependent_type_requires_typename']
            suffix = '\nstruct Sample { using value_type = int; }; int main() { reset<Sample>(); }'
            check(dependent['code'] + suffix, compiles=False)
            answer = next(o['text'] for o in dependent['task']['options']
                          if o['id'] == dependent['task']['correct_option_id'])
            check(dependent['code'].replace('T::value_type value{};', answer) + suffix)

            widget = '''
struct Widget {
  static inline int runs = 0;
  static inline int destructions = 0;
  void run() { ++runs; }
  ~Widget() { ++destructions; }
};
int main() {
'''
            check(widget + bank['dynamic_object_outlives_pointer_scope']['code'] +
                  '\nassert(Widget::runs == 1 && Widget::destructions == 1); }')

            check(bank['erase_remove_vector_size']['code'] + '''
int main() {
  assert(values.size() == 4 && new_end == values.begin() + 2);
  assert(values[0] == 2 && values[1] == 3);
  values.erase(new_end, values.end());
  assert((values == std::vector<int>{2, 3}));
  std::vector<int> other{1, 2, 1, 3};
  assert(std::erase(other, 1) == 2);
  assert(other == values);
}
''')
            check(bank['extern_c_language_linkage']['code'] + '\nint main() {}')
            check('''
struct Counter { mutable int hits = 0; int value = 2; };
int main() {
  const Counter counter;
  ++counter.hits;
  assert(counter.hits == 1 && counter.value == 2);
  int original = 3;
  const int& view = original;
  original = 8;
  assert(view == 8);
  struct Holder { int* pointer; };
  Holder first{&original};
  Holder second = first;
  assert(&first != &second && first.pointer == second.pointer);
}
''')
            check('struct Counter { int value = 2; }; '
                  'int main() { const Counter counter; counter.value = 3; }', compiles=False)

    def test_a12_construct_on_first_use(self):
        # Exercise only the corrected design, in both link-input orders.
        # The original initialization-order hazard is not executed.
        with tempfile.TemporaryDirectory(prefix='cpp-recall-a12-static-') as directory:
            folder = Path(directory)
            header = folder / 'fixture.h'
            header.write_text('''
#ifndef CPP_RECALL_A12_FIXTURE_H
#define CPP_RECALL_A12_FIXTURE_H
struct Config { int value; };
Config& config();
struct Logger {
  int value;
  explicit Logger(const Config& source) : value(source.value) {}
};
extern Logger logger;
#endif
''', encoding='utf-8')
            config = folder / 'config.cc'
            config.write_text('''
#include "fixture.h"
Config load_config() { return {42}; }
Config& config() { static Config value = load_config(); return value; }
''', encoding='utf-8')
            logger = folder / 'logger.cc'
            logger.write_text('''
#include "fixture.h"
#include <cassert>
Logger logger(config());
int main() { assert(logger.value == 42); }
''', encoding='utf-8')
            binary = folder / 'example'
            for sources in ((config, logger), (logger, config)):
                with self.subTest(order=[p.name for p in sources]):
                    compiled = subprocess.run(
                        [COMPILER, '-std=c++23', '-Wall', '-Wextra', '-pedantic-errors',
                         *map(str, sources), '-o', str(binary)], capture_output=True,
                        text=True, timeout=40, check=False)
                    self.assertEqual(compiled.returncode, 0, compiled.stderr)
                    executed = subprocess.run([str(binary)], capture_output=True,
                                              text=True, timeout=5, check=False)
                    self.assertEqual(executed.returncode, 0, executed.stderr)
                    self.assertEqual(executed.stdout, '')

    def test_values_and_references_examples(self):
        bank = {q['id']: q for p in (ROOT / 'content/questions').rglob('*.json')
                for q in [json.loads(p.read_text(encoding='utf-8'))]}
        ledger = json.loads((ROOT / 'docs/reviews/references/2026-10-26-bindings.json').read_text())
        examples = {record['id']: record['example'] for record in ledger['references']}
        with tempfile.TemporaryDirectory(prefix='cpp-recall-values-references-') as directory:
            source = Path(directory) / 'example.cc'
            binary = Path(directory) / 'example'

            def check(code, *, output='', compiles=True):
                source.write_text('#include <cassert>\n#include <type_traits>\n' + code, encoding='utf-8')
                result = subprocess.run(
                    [COMPILER, '-std=c++23', '-Wall', '-Wextra', '-pedantic-errors', str(source), '-o', str(binary)],
                    capture_output=True, text=True, timeout=40, check=False)
                if not compiles:
                    self.assertNotEqual(result.returncode, 0, 'invalid reference/value assignment compiled')
                    return
                self.assertEqual(result.returncode, 0, result.stderr)
                executed = subprocess.run([str(binary)], capture_output=True, text=True, timeout=5, check=False)
                self.assertEqual(executed.returncode, 0, executed.stderr)
                self.assertEqual(executed.stdout, output)

            basics = bank['value_category_name_and_sum']['code']
            check('int main() {\n' + basics + '\n'
                  'static_assert(std::is_same_v<decltype((count)), int&>);\n'
                  'static_assert(std::is_same_v<decltype(count + 2), int>); assert(total == 6);\n}')
            assignment = bank['value_category_reference_call_assignment']['code']
            # Each line must be evaluated on its own, exactly as the prompt says.
            good = '\n'.join(line for line in assignment.splitlines() if '// A' not in line)
            good = good.replace('Second(settings) = 14;',
                                'Second(settings) = 14; assert(settings.limit == 14); '
                                'static_assert(std::is_same_v<decltype(Second(settings)), int&>);')
            check(good)
            bad = '\n'.join(line for line in assignment.splitlines() if '// Б' not in line)
            check(bad, compiles=False)
            const_access = bank['const_reference_observes_changes']['code']
            check(const_access.replace('limit += 4;', 'shown += 4;'), compiles=False)
            completion = bank['reference_return_existing_member']
            for answer in completion['task']['accepted_answers']:
                with self.subTest(answer=answer):
                    completed = completion['code'].replace('/* тип */', answer)
                    check(completed, output='3 12')
                    declarations = completed.split('int main()', 1)[0]
                    check(declarations + '''
int main() {
  Reading low{2}, high{17};
  assert(&Select(low, high, true) == &low.value);
  assert(&Select(low, high, false) == &high.value);
  Select(low, high, true) = 23;
  Select(low, high, false) = 31;
  assert(low.value == 23 && high.value == 31);
  Select(low, low, false) = 42;
  assert(low.value == 42);
}
''')
            for reference_id, assertion in {
                'value_categories_basics': 'assert(wider == 12);',
                'reference_alias_basics': 'assert(length == 13 && &left == &right && &right == &length);',
                'reference_function_access': 'assert(debt == 0);',
            }.items():
                with self.subTest(reference_id=reference_id):
                    code = examples[reference_id]
                    boundary = code.rfind('}')
                    check(code[:boundary] + assertion + '\n' + code[boundary:])

    def test_reviewed_reference_examples(self):
        # The C++ matrix test verifies these exact examples against the runtime
        # catalog. Only known, well-defined snippets are executed here.
        ledger = json.loads((ROOT / 'docs/reviews/references/2026-10-26-bindings.json').read_text())
        examples = {record['id']: record['example'] for record in ledger['references']}
        checks = {
            'object_slicing': 'assert(copy.corners() == 0); assert(alias.corners() == 3);',
            'virtual_dispatch': 'assert(device.code() == 9);',
            'virtual_destruction': 'static_assert(std::has_virtual_destructor_v<Resource>); '
                                   'assert(owner); owner.reset(); assert(!owner);',
        }
        with tempfile.TemporaryDirectory(prefix='cpp-recall-reference-examples-') as directory:
            for reference_id, check in checks.items():
                with self.subTest(reference_id=reference_id):
                    example = examples[reference_id]
                    # Declarations belong at namespace scope: in particular the
                    # out-of-class pure virtual destructor definition.
                    boundary = {'object_slicing': 'Triangle original;',
                                'virtual_dispatch': 'Sensor sensor;',
                                'virtual_destruction': 'std::unique_ptr<Resource> owner'}[reference_id]
                    declarations, statements = example.split(boundary, 1)
                    code = ('#include <cassert>\n#include <memory>\n#include <type_traits>\n' + declarations
                            + '\nint main() {\n' + boundary + statements + '\n' + check + '\n}\n')
                    source = Path(directory) / 'reference.cc'
                    binary = Path(directory) / 'reference'
                    source.write_text(code, encoding='utf-8')
                    compiled = subprocess.run(
                        [COMPILER, '-std=c++23', '-Wall', '-Wextra', '-pedantic-errors', str(source), '-o', str(binary)],
                        capture_output=True, text=True, timeout=40, check=False)
                    self.assertEqual(compiled.returncode, 0, compiled.stderr)
                    executed = subprocess.run([str(binary)], capture_output=True, text=True, timeout=5, check=False)
                    self.assertEqual(executed.returncode, 0, executed.stderr)

    def test_projected_key_alias_forms(self):
        card = json.loads((ROOT / 'content/questions/templates/sorted_snapshot_key_alias_completion.json').read_text())
        fixtures = '''
#include <string>
struct Record { std::string name; };
struct KeyOf {
  const std::string& operator()(const Record&) const &;
  int operator()(const Record&) &;
  double operator()(const Record&) &&;
  long operator()(Record&) const &;
};
struct PointerKey { const int* const& operator()(const Record&) const; };
static_assert(std::is_same_v<SortedSnapshot<Record, KeyOf>::Key, std::string>);
static_assert(std::is_same_v<SortedSnapshot<Record, PointerKey>::Key, const int*>);
static_assert(std::is_same_v<SortedSnapshot<Record, decltype(&Record::name)>::Key, std::string>);
'''
        with tempfile.TemporaryDirectory(prefix='cpp-recall-key-alias-') as directory:
            source = Path(directory) / 'alias.cc'
            for answer in card['task']['accepted_answers']:
                with self.subTest(answer=answer):
                    declaration = answer if answer.startswith('using ') else 'using Key = ' + answer.rstrip(';') + ';'
                    code = card['code'].replace('using Key = /* допиши тип */;', declaration)
                    source.write_text(code + '\n' + fixtures)
                    result = subprocess.run([COMPILER, '-std=c++23', '-Wall', '-Wextra', '-pedantic-errors',
                                             '-fsyntax-only', str(source)], capture_output=True, text=True,
                                            timeout=40, check=False)
                    self.assertEqual(result.returncode, 0, result.stderr)

    def test_concrete_projected_key_types(self):
        cases = {
            'projected_name_key_concrete_type': 'std::string',
            'projected_pointer_key_concrete_type': 'const int*',
        }
        with tempfile.TemporaryDirectory(prefix='cpp-recall-concrete-key-') as directory:
            source = Path(directory) / 'key.cc'
            for question_id, expected in cases.items():
                card = json.loads((ROOT / f'content/questions/templates/{question_id}.json').read_text())
                with self.subTest(question_id=question_id):
                    code = card['code'] + '\nstatic_assert(std::is_same_v<Key, ' + expected + '>);\n'
                    # Check both the displayed alias and every accepted concrete spelling.
                    code += '\n'.join('static_assert(std::is_same_v<' + answer.rstrip(';') + ', Key>);'
                                      for answer in card['task']['accepted_answers'])
                    source.write_text(code, encoding='utf-8')
                    result = subprocess.run([COMPILER, '-std=c++23', '-Wall', '-Wextra', '-pedantic-errors',
                                             '-fsyntax-only', str(source)], capture_output=True, text=True,
                                            timeout=40, check=False)
                    self.assertEqual(result.returncode, 0, result.stderr)

    def test_template_implementation_forms(self):
        cases = {
            'fold_validate_each_measurement': (
                'assert(readings_ok(0)); assert(readings_ok(0, 100, 45)); '
                'assert(!readings_ok(-1)); assert(!readings_ok(20, 101, 45)); '
                'assert(!readings_ok(80, -2));'),
            'binary_fold_registration_fee': (
                'assert(registration_fee(25) == 25); assert(registration_fee(9, 6) == 15); '
                'assert(registration_fee(25, 3, 4) == 32); assert(registration_fee(0, 2, 0, 5) == 7);'),
        }
        with tempfile.TemporaryDirectory(prefix='cpp-recall-template-implementation-') as directory:
            source = Path(directory) / 'fold.cc'
            binary = Path(directory) / 'fold'
            for question_id, checks in cases.items():
                card = json.loads((ROOT / f'content/questions/templates/{question_id}.json').read_text())
                grouped = {
                    'fold_validate_each_measurement': ['((... && (in_range((values)))))',
                                                       'return (((in_range)(values)) && ...);'],
                    'binary_fold_registration_fee': ['(((base) + ... + (extras)))',
                                                     'return ((extras) + ... + (base));'],
                }
                for answer in card['task']['accepted_answers'] + grouped[question_id]:
                    with self.subTest(question_id=question_id, answer=answer):
                        statement = answer if answer.startswith('return ') else 'return ' + answer.rstrip(';') + ';'
                        code = card['code'].replace('return /* допиши выражение */;', statement)
                        source.write_text('#include <cassert>\n' + code + '\nint main() { ' + checks + ' }\n',
                                          encoding='utf-8')
                        compiled = subprocess.run(
                            [COMPILER, '-std=c++23', '-Wall', '-Wextra', '-pedantic-errors', str(source), '-o', str(binary)],
                            capture_output=True, text=True, timeout=40, check=False)
                        self.assertEqual(compiled.returncode, 0, compiled.stderr)
                        executed = subprocess.run([str(binary)], capture_output=True, text=True, timeout=5, check=False)
                        self.assertEqual(executed.returncode, 0, executed.stderr)

    def test_lifetime_reference_examples(self):
        ledger = json.loads((ROOT / 'docs/reviews/references/2026-10-26-bindings.json').read_text())
        examples = {record['id']: record['example'] for record in ledger['references']}
        checks = {
            'unique_ptr_access': 'assert(*owner == 25); assert(*view == 25); assert(owner.get() == view);',
            'unique_ptr_move': 'assert(!first); assert(second.get() == view); assert(*view == 18);',
            'unique_ptr_reset': 'assert(owner); assert(*owner == 25);',
        }
        with tempfile.TemporaryDirectory(prefix='cpp-recall-raii-references-') as directory:
            for reference_id, check in checks.items():
                with self.subTest(reference_id=reference_id):
                    source = Path(directory) / 'reference.cc'
                    binary = Path(directory) / 'reference'
                    source.write_text('#include <cassert>\n#include <memory>\n#include <utility>\n'
                                      'int main() {\n' + examples[reference_id] + '\n' + check + '\n}\n',
                                      encoding='utf-8')
                    compiled = subprocess.run(
                        [COMPILER, '-std=c++23', '-Wall', '-Wextra', '-pedantic-errors', str(source), '-o', str(binary)],
                        capture_output=True, text=True, timeout=40, check=False)
                    self.assertEqual(compiled.returncode, 0, compiled.stderr)
                    executed = subprocess.run([str(binary)], capture_output=True, text=True, timeout=5, check=False)
                    self.assertEqual(executed.returncode, 0, executed.stderr)

    def test_lifetime_theory_examples(self):
        # core_tests verifies that these fixtures are the exact examples served
        # by TheoryCatalog. Neither example executes dangling-pointer access.
        review = json.loads((ROOT / 'docs/reviews/theory/2026-10-27-lifetime-examples.json').read_text())
        self.assertEqual(review['standard_document'], 'N4950')
        self.assertEqual(len(review['reviews']), 2)
        with tempfile.TemporaryDirectory(prefix='cpp-recall-theory-examples-') as directory:
            for record in review['reviews']:
                with self.subTest(theory=record['id']):
                    source = Path(directory) / 'example.cc'
                    binary = Path(directory) / 'example'
                    source.write_text('#include <cassert>\n' + record['example']
                                      + '\nint main() {\n' + record['assertions'] + '\n}\n', encoding='utf-8')
                    compiled = subprocess.run(
                        [COMPILER, '-std=c++23', '-Wall', '-Wextra', '-pedantic-errors', str(source), '-o', str(binary)],
                        capture_output=True, text=True, timeout=40, check=False)
                    self.assertEqual(compiled.returncode, 0, compiled.stderr)
                    executed = subprocess.run([str(binary)], capture_output=True, text=True, timeout=5, check=False)
                    self.assertEqual(executed.returncode, 0, executed.stderr)

    def test_sfinae_accepted_conditions(self):
        card = json.loads((ROOT / 'content/questions/templates/sfinae_enable_if_integral_condition.json').read_text())
        checks = '''
template <typename T> concept CanEcho = requires(T value) { integral_echo(value); };
struct UserType {};
static_assert(CanEcho<bool> && CanEcho<char> && CanEcho<int> && CanEcho<unsigned>);
static_assert(!CanEcho<double> && !CanEcho<UserType> && !CanEcho<int*>);
static_assert(std::is_same_v<decltype(integral_echo(true)), bool>);
int main() { assert(integral_echo(17) == 17); assert(integral_echo(true)); }
'''
        with tempfile.TemporaryDirectory(prefix='cpp-recall-enable-if-') as directory:
            source = Path(directory) / 'condition.cc'
            binary = Path(directory) / 'condition'
            for answer in card['task']['accepted_answers']:
                with self.subTest(answer=answer):
                    code = card['code'].replace('/* допиши условие */', answer)
                    source.write_text('#include <cassert>\n' + code + '\n' + checks, encoding='utf-8')
                    compiled = subprocess.run(
                        [COMPILER, '-std=c++23', '-Wall', '-Wextra', '-pedantic-errors', str(source), '-o', str(binary)],
                        capture_output=True, text=True, timeout=40, check=False)
                    self.assertEqual(compiled.returncode, 0, compiled.stderr)
                    executed = subprocess.run([str(binary)], capture_output=True, text=True, timeout=5, check=False)
                    self.assertEqual(executed.returncode, 0, executed.stderr)

    def test_sfinae_body_is_expected_compile_failure(self):
        card = json.loads((ROOT / 'content/questions/templates/sfinae_body_error_is_hard_error.json').read_text())
        with tempfile.TemporaryDirectory(prefix='cpp-recall-sfinae-body-') as directory:
            source = Path(directory) / 'body.cc'
            source.write_text(card['code'], encoding='utf-8')
            result = subprocess.run(
                [COMPILER, '-std=c++23', '-Wall', '-Wextra', '-pedantic-errors', '-fsyntax-only', str(source)],
                capture_output=True, text=True, timeout=40, check=False)
            self.assertNotEqual(result.returncode, 0, 'body error unexpectedly selected the fallback')
            self.assertIn('value_type', result.stderr)

    def test_sfinae_reference_examples(self):
        ledger = json.loads((ROOT / 'docs/reviews/references/2026-10-26-bindings.json').read_text())
        examples = {r['id']: r['example'] for r in ledger['references']}
        cases = {
            'sfinae': '''
struct Tagged { using tag_type = long; };
static_assert(std::is_same_v<decltype(tag(static_cast<Tagged*>(nullptr))), long>);
static_assert(std::is_same_v<decltype(tag(static_cast<int*>(nullptr))), void>);
''',
            'enable_if': '''
template <typename T> concept CanCopy = requires(T value) { floating_copy(value); };
static_assert(CanCopy<float> && CanCopy<double>);
static_assert(!CanCopy<int> && !CanCopy<bool>);
''',
        }
        with tempfile.TemporaryDirectory(prefix='cpp-recall-sfinae-reference-') as directory:
            source = Path(directory) / 'reference.cc'
            for reference_id, checks in cases.items():
                with self.subTest(reference_id=reference_id):
                    source.write_text('#include <type_traits>\n' + examples[reference_id] + '\n' + checks, encoding='utf-8')
                    result = subprocess.run(
                        [COMPILER, '-std=c++23', '-Wall', '-Wextra', '-pedantic-errors', '-fsyntax-only', str(source)],
                        capture_output=True, text=True, timeout=40, check=False)
                    self.assertEqual(result.returncode, 0, result.stderr)

    def test_audit_distinguishing_examples(self):
        # Verify that plausible alternative mechanisms change the observation.
        cases = (
            ('references/reference_parameter_updates_argument', 'NextValue(int value)',
             'NextValue(int& value)', '11 11 13'),
            ('oop/oop_overload_then_virtual_dispatch', 'Base& base = object',
             'Derived& base = object', 'D-short'),
            ('containers/ranges_sort_member_projection', '&Row::score', '&Row::name', 'abc'),
            ('lifetime/placement_new_starts_new_lifetime', 'first->~Token();', '(void)first;', '02'),
            ('containers/map_update_existing_stock', 'stock.contains("tea")', 'true', 'out_of_range'),
        )
        for path, original, replacement, expected in cases:
            with self.subTest(path=path), tempfile.TemporaryDirectory(prefix='cpp-recall-audit-') as directory:
                card = json.loads((ROOT / 'content/questions' / (path + '.json')).read_text())
                self.assertEqual(card['code'].count(original), 1)
                code = card['code'].replace(original, replacement)
                if expected == 'out_of_range':
                    # Catch the specified exception rather than relying on an abort.
                    code = code.replace('  Update(b);', '  try { Update(b); } catch (const std::out_of_range&) { std::cout << "out_of_range"; }')
                    code = '#include <stdexcept>\n' + code
                    expected = '3 1 out_of_range'
                source = Path(directory) / 'example.cc'
                binary = Path(directory) / 'example'
                source.write_text(code, encoding='utf-8')
                compiled = subprocess.run([COMPILER, '-std=c++23', '-Wall', '-Wextra', '-pedantic-errors',
                                           str(source), '-o', str(binary)], capture_output=True, text=True, timeout=30)
                self.assertEqual(compiled.returncode, 0, compiled.stderr)
                run = subprocess.run([str(binary)], capture_output=True, text=True, timeout=5)
                self.assertEqual((run.returncode, run.stdout), (0, expected))

    def test_qa15_17_distinguishing_examples_and_help(self):
        card_root = ROOT / 'content/questions/templates'
        card = json.loads((card_root / 'decltype_auto_parenthesized_return.json').read_text())
        option = next(o for o in card['task']['options'] if o['id'] == card['task']['correct_option_id'])
        self.assertEqual(option['text'], '21')
        self.assertIn('auto copy()', card['code'])
        mutant = card['code'].replace('auto copy()', 'decltype(auto) copy()')
        with tempfile.TemporaryDirectory(prefix='cpp-recall-deduction-mutant-') as directory:
            source = Path(directory) / 'mutant.cc'
            binary = Path(directory) / 'mutant'
            source.write_text(mutant, encoding='utf-8')
            compiled = subprocess.run([COMPILER, '-std=c++23', '-Wall', '-Wextra', '-pedantic-errors',
                                       str(source), '-o', str(binary)], capture_output=True, text=True, timeout=30)
            self.assertEqual(compiled.returncode, 0, compiled.stderr)
            result = subprocess.run([str(binary)], capture_output=True, text=True, timeout=5)
            self.assertEqual((result.returncode, result.stdout), (0, '22'))
        requires = json.loads((card_root / 'requires_expression_invalid_requirement.json').read_text())
        compiled = self.compile_preparation(requires['code'])
        self.assertEqual(compiled.returncode, 0, compiled.stderr)
        material = json.loads((ROOT / 'content/cpp/topics/templates/skills/templates.sfinae/materials.json').read_text())
        refs = {r['id']: r for r in material['references']}
        bindings = {b['question_id']: b['reference_ids'] for b in material['reference_bindings']}
        for qid, hint, banned in (
            ('sfinae_enable_if_integral_condition', 'qa20261125.trait_selection', 'is_integral'),
            ('sfinae_body_error_is_hard_error', 'qa20261125.overload_phase_trace', 'не запускает выбор'),
        ):
            self.assertEqual(bindings[qid], [hint])
            article = refs[hint]
            self.assertNotIn(banned, ' '.join(article[k] for k in
                                               ('title', 'principle', 'mechanism', 'example', 'common_mistake')))
            compiled = self.compile_preparation(article['example'])
            self.assertEqual(compiled.returncode, 0, compiled.stderr)

    def test_qa18_virtual_dispatch_and_destruction(self):
        root = ROOT / 'content/questions/oop'
        cases = (
            ('oop_nonvirtual_static_binding', 'void sound() const { std::cout << "A"; }',
             'virtual void sound() const { std::cout << "A"; }', 'DD'),
            ('oop_virtual_dispatch_basic', 'virtual void sound()', 'void sound()', 'AD'),
            ('oop_virtual_call_in_constructor', 'virtual void identify()', 'void identify()', 'BB'),
            ('oop_private_virtual_override', 'virtual void run()', 'void run()', 'BB'),
            ('oop_dynamic_cast_pointer_failure', 'Animal* second = &dog;', 'Animal* second = &cat;', '00'),
        )
        with tempfile.TemporaryDirectory(prefix='cpp-recall-virtual-qa-') as directory:
            source = Path(directory) / 'example.cc'
            binary = Path(directory) / 'example'
            for qid, original, replacement, expected in cases:
                with self.subTest(question_id=qid):
                    card = json.loads((root / (qid + '.json')).read_text(encoding='utf-8'))
                    self.assertEqual(card['code'].count(original), 1)
                    mutant = card['code'].replace(original, replacement)
                    if qid in ('oop_virtual_dispatch_basic', 'oop_virtual_call_in_constructor',
                               'oop_private_virtual_override'):
                        mutant = mutant.replace(' override', '')
                    source.write_text(mutant, encoding='utf-8')
                    compiled = subprocess.run([COMPILER, '-std=c++23', '-Wall', '-Wextra', '-pedantic-errors',
                                               str(source), '-o', str(binary)], capture_output=True, text=True, timeout=30)
                    self.assertEqual(compiled.returncode, 0, compiled.stderr)
                    result = subprocess.run([str(binary)], capture_output=True, text=True, timeout=5)
                    self.assertEqual((result.returncode, result.stdout), (0, expected))
            for qid, original, replacement in (
                ('oop_override_const_mismatch', 'name() override', 'name() const override'),
                ('oop_final_prevents_override', 'void click() override;', 'void click(int);'),
            ):
                with self.subTest(question_id=qid):
                    card = json.loads((root / (qid + '.json')).read_text(encoding='utf-8'))
                    self.assertNotEqual(self.compile_preparation(card['code']).returncode, 0)
                    self.assertEqual(card['code'].count(original), 1)
                    repaired = self.compile_preparation(card['code'].replace(original, replacement))
                    self.assertEqual(repaired.returncode, 0, repaired.stderr)
            card = json.loads((root / 'oop_pure_virtual_destructor_definition.json').read_text(encoding='utf-8'))
            compiled = self.compile_preparation(card['code'])
            self.assertEqual(compiled.returncode, 0, compiled.stderr)
            source.write_text(card['code'], encoding='utf-8')
            args = [COMPILER, '-std=c++23', '-Wall', '-Wextra', '-pedantic-errors', str(source), '-o', str(binary)]
            missing = subprocess.run(args, capture_output=True, text=True, timeout=30)
            self.assertNotEqual(missing.returncode, 0)
            source.write_text(card['code'] + '\nInterface::~Interface() = default;\n', encoding='utf-8')
            repaired = subprocess.run(args, capture_output=True, text=True, timeout=30)
            self.assertEqual(repaired.returncode, 0, repaired.stderr)
            result = subprocess.run([str(binary)], capture_output=True, text=True, timeout=5)
            self.assertEqual(result.returncode, 0, result.stderr)
            covariant = json.loads((root / 'oop_covariant_virtual_return.json').read_text(encoding='utf-8'))
            self.assertEqual(self.compile_preparation(covariant['code']).returncode, 0)
            self.assertNotEqual(self.compile_preparation(
                covariant['code'].replace('Derived* clone()', 'int* clone()')).returncode, 0)
            self.assertNotEqual(self.compile_preparation(
                covariant['code'].replace('Derived* clone()', 'const Derived* clone()')).returncode, 0)
            self.assertEqual(self.compile_preparation(
                covariant['code'].replace('Base* clone()', 'const Base* clone()')).returncode, 0)

    def test_qa19_object_contracts_and_noexcept_default(self):
        cases = (
            ('oop/oop_encapsulation_preserves_invariant',
             'if (value < 0 || value > 100) return false;', '(void)value;', '1 1 120'),
            ('oop/oop_objects_independent_state', 'int value = 0;', 'inline static int value = 0;', '33'),
            ('oop/oop_public_inheritance_upcast', 'update(Shape& shape)', 'update(Shape shape)', '1'),
            ('oop/oop_static_member_shared_state', 'inline static int total = 0;', 'int total = 0;', '1 1'),
            ('oop/oop_virtual_diamond_single_base', ': virtual Device', ': Device', '0 0'),
            ('move_semantics/move_if_noexcept_copy_fallback', 'Packet(Packet&&) {',
             'Packet(Packet&&) noexcept(false) {', 'C'),
            ('move_semantics/move_if_noexcept_copy_fallback', 'Packet(Packet&&) {',
             'Packet(Packet&&) noexcept {', 'M'),
        )
        with tempfile.TemporaryDirectory(prefix='cpp-recall-object-qa-') as directory:
            source = Path(directory) / 'example.cc'
            binary = Path(directory) / 'example'
            for path, original, replacement, expected in cases:
                with self.subTest(path=path, replacement=replacement):
                    card = json.loads((ROOT / 'content/questions' / (path + '.json')).read_text(encoding='utf-8'))
                    count = 2 if path.endswith('oop_virtual_diamond_single_base') else 1
                    self.assertEqual(card['code'].count(original), count)
                    source.write_text(card['code'].replace(original, replacement), encoding='utf-8')
                    compiled = subprocess.run(
                        [COMPILER, '-std=c++23', '-Wall', '-Wextra', '-pedantic-errors',
                         str(source), '-o', str(binary)], capture_output=True, text=True, timeout=30)
                    self.assertEqual(compiled.returncode, 0, compiled.stderr)
                    result = subprocess.run([str(binary)], capture_output=True, text=True, timeout=5)
                    self.assertEqual((result.returncode, result.stdout), (0, expected))
        # Distinguish the implicit exception specification of a defaulted move
        # from the potentially-throwing specification of a user-provided body.
        spec = self.compile_preparation("""#include <type_traits>
struct Defaulted { Defaulted(Defaulted&&) = default; };
struct LateDefaulted { LateDefaulted(LateDefaulted&&); };
LateDefaulted::LateDefaulted(LateDefaulted&&) = default;
struct UserProvided { UserProvided(UserProvided&&) {} };
struct ExplicitFalse { ExplicitFalse(ExplicitFalse&&) noexcept(false) {} };
static_assert(std::is_nothrow_move_constructible_v<Defaulted>);
static_assert(!std::is_nothrow_move_constructible_v<LateDefaulted>);
static_assert(!std::is_nothrow_move_constructible_v<UserProvided>);
static_assert(!std::is_nothrow_move_constructible_v<ExplicitFalse>);
""")
        self.assertEqual(spec.returncode, 0, spec.stderr)

    def test_qa19_rvalue_reference_getter(self):
        code = """#include <utility>
#include <cassert>
class Percentage {
 public:
  int&& value() { return std::move(value_); }
  int read() const { return value_; }
 private:
  int value_ = 0;
};
int main() {
  Percentage p;
  int&& ref = p.value();
  ref = 1000;
  assert(p.read() == 1000);
}
"""
        bad = code.replace('int&& ref = p.value();\n  ref = 1000;', 'p.value() = 1000;')
        self.assertNotEqual(self.compile_preparation(bad).returncode, 0)
        with tempfile.TemporaryDirectory(prefix='cpp-recall-rvalue-getter-') as directory:
            source = Path(directory) / 'example.cc'
            binary = Path(directory) / 'example'
            source.write_text(code, encoding='utf-8')
            compiled = subprocess.run([COMPILER, '-std=c++23', '-Wall', '-Wextra', '-pedantic-errors',
                                       str(source), '-o', str(binary)], capture_output=True, text=True, timeout=30)
            self.assertEqual(compiled.returncode, 0, compiled.stderr)
            result = subprocess.run([str(binary)], capture_output=True, text=True, timeout=5)
            self.assertEqual(result.returncode, 0, result.stderr)

    def test_qa20_static_constraints_and_slicing(self):
        root = ROOT / 'content/questions/oop'
        concept = json.loads((root / 'oop_concept_static_interface.json').read_text(encoding='utf-8'))
        constraints = concept['code'] + """
static_assert(Drawable<Circle>);
static_assert(!Drawable<Square>);
static_assert(!Drawable<Point>);
"""
        result = self.compile_preparation(constraints)
        self.assertEqual(result.returncode, 0, result.stderr)
        changed = constraints.replace('requires(const T& value)', 'requires(T& value)')
        self.assertNotEqual(self.compile_preparation(changed).returncode, 0)
        changed = changed.replace('static_assert(!Drawable<Square>);', 'static_assert(Drawable<Square>);')
        result = self.compile_preparation(changed)
        self.assertEqual(result.returncode, 0, result.stderr)
        interface = json.loads((root / 'oop_template_static_interface.json').read_text(encoding='utf-8'))
        valid = interface['code'] + '\nint main() { print_name(User{}); print_name(File{}); }'
        invalid = interface['code'] + '\nint main() { print_name(Task{}); }'
        self.assertNotEqual(self.compile_preparation(invalid).returncode, 0)
        slicing = json.loads((root / 'oop_vector_base_slices_derived.json').read_text(encoding='utf-8'))
        mutant = slicing['code'].replace('std::vector<Base>', 'std::vector<Derived>')
        cases = (
            (valid, 'userfile'),
            (mutant, 'DD'),
            (json.loads((root / 'oop_crtp_static_dispatch.json').read_text(encoding='utf-8'))['code']
             .replace('c.draw();\n  s.draw();', 's.draw();\n  c.draw();'), 'SC'),
        )
        with tempfile.TemporaryDirectory(prefix='cpp-recall-qa20-') as directory:
            source = Path(directory) / 'example.cc'
            binary = Path(directory) / 'example'
            for code, expected in cases:
                with self.subTest(expected=expected):
                    source.write_text(code, encoding='utf-8')
                    compiled = subprocess.run(
                        [COMPILER, '-std=c++23', '-Wall', '-Wextra', '-pedantic-errors',
                         str(source), '-o', str(binary)], capture_output=True, text=True, timeout=30)
                    self.assertEqual(compiled.returncode, 0, compiled.stderr)
                    result = subprocess.run([str(binary)], capture_output=True, text=True, timeout=5)
                    self.assertEqual((result.returncode, result.stdout), (0, expected))

    def test_qa22_destructor_exception_and_include_guard(self):
        root = ROOT / 'content/questions/language_core'
        card = json.loads((root / 'throwing_destructor_during_unwinding.json').read_text(encoding='utf-8'))
        self.assertEqual(card['task']['correct_option_id'], 'c')
        self.assertEqual([option['text'] for option in card['task']['options']], [
            'Да, будет обработано исключение 2',
            'Да, будет обработано исключение 1',
            'Нет, будет вызван std::terminate',
            'Нет, программа не компилируется',
        ])
        code = card['code'].replace('#include <iostream>', '#include <iostream>\n#include <exception>\n#include <cstdlib>')
        code = code.replace('int main() {', 'int main() {\n  std::set_terminate([] { std::cout << "terminated" << std::flush; std::_Exit(0); });')
        ordinary = code.replace('    throw 1;', '')
        caught_inside = code.replace('throw 2;', 'try { throw 2; } catch (int) {}')
        nonthrowing = ordinary.replace(' noexcept(false)', '')
        guard = json.loads((root / 'header_guard_purpose.json').read_text(encoding='utf-8'))['code']
        self.assertIn('// declarations', guard)
        with tempfile.TemporaryDirectory(prefix='cpp-recall-qa22-') as directory:
            source = Path(directory) / 'example.cc'
            binary = Path(directory) / 'example'
            header = Path(directory) / 'guard.h'
            header.write_text(guard.replace('// declarations', 'struct Guarded {};'), encoding='utf-8')
            source.write_text('#include "guard.h"\n#include "guard.h"\nint main() { Guarded value; (void)value; }\n',
                              encoding='utf-8')
            compiled = subprocess.run(
                [COMPILER, '-std=c++23', '-Wall', '-Wextra', '-pedantic-errors', str(source), '-o', str(binary)],
                capture_output=True, text=True, timeout=30)
            self.assertEqual(compiled.returncode, 0, compiled.stderr)
            header.write_text('struct Guarded {};\n', encoding='utf-8')
            duplicate = subprocess.run([COMPILER, '-std=c++23', '-fsyntax-only', str(source)],
                                       capture_output=True, text=True, timeout=30)
            self.assertNotEqual(duplicate.returncode, 0)
            for example, expected in ((code, 'terminated'), (ordinary, 'caught'),
                                      (nonthrowing, 'terminated'), (caught_inside, 'caught')):
                with self.subTest(expected=expected):
                    source.write_text(example, encoding='utf-8')
                    compiled = subprocess.run(
                        [COMPILER, '-std=c++23', '-Wall', '-Wextra', '-pedantic-errors', str(source), '-o', str(binary)],
                        capture_output=True, text=True, timeout=30)
                    self.assertEqual(compiled.returncode, 0, compiled.stderr)
                    result = subprocess.run([str(binary)], capture_output=True, text=True, timeout=5)
                    self.assertEqual((result.returncode, result.stdout), (0, expected))

    def test_r4_independent_reference_prompts(self):
        for question_id in ('reference_alias_and_copy', 'const_reference_observes_changes'):
            with self.subTest(question_id=question_id):
                card = json.loads((ROOT / 'content/questions/references' /
                                   (question_id + '.json')).read_text(encoding='utf-8'))
                # Preserve the question as an independent code-reading task.
                # Instruction and rule remain in separately opened help and feedback.
                self.assertEqual(card['text'], 'Что выведет программа?')
                self.assertEqual(card['evidence_type'], 'application')
                self.assertFalse(card['transfer'])

    def test_r4_container_prompts_keep_rules_out_of_stems(self):
        cases = {
            "containers/vector/vector_resize_adds_elements": "Все операции успешно завершились. Что выведет программа?",
            "containers/find_missing_end_guard": "Что выведет программа?",
            "containers/lower_bound_first_equal_position": "Какой индекс выведет программа?",
            "containers/span_observes_owner_changes": "Что выведет программа?",
            "containers/vector_erase_return_next": "Что выведет программа?",
        }
        for path, stem in cases.items():
            with self.subTest(path=path):
                card = json.loads((ROOT / 'content/questions' / (path + '.json')).read_text(encoding='utf-8'))
                self.assertEqual(card['text'], stem)
                self.assertEqual(card['evidence_type'], 'application')
                self.assertFalse(card['transfer'])

    def test_r4_lifetime_prompts_keep_rules_out_of_stems(self):
        cases = {
            "lifetime/pointer_reference_share_object": "Что выведет программа?",
            "lifetime/unique_ptr_make_get_observe": "Все операции успешно завершились. Что выведет программа?",
            "lifetime/unique_ptr_reset_destroys_now": "Все операции успешно завершились. Что выведет программа?",
        }
        for path, stem in cases.items():
            with self.subTest(path=path):
                card = json.loads((ROOT / 'content/questions' / (path + '.json')).read_text(encoding='utf-8'))
                self.assertEqual(card['text'], stem)
                self.assertEqual(card['evidence_type'], 'application')
                self.assertFalse(card['transfer'])

    def test_r4_template_prompts_keep_rules_out_of_stems(self):
        cases = {
            "templates/parameter_pack_element_count": "Что выведет программа?",
            "templates/parameter_pack_expand_call": "Что выведет программа?",
            "templates/fold_and_nonempty_pack": "Что выведет программа без boolalpha?",
            "templates/fold_subtraction_grouping": "Что выведет программа?",
        }
        for path, stem in cases.items():
            with self.subTest(path=path):
                card = json.loads((ROOT / 'content/questions' / (path + '.json')).read_text(encoding='utf-8'))
                self.assertEqual(card['text'], stem)
                self.assertEqual(card['evidence_type'], 'application')
                self.assertFalse(card['transfer'])

    def test_cpp08a_core_foundations(self):
        cases = {
            'const_pointer_access_layers': "2 7",
            'const_member_overload_selection': "MC",
            'const_mutable_cache': "8 1",
            'const_cast_original_object': "9",
            'ub_signed_overflow_boundary': "",
            'ub_one_past_read': "",
            'ub_unsequenced_increments': "",
            'ub_argument_order_cpp23': None,
            'scope_nested_name_shadow': "8 3",
            'scope_declaration_initializer': "6 5",
            'scope_base_overload_hiding': "D",
            'scope_adl_namespace_function': "N",
        }
        bank = ROOT / 'content/questions/language_core'
        materials = {}
        for path in (ROOT / 'content/cpp/topics/language_core/skills').glob('*/materials-cpp08a.json'):
            for ref in json.loads(path.read_text(encoding='utf-8'))['references']:
                materials[ref['id']] = ref['example']
        self.assertEqual(len(materials), len(cases))
        with tempfile.TemporaryDirectory(prefix='cpp08a-') as directory:
            for question_id, expected in cases.items():
                with self.subTest(question_id=question_id):
                    card = json.loads((bank / (question_id + '.json')).read_text(encoding='utf-8'))
                    for kind, code in [('card', card['code']), ('help', materials['cpp08a.' + question_id])]:
                        source = Path(directory) / (kind + '.cc')
                        binary = Path(directory) / kind
                        source.write_text(code, encoding='utf-8')
                        compiled = subprocess.run(
                            [COMPILER, '-std=c++23', '-Wall', '-Wextra', '-pedantic-errors',
                             str(source), '-o', str(binary)], capture_output=True, text=True, timeout=40)
                        self.assertEqual(compiled.returncode, 0, compiled.stderr)
                        # UB examples contain only dormant functions or safe prefix code.
                        result = subprocess.run([str(binary)], capture_output=True, text=True, timeout=5)
                        self.assertEqual(result.returncode, 0, result.stderr)
                        if kind == 'help':
                            self.assertEqual(result.stdout, '')
                        elif expected is None:
                            self.assertIn(result.stdout, ('12', '21'))
                        else:
                            self.assertEqual(result.stdout, expected)

    def test_cpp08b_object_model(self):
        cases = {
            'object_aggregate_defaulted_ctor': "10",
            'object_aggregate_member_defaults': "443 3 0",
            'object_aggregate_public_base': "5 12",
            'object_trivial_copy_destructor': "10",
            'object_trivial_copy_default_member': "01",
            'object_trivial_copy_memcpy': "4 9",
            'object_standard_layout_access': "10",
            'object_standard_layout_first_member': "6",
            'object_alignment_array_stride': "11",
            'object_padding_size_bound': "",
            'object_representation_value_roundtrip': "17",
            'object_bit_cast_equal_size': "7 1",
        }
        bank = {p.stem: p for p in (ROOT / 'content/questions').rglob('*.json')}
        materials = {}
        for path in (ROOT / 'content/cpp').rglob('materials-cpp08b.json'):
            for ref in json.loads(path.read_text(encoding='utf-8'))['references']:
                materials[ref['id']] = ref['example']
        self.assertEqual(len(materials), len(cases))
        with tempfile.TemporaryDirectory(prefix='cpp08b-') as directory:
            for question_id, expected in cases.items():
                with self.subTest(question_id=question_id):
                    card = json.loads(bank[question_id].read_text(encoding='utf-8'))
                    for kind, code in [('card', card['code']), ('help', materials['cpp08b.' + question_id])]:
                        source = Path(directory) / (kind + '.cc')
                        binary = Path(directory) / kind
                        source.write_text(code, encoding='utf-8')
                        compiled = subprocess.run(
                            [COMPILER, '-std=c++23', '-Wall', '-Wextra', '-pedantic-errors',
                             str(source), '-o', str(binary)], capture_output=True, text=True, timeout=40)
                        self.assertEqual(compiled.returncode, 0, compiled.stderr)
                        result = subprocess.run([str(binary)], capture_output=True, text=True, timeout=5)
                        self.assertEqual(result.returncode, 0, result.stderr)
                        self.assertEqual(result.stdout, expected if kind == 'card' else '')

    def test_r3_principle_examples_and_splice_reference(self):
        examples = {}
        for path in (ROOT / 'content/cpp/topics').glob('*/skills/*/materials-r4-principles01.json'):
            material = json.loads(path.read_text(encoding='utf-8'))
            for article in material['theory'] + material['references']:
                self.assertNotIn(article['id'], examples)
                examples[article['id']] = article['example']
        self.assertEqual(set(examples), {
            'r4.invariant_after_failure', 'r4.prepare_then_commit', 'r4.capture_and_call',
            'r4.list_node_identity', 'r4.list_position', 'r4.cas_candidate', 'r4.cas_observation',
        })
        with tempfile.TemporaryDirectory(prefix='r4-principles-') as directory:
            source, binary = Path(directory) / 'main.cc', Path(directory) / 'example'
            for article_id, code in examples.items():
                with self.subTest(article_id=article_id):
                    source.write_text(code, encoding='utf-8')
                    compiled = subprocess.run(
                        [COMPILER, '-std=c++23', '-Wall', '-Wextra', '-pedantic-errors',
                         str(source), '-o', str(binary)], capture_output=True, text=True, timeout=40)
                    self.assertEqual(compiled.returncode, 0, compiled.stderr)
                    result = subprocess.run([str(binary)], capture_output=True, text=True, timeout=5)
                    self.assertEqual(result.returncode, 0, result.stderr)
                    self.assertEqual(result.stdout, '')

    def test_cpp08c_exception_safety(self):
        state_after_throw = {
            'exception_basic_guarantee_state': 's.count == 3 && s.limit == 5',
            'exception_strong_guarantee_commit': 's.x == 1 && s.y == 2',
        }
        cases = {
            'exception_handler_first_match': "B",
            'exception_catch_value_slicing': "BD",
            'exception_rethrow_preserves_type': "D",
            'exception_conditional_noexcept': "10",
            'exception_noexcept_termination': "T",
            'exception_basic_guarantee_state': "",
            'exception_strong_guarantee_commit': "",
            'exception_ptr_deferred_rethrow': "42",
        }
        bank = ROOT / 'content/questions/language_core'
        material_path = (ROOT / 'content/cpp/topics/language_core/skills/core.exception_safety'
                         / 'materials-cpp08c.json')
        material = json.loads(material_path.read_text(encoding='utf-8'))
        references = {ref['id']: ref['example'] for ref in material['references']}
        self.assertEqual(len(references), len(cases))
        with tempfile.TemporaryDirectory(prefix='cpp08c-') as directory:
            for question_id, expected in cases.items():
                with self.subTest(question_id=question_id):
                    card = json.loads((bank / (question_id + '.json')).read_text(encoding='utf-8'))
                    for kind, code in [('card', card['code']), ('help', references['cpp08c.' + question_id])]:
                        source = Path(directory) / (kind + '.cc')
                        binary = Path(directory) / kind
                        if kind == 'card' and question_id in state_after_throw:
                            # Keep the oracle in the test, not the displayed question.
                            self.assertNotRegex(code, r'\bassert\s*\(')
                            handler = 'catch (int) {}'
                            self.assertEqual(code.count(handler), 1)
                            self.assertEqual(code.count('try { update(s); }'), 1)
                            state = state_after_throw[question_id]
                            code = '#include <cassert>\n' + code.replace(
                                handler, 'catch (int value) { assert(value == 1 && ' + state + '); return 0; }')
                            code = code.replace('try { update(s); }', 'try { update(s); return 1; }')
                        source.write_text(code, encoding='utf-8')
                        compiled = subprocess.run(
                            [COMPILER, '-std=c++23', '-Wall', '-Wextra', '-pedantic-errors',
                             str(source), '-o', str(binary)], capture_output=True, text=True, timeout=40)
                        self.assertEqual(compiled.returncode, 0, compiled.stderr)
                        result = subprocess.run([str(binary)], capture_output=True, text=True, timeout=5)
                        self.assertEqual(result.returncode, 0, result.stderr)
                        self.assertEqual(result.stdout, expected if kind == 'card' else '')

    def test_cpp08d_callables_vocabulary(self):
        cases = {
            'lambda_capture_snapshot_vs_reference': "38",
            'lambda_mutable_closure_copy_state': "2321",
            'lambda_init_capture_unique_owner': "190",
            'lambda_this_vs_object_copy': "72",
            'lambda_generic_distinct_specializations': "10",
            'function_empty_invocation_contract': "0E",
            'function_copy_stateful_target': "232",
            'optional_checked_access': "0E",
            'optional_transform_lazy_call': "061",
            'variant_active_alternative_access': "1E",
            'variant_visit_active_value': "53",
            'expected_error_vs_success': "1704",
        }
        bank = ROOT / 'content/questions/containers'
        references = {}
        for path in (ROOT / 'content/cpp/topics/containers/skills').glob('*/materials-cpp08d.json'):
            for ref in json.loads(path.read_text(encoding='utf-8'))['references']:
                references[ref['id']] = ref['example']
        self.assertEqual(len(references), len(cases))
        with tempfile.TemporaryDirectory(prefix='cpp08d-') as directory:
            for question_id, expected in cases.items():
                with self.subTest(question_id=question_id):
                    card = json.loads((bank / (question_id + '.json')).read_text(encoding='utf-8'))
                    for kind, code in [('card', card['code']), ('help', references['cpp08d.' + question_id])]:
                        source = Path(directory) / (kind + '.cc')
                        binary = Path(directory) / kind
                        source.write_text(code, encoding='utf-8')
                        compiled = subprocess.run(
                            [COMPILER, '-std=c++23', '-Wall', '-Wextra', '-pedantic-errors',
                             str(source), '-o', str(binary)], capture_output=True, text=True, timeout=40)
                        self.assertEqual(compiled.returncode, 0, compiled.stderr)
                        result = subprocess.run([str(binary)], capture_output=True, text=True, timeout=5)
                        self.assertEqual(result.returncode, 0, result.stderr)
                        self.assertEqual(result.stdout, expected if kind == 'card' else '')

    def test_cpp08e_constraints_constant_evaluation(self):
        cases = {
            'concept_constrained_overload_fallback': "IG",
            'concept_named_constraint_subsumption': "S",
            'concept_compound_requirement_expression_category': "10",
            'concept_compound_noexcept_requirement': "10",
            'concept_constraint_short_circuit': "01",
            'constexpr_runtime_and_constant_calls': "9 16",
            'consteval_immediate_invocation': "5",
            'constinit_mutable_static_state': "5",
            'constant_evaluation_branch_selection': "12",
            'if_consteval_immediate_context': "45",
        }
        bank = ROOT / 'content/questions/templates'
        references = {}
        for path in (ROOT / 'content/cpp/topics/templates/skills').glob('*/materials-cpp08e.json'):
            for ref in json.loads(path.read_text(encoding='utf-8'))['references']:
                references[ref['id']] = ref['example']
        self.assertEqual(len(references), len(cases))
        with tempfile.TemporaryDirectory(prefix='cpp08e-') as directory:
            for question_id, expected in cases.items():
                with self.subTest(question_id=question_id):
                    card = json.loads((bank / (question_id + '.json')).read_text(encoding='utf-8'))
                    for kind, code in [('card', card['code']), ('help', references['cpp08e.' + question_id])]:
                        source = Path(directory) / (kind + '.cc')
                        binary = Path(directory) / kind
                        source.write_text(code, encoding='utf-8')
                        compiled = subprocess.run(
                            [COMPILER, '-std=c++23', '-Wall', '-Wextra', '-pedantic-errors',
                             str(source), '-o', str(binary)], capture_output=True, text=True, timeout=40)
                        self.assertEqual(compiled.returncode, 0, compiled.stderr)
                        result = subprocess.run([str(binary)], capture_output=True, text=True, timeout=5)
                        self.assertEqual(result.returncode, 0, result.stderr)
                        self.assertEqual(result.stdout, expected if kind == 'card' else '')
                    if question_id == 'consteval_immediate_invocation':
                        # Check the precise hypothetical change asked in the card.
                        invalid = card['code'].replace('immediate(4)', 'immediate(n)')
                        self.assertNotEqual(invalid, card['code'])
                        source.write_text(invalid, encoding='utf-8')
                        rejected = subprocess.run(
                            [COMPILER, '-std=c++23', '-pedantic-errors', '-fsyntax-only', str(source)],
                            capture_output=True, text=True, timeout=40)
                        self.assertNotEqual(rejected.returncode, 0, 'nonconstant immediate call accepted')

    def test_cpp08f_build_linkage_abi(self):
        import re
        cases = {
            'build_header_guard_per_translation_unit': "0",
            'build_namespace_const_internal_identity': "0",
            'build_inline_variable_shared_identity': "2",
            'build_inline_function_local_static_identity': "12",
            'build_extern_declaration_single_definition': "7",
            'build_undefined_external_link_stage': None,
            'build_duplicate_definition_link_stage': None,
            'build_odr_unevaluated_operand': "1",
            'build_template_definition_visible': None,
            'build_abi_layout_contract': "0",
        }
        bank = ROOT / 'content/questions/language_core'
        references = {}
        for path in (ROOT / 'content/cpp/topics/language_core/skills').glob('*/materials-cpp08f.json'):
            for ref in json.loads(path.read_text(encoding='utf-8'))['references']:
                references[ref['id']] = ref['example']
        self.assertEqual(len(references), len(cases))
        for question_id, expected in cases.items():
            with self.subTest(question_id=question_id):
                card = json.loads((bank / (question_id + '.json')).read_text(encoding='utf-8'))
                for kind, code in [('card', card['code']), ('help', references['cpp08f.' + question_id])]:
                    with tempfile.TemporaryDirectory(prefix='cpp08f-') as directory:
                        root = Path(directory)
                        parts = re.split(r'^// file: ([a-zA-Z0-9_]+\.(?:cpp|h))\n', code, flags=re.MULTILINE)
                        if len(parts) == 1:
                            units = {'main.cpp': code}
                        else:
                            self.assertEqual(parts[0], '')
                            units = dict(zip(parts[1::2], parts[2::2]))
                            self.assertEqual(len(units), len(parts[1::2]))
                        for name, body in units.items():
                            (root / name).write_text(body, encoding='utf-8')
                        objects = []
                        for name in units:
                            if not name.endswith('.cpp'):
                                continue
                            obj = root / (name + '.o')
                            compiled = subprocess.run(
                                [COMPILER, '-std=c++23', '-O0', '-Wall', '-Wextra', '-pedantic-errors',
                                 '-c', str(root / name), '-o', str(obj)],
                                capture_output=True, text=True, timeout=40)
                            self.assertEqual(compiled.returncode, 0, compiled.stderr)
                            objects.append(str(obj))
                        self.assertTrue(objects)
                        binary = root / 'program'
                        linked = subprocess.run([COMPILER, *objects, '-o', str(binary)],
                                                capture_output=True, text=True, timeout=40)
                        if kind == 'card' and expected is None:
                            self.assertNotEqual(linked.returncode, 0, 'expected link failure')
                            continue
                        self.assertEqual(linked.returncode, 0, linked.stderr)
                        result = subprocess.run([str(binary)], capture_output=True, text=True, timeout=5)
                        self.assertEqual(result.returncode, 0, result.stderr)
                        self.assertEqual(result.stdout, expected if kind == 'card' else '')

    def test_cpp08g_ranges_pmr_coroutines(self):
        cases = {
            'ranges_transform_lazy_iteration': "15",
            'ranges_ref_view_mutates_source': "10 20 3 ",
            'ranges_pipeline_order_take_filter': "2:246",
            'ranges_owning_view_temporary_vector': "49",
            'ranges_borrowed_span_vs_vector': "51",
            'allocator_raw_storage_construct_destroy': "ACD",
            'pmr_vector_resource_identity': "14",
            'pmr_monotonic_upstream_exhaustion': "E",
            'pmr_monotonic_deallocate_is_noop': "E",
            'pmr_copy_uses_default_resource': "16",
            'coroutine_initial_suspend_lazy_start': "ABC",
            'coroutine_suspend_resume_trace': "1X2",
            'coroutine_final_suspend_done': "01",
            'coroutine_destroy_suspended_local': "CXDE",
            'coroutine_parameter_copy_vs_reference': "38",
        }
        references = {}
        for path in (ROOT / 'content/cpp/topics').glob('*/skills/*/materials-cpp08g.json'):
            for ref in json.loads(path.read_text(encoding='utf-8'))['references']:
                references[ref['id']] = ref['example']
        self.assertEqual(len(references), len(cases))
        for question_id, expected in cases.items():
            with self.subTest(question_id=question_id):
                matches = list((ROOT / 'content/questions').glob('*/' + question_id + '.json'))
                self.assertEqual(len(matches), 1)
                card = json.loads(matches[0].read_text(encoding='utf-8'))
                for kind, code in [('card', card['code']), ('help', references['cpp08g.' + question_id])]:
                    with tempfile.TemporaryDirectory(prefix='cpp08g-') as directory:
                        root = Path(directory)
                        source, binary = root / 'main.cpp', root / 'program'
                        source.write_text(code, encoding='utf-8')
                        compiled = subprocess.run(
                            [COMPILER, '-std=c++23', '-O0', '-Wall', '-Wextra', '-pedantic-errors',
                             str(source), '-o', str(binary)], capture_output=True, text=True, timeout=40)
                        self.assertEqual(compiled.returncode, 0, compiled.stderr)
                        result = subprocess.run([str(binary)], capture_output=True, text=True, timeout=5)
                        self.assertEqual(result.returncode, 0, result.stderr)
                        self.assertEqual(result.stdout, expected if kind == 'card' else '')

    def test_cpp09a_free_recall(self):
        cases = {
            'recall_structured_binding_copy_and_alias': "5527",
            'recall_pointer_to_member_category': "11",
            'recall_exchange_move_only_owner': "47",
            'recall_unique_ptr_release_adopt': "1ADB",
            'recall_raii_return_expression_before_cleanup': "38",
            'recall_exception_mutated_object_rethrow': "5",
            'recall_noexcept_operand_not_evaluated': "123",
            'recall_array_reference_template_deduction': "31",
            'recall_if_constexpr_reference_trait': "LRC",
            'recall_atomic_fetch_or_previous_bits': "132",
            'recall_atomic_flag_test_and_clear': "010",
            'recall_promise_exception_future_get': "70",
        }
        references = {}
        for path in (ROOT / 'content/cpp/topics').glob('*/skills/*/materials-cpp09a.json'):
            for ref in json.loads(path.read_text(encoding='utf-8'))['references']:
                references[ref['id']] = ref['example']
        self.assertEqual(len(references), len(cases))
        for question_id, expected in cases.items():
            with self.subTest(question_id=question_id):
                matches = list((ROOT / 'content/questions').glob('*/' + question_id + '.json'))
                self.assertEqual(len(matches), 1)
                card = json.loads(matches[0].read_text(encoding='utf-8'))
                self.assertEqual(card['task']['type'], 'short_answer')
                self.assertEqual(card['task']['accepted_answers'], [expected])
                self.assertNotIn('options', card['task'])
                for kind, code in [('card', card['code']), ('help', references['cpp09a.' + question_id])]:
                    with tempfile.TemporaryDirectory(prefix='cpp09a-') as directory:
                        root = Path(directory)
                        source, binary = root / 'main.cpp', root / 'program'
                        source.write_text(code, encoding='utf-8')
                        compiled = subprocess.run(
                            [COMPILER, '-std=c++23', '-O0', '-pthread', '-Wall', '-Wextra',
                             '-pedantic-errors', str(source), '-o', str(binary)],
                            capture_output=True, text=True, timeout=40)
                        self.assertEqual(compiled.returncode, 0, compiled.stderr)
                        result = subprocess.run([str(binary)], capture_output=True, text=True, timeout=5)
                        self.assertEqual(result.returncode, 0, result.stderr)
                        self.assertEqual(result.stdout, expected if kind == 'card' else '')

    def test_cpp09b_defect_diagnosis(self):
        cases = {
            'debug_shift_count_width': "2",
            'debug_division_unrepresentable_quotient': "2",
            'debug_escaped_lambda_reference_capture': "4",
            'debug_initializer_list_assignment_backing_lifetime': "3",
            'debug_vector_cached_end_without_reallocation': "3",
            'debug_string_view_data_not_terminated': "3",
            'debug_distinct_mutexes_shared_counter': "data race",
            'debug_unnamed_lock_guard_full_expression': "1",
            'debug_condition_variable_wait_without_predicate': "spurious wakeup",
            'debug_pmr_resource_destruction_order': "2",
            'debug_promise_double_satisfaction': "promise_already_satisfied",
            'debug_optional_reset_stale_reference': "3",
        }
        references = {}
        for path in (ROOT / 'content/cpp/topics').glob('*/skills/*/materials-cpp09b.json'):
            for ref in json.loads(path.read_text(encoding='utf-8'))['references']:
                references[ref['id']] = ref['example']
        self.assertEqual(len(references), len(cases))
        for question_id, answer in cases.items():
            with self.subTest(question_id=question_id):
                matches = list((ROOT / 'content/questions').glob('*/' + question_id + '.json'))
                self.assertEqual(len(matches), 1)
                card = json.loads(matches[0].read_text(encoding='utf-8'))
                self.assertEqual(card['task']['type'], 'short_answer')
                self.assertEqual(card['task']['accepted_answers'][0], answer)
                self.assertNotIn('options', card['task'])
                if answer.isdigit():
                    self.assertIn('// ' + answer, card['code'])
                if question_id == 'debug_escaped_lambda_reference_capture':
                    self.assertIn('main', card['text'])
                    self.assertIn('// ' + answer, card['code'].split('int main()')[1])
                with tempfile.TemporaryDirectory(prefix='cpp09b-') as directory:
                    root = Path(directory)
                    source, binary = root / 'main.cpp', root / 'program'
                    flags = [COMPILER, '-std=c++23', '-O0', '-pthread', '-Wall',
                             '-Wextra', '-pedantic-errors']
                    # Never execute the defective snippets; a successful compile is
                    # not a proof of defined behavior or of the diagnosis.
                    source.write_text(card['code'], encoding='utf-8')
                    checked = subprocess.run(flags + ['-fsyntax-only', str(source)],
                                             capture_output=True, text=True, timeout=40)
                    self.assertEqual(checked.returncode, 0, checked.stderr)
                    source.write_text(references['cpp09b.' + question_id], encoding='utf-8')
                    compiled = subprocess.run(flags + [str(source), '-o', str(binary)],
                                              capture_output=True, text=True, timeout=40)
                    self.assertEqual(compiled.returncode, 0, compiled.stderr)
                    result = subprocess.run([str(binary)], capture_output=True, text=True, timeout=5)
                    self.assertEqual(result.returncode, 0, result.stderr)
                    self.assertEqual(result.stdout, '')

    def test_cpp09c_contracts_invariants(self):
        cases = {
            'contract_two_field_partial_update': ("7 3", "7 3"),
            'contract_commit_after_throwing_preparation': ("2", ""),
            'contract_guard_copy_duplicate_rollback': ("2", "2"),
            'contract_default_move_cross_member_invariant': ("01", "01"),
            'contract_hash_equivalent_keys_counterexample': ("11", "11"),
            'contract_lower_bound_partition_not_sorted': ("3", "3"),
            'contract_list_splice_iterator_destination': ("b", ""),
            'contract_pmr_swap_unequal_allocators': ("no", ""),
            'contract_unique_lock_release_responsibility': ("unlock", None),
            'contract_try_emplace_preserves_argument_on_hit': ("01", "01"),
        }
        references = {}
        for path in (ROOT / 'content/cpp/topics').glob('*/skills/*/materials-cpp09c.json'):
            for ref in json.loads(path.read_text(encoding='utf-8'))['references']:
                references[ref['id']] = ref['example']
        self.assertEqual(len(references), len(cases))
        for question_id, (answer, expected) in cases.items():
            with self.subTest(question_id=question_id):
                matches = list((ROOT / 'content/questions').glob('*/' + question_id + '.json'))
                self.assertEqual(len(matches), 1)
                card = json.loads(matches[0].read_text(encoding='utf-8'))
                self.assertEqual(card['task']['type'], 'short_answer')
                self.assertEqual(card['task']['accepted_answers'][0], answer)
                self.assertNotIn('options', card['task'])
                programs = [(card['code'], expected), (references['cpp09c.' + question_id], '')]
                if question_id == 'contract_list_splice_iterator_destination':
                    marker = '// ???.erase(it);'
                    self.assertEqual(card['code'].count(marker), 1)
                    self.assertTrue(card['code'].rstrip().endswith(marker + '\n}'))
                    # Check the solved program too. Never dereference it after erase.
                    solved = card['code'].replace(marker, answer + '.erase(it);\n'
                        '  assert(a.size() == 1 && a.front() == 2);\n'
                        '  assert(b.size() == 1 && b.front() == 3);')
                    programs.append(('#include <cassert>\n' + solved, ''))
                for code, output in programs:
                    with tempfile.TemporaryDirectory(prefix='cpp09c-') as directory:
                        root = Path(directory)
                        source, binary = root / 'main.cpp', root / 'program'
                        source.write_text(code, encoding='utf-8')
                        flags = [COMPILER, '-std=c++23', '-O0', '-pthread', '-Wall',
                                 '-Wextra', '-pedantic-errors']
                        if output is None:
                            checked = subprocess.run(flags + ['-fsyntax-only', str(source)],
                                                     capture_output=True, text=True, timeout=40)
                            self.assertEqual(checked.returncode, 0, checked.stderr)
                            continue
                        compiled = subprocess.run(flags + [str(source), '-o', str(binary)],
                                                  capture_output=True, text=True, timeout=40)
                        self.assertEqual(compiled.returncode, 0, compiled.stderr)
                        result = subprocess.run([str(binary)], capture_output=True, text=True, timeout=5)
                        self.assertEqual(result.returncode, 0, result.stderr)
                        self.assertEqual(result.stdout, output)

    def test_cpp09d_complex_reasoning(self):
        cases = {
            'advanced_release_sequence_relay_comparison': ("10", None),
            'advanced_release_acquire_fence_pair': ("100", None),
            'advanced_cas_stale_desired_lost_increment': ("5 5 6", None),
            'advanced_aba_live_node_stale_successor': ("BC", None),
            'advanced_atomic_shared_ptr_snapshot_lifetime': ("01", None),
            'advanced_transitive_publication_two_flags': ("1000", None),
            'advanced_coroutine_frame_borrowed_argument': ("10", None),
            'advanced_transaction_two_indexes_rollback_trace': ("0 0 1 1", "0 0 1 1"),
            'advanced_transaction_existing_keys_counterexamples': ("000", None),
            'advanced_pmr_move_assignment_resource_lifetime': ("01", None),
        }
        references = {}
        for path in (ROOT / 'content/cpp/topics').glob('*/skills/*/materials-cpp09d.json'):
            for ref in json.loads(path.read_text(encoding='utf-8'))['references']:
                references[ref['id']] = ref['example']
        self.assertEqual(len(references), len(cases))
        for question_id, (answer, expected) in cases.items():
            with self.subTest(question_id=question_id):
                matches = list((ROOT / 'content/questions').glob('*/' + question_id + '.json'))
                self.assertEqual(len(matches), 1)
                card = json.loads(matches[0].read_text(encoding='utf-8'))
                self.assertEqual(card['task']['type'], 'short_answer')
                self.assertEqual(card['task']['accepted_answers'], [answer])
                self.assertNotIn('options', card['task'])
                for code, output in [(card['code'], expected),
                                     (references['cpp09d.' + question_id], '')]:
                    with tempfile.TemporaryDirectory(prefix='cpp09d-') as directory:
                        root = Path(directory)
                        source, binary = root / 'main.cpp', root / 'program'
                        source.write_text(code, encoding='utf-8')
                        flags = [COMPILER, '-std=c++23', '-O0', '-pthread', '-Wall',
                                 '-Wextra', '-pedantic-errors']
                        if output is None:
                            checked = subprocess.run(flags + ['-fsyntax-only', str(source)],
                                                     capture_output=True, text=True, timeout=40)
                            self.assertEqual(checked.returncode, 0, checked.stderr)
                            continue
                        compiled = subprocess.run(flags + [str(source), '-o', str(binary)],
                                                  capture_output=True, text=True, timeout=40)
                        self.assertEqual(compiled.returncode, 0, compiled.stderr)
                        result = subprocess.run([str(binary)], capture_output=True, text=True, timeout=5)
                        self.assertEqual(result.returncode, 0, result.stderr)
                        self.assertEqual(result.stdout, output)

    def test_actual_card_programs(self):
        # Expected results are independently recorded by the source review, not read from the answer key.
        cases = {
            'atomic_fetch_add_returns_old_value': '57',
            'reference_alias_and_copy': '8 5',
            'reference_parameter_updates_argument': '9 11 11',
            'const_reference_observes_changes': '10',
            'compare_exchange_updates_expected': '022',
            'deferred_future_wait_for_status': '1',
            'shared_future_deferred_side_effect': '771',
            'decltype_auto_parenthesized_return': '21',
            'template_by_value_drops_top_const': '0',
            'templates_implicit_instantiation_pointer': '1',
            'unused_member_not_instantiated': 'ok',
            'shared_future_repeated_get': '77',
            'placement_new_starts_new_lifetime': '12',
            'invoke_member_data_write': '9',
            'invoke_const_member_function': '10',
            'lower_bound_first_equal_position': '1',
            'lower_bound_descending_boundary': '60',
            'span_observes_owner_changes': '18',
            'const_span_mutable_elements': '17',
            'comparator_equivalence_not_equality': '0 0 1',
            'ranges_sort_member_projection': 'cba',
            'parameter_pack_element_count': '3:3',
            'parameter_pack_expand_call': '7',
            'parameter_pack_frame_arguments': '4279',
            'sfinae_trailing_return_fallback': '3 -1',
            'fold_and_nonempty_pack': '10',
            'fold_subtraction_grouping': '12 16',
            'fold_and_empty_pack_identity': '110',
            'binary_fold_empty_pack_initial_value': '06',
            'vector_resize_adds_elements': '4 7',
            'find_missing_end_guard': 'нет',
            'vector_erase_return_next': '9 3',
            'vector_erase_filter_loop': '1 5 ',
            'map_find_without_insertion': '1 0 1',
            'map_insert_or_assign_vs_try_emplace': '2 4 1',
            'map_update_existing_stock': '3 1 8 2',
            'oop_overload_then_virtual_dispatch': 'D-int',
            'oop_dynamic_cast_pointer_failure': '01',
            'oop_nonvirtual_static_binding': 'AD',
            'oop_private_virtual_override': 'BD',
            'oop_virtual_call_in_constructor': 'BD',
            'oop_virtual_dispatch_basic': 'DD',
            'oop_encapsulation_preserves_invariant': '1 0 80',
            'oop_objects_independent_state': '73',
            'oop_public_inheritance_upcast': '7',
            'oop_static_member_shared_state': '2 2',
            'oop_this_current_object': '10',
            'oop_virtual_diamond_single_base': '1 7',
            'oop_crtp_static_dispatch': 'CS',
            'oop_vector_base_slices_derived': 'BD',
            'block_scope_destruction_order': 'BCA',
            'pointer_reference_share_object': '9 9',
            'unique_ptr_make_get_observe': '8 1',
            'unique_ptr_reset_destroys_now': 'AD1',
            'raii_unique_ptr_caught_exception': 'ARC',
            # The displayed program is defined: the question asks about a
            # hypothetical post-reset read. Never add that invalid read here.
            'unique_ptr_borrow_across_owner_move': '',
            'move_named_rvalue_reference_is_lvalue': 'CM',
            'move_cast_does_not_transfer_resource': '1 42',
            'move_string_reuse_after_move': 'alpha beta',
            'move_optional_engagement_vs_payload': '101',
            'move_forward_preserves_overload': 'LR',
            'move_forward_preserves_const': 'MC',
            'move_class_template_fixed_rvalue_parameter': '01',
            'move_const_rvalue_not_forwarding': '01',
            'move_reference_collapsing_alias': '110',
            'move_auto_reference_deduction': '5 10',
            'move_unconditional_move_in_relay': '0',
            'move_repeat_explicit_source_contract': '9 -1 -1',
            'move_return_explicit_move_disables_nrvo': 'M',
            'move_if_noexcept_copy_fallback': 'C',
            'concurrency_unique_lock_deferred': '010',
            'concurrency_cv_predicate_initial_true': '4',
            'concurrency_producer_consumer_drain': '10 0',
            'concurrency_bounded_slot_backpressure': '123 0',
            'concurrency_stop_aware_wait': '-1 0',
            'concurrency_scoped_lock_transfer': '90 110',
            'special_members_default_ctor_suppressed': '01',
            'special_members_default_ctor_restored': '11',
            'special_members_destructor_suppresses_move': 'C',
            'special_members_explicit_move_restores_member_move': 'M',
            'special_members_move_declaration_deletes_copy': '01',
            'special_members_unique_ptr_member_deletes_copy': '01',
            'special_members_deleted_move_blocks_copy_fallback': '10',
            'special_members_copy_assignment_trace': 'CA',
            'special_members_const_member_deletes_assignment': '10',
            'special_members_reference_member_deletes_assignment': '10',
            'special_members_move_assignment_member_trace': 'M',
            'special_members_rule_zero_unique_ptr_move': '18',
            'special_members_raw_pointer_alias_copy': '9',
            'special_members_copy_before_commit_failure': '7',
            'special_members_assignment_partial_commit_failure': '83',
        }
        bank = {q['id']: q for p in (ROOT / 'content/questions').rglob('*.json')
                for q in [json.loads(p.read_text(encoding='utf-8'))]}
        with tempfile.TemporaryDirectory(prefix='cpp-recall-reviewed-examples-') as directory:
            for question_id, expected in cases.items():
                with self.subTest(question_id=question_id):
                    source = Path(directory) / f'{question_id}.cc'
                    binary = Path(directory) / question_id
                    source.write_text(bank[question_id]['code'], encoding='utf-8')
                    compiled = subprocess.run(
                        [COMPILER, '-std=c++23', '-pthread', '-Wall', '-Wextra', '-pedantic-errors',
                         str(source), '-o', str(binary)], capture_output=True, text=True, timeout=40,
                        check=False)
                    self.assertEqual(compiled.returncode, 0, compiled.stderr)
                    executed = subprocess.run([str(binary)], capture_output=True, text=True,
                                              timeout=5, check=False)
                    self.assertEqual(executed.returncode, 0, executed.stderr)
                    self.assertEqual(executed.stdout, expected)


def run_group(group):
    # Derive groups from discovered methods so future examples cannot silently
    # disappear from CTest. Direct invocation still runs the entire suite.
    names = unittest.defaultTestLoader.getTestCaseNames(ReviewedExamplesTest)

    def category(name):
        if name.startswith('test_r3_'):
            return 'theory'
        if name.startswith('test_cpp') and name[8:10].isdigit():
            return 'recent'
        if name == 'test_actual_card_programs':
            return 'programs'
        return 'legacy'

    selected = [name for name in names if category(name) == group]
    if not selected:
        raise SystemExit('empty or unknown reviewed example group: ' + group)
    suite = unittest.TestSuite(ReviewedExamplesTest(name) for name in selected)
    return 0 if unittest.TextTestRunner(verbosity=2).run(suite).wasSuccessful() else 1


if __name__ == '__main__':
    if len(sys.argv) == 3 and sys.argv[1] == '--group':
        sys.exit(run_group(sys.argv[2]))
    unittest.main()
