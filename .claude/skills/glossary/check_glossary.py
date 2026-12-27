#!/usr/bin/env python3
"""Check that a glossary keeps the format of the glossary skill

Prints what breaks it and exits with 1 if anything does: a level without a section, text in a level that is no entry, a
name with two entries, an entry out of alphabetical order, a bold word without an entry, a domain definition that uses a
technical term, a contrast to a word without an entry or without an explanation, and a line of an unknown kind. Prints
as hints, which may be right as they are, the definitions that use the name of another entry in plain text.

Usage: check_glossary.py [<glossary>]
"""

import re
import sys
from collections import Counter
from pathlib import Path
from typing import NamedTuple

LEVELS = ("Domain", "Technical")


class Entry(NamedTuple):
    level: str  # Heading of its section: Domain or Technical
    names: tuple
    definition: str
    lines: dict  # Text by kind; the format knows only Avoid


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


def stems_of(text):
    return tuple(stem(word) for word in words_of(text))


def singular(name):
    """A name in lower case with its last word in the singular, to tell whether two names are the same"""
    words = words_of(name)
    last = re.sub(r"(?<=[^s])s$", "", re.sub(r"ies$", "y", words[-1])) if words else ""
    return " ".join([*words[:-1], last])


def one_line(text):
    return re.sub(r"\s+", " ", text).strip()


def sections_of(text):
    """The text below each heading of the second level"""
    parts = re.split(r"^## (.+)$", text, flags=re.MULTILINE)
    return dict(zip(parts[1::2], parts[2::2]))


def blocks_of(sections, level):
    """The blocks of a level that blank lines separate, each with its match as an entry; None if it is no entry"""
    blocks = [block.strip() for block in re.split(r"\n{2,}", sections.get(level, "")) if block.strip()]
    return [(block, re.match(r"(\*\*.+\*\*):\n(.*)", block, re.DOTALL)) for block in blocks]


def entries_of(sections):
    entries = []
    for level in LEVELS:
        for _, found in blocks_of(sections, level):
            if found:
                names = tuple(re.findall(r"\*\*(.+?)\*\*", found.group(1)))
                definition, *lines = re.split(r"^_(\w+)_: ", found.group(2), flags=re.MULTILINE)
                by_kind = {kind: one_line(line) for kind, line in zip(lines[::2], lines[1::2])}
                entries.append(Entry(level, names, one_line(definition), by_kind))
    return entries


def levels_of(entries):
    """The level of each name, the name in the singular"""
    return {singular(name): entry.level for entry in entries for name in entry.names}


def entry_name(word, levels):
    """The name of the entry a bold word refers to, also in another form: concluded for conclude; None without one"""
    if singular(word) in levels:
        return singular(word)
    return next((name for name in levels if stems_of(name) == stems_of(word)), None)


def contrasts_of(entry):
    """The words an entry is contrasted with, each with its explanation"""
    clauses = [clause.partition(",") for clause in entry.lines.get("Avoid", "").split(";")]
    return {word.strip(): explanation.strip() for word, _, explanation in clauses if word.strip()}


def problems_of(entry, levels):
    bold = {word: entry_name(word, levels) for word in re.findall(r"\*\*(.+?)\*\*", entry.definition)}
    contrasts = contrasts_of(entry)
    return (
        [f"no entry for bold '{word}'" for word, name in bold.items() if name is None]
        + [f"uses the technical '{word}'" for word, name in bold.items()
           if entry.level == "Domain" and levels.get(name) == "Technical"]
        + [f"avoids '{word}', which has no entry" for word in contrasts if entry_name(word, levels) is None]
        + [f"avoids '{word}' without saying what it is right for" for word, why in contrasts.items() if not why]
        + [f"unknown line _{kind}_" for kind in entry.lines if kind != "Avoid"]
    )


def order_of(entry):
    """What the entries of a level are sorted by"""
    return entry.names[0].lower()


def misplaced(entries):
    """The entries that come after one they should precede"""
    neighbors = zip(entries, entries[1:])
    return [later for entry, later in neighbors if entry.level == later.level and order_of(later) < order_of(entry)]


def unread(sections):
    """What the check cannot read as a level or an entry"""
    return [f"no section '{level}'" for level in LEVELS if level not in sections] + [
        f"no entry, in {level}: '{block.splitlines()[0]}'"
        for level in LEVELS
        for block, found in blocks_of(sections, level)
        if not found
    ]


def problems_in(text):
    sections = sections_of(text)
    entries = entries_of(sections)
    levels = levels_of(entries)
    counted = Counter(singular(name) for entry in entries for name in entry.names)
    return (
        unread(sections)
        + [f"{name}: has {count} entries" for name, count in counted.items() if count > 1]
        + [f"{entry.names[0]}: not in alphabetical order" for entry in misplaced(entries)]
        + [f"{entry.names[0]}: {problem}" for entry in entries for problem in problems_of(entry, levels)]
    )


def plain_uses(entry, levels):
    """Names of other entries, of two words or more, that the definition uses without marking them"""
    plain = re.sub(r"\*\*.+?\*\*|`.+?`", " . ", entry.definition).lower()
    own = {singular(name) for name in entry.names}
    others = [name for name in levels if " " in name and name not in own]
    return [name for name in others if re.search(rf"\b{re.escape(name)}s?\b", plain)]


def main():
    text = Path(sys.argv[1] if len(sys.argv) > 1 else "GLOSSARY.md").read_text(encoding="utf-8")
    entries = entries_of(sections_of(text))
    levels = levels_of(entries)
    problems = problems_in(text)
    hints = [f"hint: {entry.names[0]}: '{name}' is not bold" for entry in entries for name in plain_uses(entry, levels)]

    if problems or hints:
        print("\n".join(problems + hints))
    per_level = Counter(entry.level for entry in entries)
    print(
        f"{len(entries)} entries, {per_level['Domain']} Domain and {per_level['Technical']} Technical; "
        f"{len(problems)} problems, {len(hints)} hints"
    )
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
