"""Tests of the ESA model against the repository's own sources

Run from the repository root: tools/esa_model/.venv/bin/python -m unittest discover tools/esa_model
"""

import contextlib
import io
import re
import unittest
from types import SimpleNamespace

import esa_model
import extraction

model = None


def websocket_configured():
    """Whether build/ compiles the WebSocket realization and its tests, so that they are in the model"""
    cache = extraction.BUILD / "CMakeCache.txt"
    flag = re.compile(r"^SNAKE_BUILD_WEBSOCKET:BOOL=(ON|TRUE|YES|Y|1)$", re.MULTILINE | re.IGNORECASE)
    return cache.is_file() and flag.search(cache.read_text()) is not None


def setUpModule():
    global model
    model = esa_model.Model(extraction.load_facts())


class SemanticArtifactsTest(unittest.TestCase):
    def test_every_role_declaration_in_a_header_is_in_the_model(self):
        headers = (extraction.SEMANTIC_ARTIFACTS / "include").rglob("*.hpp")
        declaring = {str(p.relative_to(extraction.REPO)) for p in headers if "@esa role" in p.read_text()}

        declared_files = {d["file"] for d in model.declarations.values()}

        self.assertEqual(declared_files, declaring)

    def test_every_role_declaration_is_reached_by_a_translation_unit(self):
        self.assertEqual(model.unparsed, [])

    def test_semantic_artifacts_of_the_same_name_in_two_scopes_are_distinct(self):
        orbital = model.declarations["orbital::scoring_policy"]
        classic = model.declarations["scoring_policy"]

        self.assertEqual((orbital["scope"], classic["scope"]), ("domain/orbital", "domain/classic"))

    def test_a_short_name_of_two_semantic_artifacts_is_ambiguous(self):
        with self.assertRaises(SystemExit):
            model.resolve("scoring_policy")

    def test_a_leading_double_colon_or_root_namespace_names_an_id_exactly(self):
        self.assertEqual(model.resolve("::scoring_policy"), "scoring_policy")
        self.assertEqual(model.resolve("snake::scoring_policy"), "scoring_policy")
        self.assertEqual(model.resolve("snake::orbital::scoring_policy"), "orbital::scoring_policy")

    def test_a_unique_short_name_resolves_to_its_semantic_artifact(self):
        self.assertEqual(model.resolve("round_authority"), "orbital::round_authority")

    def test_mechanics_belong_to_the_semantic_artifact_that_encloses_them(self):
        self.assertEqual(model.declaration_of("orbital::round_authority::mechanics"), "orbital::round_authority")

    def test_shared_vocabulary_belongs_to_no_semantic_artifact(self):
        self.assertIsNone(model.declaration_of("orbital"))

    def test_every_namespace_is_declared_or_inside_a_declared_one(self):
        self.assertEqual(model.undeclared_namespaces(), [])

    def test_a_statement_spanning_two_lines_is_read_whole(self):
        statement = model.declarations["steering_authority"]["statement"]

        self.assertTrue(statement.endswith("queue limit and handing out one turn per player at a time"), statement)


def relations(artifact, reverse=False):
    return {(d.relation, d.other) for d in esa_model.dependencies(model, artifact, reverse)}


class DependenciesTest(unittest.TestCase):
    def test_an_authority_applies_the_policies_it_asks(self):
        self.assertIn(("applies", "orbital::scoring_policy"), relations("orbital::round_authority"))

    def test_the_reverse_names_the_authorities_that_apply_a_policy(self):
        found = relations("orbital::scoring_policy", reverse=True)

        self.assertEqual(
            found, {("applied by", "orbital::handover_authority"), ("applied by", "orbital::round_authority")}
        )

    def test_a_domain_application_composes_owners_and_exposes_its_boundary(self):
        found = relations("orbital::orbital_game_domain_application")

        self.assertIn(("composes", "orbital::arena_authority"), found)
        self.assertIn(("exposes", "orbital::game_boundary"), found)

    def test_an_authority_that_holds_another_authoritys_state_nests_it(self):
        self.assertIn(("nests", "snake_authority"), relations("orbital::arena_authority"))
        self.assertIn(("nests", "steering_authority"), relations("classic_arena_authority"))
        self.assertIn(("nests", "orbital::handover_authority"), relations("orbital::round_authority"))

    def test_holding_the_state_is_nesting_even_when_no_call_reaches_the_nested_authority(self):
        self.assertIn(("nests", "snake_authority"), relations("classic_arena_authority"))

    def test_a_state_field_of_another_authoritys_types_other_than_its_state_is_no_nesting(self):
        state_fields = [{"file": "a.hpp", "line": 1, "namespace": "x", "type": "std::vector<snake::y::Event>"},
                        {"file": "b.hpp", "line": 1, "namespace": "y", "type": "int"}]
        declarations = [{"id": "x", "role": "Domain Authority"}, {"id": "y", "role": "Domain Authority"}]
        stub = esa_model.Model({"declarations": declarations, "unparsed": [], "namespaces": [], "references": [],
                                "state_fields": state_fields, "functions": [], "calls": [], "unresolved_calls": [],
                                "parse_errors": {}})

        self.assertEqual(list(esa_model.state_references(stub)), [])

    def test_an_authority_that_only_reads_another_authoritys_state_references_it(self):
        self.assertIn(("references", "snake_authority"), relations("steering_authority"))

    def test_every_dependency_carries_the_location_of_a_reference(self):
        lines = esa_model.dependency_lines(esa_model.dependencies(model, "orbital::round_authority"), evidence=False)

        for line in lines:
            self.assertRegex(line, r"semantic_artifacts/\S+:\d+$")


