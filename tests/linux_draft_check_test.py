"""Exercise the native draft CLI without a registry or review directory."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile

checker = Path(sys.argv[1]).resolve()
card = {
    "id": "linux.fixture.draft", "public_id": "CR-990001",
    "subject_id": "linux", "topic": "linux.process_io",
    "skill_id": "linux.process_io.descriptors",
    "question_family_id": "linux.process_io.descriptors.fixture",
    "evidence_type": "application", "transfer": False,
    "kind": "theory", "level": 2, "standard": "Linux man-pages 6.15",
    "tags": ["fixture"], "text": "Fixture",
    "task": {"type": "short_answer", "grading": "literal", "accepted_answers": ["a + b"]},
    "explanation": "Fixture",
    "source": "https://man7.org/linux/man-pages/man2/open.2.html",
    "source_section": "DESCRIPTION",
}


def run(*args):
    return subprocess.run([str(checker), *map(str, args)], capture_output=True, text=True)


with tempfile.TemporaryDirectory() as directory:
    path = Path(directory) / "draft.json"

    def check(expected, message):
        path.write_text(json.dumps(card), encoding="utf-8")
        result = run("--linux-draft", path)
        if (result.returncode == 0) != expected or message not in result.stdout + result.stderr:
            raise AssertionError((result.returncode, result.stdout, result.stderr))

    check(True, "linux-draft-check: OK")
    for key in (" a + b", "a + b ", "\t", "a + b\n", "\ra + b", "a + b\f", "\va + b"):
        card["task"]["accepted_answers"] = [key]
        check(False, "surrounding ASCII whitespace")
    card["task"]["accepted_answers"] = ["a + b"]
    card["subject_id"] = "cpp"
    check(False, "subject")
    assert run("--linux-draft").returncode != 0
    assert run("--linux-draft", path, "extra").returncode != 0
    assert run("--linux-draft", path.with_name("missing.json")).returncode != 0
    assert list(Path(directory).iterdir()) == [path]
print("Linux draft CLI: PASS")
