"""Tests of the ESA model against the repository's own sources

Run from the repository root: tools/esa_model/.venv/bin/python -m unittest discover tools/esa_model
"""

import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace

import esa_model

model = None


def setUpModule():
    global model
    model = esa_model.Model(esa_model.load_facts())


class SemanticArtifactsTest(unittest.TestCase):
    def test_every_role_declaration_in_a_header_is_in_the_model(self):
        headers = [p for p in (esa_model.SOURCES / "include").rglob("*.hpp") if "@esa role" in p.read_text()]

        declared_files = {d["file"] for d in model.declarations.values()}

        self.assertEqual(declared_files, {str(p.relative_to(esa_model.REPO)) for p in headers})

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


class RoleDeclarationTest(unittest.TestCase):
    """declared_roles on a header written to a temporary repository"""

    def declare(self, header, extents):
        with tempfile.TemporaryDirectory() as repo:
            file = "semantic_artifacts/include/domain/x/a.hpp"
            (Path(repo) / file).parent.mkdir(parents=True)
            (Path(repo) / file).write_text(header)
            saved, esa_model.REPO = esa_model.REPO, Path(repo)
            try:
                return esa_model.declared_roles(SimpleNamespace(namespace_extents={file: extents}))
            finally:
                esa_model.REPO = saved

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
                                "state_fields": state_fields})

        self.assertEqual(list(esa_model.state_references(stub)), [])

    def test_an_authority_that_only_reads_another_authoritys_state_references_it(self):
        self.assertIn(("references", "snake_authority"), relations("steering_authority"))

    def test_every_dependency_carries_the_location_of_a_reference(self):
        lines = esa_model.dependency_lines(esa_model.dependencies(model, "orbital::round_authority"), evidence=False)

        for line in lines:
            self.assertRegex(line, r"semantic_artifacts/\S+:\d+$")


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


class FactsCacheTest(unittest.TestCase):
    def facts_with_files_read(self, change):
        facts = esa_model.load_facts()
        return {**facts, "files_read": change(dict(facts["files_read"]))}

    def test_facts_just_loaded_are_not_stale(self):
        self.assertFalse(esa_model.is_stale(esa_model.load_facts()))

    def test_headers_included_from_outside_the_sources_are_among_the_files_read(self):
        self.assertIn("include/snake/generic_lens.hpp", esa_model.load_facts()["files_read"])

    def test_a_file_read_changed_since_the_extraction_makes_the_facts_stale(self):
        facts = self.facts_with_files_read(lambda files_read: {**files_read, "include/snake/generic_lens.hpp": 0})

        self.assertTrue(esa_model.is_stale(facts))

    def test_a_file_read_removed_since_the_extraction_makes_the_facts_stale(self):
        removed = "semantic_artifacts/include/domain/gone.hpp"
        facts = self.facts_with_files_read(lambda files_read: {**files_read, removed: 1})

        self.assertTrue(esa_model.is_stale(facts))

    def test_a_source_file_added_since_the_extraction_makes_the_facts_stale(self):
        source = "semantic_artifacts/include/domain/orbital/round_authority.hpp"
        facts = self.facts_with_files_read(lambda files_read: {k: v for k, v in files_read.items() if k != source})

        self.assertTrue(esa_model.is_stale(facts))


class LibclangChoiceTest(unittest.TestCase):
    def test_llvm_libclangs_older_than_the_bindings_are_left_out_and_the_newest_comes_first(self):
        major = esa_model.BINDINGS_MAJOR
        candidates = [(major - 4, "old"), (major, "same"), (major + 1, "newer")]

        self.assertEqual(esa_model.fitting_llvm_libclangs(candidates), ["newer", "same"])


if __name__ == "__main__":
    unittest.main()
