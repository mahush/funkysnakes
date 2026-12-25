"""Tests of the vocabulary inventory

Run from the repository root: python3 -m unittest discover .claude/skills/glossary-bootstrap
"""

import unittest

import inventory

GLOSSARY = """
**Invoice** / **Credit note**:
A request for payment, and what takes it back. It mentions a shipment.
_Avoid_: bill; receipt, which confirms a payment
_Code_: `Invoice`, `InvoiceIssued`

**Order line**:
One article of an order.
"""


def candidate(kind, name):
    return inventory.Candidate("src", kind, name, 1)


class NamesTest(unittest.TestCase):
    """names_of on the declarations of a source"""

    def test_finds_types_in_several_languages(self):
        source = "struct A {};\nenum class B { X };\nusing C = int;\nexport type D = string;\ninterface E {}\n"
        self.assertEqual(inventory.names_of(source)["type"], ["A", "B", "C", "D", "E"])

    def test_finds_enum_values_without_their_comments(self):
        source = "enum class Phase {\n  OPEN,  // Not paid, not sent\n  PAID = 3\n};"
        self.assertEqual(inventory.names_of(source)["enum value"], ["OPEN", "PAID"])

    def test_finds_constants(self):
        source = "constexpr int MAX_LINES = 5;\nconstexpr Board FIRST_BOARD{1, 2};\nMIN_LINES = 1\n"
        self.assertEqual(inventory.names_of(source)["constant"], ["MAX_LINES", "FIRST_BOARD", "MIN_LINES"])

    def test_finds_each_part_of_a_nested_namespace(self):
        self.assertEqual(inventory.names_of("namespace shop::billing {")["namespace"], ["shop", "billing"])


class WordsTest(unittest.TestCase):
    """The words that become candidates"""

    def test_splits_identifiers_into_words(self):
        words = inventory.words_of("HTTPInvoiceIssued max_lines")
        self.assertEqual(words, ["http", "invoice", "issued", "max", "lines"])

    def test_counts_words_per_directory_and_drops_rare_ones(self):
        sources = {"src/a/x.cpp": "invoice invoice", "src/b/y.cpp": "invoice"}
        found = inventory.candidates_of(sources, min_count=2)
        self.assertEqual(found, [inventory.Candidate("src/a", "word", "invoice", 2)])

    def test_leaves_out_words_of_the_language(self):
        self.assertEqual(inventory.candidates_of({"x.cpp": "return return which which"}, min_count=2), [])


class AccountingTest(unittest.TestCase):
    """What the entries of a glossary and a ledger cover"""

    def setUp(self):
        self.glossary = inventory.glossary_of(GLOSSARY)

    def left(self, candidates, ledger=None):
        return [found.name for found in inventory.unaccounted(candidates, self.glossary, ledger or {})]

    def test_an_entry_covers_the_inflections_of_its_word(self):
        self.assertEqual(self.left([candidate("word", "invoices"), candidate("word", "issuing")]), [])

    def test_a_word_that_only_occurs_in_a_definition_is_left(self):
        self.assertEqual(self.left([candidate("word", "shipment")]), ["shipment"])

    def test_an_avoided_word_is_covered_but_not_its_explanation(self):
        self.assertEqual(self.left([candidate("word", "receipt"), candidate("word", "confirms")]), ["confirms"])

    def test_a_type_is_covered_as_identifier_or_by_an_entry_of_its_name(self):
        types = ["InvoiceIssued", "OrderLine", "CreditNote", "InvoiceDraft"]
        self.assertEqual(self.left([candidate("type", name) for name in types]), ["InvoiceDraft"])

    def test_a_reason_covers_every_name_of_its_pattern(self):
        ledger = inventory.ledger_of("# timers\n*Tag\ttype tag of a timer\n")
        self.assertEqual(self.left([candidate("type", "FlashTag"), candidate("type", "Flash")], ledger), ["Flash"])

    def test_a_reason_can_hold_for_one_directory_only(self):
        found = [candidate("type", "Event"), inventory.Candidate("lib", "type", "Event", 1)]
        left = inventory.unaccounted(found, self.glossary, inventory.ledger_of("lib:Event\tlocal detail\n"))
        self.assertEqual([item.directory for item in left], ["src"])

    def test_reports_reasons_no_candidate_needs(self):
        ledger = inventory.ledger_of("Flash\tlocal detail\nInvoice\tlocal detail\n")
        found = [candidate("type", "Flash"), candidate("type", "Invoice")]
        self.assertEqual(inventory.unused_reasons(found, self.glossary, ledger), ["Invoice"])

    def test_a_ledger_line_without_a_reason_is_refused(self):
        with self.assertRaises(ValueError):
            inventory.ledger_of("Flash\t\n")


class SourcesTest(unittest.TestCase):
    """Which files count, and where entries are used"""

    def test_recognizes_tests_by_their_path(self):
        paths = ["tests/a.cpp", "web/test/a.ts", "tools/test_a.py", "src/a.test.ts", "src/latest.cpp", "src/a.cpp"]
        self.assertEqual([path for path in paths if inventory.is_test(path)], paths[:4])

    def test_lists_entries_used_in_several_directories(self):
        glossary = inventory.glossary_of("**Order**:\nA wish.\n\n**Bill**:\nA demand.\n")
        uses = inventory.uses_of(glossary, {"shop/a.py": "order orders bill", "mail/b.py": "order"})
        self.assertEqual(uses, {"Order": {"mail": 1, "shop": 2}})


if __name__ == "__main__":
    unittest.main()
