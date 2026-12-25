#!/usr/bin/env python3
"""Look up and add terms of a glossary written in the format of the glossary-bootstrap skill

Run from the repository root:
  glossary.py lookup <term or identifier> ...
  glossary.py names [<level or cluster>]
  glossary.py add --level Domain|Technical --cluster <heading> --name <name> --definition <text>
                  --confirmed <source>
                  [--avoid <words>] [--code <identifiers>] [--open <question> [--evidence <text>]]

lookup prints the entry with that name, unchanged, and only names the others the term leads to: by another form of the
name, by an identifier under `_Code_` or by a word under `_Avoid_`. Without an entry of that name it prints those. An
overloaded word also gets its row of that table. It exits with 1 if a term has none. add writes an entry only if the
glossary keeps its format, and otherwise prints the problems and exits with 1.
"""

import argparse
import re
import sys
import textwrap
from pathlib import Path
from typing import NamedTuple

sys.dont_write_bytecode = True  # The skill's folder stays as it is
import check_glossary as check  # noqa: E402
import inventory  # noqa: E402

LEVELS = ("Domain", "Technical")
WIDTH = 120
BY_NAME = "by name"


class Located(NamedTuple):
    cluster: str
    text: str  # As written in the glossary
    entry: check.Entry


def located_entries(text):
    sections = check.sections_of(text)
    located = []
    for level in LEVELS:
        cluster = ""
        for block in re.split(r"\n{2,}", sections.get(level, "").strip()):
            if heading := re.match(r"### (.+)", block):
                cluster = heading.group(1).strip()
            located += [Located(cluster, block, entry) for entry in check.entries_of({level: block})]
    return located


def overloaded_rows(text):
    """The rows of the table of overloaded words, without its two header lines"""
    rows = [row for row in check.sections_of(text).get("Overloaded words", "").splitlines() if row.startswith("|")]
    return rows[2:]


def identifiers_of(entry):
    return re.findall(r"`(.+?)`", entry.lines.get("Code", ""))


def match_of(entry, term):
    """How a term leads to an entry; None if it does not"""
    if inventory.singular(term) in map(inventory.singular, entry.names):
        return BY_NAME
    if inventory.stems_of(term) in map(inventory.stems_of, entry.names):
        return "by another form of its name"
    if any(term in (name, name.split("::")[-1]) for name in identifiers_of(entry)):
        return "by identifier"
    if inventory.singular(term) in map(inventory.singular, inventory.avoided_words(entry.lines.get("Avoid", ""))):
        return f"'{term}' is a word it avoids"
    return None


def is_row_of(row, term):
    words = re.split(r"[*`,]+", row.split("|")[1])
    return inventory.singular(term) in [inventory.singular(word) for word in words if word.strip()]


def similar_names(entries, term):
    """The names that share a word with the term"""
    stems = set(inventory.stems_of(term))
    return [name for located in entries for name in located.entry.names if stems & set(inventory.stems_of(name))]


def lookup(text, term):
    """What the glossary says about a term, and whether it says anything"""
    entries = located_entries(text)
    matches = [(located, match) for located in entries if (match := match_of(located.entry, term))]
    named = [(located, match) for located, match in matches if match == BY_NAME]
    others = [(located, match) for located, match in matches if match != BY_NAME] if named else []
    found = [
        f"[{located.entry.level} / {located.cluster}, {match}]\n{located.text}" for located, match in named or matches
    ]
    if others:
        found.append("Also: " + "; ".join(f"{' / '.join(k.entry.names)} ({match})" for k, match in others))
    rows = [row for row in overloaded_rows(text) if is_row_of(row, term)]
    found += [f"[Overloaded words: word | meanings | say]\n{row}" for row in rows]
    if found:
        return "\n\n".join(found), True
    similar = similar_names(entries, term)
    return f"'{term}' has no entry." + (f" Names that share a word: {', '.join(similar)}" if similar else ""), False


def names(text, scope=None):
    """The names of all entries, one line per cluster"""
    grouped = {}
    for located in located_entries(text):
        if scope in (None, located.entry.level, located.cluster):
            grouped.setdefault((located.entry.level, located.cluster), []).append(" / ".join(located.entry.names))
    return "\n".join(f"{level} / {cluster}: {'; '.join(found)}" for (level, cluster), found in grouped.items())


def wrapped(text, **indent):
    return textwrap.fill(check.one_line(text), WIDTH, break_long_words=False, break_on_hyphens=False, **indent)


