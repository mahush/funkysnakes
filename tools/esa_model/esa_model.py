#!/usr/bin/env python3
"""ESA model of funkysnakes: the declared semantic artifacts, the references between them, their calls and their tests.

The facts come from extraction.py: the `@esa role` declarations in the headers (see the esa skill) and what libclang
resolves over the translation units in `build/compile_commands.json`. Every reference and call is static; a missing one
is no proof of absence. See README.md for setup and use.
"""

import argparse
import re
from pathlib import Path
from typing import NamedTuple

from extraction import (
    ANONYMOUS_NAMESPACE,
    REPO,
    ROLES,
    ROOT_NAMESPACE,
    STATE_TYPE,
    is_semantic_artifact_file,
    load_facts,
    run,
    source_line,
)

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
        self.call_graph = CallGraph(facts)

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


class CallGraph:
    """The project's functions and what their bodies call, pass on, or call without a function libclang can name"""

    def __init__(self, facts):
        self.declared = {}  # usr -> every declaration of the function, its definition among them
        for function in facts["functions"]:
            self.declared.setdefault(function["usr"], []).append(function)
        self.calls_by_caller = {}  # usr of the caller -> its calls and unresolved calls in source order
        for call in [*facts["calls"], *facts["unresolved_calls"]]:
            if call.get("callee") is None or call["callee"] in self.declared:
                self.calls_by_caller.setdefault(call["caller"], []).append(call)
        for calls in self.calls_by_caller.values():
            calls.sort(key=lambda c: (c["file"], c["line"], c.get("column", 0)))
        self.parse_errors = facts["parse_errors"]

    def function(self, usr):
        """The definition, or a declaration where the project defines none, as for a pure virtual function"""
        declarations = self.declared[usr]
        return next((d for d in declarations if d["definition"]), declarations[0])

    def calls(self, usr):
        return self.calls_by_caller.get(usr, [])

    def named(self, name):
        """The functions of that name or of a qualified one ending in it, several for overloads. Functions of tests
        count only where nothing else has the name."""
        name = name.removeprefix(f"{ROOT_NAMESPACE}::").removeprefix("::")
        functions = map(self.function, self.declared)
        found = [f for f in functions if f"::{plain_name(f['name'])}".endswith(f"::{name}")]
        found = [f for f in found if not is_test_code(f)] or found
        exact = [f for f in found if plain_name(f["name"]) == name]
        return sorted(exact or found, key=lambda f: (f["file"], f["line"]))


def plain_name(name):
    return name.replace(f"{ANONYMOUS_NAMESPACE}::", "")


def is_test_code(item):
    return item["file"].startswith("tests/")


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


def functions_used_outside(model, artifact):
    """Per file outside semantic_artifacts/ and the tests, the functions of artifact it calls or passes on"""
    graph = model.call_graph
    used = {}
    for calls in graph.calls_by_caller.values():
        for call in calls:
            if call.get("callee") is None or is_semantic_artifact_file(call["file"]) or is_test_code(call):
                continue
            if model.declaration_of(graph.function(call["callee"])["namespace"]) == artifact:
                used.setdefault(call["file"], set()).add(call["callee"])
    return dict(sorted(used.items()))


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


def public_functions(model, artifact):
    """The functions a semantic artifact's headers offer, in their order"""
    found = {}
    for usr, declarations in model.call_graph.declared.items():
        for d in declarations:
            in_header = d["file"].startswith("semantic_artifacts/include/")
            is_operator = d["name"].split("::")[-1].startswith("operator")
            if in_header and d["public"] and not is_operator and model.declaration_of(d["namespace"]) == artifact:
                found[usr] = (d["file"], d["line"])
    return [model.call_graph.function(usr) for usr in sorted(found, key=found.get)]


class CallTreeEntry(NamedTuple):
    level: int
    kind: str  # root, call, passed or unresolved
    function: dict  # the callee, None for an unresolved call
    call: dict  # None for a root
    hidden_calls: int  # calls below that the tree leaves out


def call_tree(model, roots, depth):
    """The calls below roots, down to depth. The tree ends at a function of another semantic artifact: how that one
    reaches its answer is a question of its own. It ends too at the domain-free helpers semantic artifacts take from
    include/, whose names and tests state what they guarantee. A function met again expands only where more levels fit
    below it."""
    graph = model.call_graph
    expanded = {}  # usr -> the highest level where the function was expanded
    entries = []

    def visit(function, level, kind, call, caller_artifact):
        in_include = function["file"].startswith("include/")
        enters_helper = in_include and call is not None and is_semantic_artifact_file(call["file"])
        artifact = model.declaration_of(function["namespace"])
        enters_other = call is not None and artifact is not None and artifact != caller_artifact
        calls = graph.calls(function["usr"])
        ends_here = enters_other or enters_helper
        expand = level < depth and not ends_here and level < expanded.get(function["usr"], depth)
        entries.append(CallTreeEntry(level, kind, function, call, 0 if expand else len(calls)))
        if not expand:
            return
        expanded[function["usr"]] = level
        for below in calls:
            if below.get("callee") is None:
                entries.append(CallTreeEntry(level + 1, "unresolved", None, below, 0))
            else:
                visit(graph.function(below["callee"]), level + 1, below["kind"], below, artifact)

    for root in roots:
        visit(root, 0, "root", None, None)
    return entries


