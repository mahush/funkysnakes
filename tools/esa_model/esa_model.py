#!/usr/bin/env python3
"""ESA model of funkysnakes: the declared semantic artifacts and the resolved references between them.

The semantic artifacts come from the `@esa role` declarations in their headers (see the esa skill), the references
from libclang over the translation units of `semantic_artifacts/` in `build/compile_commands.json`. Every reference is
static and resolved by libclang; a missing reference is no proof of absence. See README.md for setup and use.
"""

import argparse
import re
import sys
from typing import NamedTuple

from extraction import ANONYMOUS_NAMESPACE, ROLES, ROOT_NAMESPACE, STATE_TYPE, load_facts

LABEL_WIDTH = len("SEMANTIC-ARTIFACT") + 1  # labels such as APPLIES, SITE, NEXT pad to it


# --- model ----------------------------------------------------------------------------------------------------------


class Model:
    """Semantic artifacts and the references between them; each namespace maps to its nearest declared enclosing one"""

    def __init__(self, facts):
        self.declarations = {d["id"]: d for d in facts["declarations"]}
        self.unparsed = facts["unparsed"]
        self.namespaces = facts["namespaces"]
        self.references = facts["references"]
        self.state_fields = facts["state_fields"]

    def declaration_of(self, namespace):
        """The declared namespace that is namespace or encloses it most closely, or None for vocabulary"""
        parts = namespace.split("::") if namespace else []
        for length in range(len(parts), 0, -1):
            candidate = "::".join(parts[:length])
            if candidate in self.declarations:
                return candidate
        return None

    def undeclared_namespaces(self):
        """Namespaces that are neither declared nor inside a declared one, nor scopes that hold declared ones"""
        scopes = {"::".join(d.split("::")[:i]) for d in self.declarations for i in range(1, d.count("::") + 1)}
        return [
            n
            for n in self.namespaces
            if n and self.declaration_of(n) is None and n not in scopes and ANONYMOUS_NAMESPACE not in n.split("::")
        ]

    def resolve(self, name):
        """Id of a qualified id or of a unique last segment: scoring_policy is ambiguous, round_authority is not.
        A leading :: or snake:: names an id exactly, so ::scoring_policy is the one directly below snake."""
        exact = "::" in name
        for prefix in (f"{ROOT_NAMESPACE}::", "::"):
            name = name.removeprefix(prefix)
        if exact:
            if name in self.declarations:
                return name
            raise SystemExit(f"no semantic artifact named {name}; the semantic-artifacts command lists them")
        matches = [d for d in self.declarations if d.split("::")[-1] == name]
        if len(matches) == 1:
            return matches[0]
        if not matches:
            raise SystemExit(f"no semantic artifact named {name}; the semantic-artifacts command lists them")
        qualified = sorted(m if "::" in m else f"::{m}" for m in matches)
        raise SystemExit(f"{name} is ambiguous: {', '.join(qualified)}")


RELATIONS = {  # relation: its reverse
    "composes": "composed by",
    "exposes": "exposed by",
    "applies": "applied by",
    "builds on": "built on by",
    "uses": "used by",
    "nests": "nested in",
    "references": "referenced by",
}


def relation(source_role, target_role, references):
    """What the references from one declaration to another mean, given the roles at their two ends"""
    if target_role in ("Domain System Boundary", "Execution interface"):
        return "exposes" if source_role == "Domain Application" else "uses"
    if source_role == "Domain Application":
        return "composes"
    if source_role.endswith("Authority") and target_role.endswith("Policy"):
        return "applies"
    if source_role.endswith("Policy") and target_role.endswith("Policy"):
        return "builds on"
    if source_role.endswith("Authority") and target_role.endswith("Authority"):
        holds_state = any(r["kind"] == "state" for r in references)
        return "nests" if holds_state else "references"  # a reference to a peer, worth a look in review
    return "references"


class Dependency(NamedTuple):
    relation: str  # seen from the semantic artifact asked about, e.g. "applied by" for the reverse of "applies"
    other: str
    references: list


