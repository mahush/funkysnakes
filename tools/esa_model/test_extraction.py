"""Tests of the facts the ESA model extracts from the sources

Run from the repository root: tools/esa_model/.venv/bin/python -m unittest discover tools/esa_model
"""

import json
import tempfile
import unittest
from pathlib import Path
from unittest import mock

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
                return extraction.declared_roles({file: extents})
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


class UnitCacheTest(unittest.TestCase):
    """Which translation units are parsed again, after a first extraction cached them all"""

    file = "semantic_artifacts/src/domain/orbital/scoring_policy.cpp"

    def setUp(self):
        extraction.load_facts()
        self.unit = json.loads(extraction.unit_facts_path(self.file).read_text())

    def test_the_facts_of_an_unchanged_unit_are_reused(self):
        self.assertEqual(extraction.cached_unit(self.file, self.unit["arguments"]), self.unit)

    def test_a_unit_compiled_with_other_arguments_is_parsed_again(self):
        self.assertIsNone(extraction.cached_unit(self.file, [*self.unit["arguments"], "-DOTHER"]))

    def test_a_unit_whose_header_changed_is_parsed_again(self):
        header = "semantic_artifacts/include/domain/orbital/scoring_policy.hpp"
        changed = {**self.unit, "files_read": {**self.unit["files_read"], header: 0}}

        with tempfile.TemporaryDirectory() as directory, mock.patch.object(extraction, "UNIT_FACTS", Path(directory)):
            extraction.write_json(extraction.unit_facts_path(self.file), changed)

            self.assertIsNone(extraction.cached_unit(self.file, self.unit["arguments"]))

    def test_a_unit_depends_only_on_the_files_it_reads(self):
        self.assertNotIn("semantic_artifacts/include/domain/orbital/round_authority.hpp", self.unit["files_read"])


class LibclangChoiceTest(unittest.TestCase):
    def test_llvm_libclangs_older_than_the_bindings_are_left_out_and_the_newest_comes_first(self):
        major = extraction.BINDINGS_MAJOR
        candidates = [(major - 4, "old"), (major, "same"), (major + 1, "newer")]

        self.assertEqual(extraction.fitting_llvm_libclangs(candidates), ["newer", "same"])


if __name__ == "__main__":
    unittest.main()
