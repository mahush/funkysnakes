#!/usr/bin/env python3
"""Inventory of a codebase's vocabulary: which candidates for its glossary are not accounted for yet

Collects types, enum values, constants, namespaces and frequent words per directory from the files git tracks, tests
left out unless asked for: their words are mostly prose and helpers, and what they test is named in the code. A
candidate is accounted for if an entry of the glossary covers it (by its name, or under `_Code_` or `_Avoid_`) or the
ledger gives a reason why it has none. Prints the rest and exits with 1 while there is any.

Usage: inventory.py --ledger <file> [--glossary <file>] [--min-count <n>] [--include-tests] [<path> ...]
       inventory.py --uses [--glossary <file>] [<path> ...]

The ledger is a text file with one decision per line, `<candidate><tab><reason>`; `#` starts a comment. A candidate is
written as printed, or as a pattern such as `*Tag` for several names of one kind. `<directory>:<candidate>` limits a
decision to one directory, for a name that means different things in different places.

With --uses, prints where the words of each entry occur instead: the entries to check for a second meaning are those
used in several directories.
"""

import argparse
import re
import subprocess
import sys
from collections import Counter, defaultdict
from fnmatch import fnmatchcase
from pathlib import Path, PurePosixPath
from typing import NamedTuple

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
EXPLANATION = re.compile(r"\s*(?:which|who|whose|as|the|its?|a|an|what|that|except|since|because|one)\b")
COMMENT = re.compile(r"//[^\n]*|/\*.*?\*/", re.DOTALL)


class Candidate(NamedTuple):
    directory: str
    kind: str
    name: str
    count: int


def words_of(text):
    """The words of prose and of identifiers, in lower case: `OrderEnded` gives order and ended"""
    split = re.sub(r"([a-z0-9])([A-Z])|([A-Z])([A-Z][a-z])", r"\1\3 \2\4", text)
    return [word.lower() for word in re.findall(r"[A-Za-z]+", split)]


def stem(word):
    """A word without its inflection, so that one entry covers its plural and its verb forms; rough on purpose"""
    for suffix in ("ings", "ing", "ies", "ions", "ion", "ed", "es", "s", "e"):
        if word.endswith(suffix) and len(word) - len(suffix) >= 3:
            return word[: -len(suffix)] + ("y" if suffix == "ies" else "")
    return word


def singular(name):
    """A name in lower case with its last word in the singular, to tell whether two names are the same"""
    words = words_of(name)
    last = re.sub(r"(?<=[^s])s$", "", re.sub(r"ies$", "y", words[-1])) if words else ""
    return " ".join([*words[:-1], last])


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
            word for word in words_of(source) if len(word) >= MIN_WORD_LENGTH and word not in COMMON_WORDS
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


class Glossary(NamedTuple):
    identifiers: frozenset  # Named under _Code_
    entry_names: dict  # By the stems of their words
    stems: frozenset  # Of the words in the names of the entries and under _Code_ and _Avoid_


def stems_of(text):
    return tuple(stem(word) for word in words_of(text))


def avoided_words(line):
    """The words an _Avoid_ line names, without the explanations: tap of `tap, which is the gesture that causes it`"""
    words = []
    for clause in line.replace("\n", " ").split(";"):
        for part in clause.split(","):
            if EXPLANATION.match(part):
                break
            words.append(re.split(r" for | alone\b", part)[0].strip())
    return [word for word in words if word]


def glossary_of(text):
    """What the entries of a glossary cover. A word that only occurs in a definition has no entry"""
    text = re.sub(r"```.*?```", "", text, flags=re.DOTALL)
    headings = re.findall(r"^(\*\*.+\*\*):$", text, re.MULTILINE)
    entry_names = [name for heading in headings for name in re.findall(r"\*\*(.+?)\*\*", heading)]
    code, avoid = (
        re.findall(rf"^_{kind}_: (.*(?:\n(?!_\w+_:|\n).*)*)", text, re.MULTILINE) for kind in ("Code", "Avoid")
    )
    avoided = [word for line in avoid for word in avoided_words(line)]
    identifiers = re.findall(r"\w+", " ".join(re.findall(r"`([^`]+)`", " ".join(code))))
    return Glossary(
        frozenset(identifiers),
        {stems_of(name): name for name in entry_names},
        frozenset(stems_of(" ".join(entry_names + identifiers + avoided))),
    )