TEST_BODY = re.compile(r"(?:.*::)?([^_:]+)_(\w+)_Test::TestBody$")  # the function GoogleTest makes of TEST(Suite, Name)


class Test(NamedTuple):
    suite: str
    name: str
    file: str
    line: int
    usr: str


def all_tests(model):
    """Every test in source order"""
    tests = []
    for usr in model.call_graph.declared:
        function = model.call_graph.function(usr)
        body = TEST_BODY.match(function["name"])
        if body:
            tests.append(Test(body.group(1), body.group(2), function["file"], function["line"], usr))
    return sorted(tests, key=lambda t: (t.file, t.line))


def reaches(model, test, artifact):
    """Whether a test calls a function of artifact or passes it on, itself or through helpers of the tests"""
    graph = model.call_graph
    visited = set()
    pending = [test.usr]
    while pending:
        usr = pending.pop()
        visited.add(usr)
        for call in graph.calls(usr):
            if call.get("callee") is None:
                continue
            callee = graph.function(call["callee"])
            if model.declaration_of(callee["namespace"]) == artifact:
                return True
            if is_test_code(callee) and callee["usr"] not in visited:
                pending.append(callee["usr"])
    return False


def own_test_file(artifact):
    """Where the tests of an owner are by convention: test_orbital_<owner>.cpp below orbital::, test_<owner>.cpp
    directly below the root namespace"""
    *enclosing, owner = artifact.split("::")
    prefix = f"{enclosing[0]}_" if enclosing else ""
    return f"tests/test_{prefix}{owner.removeprefix(prefix)}.cpp"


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
        none = "no other semantic artifact references it" if arguments.reverse else "references no other declaration"
        print(f"{'NONE':<{LABEL_WIDTH}} {none}")
    if arguments.reverse:
        for file, functions in functions_used_outside(model, artifact).items():
            print(f"{'OUTSIDE':<{LABEL_WIDTH}} {file}  functions used: {len(functions)}")
        for line in parse_error_lines(model):
            print(line)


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


CHARACTERS_PER_TOKEN = 4  # roughly, for code and names


def fits(lines, max_tokens):
    return len("\n".join(lines)) <= max_tokens * CHARACTERS_PER_TOKEN


def head_line():
    """The revision an answer holds for"""
    changed = run(["git", "-C", str(REPO), "status", "--porcelain", "--untracked-files=no"])
    revision = run(["git", "-C", str(REPO), "rev-parse", "--short", "HEAD"])
    return f"{'HEAD':<{LABEL_WIDTH}} {revision}{', uncommitted changes included' if changed else ''}"


def parse_error_lines(model):
    return [f"{'NOT-PARSED':<{LABEL_WIDTH}} {error}" for error in model.call_graph.parse_errors.values()]


def short_file_names(files):
    """File names for locations; the whole path where two files share a name"""
    names = [Path(f).name for f in files]
    return {f: Path(f).name if names.count(Path(f).name) == 1 else f for f in files}


def function_text(model, function, artifact):
    """Result, name and parameters; the name is relative to artifact for its own functions and qualified for others"""
    name = plain_name(function["name"])
    if artifact is not None and model.declaration_of(function["namespace"]) == artifact:
        name = name.removeprefix(f"{artifact}::")
    result = f"{function['result']} " if function["result"] else ""
    return f"{result}{name}({function['parameters']})"


def call_tree_lines(model, entries):
    files = sorted({(e.function or e.call)["file"] for e in entries})
    short = short_file_names(files)
    artifacts = []  # per level, the semantic artifact of the last function there
    lines = []
    for entry in entries:
        indent = "  " * entry.level
        place = entry.function or entry.call
        at = f"{short[place['file']]}:{place['line']}"
        if entry.kind == "unresolved":
            lines.append(f"{indent}UNRESOLVED {at}  {source_line(entry.call)}")
            continue
        artifact = model.declaration_of(entry.function["namespace"])
        artifacts[entry.level :] = [artifact]
        text = function_text(model, entry.function, artifacts[entry.level - 1] if entry.level else None)
        passed = "passes " if entry.kind == "passed" else ""
        hidden = f"  +{entry.hidden_calls} calls" if entry.hidden_calls else ""
        lines.append(f"{indent}{passed}{text}  {at}{hidden}")
    return lines + [f"{'FILE':<{LABEL_WIDTH}} {f}" for f in files]


