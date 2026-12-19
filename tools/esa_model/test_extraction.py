"""Tests of the facts the ESA model extracts from the sources

Run from the repository root: tools/esa_model/.venv/bin/python -m unittest discover tools/esa_model
"""

import json
import sys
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


class FunctionFactsTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.facts = extraction.load_facts()

    def definitions(self, name):
        return [f for f in self.facts["functions"] if f["name"] == name and f["definition"]]

    def callees(self, name, kind="call"):
        callers = {f["usr"] for f in self.definitions(name)}
        called = {c["callee"] for c in self.facts["calls"] if c["caller"] in callers and c["kind"] == kind}
        return {f["name"] for f in self.facts["functions"] if f["usr"] in called}

    def unresolved_lines(self, name):
        callers = {f["usr"] for f in self.definitions(name)}
        calls = [c for c in self.facts["unresolved_calls"] if c["caller"] in callers]
        return [extraction.source_line(c) for c in calls]

    def test_overloads_are_distinct_functions_with_their_own_signatures(self):
        overloads = self.definitions("orbital::round_authority::mechanics::applyEffect")

        self.assertGreater(len(overloads), 1)
        self.assertEqual(len({f["usr"] for f in overloads}), len(overloads))
        self.assertEqual(len({f["parameters"] for f in overloads}), len(overloads))

    def test_the_main_functions_of_several_programs_are_distinct_and_keep_their_own_calls(self):
        mains = self.definitions("main")
        calls = [c for c in self.facts["calls"] if c["caller"] in {f["usr"] for f in mains}]
        file_of = {f["usr"]: f["file"] for f in mains}

        self.assertGreater(len(mains), 1)
        self.assertEqual(len(file_of), len(mains))
        self.assertTrue(calls)
        self.assertEqual([c for c in calls if c["file"] != file_of[c["caller"]]], [])

    def test_a_function_carries_its_result_and_parameters(self):
        (function,) = self.definitions("orbital::round_authority::isRunning")

        self.assertEqual((function["result"], function["parameters"]), ("bool", "const State& state"))

    def test_functions_of_tests_realizations_and_front_ends_are_among_the_facts(self):
        directories = {f["file"].split("/")[0] for f in self.facts["functions"]}

        self.assertEqual(directories, set(extraction.PROJECT_DIRECTORIES))

    def test_a_call_into_another_semantic_artifact_is_resolved(self):
        self.assertIn(
            "orbital::handover_authority::observeStep", self.callees("orbital::round_authority::observeStep")
        )

    def test_a_call_of_a_template_names_the_template(self):
        template = "orbital::arena_authority::mechanics::with_event_accumulation"

        self.assertIn(template, self.callees("orbital::arena_authority::tick"))

    def test_a_function_passed_without_calling_it_is_told_apart_from_a_call(self):
        caller = "classic_arena_authority::steer"

        self.assertIn("steering_authority::try_add", self.callees(caller, kind="passed"))
        self.assertNotIn("steering_authority::try_add", self.callees(caller))

    def test_a_call_through_a_callback_is_unresolved(self):
        lines = self.unresolved_lines("generateRandomFoodPosition")

        self.assertTrue(any("random_int_fn(" in line for line in lines), lines)

    def test_a_call_among_overloads_in_a_generic_lambda_is_unresolved(self):
        lines = self.unresolved_lines("orbital::round_authority::mechanics::applyEffect")

        self.assertTrue(any("std::visit(" in line for line in lines), lines)

    def test_a_library_call_in_a_template_is_not_listed_as_unresolved(self):
        lines = [extraction.source_line(c) for c in self.facts["unresolved_calls"]]

        self.assertFalse([line for line in lines if "std::make_pair(entry.first" in line])


class ParseErrorsTest(unittest.TestCase):
    def unit(self, file):
        kinds = ("namespace_extents", "references", "state_fields", "functions", "calls", "unresolved_calls")
        return {"file": file, "parse_errors": ["broken"], "files_read": {}, **{kind: [] for kind in kinds}}

    def test_a_test_that_does_not_parse_is_stated_in_the_facts(self):
        facts = extraction.merge([self.unit("tests/test_x.cpp")])

        self.assertEqual(facts["parse_errors"], {"tests/test_x.cpp": "broken"})

    def test_a_compiled_file_that_is_gone_is_a_parse_error_of_its_unit(self):
        extraction.configure_libclang()

        unit = extraction.extract_unit("tests/gone.cpp", str(extraction.BUILD), [])

        self.assertRegex(unit["parse_errors"][0], r"^tests/gone\.cpp: cannot be read")
        self.assertEqual(extraction.merge([unit])["parse_errors"].keys(), {"tests/gone.cpp"})

    def test_a_semantic_artifact_that_does_not_parse_is_refused(self):
        with self.assertRaises(SystemExit):
            extraction.merge([self.unit("semantic_artifacts/src/domain/x.cpp")])

    def test_facts_with_parse_errors_are_stale_since_what_was_missing_may_appear(self):
        facts = {**extraction.load_facts(), "parse_errors": {"tests/test_x.cpp": "broken"}}

        self.assertTrue(extraction.is_stale(facts))


class WorkerPoolTest(unittest.TestCase):
    def test_a_worker_configures_libclang_though_this_process_loaded_it_and_may_recurse_deeply(self):
        extraction.configure_libclang()

        with extraction.worker_pool(1) as pool:
            limit = pool.submit(sys.getrecursionlimit).result()

        self.assertEqual(limit, 10000)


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
