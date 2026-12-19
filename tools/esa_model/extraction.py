"""Facts about the sources for the ESA model: the `@esa role` declarations and the references libclang resolves

Reads the translation units of `semantic_artifacts/` in `build/compile_commands.json` and caches what it found in
`build/esa_model/`: the facts of each translation unit until a file it read changes, and all of them merged.
"""

import importlib.metadata
import json
import os
import re
import subprocess
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import clang.cindex as ci

BINDINGS_VERSION = importlib.metadata.version("libclang")
BINDINGS_MAJOR = int(BINDINGS_VERSION.split(".")[0])

REPO = Path(__file__).resolve().parents[2]
SOURCES = REPO / "semantic_artifacts"
BUILD = REPO / "build"
COMPILE_DATABASE = BUILD / "compile_commands.json"
FACTS = BUILD / "esa_model" / "facts.json"
UNIT_FACTS = BUILD / "esa_model" / "units"  # the facts of each translation unit, which FACTS merges
EXTRACTION_FILE = str(Path(__file__).resolve().relative_to(REPO))
COMPILE_DATABASE_FILE = str(COMPILE_DATABASE.relative_to(REPO))

ROOT_NAMESPACE = "snake"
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


def declared_roles(namespace_extents):
    """Semantic artifacts with their declared roles, from the `@esa role` lines and the namespaces enclosing them"""
    declarations = []
    declared = {}  # namespace id -> location of its declaration
    for file, extents in sorted(namespace_extents.items()):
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


def unparsed_declarations(namespace_extents):
    """Role declarations in headers that no translation unit of semantic_artifacts/ includes, so the model lacks them"""
    return [
        f"{path.relative_to(REPO)}:{number}"
        for path in sorted((SOURCES / "include").rglob("*.hpp"))
        if str(path.relative_to(REPO)) not in namespace_extents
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


def merged_by_location(units, kind):
    """The facts of one kind from all units in source order, those of a header several units include only once"""
    merged = {}
    for unit in units:
        for fact in unit[kind]:
            merged[(fact["file"], fact["line"], fact.get("column", 0), json.dumps(fact, sort_keys=True))] = fact
    return [fact for _location, fact in sorted(merged.items(), key=lambda item: item[0])]


def extract_unit(file, directory, arguments):
    """The facts of one translation unit and what they depend on: its arguments and the files it read"""
    cwd = os.getcwd()
    os.chdir(directory)
    try:
        unit = ci.Index.create().parse(str(REPO / file), args=arguments)
    finally:
        os.chdir(cwd)
    extraction = Extraction()
    extraction.add_translation_unit(unit)
    return {
        "file": file,
        "arguments": arguments,
        "parse_errors": [str(d) for d in unit.diagnostics if d.severity >= ci.Diagnostic.Error],
        "namespace_extents": sorted([f, *e] for f, extents in extraction.namespace_extents.items() for e in extents),
        "references": list(extraction.references.values()),
        "state_fields": list(extraction.state_fields.values()),
        "files_read": modification_times(sorted({EXTRACTION_FILE, file, *repository_includes(unit)})),
    }


def compiled_units():
    """(file, directory, arguments) of each translation unit of the sources in the compilation database"""
    units = {}
    for command in ci.CompilationDatabase.fromDirectory(str(BUILD)).getAllCompileCommands():
        path = os.path.realpath(os.path.join(command.directory, command.filename))
        if path.startswith(str(SOURCES) + os.sep):
            file = relative_path(path)
            units[file] = (file, command.directory, compile_arguments(command))
    return list(units.values())


def extract(refresh=False):
    """Facts of all translation units, parsing in parallel those whose cached facts are stale, or all with refresh"""
    configure_libclang()
    compiled = compiled_units()
    cached = {} if refresh else {file: cached_unit(file, arguments) for file, _directory, arguments in compiled}
    stale = [unit for unit in compiled if cached.get(unit[0]) is None]
    if stale:
        with ProcessPoolExecutor(min(len(stale), os.cpu_count() or 1), initializer=configure_libclang) as pool:
            for unit in pool.map(extract_unit, *zip(*stale)):
                cached[unit["file"]] = unit
                if not unit["parse_errors"]:  # what is missing may appear without a file the unit read changing
                    write_json(unit_facts_path(unit["file"]), unit)
    return merge([cached[file] for file, _directory, _arguments in compiled])


def merge(units):
    errors = [error for unit in units for error in unit["parse_errors"]]
    if errors:
        raise SystemExit("libclang could not parse the sources:\n  " + "\n  ".join(errors[:10]))
    namespace_extents = {}
    for unit in units:
        for file, *extent in unit["namespace_extents"]:
            namespace_extents.setdefault(file, set()).add(tuple(extent))
    files_read = modification_times([EXTRACTION_FILE, COMPILE_DATABASE_FILE, *source_files()])
    for unit in units:
        files_read |= unit["files_read"]
    return {
        "declarations": declared_roles(namespace_extents),
        "unparsed": unparsed_declarations(namespace_extents),
        "namespaces": sorted({e[2] for extents in namespace_extents.values() for e in extents}),
        "references": merged_by_location(units, "references"),
        "state_fields": merged_by_location(units, "state_fields"),
        "files_read": files_read,
    }


# --- facts cache ----------------------------------------------------------------------------------------------------


def unit_facts_path(file):
    return UNIT_FACTS / f"{file}.json"


def cached_unit(file, arguments):
    """The cached facts of a translation unit, or None if there are none or they are stale"""
    path = unit_facts_path(file)
    unit = json.loads(path.read_text()) if path.exists() else None
    if unit is None or unit["arguments"] != arguments or modification_times(unit["files_read"]) != unit["files_read"]:
        return None
    return unit


def write_json(path, content):
    """Replaces the file in one step, so that a query running at the same time never reads half of it"""
    path.parent.mkdir(parents=True, exist_ok=True)
    partial = path.with_name(f"{path.name}.{os.getpid()}")
    partial.write_text(json.dumps(content))
    partial.replace(path)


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
        facts = extract(refresh)
        write_json(FACTS, facts)
    return facts
