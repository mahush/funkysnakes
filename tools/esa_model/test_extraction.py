"""Tests of the facts the ESA model extracts from the sources

Run from the repository root: tools/esa_model/.venv/bin/python -m unittest discover tools/esa_model
"""

import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace

import extraction


class RoleDeclarationTest(unittest.TestCase):
    """declared_roles on a header written to a temporary repository"""

    def declare(self, header, extents):
        with tempfile.TemporaryDirectory() as repo:
            file = "semantic_artifacts/include/domain/x/a.hpp"
            (Path(repo) / file).parent.mkdir(parents=True)
            (Path(repo) / file).write_text(header)
            saved, extraction.REPO = extraction.REPO, Path(repo)
            try:
                return extraction.declared_roles(SimpleNamespace(namespace_extents={file: extents}))
            finally:
                extraction.REPO = saved

    def test_a_nested_namespace_definition_declares_its_innermost_namespace(self):
        header = "namespace snake::x::a {\n/**\n * A Policy\n *\n * @esa role Domain Policy\n */\n}\n"

        declarations = self.declare(header, {(1, 7, ""), (1, 7, "x"), (1, 7, "x::a")})

        self.assertEqual([d["id"] for d in declarations], ["x::a"])

    def test_a_platform_guarantee_is_declared_like_an_owner(self):
        header = "namespace a {\n/**\n * A guarantee\n *\n * @esa role Platform Guarantee\n */\n}\n"

        declarations = self.declare(header, {(1, 7, "a")})

        self.assertEqual([d["role"] for d in declarations], ["Platform Guarantee"])

    def test_a_platform_assumption_is_declared_like_an_owner(self):
        header = "namespace a {\n/**\n * An assumption\n *\n * @esa role Platform Assumption\n */\n}\n"

        declarations = self.declare(header, {(1, 7, "a")})

        self.assertEqual([d["role"] for d in declarations], ["Platform Assumption"])

    def test_a_second_role_for_the_same_namespace_is_refused(self):
        header = "namespace a {\n/**\n * @esa role Domain Policy\n */\n/**\n * @esa role Domain Authority\n */\n}\n"

        with self.assertRaises(SystemExit):
            self.declare(header, {(1, 8, "a")})


class FactsCacheTest(unittest.TestCase):
    def facts_with_files_read(self, change):
        facts = extraction.load_facts()
        return {**facts, "files_read": change(dict(facts["files_read"]))}

    def test_facts_just_loaded_are_not_stale(self):
        self.assertFalse(extraction.is_stale(extraction.load_facts()))

    def test_headers_included_from_outside_the_sources_are_among_the_files_read(self):
        self.assertIn("include/snake/generic_lens.hpp", extraction.load_facts()["files_read"])

    def test_a_file_read_changed_since_the_extraction_makes_the_facts_stale(self):
        facts = self.facts_with_files_read(lambda files_read: {**files_read, "include/snake/generic_lens.hpp": 0})

        self.assertTrue(extraction.is_stale(facts))

    def test_a_file_read_removed_since_the_extraction_makes_the_facts_stale(self):
        removed = "semantic_artifacts/include/domain/gone.hpp"
        facts = self.facts_with_files_read(lambda files_read: {**files_read, removed: 1})

        self.assertTrue(extraction.is_stale(facts))

    def test_a_source_file_added_since_the_extraction_makes_the_facts_stale(self):
        source = "semantic_artifacts/include/domain/orbital/round_authority.hpp"
        facts = self.facts_with_files_read(lambda files_read: {k: v for k, v in files_read.items() if k != source})

        self.assertTrue(extraction.is_stale(facts))


class LibclangChoiceTest(unittest.TestCase):
    def test_llvm_libclangs_older_than_the_bindings_are_left_out_and_the_newest_comes_first(self):
        major = extraction.BINDINGS_MAJOR
        candidates = [(major - 4, "old"), (major, "same"), (major + 1, "newer")]

        self.assertEqual(extraction.fitting_llvm_libclangs(candidates), ["newer", "same"])


if __name__ == "__main__":
    unittest.main()
