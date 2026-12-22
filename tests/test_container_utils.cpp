// Tests for the container operations: each pins a guarantee stated in snake/container_utils.hpp.

#include <gtest/gtest.h>

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "snake/container_utils.hpp"

namespace {

using snake::containers::alternativesOf;
using snake::containers::changedValues;
using snake::containers::filtered;
using snake::containers::foldLeft;
using snake::containers::indexedBy;
using snake::containers::keyOf;
using snake::containers::keysWhere;
using snake::containers::nestedKeysOf;
using snake::containers::sumOfValues;
using snake::containers::takeEntry;
using snake::containers::valueAt;
using snake::containers::valueOr;

struct Record {
  int key;
  std::string label;

  bool operator==(const Record& other) const noexcept { return key == other.key && label == other.label; }
};

}  // namespace

/// @section alternativesOf

TEST(ContainerUtils, SelectsHeldAlternativeInOrder) {
  // When: the ints are selected from mixed variants
  const std::vector<int> selected =
      alternativesOf<int>(std::vector<std::variant<int, std::string>>{1, std::string{"a"}, 2, std::string{"b"}, 3});

  // Then: every int is selected in its order
  EXPECT_EQ(selected, (std::vector<int>{1, 2, 3}));
}

TEST(ContainerUtils, SelectsNothingWhenNoVariantHoldsAlternative) {
  // When: the ints are selected from variants holding only strings
  const std::vector<int> selected =
      alternativesOf<int>(std::vector<std::variant<int, std::string>>{std::string{"a"}, std::string{"b"}});

  // Then: nothing is selected
  EXPECT_TRUE(selected.empty());
}

/// @section filtered

TEST(ContainerUtils, KeepsElementsSatisfyingPredicateInOrder) {
  // When: the even numbers are kept
  const std::vector<int> kept = filtered(std::vector<int>{5, 2, 7, 4, 6}, [](int n) { return n % 2 == 0; });

  // Then: the even numbers remain in their order
  EXPECT_EQ(kept, (std::vector<int>{2, 4, 6}));
}

TEST(ContainerUtils, KeepsNothingWhenNoElementSatisfiesPredicate) {
  // When: nothing satisfies the predicate
  const std::vector<int> kept = filtered(std::vector<int>{1, 3}, [](int n) { return n % 2 == 0; });

  // Then: nothing is kept
  EXPECT_TRUE(kept.empty());
}

/// @brief std::vector<bool> hands out proxies instead of references to its elements
TEST(ContainerUtils, KeepsElementsOfBoolVector) {
  // When: the true values are kept
  const std::vector<bool> kept = filtered(std::vector<bool>{true, false, true}, [](bool value) { return value; });

  // Then: only the true values remain
  EXPECT_EQ(kept, (std::vector<bool>{true, true}));
}

/// @section foldLeft

/// @brief The order of the reductions is part of the contract: a reducer that does not commute shows it
TEST(ContainerUtils, FoldsElementsFromTheLeft) {
  // When: digits are folded into a number, which depends on their order
  const int folded =
      foldLeft(std::vector<int>{1, 2, 3}, 0, [](int accumulator, int digit) { return accumulator * 10 + digit; });

  // Then: the first element was reduced first
  EXPECT_EQ(folded, 123);
}

TEST(ContainerUtils, FoldsNoElementsToInitialAccumulator) {
  // When: no elements are folded
  const std::string folded = foldLeft(
      std::vector<int>{}, std::string{"initial"}, [](std::string accumulator, int) { return accumulator + "!"; });

  // Then: the initial accumulator is the result
  EXPECT_EQ(folded, "initial");
}

/// @brief A move-only accumulator compiles only if the fold moves it into each reduction instead of copying it
TEST(ContainerUtils, FoldsMoveOnlyAccumulator) {
  // When: digits are summed into an accumulator that cannot be copied
  const std::unique_ptr<int> folded =
      foldLeft(std::vector<int>{1, 2, 3}, std::make_unique<int>(0), [](std::unique_ptr<int> sum, int digit) {
        *sum += digit;
        return sum;
      });

  // Then: every digit was added to the one accumulator
  EXPECT_EQ(*folded, 6);
}

/// @section sumOfValues

TEST(ContainerUtils, SumsMapValues) {
  // When: the values of a map are summed
  const int sum = sumOfValues(std::map<std::string, int>{{"a", 2}, {"b", 3}, {"c", 5}});

  // Then: the sum of all values results
  EXPECT_EQ(sum, 10);
}

