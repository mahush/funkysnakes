#!/usr/bin/env python3
"""Inventory of a codebase's vocabulary: a search aid for terms its glossary may lack

Collects types, enum values, constants, namespaces and frequent words per directory from the files git tracks, tests
left out unless asked for: their words are mostly prose and helpers, and what they test is named in the code. Prints
those that no entry of the glossary has in its name. Most of them need no entry.

Usage: inventory.py [--glossary <file>] [--min-count <n>] [--include-tests] [<path> ...]
       inventory.py --uses [--glossary <file>] [<path> ...]

With --uses, prints where the words of each entry occur instead: the entries to check for a second meaning are those
used in several directories.
"""

import argparse
import re
import subprocess
import sys
from collections import Counter, defaultdict
from pathlib import Path, PurePosixPath
from typing import NamedTuple

sys.dont_write_bytecode = True  # The skill's folder stays as it is
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "glossary"))
import check_glossary as check  # noqa: E402

SOURCE_SUFFIXES = {
    ".c", ".cc", ".cpp", ".cs", ".go", ".h", ".hpp", ".java", ".js", ".jsx", ".kt", ".mjs", ".py", ".rs", ".swift",
    ".ts", ".tsx",
}
MIN_WORD_LENGTH = 4
DIRECTORY_DEPTH = 4  # directories deeper than this count as part of the one above

# Words of English grammar and of programming languages: never a term of a project on their own
COMMON_WORDS = frozenset(
    """
    about above after again against also although among another anything around because been before behind being
    below beside besides between beyond both cannot could does doing done down during each either else even ever
    every exactly fifth first fourth from further gets gives goes have having here however inside instead into
    itself just last least less like made make makes many might more most much must neither never next none nothing
    once only onto other others otherwise outside over own rather same second several shall should since some such
    than that their them then there therefore these they third this those three through thus twice together toward
    towards under unless until upon used uses using very well were what when whenever where whether which while
    whole whom whose will with within without would your abstract array assert async auto await bool boolean break
    case cast catch char class const constexpr continue default define delete double elif else endif enum except
    explicit export extends extern false final finally float friend function goto ifdef ifndef implements import
    include index inline instanceof integer interface iterator lambda list long mutable namespace noexcept null
    nullopt nullptr object operator optional override package param pragma private protected public raise readonly
    register reinterpret return returns self short signed sizeof static string struct super switch template throw
    throws true tuple type typedef typename typeof undefined union unsigned using vector virtual void volatile yield
    brief tparam args argument arguments parameter parameters chrono
    """.split()
)

TYPE = re.compile(
    r"\b(?:enum\s+class|enum\s+struct|class|struct|enum|interface|trait|record|protocol)\s+([A-Z]\w*)"
    r"|\b(?:using|type)\s+([A-Z]\w*)\s*(?:<[^=;{]*>)?\s*="
    r"|^type\s+([A-Z]\w*)\s+(?:struct|interface)",
    re.MULTILINE,
)
ENUM_BODY = re.compile(r"\benum(?:\s+(?:class|struct))?\s+\w+[^{;]*\{([^}]*)\}")
CONSTANT = re.compile(r"\b(?:const|constexpr|final|static)\b[^=({;\n]*?\b([A-Z][A-Z0-9]*(?:_[A-Z0-9]+)+)\s*[={]")
MODULE_CONSTANT = re.compile(r"^([A-Z][A-Z0-9]*(?:_[A-Z0-9]+)+)\s*(?::[^=\n]+)?=", re.MULTILINE)
NAMESPACE = re.compile(r"^\s*(?:export\s+)?(?:namespace|mod|module)\s+([A-Za-z_][\w:.]*)", re.MULTILINE)
COMMENT = re.compile(r"//[^\n]*|/\*.*?\*/", re.DOTALL)


class Candidate(NamedTuple):
    directory: str
    kind: str
    name: str
    count: int


def without_comments(source):
    return COMMENT.sub(" ", source)


def enum_values(source):
    values = [value for body in ENUM_BODY.findall(source) for value in body.split(",")]
    names = [re.match(r"\s*([A-Za-z_]\w*)", value) for value in values]
    return [name.group(1) for name in names if name]


def names_of(source):
    """The names a source declares, by kind"""
    code = without_comments(source)
    return {
        "type": [next(filter(None, groups)) for groups in TYPE.findall(code)],
        "enum value": enum_values(code),
        "constant": CONSTANT.findall(code) + MODULE_CONSTANT.findall(code),
        "namespace": [part for name in NAMESPACE.findall(code) for part in re.split(r"::|\.", name) if part],
    }