class FunctionsUsedOutsideTest(unittest.TestCase):
    def test_a_realization_that_calls_an_owner_is_listed_though_no_semantic_artifact_references_it(self):
        artifact = "orbital::platform::phone_fact_reception_authority"

        self.assertEqual(esa_model.dependencies(model, artifact, reverse=True), [])
        self.assertIn(
            "realizations/orbital_placements/host_composition.cpp", esa_model.functions_used_outside(model, artifact)
        )

    def test_a_front_end_that_calls_an_owner_is_listed(self):
        self.assertIn("src/game_engine_actor.cpp", esa_model.functions_used_outside(model, "classic_arena_authority"))

    def test_a_file_that_did_not_parse_is_stated_since_it_may_use_the_owner_too(self):
        facts = {**extraction.load_facts(), "parse_errors": {"realizations/x.cpp": "realizations/x.cpp:1: broken"}}
        arguments = SimpleNamespace(semantic_artifact="round_authority", reverse=True, evidence=False)
        output = io.StringIO()

        with contextlib.redirect_stdout(output):
            esa_model.print_dependencies(esa_model.Model(facts), arguments)

        self.assertRegex(output.getvalue(), r"NOT-PARSED +realizations/x\.cpp:1: broken")

    def test_neither_tests_nor_semantic_artifacts_are_listed(self):
        files = [f for a in model.declarations for f in esa_model.functions_used_outside(model, a)]

        self.assertTrue(files)
        self.assertFalse([f for f in files if f.startswith(("tests/", "semantic_artifacts/"))])


class SitesTest(unittest.TestCase):
    def names_enclosing_mentions_of(self, boundary_type):
        sites = esa_model.composition_sites(model, "orbital::game_boundary", types=True)
        header = "orbital_game_domain_application.hpp"
        return {
            esa_model.local_enclosing_name(model, s)
            for s in sites
            if s["file"].endswith(header) and s["target"].endswith(f"::{boundary_type}")
        }

    def test_a_composition_site_names_the_reference_and_its_enclosing_function(self):
        sites = esa_model.composition_sites(model, "orbital::transmission_schedule_policy")

        takes_part_in = [s for s in sites if s["target"].endswith("::takesPartIn")]
        self.assertEqual(len(takes_part_in), 1)
        self.assertTrue(takes_part_in[0]["file"].endswith("orbital_game_domain_application.cpp"))
        self.assertIsNotNone(takes_part_in[0]["enclosing"])

    def test_a_type_in_a_declared_member_function_is_a_site_in_that_function(self):
        names = self.names_enclosing_mentions_of("SelectionView")

        self.assertIn("DomainApplication::reportChangedSelectionViews", names)

    def test_a_type_of_a_member_field_is_a_site_in_its_class(self):
        names = self.names_enclosing_mentions_of("SharedScreenEndOutbound")

        self.assertIn("DomainApplication", names)

    def test_type_mentions_are_sites_only_when_asked_for(self):
        without = esa_model.composition_sites(model, "orbital::arena_authority")
        with_types = esa_model.composition_sites(model, "orbital::arena_authority", types=True)

        self.assertNotIn("type", {s["kind"] for s in without})
        self.assertIn("type", {s["kind"] for s in with_types})

    def test_state_fields_are_sites_only_when_asked_for_and_name_the_state(self):
        without = esa_model.composition_sites(model, "orbital::round_authority")
        with_types = esa_model.composition_sites(model, "orbital::round_authority", types=True)
        state_fields = [s for s in with_types if s["kind"] == "state"]

        self.assertNotIn("state", {s["kind"] for s in without})
        self.assertTrue(state_fields)
        self.assertEqual({esa_model.local_enclosing_name(model, s) for s in state_fields}, {"State"})

    def test_sites_are_in_source_order(self):
        sites = esa_model.composition_sites(model, "orbital::round_authority", types=True)

        positions = [(s["file"], s["line"], s.get("column", 0)) for s in sites]
        self.assertEqual(positions, sorted(positions))

    def test_a_policy_without_sites_is_reached_through_the_authority_that_applies_it(self):
        self.assertEqual(esa_model.composition_sites(model, "orbital::scoring_policy"), [])
        self.assertEqual(
            esa_model.reached_through(model, "orbital::scoring_policy"),
            ["orbital::handover_authority", "orbital::round_authority"],
        )