def entry_text(entry):
    heading = " / ".join(f"**{name}**" for name in entry.names) + ":"
    lines = [wrapped(f"_{kind}_: {line}") for kind, line in entry.lines.items()]
    return "\n".join([heading, wrapped(entry.definition), *lines])


def with_block(text, section, cluster, block):
    """The text with a block at the end of a section or of a cluster in it; None if there is no such place"""
    place = rf"^## {re.escape(section)}\n(?:(?!## ).*\n)*?" + (rf"### {re.escape(cluster)}\n" if cluster else "")
    found = re.search(place + r"(?:(?!##).*(?:\n|\Z))*", text, re.MULTILINE)
    if not found:
        return None
    separator = "\n" if block.startswith("- ") else "\n\n"
    rest = text[found.end():]
    return text[:found.end()].rstrip("\n") + separator + block + "\n" + (f"\n{rest}" if rest else "")


def problems_of_all(text):
    """The problems of every entry, without the search for its identifiers, which only a change of the code affects"""
    sections = check.sections_of(text)
    entries = check.entries_of(sections)
    levels, titles = check.levels_of(entries), check.question_titles(sections)
    return {
        f"{entry.names[0]}: {problem}"
        for entry in entries
        for problem in check.problems_of(entry, levels, titles, lambda _: True)
    }


def add(text, cluster, entry, evidence=None, exists=check.is_tracked):
    """The glossary with the entry, None if it has problems, and the problems or notes"""
    known = located_entries(text)
    taken = [name for name in entry.names if any(match_of(k.entry, name) == BY_NAME for k in known)]
    if taken:
        return None, [f"has an entry already: {name}" for name in taken]

    changed = with_block(text, entry.level, cluster, entry_text(entry))
    if changed is None:
        clusters = dict.fromkeys(k.cluster for k in known if k.entry.level == entry.level)
        return None, [f"no cluster '{cluster}' in {entry.level}; there are: {'; '.join(clusters)}"]
    if evidence:
        question = wrapped(f"- **{entry.lines['Open']}** {evidence}", subsequent_indent="  ")
        changed = with_block(changed, "Open questions", None, question)
        if changed is None:
            return None, ["no section 'Open questions'"]

    problems = sorted(problems_of_all(changed) - problems_of_all(text))
    problems += [f"no such identifier: {name}" for name in identifiers_of(entry) if not exists(name)]
    if problems:
        return None, problems
    return changed, [
        f"note: `{name}` is also under _Code_ of {k.entry.names[0]}"
        for name in identifiers_of(entry)
        for k in known
        if name in identifiers_of(k.entry)
    ]


def entry_of(options):
    code = ", ".join(f"`{name.strip(' `')}`" for name in options.code.split(",")) if options.code else None
    lines = {"Avoid": options.avoid, "Code": code, "Open": options.open, "Confirmed": options.confirmed}
    return check.Entry(
        options.level,
        tuple(name.strip(" *") for name in options.name.split(" / ")),
        options.definition,
        {kind: line for kind, line in lines.items() if line},
    )


def parser():
    result = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    result.add_argument("--glossary", type=Path, default=Path("GLOSSARY.md"))
    commands = result.add_subparsers(dest="command", required=True)
    commands.add_parser("lookup", help="print the entries of terms").add_argument("terms", nargs="+")
    commands.add_parser("names", help="print all names by cluster").add_argument("scope", nargs="?")
    adding = commands.add_parser("add", help="add an entry")
    adding.add_argument("--level", choices=LEVELS, required=True)
    adding.add_argument("--cluster", required=True, help="an existing heading of that level")
    adding.add_argument("--name", required=True, help="two that belong together: 'Head / Tail'")
    adding.add_argument("--definition", required=True, help="with other entries in **bold** at first mention")
    adding.add_argument("--avoid")
    adding.add_argument("--code", help="identifiers, separated by commas")
    adding.add_argument("--open", help="title of the open question the entry depends on")
    adding.add_argument("--evidence", help="adds that question, with this evidence and a recommendation")
    adding.add_argument("--confirmed", required=True, help="where the developer approved the entry")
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
        print(names(text, options.scope))
        return 0

    if options.evidence and not options.open:
        arguments.error("--evidence needs --open")
    entry = entry_of(options)
    changed, messages = add(text, options.cluster, entry, options.evidence)
    print("\n".join(messages + ([entry_text(entry)] if changed else ["nothing added"])))
    if changed is None:
        return 1
    options.glossary.write_text(changed, encoding="utf-8")
    return 0


if __name__ == "__main__":
    sys.exit(main())
