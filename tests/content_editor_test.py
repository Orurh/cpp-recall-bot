"""Exercise the editorial CLI using isolated authoring fixtures and the real bank."""
import hashlib
import json
from pathlib import Path
import subprocess
import shutil
import sys
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
CLI = ROOT / "scripts/content_editor.py"
NATIVE = ROOT / "build/content_check"
if len(sys.argv) > 1 and sys.argv[1].startswith("--content-check="):
    NATIVE = Path(sys.argv.pop(1).split("=", 1)[1]).resolve()


def digest(value):
    return hashlib.sha256(json.dumps(value, ensure_ascii=False, sort_keys=True,
                                     separators=(",", ":")).encode("utf-8")).hexdigest()


def write(root, relative, value):
    path = root / relative
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(value, ensure_ascii=False, indent=2), encoding="utf-8")
    return path


class EditorialCliTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        # Synthetic fixtures intentionally use a fake skill and cannot pass the
        # real bank validator. This stub checks the invocation only; RealBankTest
        # separately exercises the actual C++ executable against a copied bank.
        self.validator = self.root / "validator"
        self.validator.write_text(
            "#!/usr/bin/env python3\nimport sys\n"
            "assert len(sys.argv) == 3 and sys.argv[1] == '--questions-only'\n",
            encoding="utf-8")
        self.validator.chmod(0o755)
        self.source = "https://timsong-cpp.github.io/cppwp/n4950/basic.life"
        self.card = {
            "id": "sample_card", "public_id": "CR-000001", "topic": "core",
            "skill_id": "core.lifetime", "question_family_id": "core.lifetime.sample",
            "standard": "C++23", "kind": "theory", "level": 2,
            "evidence_type": "recognition", "transfer": False,
            "tags": ["lifetime"], "text": "Время жизни объекта",
            "task": {"type": "matching"}, "explanation": "Explanation",
            "source": self.source,
        }
        self.revision = digest(self.card)
        self.card_path = write(self.root, "content/questions/core/sample.json", self.card)
        write(self.root, "content/question_registry.json",
              {"sample_card": "CR-000001", "reserved_card": "CR-000002"})
        article = {
            "catalog_order": 0, "id": "sample.help", "title": "Help",
            "principle": "Rule", "mechanism": "Mechanism", "example": "Example",
            "common_mistake": "Mistake", "sources": [self.source],
            "source_kind": "cpp_standard",
        }
        material = {
            "schema_version": 1, "skill_id": "core.lifetime",
            "references": [article],
            "theory": [dict(article, id="sample.theory", primary=True)],
            "theory_bindings": [],
            "reference_bindings": [{"catalog_order": 0, "question_id": "sample_card",
                                    "content_revision": self.revision,
                                    "reference_ids": ["sample.help"]}],
        }
        write(self.root, "content/cpp/topics/core/skills/core.lifetime/materials.json", material)
        document = {
            "schema_version": 1, "reviewed_at": "2026-10-26",
            "standard_document": "N4950", "scope": "Test",
            "reviewer": {"name": "Test", "mode": "self_review", "independent": False},
        }
        record = {key: self.card[key] for key in (
            "public_id", "skill_id", "question_family_id", "standard")}
        record.update(question_id="sample_card", content_revision=self.revision,
                      decision="accepted", rationale="Test", sources=[self.source])
        write(self.root, "docs/reviews/content/2026-10-26-test.json",
              dict(document, reviews=[record]))
        initial = write(self.root, "docs/reviews/references/2026-10-26-bindings.json",
                        dict(document, references=[{"id": "sample.help", "content_revision": digest({
                            key: value for key, value in article.items()
                            if key not in ("catalog_order", "source_kind")})}],
                             cards=[{"question_id": "sample_card", "public_id": "CR-000001",
                                     "content_revision": self.revision,
                                     "reference_ids": ["sample.help"], "rationale": "Test"}]))
        write(self.root, "tests/fixtures/reference_review_history.json",
              {"schema_version": 1, "reviews": [{"file": initial.name,
                 "sha256": hashlib.sha256(initial.read_bytes()).hexdigest()}]})
        write(self.root, "tests/fixtures/learning_materials_legacy.json",
              {"questions": [{"id": "sample_card", "revision": self.revision}]})

    def run_cli(self, *args, success=True):
        if args[0] == "record-review" and "--content-check" not in args:
            args = (*args, "--content-check", str(self.validator))
        result = subprocess.run([sys.executable, str(CLI), "--repo", str(self.root), *args],
                                capture_output=True, text=True, encoding="utf-8", check=False)
        self.assertEqual(result.returncode, 0 if success else 1, result.stderr)
        return json.loads(result.stdout) if success else result.stderr

    def snapshot(self):
        return {str(path.relative_to(self.root)): path.read_bytes()
                for path in self.root.rglob("*") if path.is_file()}

    def test_inspect_filter_check_and_plan_without_writes(self):
        before = self.snapshot()
        detail = self.run_cli("show", "CR-000001")
        self.assertEqual(detail, self.run_cli("show", "sample_card"))
        self.assertEqual(detail["summary"]["content_revision"], self.revision)
        self.assertEqual(detail["summary"]["review"]["status"], "accepted_revision")
        self.assertEqual(detail["summary"]["reference_status"], "matched")
        self.assertEqual(detail["summary"]["theory_origin"], "primary")
        self.assertEqual(detail["references"][0]["id"], "sample.help")
        self.assertEqual(detail["theory"]["id"], "sample.theory")
        self.assertEqual(len(detail["review_history"]["card"]), 1)
        self.assertEqual(len(detail["review_history"]["reference"]), 1)
        self.assertEqual(len(self.run_cli("list", "--topic", "core", "--skill", "core.lifetime",
                                          "--query", "ВРЕМЯ")), 1)
        self.assertEqual(self.run_cli("list", "--missing-reference"), [])
        self.assertEqual(self.run_cli("list", "--stale"), [])
        self.assertEqual(self.run_cli("list", "--family", "unknown"), [])
        self.assertEqual(self.run_cli("check")["status"], "matched")
        self.assertIn("unknown card", self.run_cli("show", "CR-000002", success=False))
        self.assertEqual(before, self.snapshot())

        candidate = write(self.root, "candidate.json", dict(self.card, text="Changed"))
        before = self.snapshot()
        plan = self.run_cli("plan-edit", "CR-000001", str(candidate))
        self.assertTrue(plan["changed"])
        self.assertFalse(plan["applied"])
        self.assertEqual(plan["previous_content_revision"], self.revision)
        self.assertEqual(plan["candidate_content_revision"], digest(dict(self.card, text="Changed")))
        self.assertIn("+", plan["diff"])
        self.assertEqual(before, self.snapshot())
        unchanged = self.run_cli("plan-edit", "sample_card", str(self.card_path))
        self.assertFalse(unchanged["changed"])
        self.assertEqual(unchanged["diff"], "")

    def test_new_draft_reserves_next_number_only_on_explicit_application(self):
        candidate = dict(self.card, id="new_card", public_id=None, text="New question")
        candidate_path = write(self.root, "candidate.json", candidate)
        before = self.snapshot()
        plan = self.run_cli("prepare-new", str(candidate_path), "--reference", "sample.help")
        self.assertEqual(plan["public_id"], "CR-000003")
        self.assertEqual(plan["status"], "unreviewed_draft")
        self.assertEqual(plan["review_templates"]["card"]["reviews"][0]["decision"], "pending")
        self.assertEqual(before, self.snapshot())
        plan_path = write(self.root, "plan.json", plan)
        before = self.snapshot()

        # Tampering with a path or reviewed template must invalidate the plan.
        tampered = json.loads(json.dumps(plan))
        tampered["changes"][0]["path"] = "../outside.json"
        tampered_path = write(self.root, "tampered.json", tampered)
        before = self.snapshot()
        self.assertIn("stale", self.run_cli("apply-draft", str(tampered_path),
                                           "--accept-unreviewed", success=False))
        self.assertEqual(before, self.snapshot())
        result = self.run_cli("apply-draft", str(plan_path), "--accept-unreviewed")
        self.assertFalse(result["publication_ready"])
        registry = json.loads((self.root / "content/question_registry.json").read_text())
        self.assertEqual(registry["new_card"], "CR-000003")
        self.assertEqual(registry["reserved_card"], "CR-000002")
        detail = self.run_cli("show", "CR-000003")
        self.assertEqual(detail["summary"]["review"]["status"], "missing")
        self.assertEqual(detail["summary"]["reference_status"], "missing")
        self.assertEqual(detail["summary"]["reference_ids"], ["sample.help"])
        self.assertEqual(detail["summary"]["content_revision"], plan["candidate_content_revision"])
        self.assertEqual(detail["review_history"], {"card": [], "reference": []})
        self.assertIn("review", self.run_cli("check", success=False))
        for path, value in before.items():
            if path.startswith("docs/reviews/") or path.startswith("tests/fixtures/"):
                self.assertEqual(self.snapshot()[path], value)

    def test_edit_draft_preserves_order_and_requires_fresh_plan(self):
        candidate_path = write(self.root, "candidate.json", dict(self.card, text="Changed"))
        plan = self.run_cli("prepare-edit", "CR-000001", str(candidate_path))
        self.assertEqual(plan["public_id"], "CR-000001")
        self.assertEqual(plan["review_templates"]["card"]["replaces_card_revisions"],
                         {"sample_card": self.revision})
        ref = plan["review_templates"]["reference"]["cards"][0]
        self.assertEqual(ref["previous_content_revision"], self.revision)
        self.assertEqual(ref["previous_reference_ids"], ["sample.help"])
        self.assertEqual(len(plan["changes"]), 2)
        plan_path = write(self.root, "plan.json", plan)
        # Even a formatting-only edit changes the raw file precondition.
        original_bytes = self.card_path.read_bytes()
        self.card_path.write_bytes(original_bytes + b"\n")
        before = self.snapshot()
        self.assertIn("stale", self.run_cli("apply-draft", str(plan_path),
                                           "--accept-unreviewed", success=False))
        self.assertEqual(before, self.snapshot())
        self.card_path.write_bytes(original_bytes)

        for flags in (("--reference", "unknown"), ("--reference", "sample.help",
                     "--reference", "sample.help"), ("--no-reference",)):
            before = self.snapshot()
            self.run_cli("prepare-edit", "sample_card", str(candidate_path), *flags, success=False)
            self.assertEqual(before, self.snapshot())
        result = self.run_cli("apply-draft", str(plan_path), "--accept-unreviewed")
        self.assertEqual(result["status"], "applied_unreviewed_draft")
        detail = self.run_cli("show", "sample_card")
        self.assertEqual(detail["summary"]["review"]["status"], "stale")
        self.assertEqual(detail["reference_binding"]["catalog_order"], 0)
        self.assertEqual(detail["reference_binding"]["content_revision"],
                         plan["candidate_content_revision"])
        self.assertEqual(len(detail["review_history"]["card"]), 1)
        self.assertEqual(len(detail["review_history"]["reference"]), 1)
        self.run_cli("check", success=False)

    def test_explicit_review_round_trip_and_rejection(self):
        candidate = write(self.root, "candidate.json", dict(self.card, text="Reviewed new text"))
        plan = self.run_cli("prepare-edit", "sample_card", str(candidate))
        plan_path = write(self.root, "plan.json", plan)
        self.run_cli("apply-draft", str(plan_path), "--accept-unreviewed")
        review = self.run_cli("prepare-review", "CR-000001")
        self.assertEqual(review["card_review"]["decision"], "pending")
        self.assertEqual(review["previous_card_revision"], self.revision)
        self.assertEqual(review["previous_reference"]["reference_ids"], ["sample.help"])
        self.assertEqual(review["content_revision"], plan["candidate_content_revision"])
        review.update(reviewed_at="2026-11-29", reviewer="Test reviewer", scope="Exact draft")
        review_path = write(self.root, "review.json", review)
        before = self.snapshot()
        self.run_cli("record-review", str(review_path), "--confirm-reviewed", success=False)
        self.assertEqual(before, self.snapshot())

        review["card_review"] = {"decision": "accepted", "rationale": "Reviewed card",
                                 "sources": [self.source]}
        review["reference_review"] = {"decision": "accepted", "rationale": "Reviewed help"}
        for invalid in (
            dict(review, content_revision="a" * 64),
            dict(review, previous_card_revision="b" * 64),
            dict(review, reference_ids=[]),
            dict(review, reviewed_at="2026-10-01"),
            dict(review, reviewer=" "),
            dict(review, card_review=dict(review["card_review"], sources=["https://example.com"])),
            dict(review, reference_review=dict(review["reference_review"], rationale="")),
        ):
            path = write(self.root, "invalid.json", invalid)
            before = self.snapshot()
            self.run_cli("record-review", str(path), "--confirm-reviewed", success=False)
            self.assertEqual(before, self.snapshot())

        review_path = write(self.root, "review.json", review)
        before = self.snapshot()
        result = self.run_cli("record-review", str(review_path), "--confirm-reviewed")
        self.assertFalse(result["independent"])
        self.assertFalse(result["publication_ready"])
        self.assertEqual(len(result["paths"]), 2)
        after = self.snapshot()
        self.assertEqual(set(after) - set(before), set(result["paths"]))
        self.assertTrue(all(after[key] == value for key, value in before.items()))
        self.assertEqual(self.run_cli("check")["status"], "matched")
        self.assertEqual(len(self.run_cli("show", "sample_card")["review_history"]["card"]), 2)
        self.run_cli("record-review", str(review_path), "--confirm-reviewed", success=False)
        self.assertEqual(after, self.snapshot())

    def test_review_pins_selected_article_content(self):
        candidate = write(self.root, "candidate.json", dict(self.card, text="Reviewed new text"))
        plan = self.run_cli("prepare-edit", "sample_card", str(candidate))
        self.run_cli("apply-draft", str(write(self.root, "plan.json", plan)), "--accept-unreviewed")
        review = self.run_cli("prepare-review", "sample_card")
        self.assertEqual(set(review["reference_revisions"]), {"sample.help"})
        review.update(reviewed_at="2026-11-29", reviewer="Test reviewer", scope="Exact draft")
        review["card_review"] = {"decision": "accepted", "rationale": "Reviewed card",
                                 "sources": [self.source]}
        review["reference_review"] = {"decision": "accepted", "rationale": "Reviewed help"}
        review_path = write(self.root, "review.json", review)
        # A missing native executable is a hard failure, not a Python fallback.
        before = self.snapshot()
        self.assertIn("build content_check", self.run_cli(
            "record-review", str(review_path), "--confirm-reviewed",
            "--content-check", str(self.root / "missing"), success=False))
        self.assertEqual(before, self.snapshot())

        material_path = self.root / "content/cpp/topics/core/skills/core.lifetime/materials.json"
        material = json.loads(material_path.read_text(encoding="utf-8"))
        material["references"][0]["mechanism"] = "Changed without a new ID"
        material_path.write_text(json.dumps(material), encoding="utf-8")
        before = self.snapshot()
        self.assertIn("reference article", self.run_cli(
            "record-review", str(review_path), "--confirm-reviewed", success=False))
        self.assertIn("reference article", self.run_cli("prepare-review", "sample_card", success=False))
        self.assertEqual(before, self.snapshot())

    def test_new_card_review_has_no_predecessors(self):
        candidate = write(self.root, "candidate.json", dict(self.card, id="new_card", public_id=None))
        plan = self.run_cli("prepare-new", str(candidate))
        self.run_cli("apply-draft", str(write(self.root, "plan.json", plan)), "--accept-unreviewed")
        review = self.run_cli("prepare-review", "CR-000003")
        self.assertIsNone(review["previous_card_revision"])
        self.assertIsNone(review["previous_reference"])
        review.update(reviewed_at="2026-11-29", reviewer="Test reviewer", scope="New card")
        review["card_review"] = {"decision": "accepted", "rationale": "New card reviewed",
                                 "sources": [self.source]}
        review["reference_review"] = {"decision": "accepted", "rationale": "No relevant article"}
        result = self.run_cli("record-review", str(write(self.root, "review.json", review)),
                              "--confirm-reviewed")
        for path in result["paths"]:
            document = json.loads((self.root / path).read_text())
            if "reviews" in document:
                self.assertEqual(document["replaces_card_revisions"], {})
            else:
                self.assertNotIn("previous_content_revision", document["cards"][0])
        self.assertEqual(self.run_cli("check")["cards"], 2)

    def test_new_draft_rejects_reserved_ids_and_unknown_skills(self):
        for candidate in (
            dict(self.card, id="reserved_card", public_id=None),
            dict(self.card, id="new_card", public_id="CR-000099"),
            dict(self.card, id="new_card", public_id=None, skill_id="unknown.skill"),
            dict(self.card, id="../escape", public_id=None),
        ):
            path = write(self.root, "candidate.json", candidate)
            before = self.snapshot()
            self.run_cli("prepare-new", str(path), success=False)
            self.assertEqual(before, self.snapshot())

    def test_stale_revision_and_identity_change(self):
        candidate = write(self.root, "candidate.json", dict(self.card, public_id="CR-000002"))
        before = self.snapshot()
        self.assertIn("protected identity", self.run_cli("plan-edit", "sample_card",
                                                         str(candidate), success=False))
        self.assertEqual(before, self.snapshot())
        write(self.root, "content/questions/core/sample.json", dict(self.card, text="Edited"))
        before = self.snapshot()
        row = self.run_cli("show", "sample_card")["summary"]
        self.assertEqual(row["review"]["status"], "stale")
        self.assertEqual(row["reference_status"], "stale")
        self.assertEqual(len(self.run_cli("list", "--stale")), 1)
        self.assertIn("stale", self.run_cli("check", success=False))
        self.assertEqual(before, self.snapshot())


