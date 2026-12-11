#!/usr/bin/env python3
"""ESA model of funkysnakes: the declared semantic artifacts and the resolved references between them.

The semantic artifacts come from the `@esa role` declarations in their headers (see the esa skill), the references
from libclang over the translation units of `semantic_artifacts/` in `build/compile_commands.json`. Every reference is
static and resolved by libclang; a missing reference is no proof of absence. See README.md for setup and use.
"""

import argparse
import importlib.metadata
import json
import os
import re
import subprocess
import sys
from pathlib import Path
from typing import NamedTuple

import clang.cindex as ci

BINDINGS_VERSION = importlib.metadata.version("libclang")
BINDINGS_MAJOR = int(BINDINGS_VERSION.split(".")[0])

REPO = Path(__file__).resolve().parents[2]
SOURCES = REPO / "semantic_artifacts"
BUILD = REPO / "build"
COMPILE_DATABASE = BUILD / "compile_commands.json"
FACTS = BUILD / "esa_model" / "facts.json"

ROOT_NAMESPACE = "snake"
LABEL_WIDTH = len("SEMANTIC-ARTIFACT") + 1  # labels such as APPLIES, SITE, NEXT pad to it
STATE_TYPE = "State"  # the type that holds an Authority's state
ANONYMOUS_NAMESPACE = "(anonymous)"
ROLE_LINE = re.compile(r"@esa role (.+?)\s*$")
ROLES = (
    "Domain Authority",
    "Domain Policy",
    "Platform Authority",
    "Platform Policy",
    "Platform Guarantee",
    "Platform Assumption",
    "Domain Application",
    "Domain System Boundary",
    "Execution interface",
)

K = ci.CursorKind
FUNCTION_KINDS = {
    K.FUNCTION_DECL,
    K.CXX_METHOD,
    K.CONSTRUCTOR,
    K.DESTRUCTOR,
    K.CONVERSION_FUNCTION,
    K.FUNCTION_TEMPLATE,
}
EXPRESSION_REFERENCE_KINDS = {K.DECL_REF_EXPR, K.MEMBER_REF_EXPR}
TYPE_REFERENCE_KINDS = {K.TYPE_REF, K.TEMPLATE_REF}
CLASS_KINDS = {
    K.CLASS_DECL,
    K.STRUCT_DECL,
    K.UNION_DECL,
    K.CLASS_TEMPLATE,
    K.CLASS_TEMPLATE_PARTIAL_SPECIALIZATION,
}


# --- libclang setup -------------------------------------------------------------------------------------------------


def run(command):
    try:
        return subprocess.run(command, capture_output=True, text=True, check=True).stdout.strip()
    except (OSError, subprocess.CalledProcessError):
        return ""


def xcode_libclangs():
    """libclang of the Command Line Tools or Xcode on macOS; Apple numbers its versions apart from LLVM, and those
    of a supported macOS are newer than the bindings"""
    developer = run(["xcode-select", "-p"])
    if not developer:
        return []
    return [
        Path(developer) / "usr/lib/libclang.dylib",
        Path(developer) / "Toolchains/XcodeDefault.xctoolchain/usr/lib/libclang.dylib",
    ]


def llvm_libclangs():
    """libclang of LLVM installations, each with its major version"""
    candidates = []
    llvm_libdir = run(["llvm-config", "--libdir"])
    llvm_version = run(["llvm-config", "--version"])
    if llvm_libdir and llvm_version:
        major = int(llvm_version.split(".")[0])
        candidates += [(major, path) for path in Path(llvm_libdir).glob("libclang.so*")]
    for path in Path("/usr/lib").glob("llvm-*/lib/libclang.so*"):
        candidates.append((int(re.search(r"llvm-(\d+)", str(path)).group(1)), path))
    return candidates


