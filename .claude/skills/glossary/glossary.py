#!/usr/bin/env python3
"""Look up and add terms of a glossary written in the format of the glossary skill

Run from the repository root:
  glossary.py lookup <term> ...
  glossary.py names [Domain | Technical]
  glossary.py add --level Domain|Technical --name <name> --definition <text> [--avoid <contrasts>]

lookup prints the entry with that name, or else those with the term in their name, and only names the entries that are
contrasted with it. It exits with 1 if a term has neither. add writes an entry in its alphabetical place, but only if
the glossary keeps its format; otherwise it prints the problems and exits with 1.
"""

import argparse
import re
import sys
import textwrap
from pathlib import Path

sys.dont_write_bytecode = True  # The skill's folder stays as it is
import check_glossary as check  # noqa: E402

WIDTH = 120


def entries_in(text):
    return check.entries_of(check.sections_of(text))


def entries_for(entries, term):
    """The entries with that name; else another form of it, conclude for concluded; else those with it in their name"""
    stems = check.stems_of(term)
    matches = (
        lambda name: check.singular(name) == check.singular(term),
        lambda name: check.stems_of(name) == stems,
        lambda name: bool(stems) and set(stems) <= set(check.stems_of(name)),
    )
    found = ([entry for entry in entries if any(map(is_match, entry.names))] for is_match in matches)
    return next(filter(None, found), [])


def similar_names(entries, term):
    """The names that share a word with the term"""
    stems = set(check.stems_of(term))
    return [name for entry in entries for name in entry.names if stems & set(check.stems_of(name))]


def lookup(text, term):
    """What the glossary says about a term, also a pair as names prints it, and whether it says anything"""
    term = term.split(" / ")[0]
    entries = entries_in(text)
    found = [f"[{entry.level}]\n{entry_text(entry)}" for entry in entries_for(entries, term)]
    if not found:
        similar = similar_names(entries, term)
        return f"'{term}' has no entry." + (f" Names that share a word: {', '.join(similar)}" if similar else ""), False
    contrasted = [
        " / ".join(entry.names)
        for entry in entries
        if check.singular(term) in map(check.singular, check.contrasts_of(entry))
    ]
    return "\n\n".join(found + ([f"Contrasted with it: {'; '.join(contrasted)}"] if contrasted else [])), True


def names(text, level=None):
    """The names of all entries, one line per level"""
    return "\n".join(
        f"{shown}: " + "; ".join(" / ".join(entry.names) for entry in entries_in(text) if entry.level == shown)
        for shown in check.LEVELS
        if level in (None, shown)
    )


def wrapped(text):
    return textwrap.fill(check.one_line(text), WIDTH, break_long_words=False, break_on_hyphens=False)


def entry_text(entry):
    heading = " / ".join(f"**{name}**" for name in entry.names) + ":"
    lines = [wrapped(f"_{kind}_: {line}") for kind, line in entry.lines.items()]
    return "\n".join([heading, wrapped(entry.definition), *lines])


def with_entry(text, entry):
    """The text with the entry in its alphabetical place; None if its level has no section"""
    section = re.search(rf"^## {entry.level}\n(?:(?!## ).*(?:\n|\Z))*", text, re.MULTILINE)
    if not section:
        return None
    headings = re.finditer(r"^\*\*(.+?)\*\*.*:$", section.group(), re.MULTILINE)
    later = next((found for found in headings if found.group(1).lower() > check.order_of(entry)), None)
    place = section.start() + later.start() if later else section.end()
    before, after = text[:place].rstrip(), text[place:]
    return f"{before}\n\n{entry_text(entry)}\n" + (f"\n{after}" if after else "")


def add(text, entry):
    """The glossary with the entry, None if it causes problems, and the problems"""
    changed = with_entry(text, entry)
    if changed is None:
        return None, [f"no section '{entry.level}'"]
    known = check.problems_in(text)
    problems = [problem for problem in check.problems_in(changed) if problem not in known]
    return (None if problems else changed), problems


def entry_of(options):
    names_given = tuple(name.strip(" *") for name in options.name.split(" / "))
    return check.Entry(
        options.level, names_given, options.definition, {"Avoid": options.avoid} if options.avoid else {}
    )


def parser():
    result = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    result.add_argument("--glossary", type=Path, default=Path("GLOSSARY.md"))
    commands = result.add_subparsers(dest="command", required=True)
    commands.add_parser("lookup", help="print the entries of terms").add_argument("terms", nargs="+")
    commands.add_parser("names", help="print all names").add_argument("level", nargs="?", choices=check.LEVELS)
    adding = commands.add_parser("add", help="add an entry")
    adding.add_argument("--level", choices=check.LEVELS, required=True)
    adding.add_argument("--name", required=True, help="two that belong together: 'Head / Tail'")
    adding.add_argument("--definition", required=True, help="with other entries in **bold** at first mention")
    adding.add_argument("--avoid", help="contrasts to other entries: 'reservation, which only claims a book; ...'")
    return result


def main():
    arguments = parser()
    options = arguments.parse_args()
    text = options.glossary.read_text(encoding="utf-8")
    if options.command == "lookup":
        answers = [lookup(text, term) for term in options.terms]
        print("\n\n".join(answer for answer, _ in answers))
        return 0 if all(found for _, found in answers) else 1
    if options.command == "names":
        print(names(text, options.level))
        return 0

    entry = entry_of(options)
    changed, problems = add(text, entry)
    print("\n".join([*problems, "nothing added"]) if changed is None else entry_text(entry))
    if changed is None:
        return 1
    options.glossary.write_text(changed, encoding="utf-8")
    return 0


if __name__ == "__main__":
    sys.exit(main())