class RealBankTest(unittest.TestCase):
    def test_current_bank_is_inspectable(self):
        def run(*args):
            result = subprocess.run([sys.executable, str(CLI), *args], cwd=ROOT,
                                    capture_output=True, text=True, encoding="utf-8", check=False)
            self.assertEqual(result.returncode, 0, result.stderr)
            return json.loads(result.stdout)

        rows = run("list")
        self.assertGreater(len(rows), 0)
        self.assertEqual(run("check")["cards"], len(rows))
        self.assertEqual(run("show", rows[0]["public_id"])["summary"], rows[0])


    def test_native_validation_rejects_invalid_key_before_recording(self):
        self.assertTrue(NATIVE.is_file(), "build content_check before running integration tests")
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            for path in ("content", "docs/reviews", "tests/fixtures"):
                shutil.copytree(ROOT / path, root / path)

            def run(*args, success=True):
                result = subprocess.run([sys.executable, str(CLI), "--repo", str(root), *args],
                                        cwd=ROOT, capture_output=True, text=True, encoding="utf-8")
                self.assertEqual(result.returncode, 0 if success else 1, result.stderr)
                return json.loads(result.stdout) if success else result.stderr

            rows = run("list")
            card = next(
                value for row in rows
                if row["reference_ids"]
                for value in [json.loads((root / row["path"]).read_text(encoding="utf-8"))]
                if value["task"]["type"] == "single_choice"
                and value.get("source", "").startswith("https://timsong-cpp.github.io/cppwp/n4950/"))

            def prepare(candidate):
                path = write(root, "candidate.json", candidate)
                plan = run("prepare-edit", card["id"], str(path))
                run("apply-draft", str(write(root, "plan.json", plan)), "--accept-unreviewed")
                review = run("prepare-review", card["id"])
                review.update(reviewed_at="2099-01-01", reviewer="Integration test", scope="Disposable fixture")
                review["card_review"] = {"decision": "accepted", "rationale": "Test fixture",
                                         "sources": [card["source"]]}
                review["reference_review"] = {"decision": "accepted", "rationale": "Test fixture"}
                return write(root, "review.json", review)

            # First demonstrate the real native validator accepts a structurally
            # valid edited bank. No review is written to the source repository.
            valid = dict(card, text=card["text"] + " (Тестовая редакция)")
            review = prepare(valid)
            run("record-review", str(review), "--confirm-reviewed", "--content-check", str(NATIVE))
            self.assertEqual(run("check")["status"], "matched")

            invalid = dict(valid, task=dict(valid["task"], correct_option_id="nonexistent_test_key"))
            review = prepare(invalid)
            def journal_bytes():
                return {str(path.relative_to(root)): path.read_bytes()
                        for path in (root / "docs/reviews").rglob("*.json")}
            before = journal_bytes()
            error = run("record-review", str(review), "--confirm-reviewed",
                        "--content-check", str(NATIVE), success=False)
            self.assertIn("native question validation failed", error)
            self.assertIn("correct_option_id", error)
            self.assertEqual(journal_bytes(), before)


if __name__ == "__main__":
    unittest.main()