def state_type_prefix(model, target):
    """What names target's state in a type: its State, or where it declares none (as the Snake Authority, whose state
    is its Snake), any type of its namespace"""
    has_state = any(model.declaration_of(f["namespace"]) == target for f in model.state_fields)
    return f"{ROOT_NAMESPACE}::{target}::{STATE_TYPE}" if has_state else f"{ROOT_NAMESPACE}::{target}::"


def state_references(model):
    """A field of a semantic artifact's State that holds another declaration's state, as a reference of kind state"""
    prefixes = {target: state_type_prefix(model, target) for target in model.declarations}
    for field in model.state_fields:
        for target, prefix in prefixes.items():
            if re.search(re.escape(prefix) + r"\b", field["type"]):
                yield {
                    "file": field["file"],
                    "line": field["line"],
                    "kind": "state",
                    "source_namespace": field["namespace"],
                    "enclosing": f"{field['namespace']}::{STATE_TYPE}",
                    "target_namespace": target,
                    "target": field["type"],
                }


def edges(model):
    """References between two different declarations, grouped by (source, target), state fields included"""
    grouped = {}
    for reference in [*model.references, *state_references(model)]:
        source = model.declaration_of(reference["source_namespace"])
        target = model.declaration_of(reference["target_namespace"])
        if source is not None and target is not None and source != target:
            grouped.setdefault((source, target), []).append(reference)
    return grouped


def dependencies(model, artifact, reverse=False):
    """The declarations artifact references, or with reverse those that reference it"""
    found = []
    for (source, target), references in sorted(edges(model).items()):
        if (target if reverse else source) != artifact:
            continue
        label = relation(model.declarations[source]["role"], model.declarations[target]["role"], references)
        found.append(Dependency(RELATIONS[label] if reverse else label, source if reverse else target, references))
    return found


def composition_sites(model, artifact, types=False):
    """References to artifact from a Domain Application, in source order; type mentions and state fields only with
    types"""
    sites = [
        reference
        for (source, target), references in edges(model).items()
        if target == artifact and model.declarations[source]["role"] == "Domain Application"
        for reference in references
        if types or reference["kind"] not in ("type", "state")
    ]
    return sorted(sites, key=lambda r: (r["file"], r["line"], r.get("column", 0)))


def reached_through(model, artifact):
    """The declarations other than a Domain Application that reference artifact: where its composition sites may be"""
    return [
        d.other
        for d in dependencies(model, artifact, reverse=True)
        if model.declarations[d.other]["role"] != "Domain Application"
    ]


# --- commands -------------------------------------------------------------------------------------------------------


def location(item):
    return f"{item['file']}:{item['line']}"


def print_semantic_artifacts(model, _arguments):
    declarations = sorted(model.declarations.values(), key=lambda d: (ROLES.index(d["role"]), d["id"]))
    width = max(len(d["id"]) for d in declarations)
    for d in declarations:
        print(f"{d['role']:<22}  {d['scope']:<16}  {d['id']:<{width}}  {location(d)}  {d['statement']}")
    for namespace in model.undeclared_namespaces():
        print(f"UNDECLARED {namespace}: a namespace without a role and outside every declared one")
    for declaration in model.unparsed:
        print(f"UNPARSED   {declaration}: no translation unit of semantic_artifacts/ includes it")


def kind_counts(references):
    counts = {}
    for reference in references:
        counts[reference["kind"]] = counts.get(reference["kind"], 0) + 1
    return ", ".join(f"{kind} {count}" for kind, count in sorted(counts.items()))


def dependency_lines(found, evidence):
    lines = []
    for dependency in found:
        references = dependency.references
        label = dependency.relation.upper()
        counts = kind_counts(references)
        lines.append(f"{label:<{LABEL_WIDTH}} {dependency.other}  ({counts})  {location(references[0])}")
        if evidence:
            lines += [f"    {location(r)}  {r['kind']} {r['target']}" for r in references]
    return lines


