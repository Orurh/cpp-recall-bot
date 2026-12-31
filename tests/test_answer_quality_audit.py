"""Focused regression tests for heuristic card and pre-answer help audit."""
from __future__ import annotations

import json
from pathlib import Path
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from scripts.audit_answer_quality import audit, markdown  # noqa: E402


class AnswerQualityAuditTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        (self.root / "content/questions/demo").mkdir(parents=True)
        (self.root / "content/cpp/topics/demo/skills/demo.skill").mkdir(parents=True)

    def build(self, options, correct="b", text="Что выведет программа?", article=None):
        q = {
            "id": "sample", "public_id": "CR-TEST", "topic": "demo",
            "level": 2, "evidence_type": "application", "text": text,
            "task": {"type": "single_choice", "correct_option_id": correct,
                     "options": [{"id": chr(97 + i), "text": item}
                                 for i, item in enumerate(options)]},
        }
        (self.root / "content/questions/demo/sample.json").write_text(
            json.dumps(q, ensure_ascii=False), encoding="utf-8")
        refs = [] if article is None else [{
            "id": "help.sample", "title": "Помощь", "principle": article,
            "mechanism": "", "example": "", "common_mistake": "",
        }]
        binds = [] if article is None else [
            {"question_id": "sample", "reference_ids": ["help.sample"]}]
        (self.root / "content/cpp/topics/demo/skills/demo.skill/materials.json").write_text(
            json.dumps({"references": refs, "reference_bindings": binds},
                       ensure_ascii=False), encoding="utf-8")
        return {entry["category"] for entry in audit(self.root)["findings"]}

    def test_neutral_choices(self):
        kinds = self.build(["MM", "CM", "CC", "Ошибка компиляции"])
        self.assertEqual(kinds, set())

    def test_correct_choice_has_unique_rationale(self):
        kinds = self.build([
            "Программа не компилируется",
            "Печатает 5: это происходит из-за вызова копирующего конструктора",
            "Печатает 7",
            "Неопределённое поведение",
        ])
        self.assertIn("asymmetric_rationale", kinds)

    def test_multiple_explained_choices(self):
        kinds = self.build([
            "5: оба слагаемых постоянны",
            "7: используется старое значение",
            "9: значение уже обновилось",
            "Код не компилируется: тип не совпадает",
        ])
        self.assertIn("rationales_in_choices", kinds)

    def test_before_answer_full_solution_is_flagged(self):
        full = "Перемещение заменяется копированием при потенциально бросающем конструкторе"
        kinds = self.build(["Ошибка компиляции", full, "Перемещение",
                            "Неопределённое поведение"], article=full)
        self.assertIn("help_repeats_answer", kinds)

    def short_answer(self, text, answers, code=None):
        self.build(["MM", "CM", "CC", "Ошибка компиляции"])
        path = self.root / "content/questions/demo/sample.json"
        card = json.loads(path.read_text(encoding="utf-8"))
        card.update(text=text, code=code,
                    task={"type": "short_answer", "accepted_answers": answers})
        path.write_text(json.dumps(card), encoding="utf-8")
        return audit(self.root)

    def test_short_answer_identifier_in_stem(self):
        report = self.short_answer("Метод try_lock() вернул false. Назовите метод.",
                                   ["try_lock", " try_lock ", "lock"])
        self.assertEqual(report["counts"]["short_answer"], 1)
        self.assertEqual(report["counts"]["short_answer_identifier_in_stem"], 1)
        self.assertEqual([f["category"] for f in report["findings"]],
                         ["short_answer_identifier_in_stem"])
        self.assertIn("try_lock", report["findings"][0]["detail"])
        self.assertIn("short_answer_identifier_in_stem", markdown(report))

    def test_short_answer_identifier_boundaries_and_scope(self):
        report = self.short_answer("try_lock_for(), TRY_LOCK, число 1234 и int.",
                                   ["try_lock", "lock", "1234", "int", "try_lock()"],
                                   code="mutex.try_lock();")
        self.assertEqual(report["findings"], [])

    def test_actual_try_lock_prompt_does_not_name_answer(self):
        path = ROOT / "content/questions/concurrency/concurrency_try_lock_failure_ownership.json"
        card = json.loads(path.read_text(encoding="utf-8"))
        self.assertEqual(card["task"]["accepted_answers"], ["try_lock"])
        self.assertEqual(card["text"],
                         "Поток не владеет std::mutex. Предыдущая неблокирующая попытка захвата "
                         "завершилась неудачно. Какой метод std::mutex нужно вызвать для новой "
                         "неблокирующей попытки захвата? Введите имя метода без скобок.")
        self.assertEqual(self.short_answer(card["text"], card["task"]["accepted_answers"])["findings"], [])

    def test_learning_support_reports_all_task_types(self):
        self.build(["MM", "CM", "CC", "Ошибка компиляции"])
        qpath = self.root / "content/questions/demo/sample.json"
        q = json.loads(qpath.read_text())
        q.update(skill_id="demo.skill", question_family_id="demo.skill.sample",
                 task={"type": "matching"}, explanation="   ")
        qpath.write_text(json.dumps(q), encoding="utf-8")
        support = audit(self.root)["learning_support"]
        self.assertEqual(support["counts"], {"missing_reference": 1, "missing_theory": 1,
                                             "missing_explanation": 1})
        self.assertEqual(support["gaps"][0]["id"], "sample")
        q["explanation"] = "Проверенное объяснение"
        qpath.write_text(json.dumps(q), encoding="utf-8")
        mpath = self.root / "content/cpp/topics/demo/skills/demo.skill/materials.json"
        mpath.write_text(json.dumps({"skill_id": "demo.skill",
            "references": [{"id": "help.sample"}],
            "reference_bindings": [{"question_id": "sample", "reference_ids": ["help.sample"]}],
            "theory": [{"id": "theory.sample", "primary": False}],
            "theory_bindings": [{"question_family_id": "demo.skill.sample",
                                  "theory_id": "theory.sample"}]}), encoding="utf-8")
        self.assertEqual(audit(self.root)["learning_support"]["gaps"], [])

    def test_only_effective_theory_is_checked_for_solution_copy(self):
        self.short_answer("Введите число.", ["7"])
        qpath = self.root / "content/questions/demo/sample.json"
        card = json.loads(qpath.read_text())
        solution = "В последней строке получается семь, потому что индекс уже увеличен."
        card.update(skill_id="demo.skill", question_family_id="demo.skill.sample",
                    explanation=solution)
        qpath.write_text(json.dumps(card), encoding="utf-8")
        folder = self.root / "content/cpp/topics/demo/skills/demo.skill"
        # A successor may live in a different file from its binding.
        binding = {"question_family_id": card["question_family_id"], "theory_id": "specific"}
        common = {"skill_id": card["skill_id"], "references": [], "reference_bindings": []}
        (folder / "materials-extra.json").write_text(json.dumps(dict(common, theory=[
            {"id": "default", "primary": True, "mechanism": solution},
            {"id": "specific", "primary": False, "mechanism": "Проверь порядок вычислений."},
            {"id": "old", "primary": False, "mechanism": "Общий принцип. " + solution},
        ])), encoding="utf-8")

        def findings(bindings):
            (folder / "materials.json").write_text(
                json.dumps(dict(common, theory_bindings=bindings)), encoding="utf-8")
            return audit(self.root)["findings"]

        self.assertEqual(findings([binding]), [])
        self.assertEqual([item["category"] for item in findings([])],
                         ["theory_repeats_explanation"])
        binding["theory_id"] = "old"
        self.assertIn("old", findings([binding])[0]["detail"])
        self.assertIn("theory_repeats_explanation", markdown(audit(self.root)))
        card.update(task={"type": "matching"})
        qpath.write_text(json.dumps(card), encoding="utf-8")
        self.assertEqual(len(findings([binding])), 1)
        card.update(explanation="   ")
        qpath.write_text(json.dumps(card), encoding="utf-8")
        self.assertEqual(findings([binding]), [])

    def test_reviewed_principles_do_not_reproduce_the_solution(self):
        reviewed = {"CR-000361", "CR-000362", "CR-000425", "CR-000441", "CR-000447", "CR-000448"}
        report = audit(ROOT)
        self.assertFalse([item for item in report["findings"]
                          if item["public_id"] in reviewed and item["category"] == "theory_repeats_explanation"])

    def test_no_content_changes(self):
        options = ["MM", "CM", "CC", "Ошибка компиляции"]
        path = self.root / "content/questions/demo/sample.json"
        self.build(options)
        before = path.read_bytes()
        audit(self.root)
        self.assertEqual(path.read_bytes(), before)


if __name__ == "__main__":
    unittest.main()
