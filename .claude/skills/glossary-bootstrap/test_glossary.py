"""Tests of looking up and adding terms

Run from the repository root: python3 -m unittest discover .claude/skills/glossary-bootstrap
"""

import unittest

import check_glossary as check
import glossary

ORDER = """**Order**:
What a customer wants.
_Avoid_: request; purchase, which is an order that was paid
_Code_: `shop::Order`"""

GLOSSARY = f"""# Shop Glossary

## Domain

### Sales

{ORDER}

### Payment

**Bill**:
A demand for payment.

## Technical

### Sales

**Order queue**:
Where each **order** waits.

## Overloaded words

| Word | Meanings | Say |
|---|---|---|
| **copy** | One book of a title; a duplicate of a record | *copy*; *record copy* |

## Open questions

- **Bill or invoice?** Both are used. Recommendation: bill.
"""


def entry(name="Refund", definition="Money given back for an **order**.", level="Domain", **lines):
    return check.Entry(level, (name,), definition, lines)


def added(new, cluster="Payment", evidence=None):
    return glossary.add(GLOSSARY, cluster, new, evidence, exists=lambda name: name != "Missing")


class LookupTest(unittest.TestCase):
    def test_finds_an_entry_by_name_identifier_and_avoided_word(self):
        for term in ("order", "Orders", "Order", "shop::Order", "request", "purchase"):
            answer, found = glossary.lookup(GLOSSARY, term)
            self.assertTrue(found, term)
            self.assertIn(ORDER, answer, term)

    def test_prints_only_the_entry_of_that_name_and_names_the_others(self):
        text = GLOSSARY.replace("A demand for payment.", "A demand for payment.\n_Avoid_: order, which comes first")
        answer, _ = glossary.lookup(text, "order")
        self.assertIn(ORDER, answer)
        self.assertIn("Also: Bill ('order' is a word it avoids)", answer)
        self.assertNotIn("A demand for payment.", answer)

    def test_finds_an_overloaded_word(self):
        answer, found = glossary.lookup(GLOSSARY, "copy")
        self.assertTrue(found)
        self.assertIn("*record copy*", answer)

    def test_names_entries_that_share_a_word_with_an_unknown_term(self):
        answer, found = glossary.lookup(GLOSSARY, "order list")
        self.assertFalse(found)
        self.assertIn("Order, Order queue", answer)

    def test_lists_the_names_of_a_level(self):
        self.assertEqual(glossary.names(GLOSSARY, "Domain"), "Domain / Sales: Order\nDomain / Payment: Bill")


class AddTest(unittest.TestCase):
    def test_adds_an_entry_at_the_end_of_its_cluster_and_changes_nothing_else(self):
        changed, _ = added(entry())
        block = "**Refund**:\nMoney given back for an **order**.\n\n"
        self.assertEqual(changed, GLOSSARY.replace("## Technical", block + "## Technical"))

    def test_tells_clusters_of_the_same_name_apart_by_level(self):
        changed, _ = added(entry(level="Technical"), cluster="Sales")
        self.assertGreater(changed.index("**Refund**"), changed.index("**Order queue**"))

    def test_adds_an_open_question_with_its_evidence(self):
        changed, _ = added(entry(Open="Refund or return?"), evidence="Both are used. Recommendation: refund.")
        self.assertTrue(changed.endswith("- **Refund or return?** Both are used. Recommendation: refund.\n"))

    def test_rejects_an_entry_that_breaks_the_format(self):
        for new, problem in (
            (entry(name="Orders"), "has an entry already"),
            (entry(name="Request"), "avoids 'request'"),
            (entry(definition="Money for a **basket**."), "no entry for bold 'basket'"),
            (entry(definition="Leaves the **order queue**."), "uses the technical"),
            (entry(Code="`Missing`"), "no such identifier"),
            (entry(Open="Refund or return?"), "no such open question"),
        ):
            changed, messages = added(new)
            self.assertIsNone(changed, problem)
            self.assertIn(problem, "\n".join(messages))

    def test_rejects_an_unknown_cluster_and_names_the_known_ones(self):
        self.assertEqual(added(entry(), "Stock"), (None, ["no cluster 'Stock' in Domain; there are: Sales; Payment"]))

    def test_notes_an_identifier_another_entry_has(self):
        changed, messages = added(entry(Code="`shop::Order`"))
        self.assertIsNotNone(changed)
        self.assertEqual(messages, ["note: `shop::Order` is also under _Code_ of Order"])


if __name__ == "__main__":
    unittest.main()
