"""Regression tests for the Linux source gate (synthetic data only)."""
import copy
import io
from pathlib import Path
import sys
import tarfile
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
import validate_linux_sources as gate


class LinuxSourceTests(unittest.TestCase):
    def setUp(self):
        self.index = {p: {"DESCRIPTION", "RETURN VALUE"} for p in gate.PAGES}
        self.card = dict(id="linux.fixture", subject_id="linux", standard=gate.RELEASE,
                         source=gate.SOURCE_PREFIX + "open.2.html",
                         source_section="DESCRIPTION", public_id="CR-990001",
                         skill_id="fixture", question_family_id="fixture", text="fixture")
        self.review = {k: self.card[k] for k in (
            "public_id", "standard", "source", "source_section", "skill_id", "question_family_id")}
        self.review.update(decision="accepted", content_revision=gate.canonical_digest(self.card),
                           archive_sha256=gate.ARCHIVE_SHA256, reviewer_mode="self_review",
                           rationale="Synthetic fixture only")

    def check(self, card=None, review=None):
        return gate.validate_cards([self.card if card is None else card],
                                   {"linux.fixture": self.review if review is None else review},
                                   self.index)

    def test_valid_and_empty(self):
        self.assertEqual(self.check(), 1)
        self.assertEqual(gate.validate_cards([], {}, self.index), 0)

    def test_headings(self):
        self.assertEqual(gate.sections_from_roff('.SH DESCRIPTION\n.SS NOTES\n.SH "RETURN VALUE"\n'),
                         {"DESCRIPTION", "RETURN VALUE"})

    def test_absent_section_even_with_updated_review(self):
        self.card["source_section"] = "NOTES"
        self.review["source_section"] = "NOTES"
        self.review["content_revision"] = gate.canonical_digest(self.card)
        with self.assertRaisesRegex(ValueError, "absent"):
            self.check()

    def test_wrong_url(self):
        self.card["source"] += "?version=6.15"
        with self.assertRaisesRegex(ValueError, "absent"):
            self.check()

    def test_stale_review(self):
        card = copy.deepcopy(self.card)
        card["text"] = "changed"
        with self.assertRaisesRegex(ValueError, "stale"):
            self.check(card=card)

    def test_review_metadata(self):
        for key, value in (("decision", "rejected"), ("archive_sha256", "bad"),
                           ("rationale", ""), ("reviewer_mode", "unknown"),
                           ("source_section", "NOTES")):
            with self.subTest(key=key), self.assertRaises(ValueError):
                self.check(review={**self.review, key: value})

    def test_missing_and_orphan_reviews(self):
        with self.assertRaisesRegex(ValueError, "missing review"):
            gate.validate_cards([self.card], {}, self.index)
        with self.assertRaisesRegex(ValueError, "orphan"):
            gate.validate_cards([], {"linux.fixture": self.review}, self.index)

    def test_duplicate_cards(self):
        with self.assertRaisesRegex(ValueError, "duplicate"):
            gate.validate_cards([self.card, self.card], {"linux.fixture": self.review}, self.index)

    def test_archive_read_without_extracting(self):
        with tempfile.TemporaryDirectory() as directory:
            archive = Path(directory) / "fixture.tar.xz"
            with tarfile.open(archive, "w:xz") as tar:
                for page in gate.PAGES:
                    data = b'.SH DESCRIPTION\n.SH "RETURN VALUE"\n'
                    member = tarfile.TarInfo(f"man-pages-6.15/man/man2/{page}.2")
                    member.size = len(data)
                    tar.addfile(member, io.BytesIO(data))
            self.assertEqual(gate.index_pages(archive), self.index)
            with self.assertRaisesRegex(ValueError, "SHA-256 mismatch"):
                gate.checked_index(archive)

    def test_missing_page(self):
        with tempfile.TemporaryDirectory() as directory:
            archive = Path(directory) / "fixture.tar.xz"
            with tarfile.open(archive, "w:xz"):
                pass
            with self.assertRaisesRegex(ValueError, "missing page"):
                gate.index_pages(archive)


if __name__ == "__main__":
    unittest.main()