class ContextTest(unittest.TestCase):
    def test_the_context_begins_with_the_semantic_artifact_and_its_statement(self):
        lines = esa_model.context_lines(model, "orbital::round_authority")

        self.assertEqual([line.split()[0] for line in lines[:2]], ["SEMANTIC-ARTIFACT", "STATEMENT"])

    def test_the_context_of_a_policy_without_sites_points_to_the_next_semantic_artifact(self):
        lines = esa_model.context_lines(model, "orbital::scoring_policy")

        self.assertIn(["NEXT", "sites", "orbital::round_authority"], [line.split() for line in lines])


def root(name):
    (function,) = esa_model.call_tree_roots(model, name)
    return function


def names_at(entries, level):
    return [e.function["name"].split("::")[-1] for e in entries if e.level == level and e.function]


class CallTreeTest(unittest.TestCase):
    def test_the_first_level_names_the_direct_calls_in_source_order(self):
        entries = esa_model.call_tree(model, [root("round_authority::observeStep")], depth=1)

        self.assertEqual(names_at(entries, 0), ["observeStep"])
        self.assertEqual(
            names_at(entries, 1),
            ["isRunning", "scoreEvents", "observeStep", "applyEffects", "roundIsOver", "settleAtConclusion",
             "endChains", "decideResult"],
        )

    def test_a_deeper_level_shows_what_the_direct_calls_call(self):
        entries = esa_model.call_tree(model, [root("round_authority::observeStep")], depth=2)

        self.assertIn("settleOrder", names_at(entries, 2))

    def test_the_tree_ends_at_another_semantic_artifact_and_counts_the_calls_left_out(self):
        entries = esa_model.call_tree(model, [root("round_authority::observeStep")], depth=3)

        (end_chains,) = [e for e in entries if e.function and e.function["name"].endswith("::endChains")]
        self.assertGreater(end_chains.hidden_calls, 0)

    def test_the_tree_ends_at_a_domain_free_helper(self):
        entries = esa_model.call_tree(model, [root("handover_authority::observeStep")], depth=4)

        helpers = [e for e in entries if e.function and e.function["file"].startswith("include/")]
        self.assertTrue(helpers)
        self.assertFalse([e for e in entries if e.kind == "unresolved" and e.call["file"].startswith("include/")])

    def test_the_headers_whose_helpers_are_not_expanded_are_domain_free(self):
        """A new header here needs a look: a rule decided in it would be left out of the tree as if it were generic"""
        graph = model.call_graph
        callees = {
            call["callee"]
            for calls in graph.calls_by_caller.values()
            for call in calls
            if call.get("callee") and extraction.is_semantic_artifact_file(call["file"])
        }

        headers = {f["file"] for f in map(graph.function, callees) if f["file"].startswith("include/")}

        self.assertEqual(
            headers,
            {"include/snake/container_utils.hpp", "include/snake/functional_utils.hpp",
             "include/snake/generic_lens.hpp"},
        )

    def test_a_semantic_artifact_of_constants_only_says_so(self):
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            esa_model.print_call_tree(model, SimpleNamespace(symbol="orbital::food_policy", depth=1, max_tokens=2000))

        self.assertRegex(output.getvalue(), r"NONE +no public functions.*food_policy\.hpp:\d+")

    def test_a_rule_outside_every_semantic_artifact_is_expanded(self):
        entries = esa_model.call_tree(model, [root("arena_authority::tick")], depth=2)

        (move_snakes,) = [e for e in entries if e.function and e.function["name"] == "moveSnakes"]
        self.assertEqual(move_snakes.hidden_calls, 0)

    def test_a_function_met_below_another_root_is_still_expanded_as_a_root(self):
        roots = [root("round_authority::observeStep"), root("settleAtConclusion")]

        entries = esa_model.call_tree(model, roots, depth=3)

        self.assertEqual([e.hidden_calls for e in entries if e.level == 0], [0, 0])

    def test_a_call_through_a_callback_is_listed_with_its_location_and_source(self):
        entries = esa_model.call_tree(model, [root("orbital::scoring_policy::effectsOf")], depth=1)

        lines = esa_model.call_tree_lines(model, entries)

        self.assertRegex(lines[1], r"^  UNRESOLVED scoring_policy\.cpp:\d+  return std::visit\(")

    def test_a_function_passed_on_is_marked(self):
        lines = esa_model.call_tree_lines(model, esa_model.call_tree(model, [root("arena_authority::tick")], depth=1))

        self.assertTrue(any(line.startswith("  passes ") and "resolveCollisions(" in line for line in lines))

    def test_the_roots_of_a_semantic_artifact_are_its_public_functions(self):
        names = [f["name"].split("::")[-1] for f in esa_model.call_tree_roots(model, "round_authority")]

        self.assertEqual(
            names,
            ["startRound", "observeStep", "observeTransmission", "isRunning", "view", "handoverOutlook"],
        )

    def test_overloads_are_roots_side_by_side(self):
        self.assertGreater(len(esa_model.call_tree_roots(model, "round_authority::mechanics::applyEffect")), 1)

    def test_a_name_of_functions_in_several_places_is_ambiguous(self):
        with self.assertRaisesRegex(SystemExit, "ambiguous"):
            esa_model.call_tree_roots(model, "observeStep")

    def test_a_tree_beyond_the_budget_loses_its_deepest_levels_first(self):
        roots = esa_model.call_tree_roots(model, "round_authority")

        lines = esa_model.call_tree_within_budget(model, roots, depth=4, max_tokens=1000)

        self.assertTrue(esa_model.fits(lines[:-1], max_tokens=1000))
        self.assertRegex(lines[-1], r"^OMITTED +levels below \d")

    def test_files_of_the_same_name_keep_their_paths(self):
        short = esa_model.short_file_names(["a/x.hpp", "b/x.hpp", "b/y.hpp"])

        self.assertEqual(short, {"a/x.hpp": "a/x.hpp", "b/x.hpp": "b/x.hpp", "b/y.hpp": "y.hpp"})