def fitting_llvm_libclangs(candidates):
    """The LLVM libclang candidates the bindings can load, newest first: older ones lack functions the bindings call"""
    fitting = [(major, path) for major, path in candidates if major >= BINDINGS_MAJOR]
    return [path for _major, path in sorted(fitting, key=lambda candidate: candidate[0], reverse=True)]


def system_libclangs():
    """System libclang libraries that exist and fit the bindings: from the Command Line Tools or Xcode on macOS, from
    LLVM elsewhere"""
    candidates = [*xcode_libclangs(), *fitting_llvm_libclangs(llvm_libclangs())]
    return [str(c) for c in candidates if c.exists()]


def configure_libclang():
    """Use a system libclang where one fits: it matches the system's C++ headers and ships clang's builtin headers,
    which the one bundled with the pip bindings lacks"""
    library = os.environ.get("ESA_MODEL_LIBCLANG") or next(iter(system_libclangs()), None)
    if library:
        ci.Config.set_library_file(library)
    try:
        ci.conf.lib
    except ci.LibclangError as error:
        raise SystemExit(
            f"libclang {library or 'of the bindings'} cannot be loaded by the bindings {BINDINGS_VERSION}: {error}\n"
            f"Set ESA_MODEL_LIBCLANG to a libclang {BINDINGS_MAJOR} or newer."
        )


def sysroot_arguments():
    sdk = run(["xcrun", "--show-sdk-path"])
    return ["-isysroot", sdk] if sdk else []


def compile_arguments(command):
    arguments = []
    skip_next = False
    for argument in list(command.arguments)[1:]:
        if skip_next:
            skip_next = False
        elif argument == "-o":
            skip_next = True
        elif argument == "-Werror" or argument.startswith("-Werror="):
            continue  # libclang's warnings need not match the configured compiler's
        elif argument != "-c" and argument != command.filename:
            arguments.append(argument)
    return arguments + sysroot_arguments()


# --- extraction -----------------------------------------------------------------------------------------------------


def relative_path(name):
    return os.path.relpath(os.path.realpath(name), REPO)


def is_source(cursor, cache={}):
    file = cursor.location.file
    if file is None:
        return False
    name = file.name
    if name not in cache:
        cache[name] = os.path.realpath(name).startswith(str(SOURCES) + os.sep)
    return cache[name]


def namespace_id(names):
    """Namespace path below the root namespace: ("snake", "orbital", "scoring_policy") -> orbital::scoring_policy"""
    names = [n or ANONYMOUS_NAMESPACE for n in names]
    if names and names[0] == ROOT_NAMESPACE:
        names = names[1:]
    return "::".join(names)


def enclosing_namespaces(cursor):
    names = []
    parent = cursor.semantic_parent
    while parent is not None and parent.kind != K.TRANSLATION_UNIT:
        if parent.kind == K.NAMESPACE:
            names.append(parent.spelling)
        parent = parent.semantic_parent
    return list(reversed(names))


def qualified_name(cursor):
    names = [cursor.spelling]
    parent = cursor.semantic_parent
    while parent is not None and parent.kind != K.TRANSLATION_UNIT:
        names.append(parent.spelling or ANONYMOUS_NAMESPACE)
        parent = parent.semantic_parent
    names = list(reversed(names))
    return "::".join(names[1:] if names[0] == ROOT_NAMESPACE else names)