TEST(ContainerUtils, SumsEmptyMapToZero) {
  // When: the values of an empty map are summed
  const int sum = sumOfValues(std::map<std::string, int>{});

  // Then: the sum is zero
  EXPECT_EQ(sum, 0);
}

/// @section indexedBy

TEST(ContainerUtils, IndexesElementsByDerivedKey) {
  // When: records are indexed by their key member
  const std::map<int, Record> indexed = indexedBy(std::vector<Record>{{2, "b"}, {1, "a"}}, &Record::key);

  // Then: each record is found under its key
  EXPECT_EQ(indexed, (std::map<int, Record>{{1, {1, "a"}}, {2, {2, "b"}}}));
}

TEST(ContainerUtils, IndexesFirstElementOfEqualKeys) {
  // When: two records share a key
  const std::map<int, Record> indexed = indexedBy(std::vector<Record>{{1, "first"}, {1, "second"}}, &Record::key);

  // Then: the first of them is kept
  EXPECT_EQ(indexed, (std::map<int, Record>{{1, {1, "first"}}}));
}

TEST(ContainerUtils, IndexesByCallableKey) {
  // When: numbers are indexed by a computed key
  const std::map<int, int> indexed = indexedBy(std::vector<int>{3, 14}, [](int n) { return n % 10; });

  // Then: each number is found under its computed key
  EXPECT_EQ(indexed, (std::map<int, int>{{3, 3}, {4, 14}}));
}

/// @section valueOr

TEST(ContainerUtils, LooksUpValueAtPresentKey) {
  // When: a present key is looked up
  const int value = valueOr(std::map<std::string, int>{{"a", 7}}, std::string{"a"}, 0);

  // Then: its value results
  EXPECT_EQ(value, 7);
}

TEST(ContainerUtils, LooksUpFallbackForAbsentKey) {
  // When: an absent key is looked up
  const int value = valueOr(std::map<std::string, int>{{"a", 7}}, std::string{"b"}, -1);

  // Then: the fallback results
  EXPECT_EQ(value, -1);
}

/// @section valueAt

TEST(ContainerUtils, LooksUpValueAtKey) {
  // When: a present key is looked up
  const std::optional<int> value = valueAt(std::map<std::string, int>{{"a", 7}, {"b", 9}}, std::string{"b"});

  // Then: its value results
  EXPECT_EQ(value, 9);
}

TEST(ContainerUtils, LooksUpNoValueAtAbsentKey) {
  // When: an absent key is looked up
  const std::optional<int> value = valueAt(std::map<std::string, int>{{"a", 7}}, std::string{"b"});

  // Then: no value results
  EXPECT_EQ(value, std::nullopt);
}

/// @section keyOf

TEST(ContainerUtils, LooksUpKeyOfPresentValue) {
  // When: a present value is looked up
  const std::optional<std::string> key = keyOf(std::map<std::string, int>{{"a", 7}, {"b", 9}}, 9);

  // Then: its key results
  EXPECT_EQ(key, std::string{"b"});
}

TEST(ContainerUtils, LooksUpNoKeyOfAbsentValue) {
  // When: an absent value is looked up
  const std::optional<std::string> key = keyOf(std::map<std::string, int>{{"a", 7}}, 9);

  // Then: no key results
  EXPECT_EQ(key, std::nullopt);
}

TEST(ContainerUtils, LooksUpFirstKeyOfValueHeldTwice) {
  // When: a value held at two keys is looked up
  const std::optional<std::string> key = keyOf(std::map<std::string, int>{{"b", 7}, {"a", 7}}, 7);

  // Then: the first key in key order results
  EXPECT_EQ(key, std::string{"a"});
}

/// @section keysWhere

TEST(ContainerUtils, KeepsKeysOfValuesSatisfyingPredicateInKeyOrder) {
  // When: the keys of the even values are kept
  const std::vector<std::string> keys =
      keysWhere(std::map<std::string, int>{{"c", 4}, {"a", 2}, {"b", 7}}, [](int n) { return n % 2 == 0; });

  // Then: their keys remain in key order
  EXPECT_EQ(keys, (std::vector<std::string>{"a", "c"}));
}

TEST(ContainerUtils, KeepsNoKeyWhenNoValueSatisfiesPredicate) {
  // When: no value satisfies the predicate
  const std::vector<std::string> keys =
      keysWhere(std::map<std::string, int>{{"a", 1}, {"b", 3}}, [](int n) { return n % 2 == 0; });

  // Then: no key is kept
  EXPECT_TRUE(keys.empty());
}

/// @section nestedKeysOf