def is_test(path):
    """Whether a path is a test by the usual names of its directories and its file"""
    pure = PurePosixPath(path)
    in_test_directory = any(part.lower() in ("test", "tests", "spec", "specs", "__tests__") for part in pure.parts[:-1])
    return in_test_directory or bool(re.search(r"^test_|_test\.|\.(test|spec)\.", pure.name))


def directory_of(path):
    return "/".join(PurePosixPath(path).parent.parts[:DIRECTORY_DEPTH]) or "."


def candidates_of(sources, min_count):
    """Every candidate of the sources, given as text by path, in the order of directory, kind and falling count"""
    names, words = defaultdict(Counter), defaultdict(Counter)
    for path, source in sources.items():
        directory = directory_of(path)
        for kind, found in names_of(source).items():
            names[directory, kind].update(found)
        words[directory].update(
            word for word in check.words_of(source) if len(word) >= MIN_WORD_LENGTH and word not in COMMON_WORDS
        )
    declared = [
        Candidate(directory, kind, name, count)
        for (directory, kind), found in sorted(names.items())
        for name, count in sorted(found.items())
    ]
    frequent = [
        Candidate(directory, "word", word, count)
        for directory, found in sorted(words.items())
        for word, count in sorted(found.items(), key=lambda item: (-item[1], item[0]))
        if count >= min_count
    ]
    return declared + frequent


def entry_names_of(text):
    """The names of a glossary's entries, by the stems of their words"""
    entries = check.entries_of(check.sections_of(text))
    return {check.stems_of(name): name for entry in entries for name in entry.names}


def has_entry(candidate, entry_names):
    """A word is covered by an entry with that word in its name, a declared name by an entry of the same name"""
    if candidate.kind == "word":
        return any(check.stem(candidate.name) in stems for stems in entry_names)
    return check.stems_of(candidate.name) in entry_names


def uses_of(entry_names, sources):
    """How often each entry of one word occurs per directory, for the entries used in more than one"""
    words = defaultdict(Counter)
    for path, source in sources.items():
        words[directory_of(path)].update(map(check.stem, check.words_of(source)))
    uses = {
        name: {directory: found[stems[0]] for directory, found in sorted(words.items()) if found[stems[0]]}
        for stems, name in sorted(entry_names.items())
        if len(stems) == 1
    }
    return {name: found for name, found in uses.items() if len(found) > 1}


def tracked_sources(paths, include_tests=False):
    """The text of the source files git tracks below the paths, by path; none in hidden directories"""
    listed = subprocess.run(["git", "ls-files", "-z", "--", *paths], capture_output=True, text=True, check=True)
    files = [name for name in listed.stdout.split("\0") if PurePosixPath(name).suffix in SOURCE_SUFFIXES]
    files = [name for name in files if include_tests or not is_test(name)]
    files = [name for name in files if not any(part.startswith(".") for part in PurePosixPath(name).parts)]
    return {name: Path(name).read_text(encoding="utf-8", errors="replace") for name in files if Path(name).is_file()}


def report_lines(candidates):
    grouped = defaultdict(list)
    for candidate in candidates:
        grouped[candidate.directory, candidate.kind].append(candidate)
    return [
        f"{directory} | {kind} | " + ", ".join(f"{found.name} {found.count}" for found in group)
        for (directory, kind), group in grouped.items()
    ]


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    parser.add_argument("--glossary", type=Path, default=Path("GLOSSARY.md"))
    parser.add_argument("--min-count", type=int, default=10, help="how often a word occurs in a directory to count")
    parser.add_argument("--include-tests", action="store_true")
    parser.add_argument("--uses", action="store_true", help="print where the words of the entries occur instead")
    parser.add_argument("paths", nargs="*", default=["."], help="what to cover, the whole repository by default")
    options = parser.parse_args()

    entry_names = entry_names_of(options.glossary.read_text(encoding="utf-8") if options.glossary.exists() else "")
    sources = tracked_sources(options.paths, options.include_tests)
    if options.uses:
        for name, found in uses_of(entry_names, sources).items():
            print(f"{name} | " + ", ".join(f"{directory} {count}" for directory, count in found.items()))
        return
    candidates = candidates_of(sources, options.min_count)
    print("\n".join(report_lines([found for found in candidates if not has_entry(found, entry_names)])))


if __name__ == "__main__":
    main()