class Extraction:
    """Collects namespace extents and references from the translation units"""

    def __init__(self):
        self.namespace_extents = {}  # file -> [(start line, end line, namespace id)]
        self.references = {}  # (file, line, column, kind, target) -> reference
        self.state_fields = {}  # (file, line) -> field of a semantic artifact's State

    def add_translation_unit(self, unit):
        self.visit(unit.cursor, [], None, None)

    def visit(self, cursor, namespaces, enclosing, called_usr):
        for child in cursor.get_children():
            if not is_source(child):
                continue
            child_namespaces, child_enclosing, child_called_usr = namespaces, enclosing, called_usr
            if child.kind == K.NAMESPACE:
                child_namespaces = namespaces + [child.spelling]
                file = relative_path(child.location.file.name)
                extent = (child.extent.start.line, child.extent.end.line, namespace_id(child_namespaces))
                self.namespace_extents.setdefault(file, set()).add(extent)
            elif child.kind == K.FIELD_DECL and child.semantic_parent.spelling == STATE_TYPE:
                self.add_state_field(child)
            elif child.kind in FUNCTION_KINDS or child.kind in CLASS_KINDS:
                child_enclosing = child  # declared or defined: a header's declarations are sites too
            elif child.kind == K.CALL_EXPR and child.referenced is not None:
                child_called_usr = child.referenced.get_usr()
            elif child.kind in EXPRESSION_REFERENCE_KINDS or child.kind in TYPE_REFERENCE_KINDS:
                self.add_reference(child, namespaces, enclosing, called_usr)
            self.visit(child, child_namespaces, child_enclosing, child_called_usr)

    def add_state_field(self, cursor):
        file = relative_path(cursor.location.file.name)
        self.state_fields[(file, cursor.location.line)] = {
            "file": file,
            "line": cursor.location.line,
            "namespace": namespace_id(enclosing_namespaces(cursor)),
            "type": cursor.type.get_canonical().spelling,  # through aliases, e.g. PerPlayerSnakes
        }

    def add_reference(self, cursor, namespaces, enclosing, called_usr):
        target = cursor.referenced
        if target is None or target.location.file is None:
            return
        if cursor.kind in TYPE_REFERENCE_KINDS:
            kind = "type"
        elif target.get_usr() == called_usr:
            kind = "call"
        else:
            kind = "value"
        source_namespaces = enclosing_namespaces(enclosing) if enclosing is not None else namespaces
        location = cursor.location
        reference = {
            "file": relative_path(location.file.name),
            "line": location.line,
            "column": location.column,
            "kind": kind,
            "source_namespace": namespace_id(source_namespaces),
            "enclosing": qualified_name(enclosing) if enclosing is not None else None,  # nearest function or class
            "target_namespace": namespace_id(enclosing_namespaces(target)),
            "target": qualified_name(target),
        }
        key = (reference["file"], reference["line"], reference["column"], kind, reference["target"])
        self.references[key] = reference


def declared_roles(extraction):
    """Semantic artifacts with their declared roles, from the `@esa role` lines and the namespaces enclosing them"""
    declarations = []
    declared = {}  # namespace id -> location of its declaration
    for file, extents in sorted(extraction.namespace_extents.items()):
        lines = (REPO / file).read_text().split("\n")
        for index, text in enumerate(lines):
            match = ROLE_LINE.search(text)
            if not match:
                continue
            line = index + 1
            if match.group(1) not in ROLES:
                raise SystemExit(f"{file}:{line}: unknown role {match.group(1)}; known: {', '.join(ROLES)}")
            enclosing = [e for e in extents if e[0] <= line <= e[1]]
            if not enclosing:
                raise SystemExit(f"{file}:{line}: @esa role outside any namespace")
            namespace = max(enclosing, key=lambda e: (e[0], len(e[2])))[2]
            if namespace in declared:
                raise SystemExit(f"{file}:{line}: {namespace} already declares its role at {declared[namespace]}")
            declared[namespace] = f"{file}:{line}"
            declarations.append(
                {
                    "id": namespace,
                    "role": match.group(1),
                    "scope": "/".join(Path(file).parts[2:4]),  # semantic_artifacts/include/<layer>/<scope>/...
                    "file": file,
                    "line": line,
                    "statement": statement_of(lines, index),
                }
            )
    return declarations


def unparsed_declarations(extraction):
    """Role declarations in headers that no translation unit of semantic_artifacts/ includes, so the model lacks them"""
    return [
        f"{path.relative_to(REPO)}:{number}"
        for path in sorted((SOURCES / "include").rglob("*.hpp"))
        if str(path.relative_to(REPO)) not in extraction.namespace_extents
        for number, text in enumerate(path.read_text().split("\n"), start=1)
        if ROLE_LINE.search(text)
    ]