TEST(ContainerUtils, ListsNestedKeyPairsInKeyOrder) {
  // When: the key pairs of a map of maps are listed
  const std::vector<std::pair<std::string, int>> keys =
      nestedKeysOf(std::map<std::string, std::map<int, int>>{{"b", {{2, 0}}}, {"a", {{3, 0}, {1, 0}}}, {"c", {}}});

  // Then: every inner entry is listed, ordered by outer and then inner key
  EXPECT_EQ(keys, (std::vector<std::pair<std::string, int>>{{"a", 1}, {"a", 3}, {"b", 2}}));
}

/// @section takeEntry

TEST(ContainerUtils, TakesEntryAtKey) {
  // When: a present entry is taken
  auto [rest, value] = takeEntry(std::map<std::string, int>{{"a", 1}, {"b", 2}}, std::string{"a"});

  // Then: its value is returned and the entry is gone
  EXPECT_EQ(value, std::optional<int>{1});
  EXPECT_EQ(rest, (std::map<std::string, int>{{"b", 2}}));
}

TEST(ContainerUtils, TakesNothingAtAbsentKey) {
  // When: an absent entry is taken
  auto [rest, value] = takeEntry(std::map<std::string, int>{{"a", 1}}, std::string{"b"});

  // Then: nothing is returned and the map is unchanged
  EXPECT_EQ(value, std::nullopt);
  EXPECT_EQ(rest, (std::map<std::string, int>{{"a", 1}}));
}

TEST(ContainerUtils, TakesNestedEntryAndKeepsNonEmptyInnerMap) {
  // When: one of two inner entries is taken
  auto [rest, value] =
      takeEntry(std::map<std::string, std::map<int, int>>{{"a", {{1, 10}, {2, 20}}}}, std::string{"a"}, 1);

  // Then: its value is returned and the other inner entry remains
  EXPECT_EQ(value, std::optional<int>{10});
  EXPECT_EQ(rest, (std::map<std::string, std::map<int, int>>{{"a", {{2, 20}}}}));
}

TEST(ContainerUtils, RemovesInnerMapLeftEmptyByTake) {
  // When: the only inner entry is taken
  auto [rest, value] =
      takeEntry(std::map<std::string, std::map<int, int>>{{"a", {{1, 10}}}, {"b", {{2, 20}}}}, std::string{"a"}, 1);

  // Then: its value is returned and the emptied inner map is gone
  EXPECT_EQ(value, std::optional<int>{10});
  EXPECT_EQ(rest, (std::map<std::string, std::map<int, int>>{{"b", {{2, 20}}}}));
}

TEST(ContainerUtils, TakesNoNestedEntryAtAbsentInnerKey) {
  // When: an absent inner entry is taken from an inner map that is already empty
  auto [rest, value] = takeEntry(std::map<std::string, std::map<int, int>>{{"a", {}}}, std::string{"a"}, 1);

  // Then: nothing is returned and the map is unchanged
  EXPECT_EQ(value, std::nullopt);
  EXPECT_EQ(rest, (std::map<std::string, std::map<int, int>>{{"a", {}}}));
}

TEST(ContainerUtils, TakesNoNestedEntryAtAbsentOuterKey) {
  // When: an entry is taken under an absent outer key
  auto [rest, value] = takeEntry(std::map<std::string, std::map<int, int>>{{"a", {{1, 10}}}}, std::string{"b"}, 1);

  // Then: nothing is returned and the map is unchanged
  EXPECT_EQ(value, std::nullopt);
  EXPECT_EQ(rest, (std::map<std::string, std::map<int, int>>{{"a", {{1, 10}}}}));
}

/// @section changedValues

TEST(ContainerUtils, ReportsAddedAndChangedValuesInKeyOrder) {
  // When: a later map adds, changes and keeps entries of an earlier one
  const std::vector<std::string> changed =
      changedValues(std::map<int, std::string>{{1, "kept"}, {2, "old"}},
                    std::map<int, std::string>{{1, "kept"}, {2, "new"}, {0, "added"}});

  // Then: the added and the changed values are reported, ordered by key
  EXPECT_EQ(changed, (std::vector<std::string>{"added", "new"}));
}

TEST(ContainerUtils, ReportsNoValueRemovedByLaterMap) {
  // When: the later map lacks an entry of the earlier one
  const std::vector<std::string> changed =
      changedValues(std::map<int, std::string>{{1, "removed"}}, std::map<int, std::string>{});

  // Then: nothing is reported
  EXPECT_TRUE(changed.empty());
}