def ledger_of(text):
    """The reason for each candidate or pattern of a ledger"""
    lines = [line for line in text.splitlines() if line.strip() and not line.startswith("#")]
    decisions = [line.split("\t", 1) for line in lines]
    without_reason = [decision[0] for decision in decisions if len(decision) < 2 or not decision[1].strip()]
    if without_reason:
        raise ValueError(f"ledger lines without a tab and a reason: {', '.join(without_reason)}")
    return {name.strip(): reason.strip() for name, reason in decisions}


def has_entry(candidate, glossary):
    """A word is covered by an entry with that word; a declared name as an identifier or by an entry of the same name"""
    if candidate.kind == "word":
        return stem(candidate.name) in glossary.stems
    return candidate.name in glossary.identifiers or stems_of(candidate.name) in glossary.entry_names


def matches(candidate, pattern):
    directory, separator, name = pattern.rpartition(":")
    return fnmatchcase(candidate.name, name) and (not separator or candidate.directory == directory)


def has_reason(candidate, ledger):
    return any(matches(candidate, pattern) for pattern in ledger)


def unused_reasons(candidates, glossary, ledger):
    """The ledger's patterns that no candidate without an entry needs"""
    without_entry = [candidate for candidate in candidates if not has_entry(candidate, glossary)]
    return [pattern for pattern in ledger if not any(matches(candidate, pattern) for candidate in without_entry)]


def uses_of(glossary, sources):
    """How often each entry of one word occurs per directory, for the entries used in more than one"""
    words = defaultdict(Counter)
    for path, source in sources.items():
        words[directory_of(path)].update(map(stem, words_of(source)))
    uses = {
        name: {directory: found[stems[0]] for directory, found in sorted(words.items()) if found[stems[0]]}
        for stems, name in sorted(glossary.entry_names.items())
        if len(stems) == 1
    }
    return {name: found for name, found in uses.items() if len(found) > 1}


def unaccounted(candidates, glossary, ledger):
    return [
        candidate
        for candidate in candidates
        if not has_entry(candidate, glossary) and not has_reason(candidate, ledger)
    ]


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
    parser.add_argument("--ledger", type=Path, help="decisions about candidates without an entry")
    parser.add_argument("--glossary", type=Path, default=Path("GLOSSARY.md"))
    parser.add_argument("--min-count", type=int, default=10, help="how often a word occurs in a directory to count")
    parser.add_argument("--include-tests", action="store_true")
    parser.add_argument("--uses", action="store_true", help="print where the words of the entries occur instead")
    parser.add_argument("paths", nargs="*", default=["."], help="what to cover, the whole repository by default")
    options = parser.parse_args()

    glossary = glossary_of(options.glossary.read_text(encoding="utf-8") if options.glossary.exists() else "")
    sources = tracked_sources(options.paths, options.include_tests)
    if options.uses:
        for name, found in uses_of(glossary, sources).items():
            print(f"{name} | " + ", ".join(f"{directory} {count}" for directory, count in found.items()))
        return 0
    if options.ledger is None:
        parser.error("--ledger is required, unless --uses is given")

    ledger = ledger_of(options.ledger.read_text(encoding="utf-8") if options.ledger.exists() else "")
    candidates = candidates_of(sources, options.min_count)
    left = unaccounted(candidates, glossary, ledger)

    print("\n".join(report_lines(left)))
    if unused := unused_reasons(candidates, glossary, ledger):
        print(f"ledger lines without use: {', '.join(unused)}")
    print(f"{len({c.name for c in candidates})} candidates, {len({c.name for c in left})} not accounted for")
    return 1 if left else 0


if __name__ == "__main__":
    sys.exit(main())
