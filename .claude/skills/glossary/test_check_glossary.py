"""Tests of the glossary check

Run from the repository root: python3 -m unittest discover .claude/skills/glossary
"""

import unittest

import check_glossary as check

GLOSSARY = """
## Domain

**Bill**:
A demand for payment.
{line}

**Order**:
What a customer wants. {domain}

## Technical

**Order queue**:
Where each **order** waits.
"""


def problems(domain="", line=""):
    return check.problems_in(GLOSSARY.format(domain=domain, line=line))


class CheckTest(unittest.TestCase):
    def test_accepts_a_glossary_that_keeps_the_format(self):
        self.assertEqual(problems(line="_Avoid_: order, which is what the customer wants"), [])

    def test_reports_a_level_without_a_section(self):
        text = GLOSSARY.format(domain="", line="").replace("## Technical", "## Tecnical")
        self.assertEqual(check.problems_in(text), ["no section 'Technical'"])

    def test_reports_text_that_is_no_entry(self):
        self.assertEqual(problems(line="\n**Box**\nWhat it is sent in."), ["no entry, in Domain: '**Box**'"])

    def test_reports_a_name_with_two_entries(self):
        self.assertEqual(problems(line="\n**Bills**:\nSeveral demands."), ["bill: has 2 entries"])

    def test_reports_a_bold_word_without_an_entry(self):
        self.assertEqual(problems(domain="See **basket**."), ["Order: no entry for bold 'basket'"])

    def test_reports_a_technical_term_in_a_domain_definition(self):
        found = problems(domain="It waits in the **order queue**.")
        self.assertEqual(found, ["Order: uses the technical 'order queue'"])

    def test_reports_a_contrast_to_a_word_without_an_entry(self):
        found = problems(line="_Avoid_: receipt, which confirms a payment")
        self.assertEqual(found, ["Bill: avoids 'receipt', which has no entry"])

    def test_reports_a_contrast_without_an_explanation(self):
        self.assertEqual(problems(line="_Avoid_: order"), ["Bill: avoids 'order' without saying what it is right for"])

    def test_reports_an_entry_out_of_alphabetical_order(self):
        self.assertEqual(problems(line="\n**Article**:\nWhat is sold."), ["Article: not in alphabetical order"])

    def test_reports_a_line_of_an_unknown_kind(self):
        self.assertEqual(problems(line="_Code_: `Bill`"), ["Bill: unknown line _Code_"])


if __name__ == "__main__":
    unittest.main()
