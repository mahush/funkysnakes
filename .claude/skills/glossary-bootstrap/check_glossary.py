#!/usr/bin/env python3
"""Check of a glossary written in the format of the glossary-bootstrap skill

Prints what breaks the format's promises and exits with 1 if anything does: identifiers that do not exist, bold words
without an entry, domain definitions that use technical terms, avoided words that have an entry of their own but no
explanation, and open questions that no entry or list knows. Prints as hints, which may be right as they are, the
definitions that use the name of another entry in plain text.

Usage: check_glossary.py [<glossary>]
"""

import re
import subprocess
import sys
from collections import Counter
from pathlib import Path
from typing import NamedTuple

sys.dont_write_bytecode = True  # The skill's folder stays as it is
import inventory  # noqa: E402


class Entry(NamedTuple):
    level: str  # Heading of its section: Domain or Technical
    names: tuple
    definition: str
    lines: dict  # Text by kind: Avoid, Code, Open, Confirmed


def one_line(text):
    return re.sub(r"\s+", " ", text).strip()


def sections_of(text):
    """The text below each heading of the second level"""
    parts = re.split(r"^## (.+)$", text, flags=re.MULTILINE)
    return dict(zip(parts[1::2], parts[2::2]))


def entries_of(sections):
    entries = []
    for level in ("Domain", "Technical"):
        for block in re.split(r"\n{2,}", sections.get(level, "")):
            found = re.match(r"(\*\*.+\*\*):\n(.*)", block.strip(), re.DOTALL)
            if found:
                names = tuple(re.findall(r"\*\*(.+?)\*\*", found.group(1)))
                definition, *lines = re.split(r"^_(\w+)_: ", found.group(2), flags=re.MULTILINE)
                by_kind = {kind: one_line(line) for kind, line in zip(lines[::2], lines[1::2])}
                entries.append(Entry(level, names, one_line(definition), by_kind))
    return entries


def levels_of(entries):
    """The level of each name, the name in the singular"""
    return {inventory.singular(name): entry.level for entry in entries for name in entry.names}


def entry_name(word, levels):
    """The name of the entry a bold word refers to, also in another form: concluded for conclude; None without one"""
    if inventory.singular(word) in levels:
        return inventory.singular(word)
    return next((name for name in levels if inventory.stems_of(name) == inventory.stems_of(word)), None)


def question_titles(sections):
    return set(re.findall(r"^- \*\*(.+?)\*\*", re.sub(r"\n +", " ", sections.get("Open questions", "")), re.MULTILINE))


def is_tracked(identifier):
    """Whether a file git tracks, other than prose, contains the identifier as a word"""
    word = re.split(r"::", identifier)[-1]
    search = ["git", "grep", "-qwF", "-e", word, "--", ".", ":!*.md"]
    return subprocess.run(search, check=False).returncode == 0


def problems_of(entry, levels, titles, exists):
    bold = {word: entry_name(word, levels) for word in re.findall(r"\*\*(.+?)\*\*", entry.definition)}
    avoid = entry.lines.get("Avoid", "")
    unexplained = [
        word
        for word in inventory.avoided_words(avoid)
        if inventory.singular(word) in levels
        and not re.search(rf"{re.escape(word)}(?: alone)?(?:,| for) [^;]*\w", avoid)
    ]
    question = entry.lines.get("Open")
    return (
        [f"no entry for bold '{word}'" for word, name in bold.items() if name is None]
        + [f"uses the technical '{word}'" for word, name in bold.items()
           if entry.level == "Domain" and levels.get(name) == "Technical"]
        + [f"no such identifier: {name}" for name in re.findall(r"`(.+?)`", entry.lines.get("Code", ""))
           if not exists(name)]
        + [f"avoids '{word}', which has an entry, without saying what it is right for" for word in unexplained]
        + ([f"no such open question: {question}"] if question and question not in titles else [])
    )


def plain_uses(entry, levels):
    """Names of other entries, of two words or more, that the definition uses without marking them"""
    plain = re.sub(r"\*\*.+?\*\*|`.+?`", " . ", entry.definition).lower()
    own = {inventory.singular(name) for name in entry.names}
    others = [name for name in levels if " " in name and name not in own]
    return [name for name in others if re.search(rf"\b{re.escape(name)}s?\b", plain)]


def main():
    text = Path(sys.argv[1] if len(sys.argv) > 1 else "GLOSSARY.md").read_text(encoding="utf-8")
    sections = sections_of(text)
    entries = entries_of(sections)
    levels, titles = levels_of(entries), question_titles(sections)

    counted = Counter(inventory.singular(name) for entry in entries for name in entry.names)
    problems = [f"{name}: has {count} entries" for name, count in counted.items() if count > 1]
    for entry in entries:
        problems += [f"{entry.names[0]}: {problem}" for problem in problems_of(entry, levels, titles, is_tracked)]
    hints = [f"{entry.names[0]}: '{name}' is not bold" for entry in entries for name in plain_uses(entry, levels)]

    print("\n".join(problems + [f"hint: {hint}" for hint in hints]))
    per_level = Counter(entry.level for entry in entries)
    print(
        f"{len(entries)} entries, {per_level['Domain']} Domain and {per_level['Technical']} Technical, "
        f"{sum('Confirmed' in entry.lines for entry in entries)} confirmed, {len(titles)} open questions; "
        f"{len(problems)} problems, {len(hints)} hints"
    )
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