def statement_of(lines, role_index):
    """First paragraph of the doc comment that holds the role declaration"""
    paragraphs = comment_paragraphs(lines, role_index)
    return paragraphs[0].removeprefix("@brief ") if paragraphs else ""


def comment_paragraphs(lines, role_index):
    """Paragraphs of the doc comment that holds the role declaration, each joined into one line"""
    start = role_index
    while start > 0 and not lines[start].lstrip().startswith("/**"):
        start -= 1
    paragraphs = [[]]
    for text in lines[start + 1 : role_index]:
        text = text.strip().lstrip("*").strip()
        if text:
            paragraphs[-1].append(text)
        elif paragraphs[-1]:
            paragraphs.append([])
    return [" ".join(p) for p in paragraphs if p]


def extract():
    configure_libclang()
    database = ci.CompilationDatabase.fromDirectory(str(BUILD))
    index = ci.Index.create()
    extraction = Extraction()
    errors = []
    files_read = {relative_path(__file__), relative_path(COMPILE_DATABASE), *source_files()}
    for command in database.getAllCompileCommands():
        file = os.path.realpath(os.path.join(command.directory, command.filename))
        if not file.startswith(str(SOURCES) + os.sep):
            continue
        cwd = os.getcwd()
        os.chdir(command.directory)
        try:
            unit = index.parse(file, args=compile_arguments(command))
        finally:
            os.chdir(cwd)
        errors += [str(d) for d in unit.diagnostics if d.severity >= ci.Diagnostic.Error]
        files_read |= repository_includes(unit)
        extraction.add_translation_unit(unit)
    if errors:
        raise SystemExit("libclang could not parse the sources:\n  " + "\n  ".join(errors[:10]))
    namespaces = sorted({e[2] for extents in extraction.namespace_extents.values() for e in extents})
    return {
        "declarations": declared_roles(extraction),
        "unparsed": unparsed_declarations(extraction),
        "namespaces": namespaces,
        "references": sorted(extraction.references.values(), key=lambda r: (r["file"], r["line"], r["column"])),
        "state_fields": sorted(extraction.state_fields.values(), key=lambda f: (f["file"], f["line"])),
        "files_read": modification_times(sorted(files_read)),
    }


# --- facts cache ----------------------------------------------------------------------------------------------------


def source_files():
    return {relative_path(path) for path in [*SOURCES.rglob("*.hpp"), *SOURCES.rglob("*.cpp")]}


def repository_includes(unit):
    """The files of the repository a translation unit includes, the build's fetched dependencies among them"""
    names = (os.path.realpath(inclusion.include.name) for inclusion in unit.get_includes())
    return {relative_path(name) for name in names if name.startswith(str(REPO) + os.sep)}


def modification_times(files):
    """Modification time in nanoseconds of each file relative to the repository, None for a missing one"""
    times = {}
    for file in files:
        try:
            times[file] = (REPO / file).stat().st_mtime_ns
        except FileNotFoundError:
            times[file] = None
    return times


def is_stale(facts):
    """Whether a file the extraction read changed or disappeared since, or a source file appeared"""
    files_read = facts.get("files_read", {})
    return modification_times(files_read) != files_read or not source_files() <= files_read.keys()


def load_facts(refresh=False):
    if not COMPILE_DATABASE.exists():
        raise SystemExit(f"{COMPILE_DATABASE.relative_to(REPO)} is missing: configure first, cmake -S . -B build")
    facts = None if refresh or not FACTS.exists() else json.loads(FACTS.read_text())
    if facts is None or is_stale(facts):
        facts = extract()
        FACTS.parent.mkdir(parents=True, exist_ok=True)
        FACTS.write_text(json.dumps(facts, indent=1))
    return facts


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
