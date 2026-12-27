"""Tests of looking up and adding terms

Run from the repository root: python3 -m unittest discover .claude/skills/glossary
"""

import unittest

import check_glossary as check
import glossary

ORDER = """**Order**:
What a customer wants.
_Avoid_: bill, which asks for its payment"""

GLOSSARY = f"""# Shop Glossary

## Domain

**Bill**:
A demand for payment.

{ORDER}

## Technical

**Order queue**:
Where each **order** waits.
"""


def entry(name="Refund", definition="Money given back for an **order**.", level="Domain", **lines):
    return check.Entry(level, (name,), definition, lines)


class LookupTest(unittest.TestCase):
    def test_finds_an_entry_by_any_form_of_its_name(self):
        for term in ("order", "Orders", "Order", "ordered"):
            answer, found = glossary.lookup(GLOSSARY, term)
            self.assertTrue(found, term)
            self.assertIn(ORDER, answer, term)

    def test_finds_the_entries_with_the_term_in_their_name(self):
        answer, found = glossary.lookup(GLOSSARY, "queue")
        self.assertTrue(found)
        self.assertIn("**Order queue**:", answer)

    def test_finds_a_pair_as_names_prints_it(self):
        text = GLOSSARY.replace("**Bill**:", "**Bill** / **Receipt**:")
        self.assertIn("Bill / Receipt", glossary.names(text))
        self.assertIn("A demand for payment.", glossary.lookup(text, "Bill / Receipt")[0])

    def test_names_the_entries_contrasted_with_the_term(self):
        answer, _ = glossary.lookup(GLOSSARY, "bill")
        self.assertIn("A demand for payment.", answer)
        self.assertIn("Contrasted with it: Order", answer)
        self.assertNotIn(ORDER, answer)

    def test_names_entries_that_share_a_word_with_an_unknown_term(self):
        answer, found = glossary.lookup(GLOSSARY, "order list")
        self.assertFalse(found)
        self.assertIn("Order, Order queue", answer)

    def test_lists_the_names_of_a_level(self):
        self.assertEqual(glossary.names(GLOSSARY, "Domain"), "Domain: Bill; Order")


class AddTest(unittest.TestCase):
    def test_adds_an_entry_in_its_alphabetical_place_and_changes_nothing_else(self):
        block = "Money given back for an **order**.\n\n"
        for name, following in (("Allowance", "**Bill**"), ("Change", "**Order**:"), ("Refund", "## Technical")):
            changed, _ = glossary.add(GLOSSARY, entry(name=name))
            self.assertEqual(changed, GLOSSARY.replace(following, f"**{name}**:\n{block}{following}", 1))

    def test_adds_an_entry_at_the_end_of_the_file(self):
        changed, _ = glossary.add(GLOSSARY, entry(level="Technical"))
        self.assertEqual(changed, GLOSSARY + "\n**Refund**:\nMoney given back for an **order**.\n")

    def test_rejects_an_entry_that_breaks_the_format(self):
        for new, problem in (
            (entry(name="Orders"), "has 2 entries"),
            (entry(definition="Money for a **basket**."), "no entry for bold 'basket'"),
            (entry(definition="Leaves the **order queue**."), "uses the technical"),
            (entry(Avoid="basket, which holds articles"), "avoids 'basket', which has no entry"),
        ):
            changed, messages = glossary.add(GLOSSARY, new)
            self.assertIsNone(changed, problem)
            self.assertIn(problem, "\n".join(messages))


if __name__ == "__main__":
    unittest.main()