def print_dependencies(model, arguments):
    artifact = model.resolve(arguments.semantic_artifact)
    print(f"{'SEMANTIC-ARTIFACT':<{LABEL_WIDTH}} {artifact}  {model.declarations[artifact]['role']}")
    found = dependencies(model, artifact, arguments.reverse)
    if found:
        print("\n".join(dependency_lines(found, arguments.evidence)))
    else:
        none = "no declaration references it" if arguments.reverse else "references no other declaration"
        print(f"{'NONE':<{LABEL_WIDTH}} {none}")


def local_enclosing_name(model, reference):
    """The nearest enclosing function or class, named relative to its declaration, e.g. runStep rather than
    orbital::...::runStep"""
    enclosing = reference["enclosing"]
    if enclosing is None:
        return "(namespace scope)"
    declaration = model.declaration_of(reference["source_namespace"])
    for prefix in (f"{declaration}::{ANONYMOUS_NAMESPACE}::", f"{declaration}::"):
        enclosing = enclosing.removeprefix(prefix)
    return enclosing


def site_lines(model, sites):
    return [
        f"{'SITE':<{LABEL_WIDTH}} {location(r)}  in {local_enclosing_name(model, r)}  {r['kind']} {r['target']}"
        for r in sites
    ]


def print_sites(model, arguments):
    artifact = model.resolve(arguments.semantic_artifact)
    print(f"{'SEMANTIC-ARTIFACT':<{LABEL_WIDTH}} {artifact}  {model.declarations[artifact]['role']}")
    sites = composition_sites(model, artifact, arguments.types)
    if sites:
        print("\n".join(site_lines(model, sites)))
        return
    print(f"{'NONE':<{LABEL_WIDTH}} no Domain Application references it")
    for other in reached_through(model, artifact):
        print(f"{'NEXT':<{LABEL_WIDTH}} sites {other}")


def context_lines(model, artifact):
    declaration = model.declarations[artifact]
    lines = [
        f"{'SEMANTIC-ARTIFACT':<{LABEL_WIDTH}} {artifact}  {declaration['role']}  {declaration['scope']}  "
        f"{location(declaration)}",
        f"{'STATEMENT':<{LABEL_WIDTH}} {declaration['statement']}",
    ]
    lines += dependency_lines(dependencies(model, artifact), evidence=False)
    lines += dependency_lines(dependencies(model, artifact, reverse=True), evidence=False)
    if declaration["role"] != "Domain Application":
        sites = composition_sites(model, artifact)
        next_lines = [f"{'NEXT':<{LABEL_WIDTH}} sites {o}" for o in reached_through(model, artifact)]
        lines += site_lines(model, sites) if sites else next_lines
    return lines


def print_context(model, arguments):
    print("\n".join(context_lines(model, model.resolve(arguments.semantic_artifact))))


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--refresh", action="store_true", help="extract again even if the facts are up to date")
    commands = parser.add_subparsers(dest="command", required=True)
    listing = commands.add_parser("semantic-artifacts", help="every semantic artifact with role, scope and statement")
    listing.set_defaults(run=print_semantic_artifacts)
    deps = commands.add_parser("deps", help="what a semantic artifact references, or with --reverse what references it")
    deps.add_argument("semantic_artifact", metavar="semantic-artifact")
    deps.add_argument("--reverse", action="store_true", help="what references the semantic artifact")
    deps.add_argument("--evidence", action="store_true", help="every reference, not only the first")
    deps.set_defaults(run=print_dependencies)
    sites = commands.add_parser("sites", help="where a Domain Application uses a semantic artifact")
    sites.add_argument("semantic_artifact", metavar="semantic-artifact")
    sites.add_argument("--types", action="store_true", help="also the places that only name one of its types")
    sites.set_defaults(run=print_sites)
    context = commands.add_parser("context", help="a semantic artifact's statement, dependencies and composition sites")
    context.add_argument("semantic_artifact", metavar="semantic-artifact")
    context.set_defaults(run=print_context)
    arguments = parser.parse_args(argv)
    model = Model(load_facts(arguments.refresh))
    arguments.run(model, arguments)


if __name__ == "__main__":
    sys.setrecursionlimit(10000)
    main()
