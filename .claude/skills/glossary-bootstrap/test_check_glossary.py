"""Tests of the glossary check

Run from the repository root: python3 -m unittest discover .claude/skills/glossary-bootstrap
"""

import unittest

import check_glossary as check

GLOSSARY = """
## Domain

**Order**:
What a customer wants. {domain}

**Bill**:
A demand for payment.
{line}

## Technical

**Order queue**:
Where each **order** waits.

## Open questions

- **Bill or invoice?** Both are used. Recommendation: bill.
"""


def problems(domain="", line="_Code_: `Bill`"):
    sections = check.sections_of(GLOSSARY.format(domain=domain, line=line))
    entries = check.entries_of(sections)
    levels, titles = check.levels_of(entries), check.question_titles(sections)
    return [found for entry in entries for found in check.problems_of(entry, levels, titles, {"Bill"}.__contains__)]


class CheckTest(unittest.TestCase):
    def test_accepts_a_glossary_that_keeps_the_format(self):
        self.assertEqual(problems(), [])

    def test_reports_a_bold_word_without_an_entry(self):
        self.assertEqual(problems(domain="See **basket**."), ["no entry for bold 'basket'"])

    def test_reports_a_technical_term_in_a_domain_definition(self):
        self.assertEqual(problems(domain="It waits in the **order queue**."), ["uses the technical 'order queue'"])

    def test_reports_an_identifier_that_does_not_exist(self):
        self.assertEqual(problems(line="_Code_: `Bill`, `Invoice`"), ["no such identifier: Invoice"])

    def test_accepts_an_avoided_entry_only_with_an_explanation(self):
        self.assertEqual(problems(line="_Avoid_: order, which is what the customer wants"), [])
        self.assertEqual(len(problems(line="_Avoid_: order; receipt")), 1)

    def test_reports_an_unknown_open_question(self):
        self.assertEqual(problems(line="_Open_: Bill or invoice?"), [])
        self.assertEqual(problems(line="_Open_: Bill or check?"), ["no such open question: Bill or check?"])


if __name__ == "__main__":
    unittest.main()