class TestsQueryTest(unittest.TestCase):
    def lines(self, name, max_tokens=2000):
        return esa_model.tests_lines(model, model.resolve(name), max_tokens)

    @unittest.skipUnless(websocket_configured(), "the WebSocket tests are not configured, so they are not in the model; "
                         "configure with: cmake -S . -B build -DSNAKE_BUILD_WEBSOCKET=ON")
    def test_every_test_in_the_sources_is_in_the_model(self):
        declaration = re.compile(r"^\s*TEST(?:_F|_P)?\((\w+),\s*(\w+)\)", re.MULTILINE)
        files = (extraction.REPO / "tests").glob("*.cpp")
        declared = {names for file in files for names in declaration.findall(file.read_text())}

        self.assertEqual({(t.suite, t.name) for t in esa_model.all_tests(model)}, declared)

    def test_the_tests_of_an_owner_are_listed_by_name_under_their_suite(self):
        lines = self.lines("round_authority")

        self.assertRegex(lines[0], r"^FILE +tests/test_orbital_round_authority\.cpp  \d+ tests$")
        self.assertRegex(lines[1], r"^SUITE +OrbitalRoundAuthority$")
        self.assertRegex(lines[2], r"^  \d+ StartsRunningWithZeroPointsAndFullDuration$")

    def test_every_owner_with_tests_reaches_them_through_the_call_graph(self):
        tests = esa_model.all_tests(model)
        files = {t.file for t in tests}
        tested = [a for a in model.declarations if esa_model.own_test_file(a) in files]

        self.assertIn("orbital::round_authority", tested)
        for artifact in tested:
            with self.subTest(artifact):
                own = [t for t in tests if t.file == esa_model.own_test_file(artifact)]
                self.assertTrue(any(esa_model.reaches(model, t, artifact) for t in own))

    def test_the_test_file_of_an_owner_names_its_outer_namespace_once(self):
        self.assertEqual(
            [esa_model.own_test_file(a) for a in ("orbital::round_authority", "orbital::platform::timing_assumption",
                                                  "orbital::orbital_game_domain_application", "scoring_policy")],
            ["tests/test_orbital_round_authority.cpp", "tests/test_orbital_timing_assumption.cpp",
             "tests/test_orbital_game_domain_application.cpp", "tests/test_scoring_policy.cpp"],
        )

    def test_tests_in_other_files_are_only_counted(self):
        elsewhere = [line for line in self.lines("pacing_policy") if line.startswith("ELSEWHERE")]

        self.assertTrue(elsewhere)
        for line in elsewhere:
            self.assertRegex(line, r"tests/\S+\.cpp  \d+ of \d+ tests reach it$")

    def test_a_semantic_artifact_without_a_test_file_points_to_those_that_use_it(self):
        lines = [line.split() for line in self.lines("orbital::food_policy")]

        self.assertEqual(lines[0][0], "NONE")
        self.assertIn(["NEXT", "tests", "orbital::arena_authority"], lines)

    def test_names_beyond_the_budget_are_counted_as_omitted(self):
        lines = self.lines("orbital_game_domain_application", max_tokens=300)

        self.assertTrue(any(re.match(r"OMITTED +\d+ more tests", line) for line in lines))


if __name__ == "__main__":
    unittest.main()