def call_tree_within_budget(model, roots, depth, max_tokens):
    """Lines of the deepest call tree that fits, cut at its end if even the roots alone do not, and what is left out"""
    for fitting_depth in range(depth, -1, -1):
        entries = call_tree(model, roots, fitting_depth)
        if fits(call_tree_lines(model, entries), max_tokens):
            break
    shown = entries
    while shown and not fits(call_tree_lines(model, shown), max_tokens):
        shown = shown[:-1]
    omitted = []
    if fitting_depth < depth:
        omitted.append(f"{'OMITTED':<{LABEL_WIDTH}} levels below {fitting_depth}: ask for one of the functions")
    if len(shown) < len(entries):
        omitted.append(f"{'OMITTED':<{LABEL_WIDTH}} {len(entries) - len(shown)} more functions: raise --max-tokens")
    return call_tree_lines(model, shown) + omitted


def call_tree_roots(model, symbol):
    """The public functions of the semantic artifact of that name, or else the functions of that name"""
    if any(artifact.split("::")[-1] == symbol.split("::")[-1] for artifact in model.declarations):
        return public_functions(model, model.resolve(symbol))
    functions = model.call_graph.named(symbol)
    if not functions:
        raise SystemExit(f"no semantic artifact or function named {symbol}")
    names = sorted({plain_name(f["name"]) for f in functions})
    if len(names) > 1:
        raise SystemExit(f"{symbol} is ambiguous: {', '.join(names)}")
    return functions


def print_call_tree(model, arguments):
    roots = call_tree_roots(model, arguments.symbol)
    lines = call_tree_within_budget(model, roots, arguments.depth, arguments.max_tokens)
    if not roots:
        declaration = model.declarations[model.resolve(arguments.symbol)]
        lines = [f"{'NONE':<{LABEL_WIDTH}} no public functions, only types or constants: {location(declaration)}"]
    limits = "conditions, repetition and state invariants; a missing call is no proof of absence"
    print("\n".join([head_line(), *parse_error_lines(model), *lines, f"{'NOT-SHOWN':<{LABEL_WIDTH}} {limits}"]))


def tests_by_suite_lines(tests):
    lines = []
    suite = None
    for test in tests:
        if test.suite != suite:
            suite = test.suite
            lines.append(f"{'SUITE':<{LABEL_WIDTH}} {suite}")
        lines.append(f"  {test.line} {test.name}")
    return lines


def tests_elsewhere_lines(model, artifact, tests):
    """Per file the number of tests that reach artifact"""
    in_file = {}
    for test in tests:
        in_file.setdefault(test.file, []).append(test)
    lines = []
    for file, candidates in in_file.items():
        reaching = sum(reaches(model, test, artifact) for test in candidates)
        if reaching:
            lines.append(f"{'ELSEWHERE':<{LABEL_WIDTH}} {file}  {reaching} of {len(candidates)} tests reach it")
    return lines


def tests_lines(model, artifact, max_tokens):
    own_file = own_test_file(artifact)
    tests = all_tests(model)
    own = [t for t in tests if t.file == own_file]
    elsewhere = tests_elsewhere_lines(model, artifact, [t for t in tests if t.file != own_file])
    if not own:
        none = f"{'NONE':<{LABEL_WIDTH}} no test file of its own ({own_file})"
        next_lines = [
            f"{'NEXT':<{LABEL_WIDTH}} tests {d.other}" for d in dependencies(model, artifact, reverse=True)
        ]
        return [none, *elsewhere, *next_lines]
    shown = own
    while shown and not fits([*tests_by_suite_lines(shown), *elsewhere], max_tokens):
        shown = shown[:-1]
    omitted = len(own) - len(shown)
    return [
        f"{'FILE':<{LABEL_WIDTH}} {own_file}  {len(own)} tests",
        *tests_by_suite_lines(shown),
        *([f"{'OMITTED':<{LABEL_WIDTH}} {omitted} more tests: raise --max-tokens"] if omitted else []),
        *elsewhere,
    ]


def print_tests(model, arguments):
    artifact = model.resolve(arguments.semantic_artifact)
    first = f"{'SEMANTIC-ARTIFACT':<{LABEL_WIDTH}} {artifact}  {model.declarations[artifact]['role']}"
    lines = tests_lines(model, artifact, arguments.max_tokens)
    print("\n".join([first, head_line(), *parse_error_lines(model), *lines]))


def add_budget_argument(command):
    command.add_argument("--max-tokens", type=int, default=2000, help="rough size limit of the answer (default 2000)")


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
    tests = commands.add_parser("tests", help="the names of a semantic artifact's tests, and where else tests reach it")
    tests.add_argument("semantic_artifact", metavar="semantic-artifact")
    add_budget_argument(tests)
    tests.set_defaults(run=print_tests)
    calltree = commands.add_parser("calltree", help="signatures of a function and what it calls, level by level")
    calltree.add_argument("symbol", help="a function, or a semantic artifact for all its public functions")
    calltree.add_argument("--depth", type=int, default=1, help="levels of calls below the function (default 1)")
    add_budget_argument(calltree)
    calltree.set_defaults(run=print_call_tree)
    arguments = parser.parse_args(argv)
    model = Model(load_facts(arguments.refresh))
    arguments.run(model, arguments)


if __name__ == "__main__":
    main()
