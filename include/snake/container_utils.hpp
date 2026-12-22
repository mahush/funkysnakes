#pragma once

// Container operations with the meaning of standard functional ones: selecting, folding, indexing, taking and
// comparing elements of vectors and maps. They know nothing of any domain; whoever uses them chooses the keys,
// predicates, reducers and the order of folding, and so every decision.
//
// They lie beneath a delegation boundary. Each guarantee is stated with its operation and pinned by
// tests/test_container_utils.cpp, the oracle of these operations: an implementation may change freely as long
// as every guarantee holds, without a review of the code that uses it. Changing a guarantee or its test changes
// a contract that users rely on, and needs their review.

#include <functional>
#include <map>
#include <optional>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace snake {
namespace containers {

// ============================================================================
// Selecting elements
// ============================================================================

/**
 * @brief The variants that hold the given alternative, as that alternative, in order
 *
 * @tparam TAlternative Alternative to select
 * @param variants Variants to select from
 * @return Every held TAlternative, in the order of variants
 */
template <typename TAlternative, typename... TAlternatives>
std::vector<TAlternative> alternativesOf(const std::vector<std::variant<TAlternatives...>>& variants) {
  std::vector<TAlternative> selected;
  for (const std::variant<TAlternatives...>& variant : variants) {
    if (const auto* alternative = std::get_if<TAlternative>(&variant)) {
      selected.push_back(*alternative);
    }
  }
  return selected;
}

/**
 * @brief The elements that satisfy a predicate, in order
 *
 * @param elements Elements to select from
 * @param keep_fn Predicate that is true for the elements to keep
 * @return Every element for which keep_fn is true, in the order of elements
 */
template <typename TElement, typename TKeepFn>
std::vector<TElement> filtered(std::vector<TElement> elements, TKeepFn keep_fn) {
  std::vector<TElement> kept;
  for (auto&& element : elements) {
    if (keep_fn(std::as_const(element))) {
      kept.push_back(std::move(element));
    }
  }
  return kept;
}

// ============================================================================
// Folding elements
// ============================================================================

/**
 * @brief Left fold: reduce_fn(... reduce_fn(reduce_fn(initial, e0), e1) ..., en)
 *
 * The accumulator is moved into each call, so a reducer taking it by value evolves it without copies.
 *
 * @param elements Elements to fold, in iteration order
 * @param initial Accumulator before the first element
 * @param reduce_fn Successor of an accumulator for one element: (TAccumulator, const element&) -> TAccumulator
 * @return Accumulator after the last element; initial if there are none
 */
template <typename TElements, typename TAccumulator, typename TReduceFn>
TAccumulator foldLeft(const TElements& elements, TAccumulator initial, TReduceFn reduce_fn) {
  TAccumulator accumulator = std::move(initial);
  for (const auto& element : elements) {
    accumulator = reduce_fn(std::move(accumulator), element);
  }
  return accumulator;
}

/**
 * @brief Sum of a map's values
 *
 * @param map Map whose values are summed
 * @return Sum of the values; a value-initialized TValue for an empty map
 */
template <typename TKey, typename TValue>
TValue sumOfValues(const std::map<TKey, TValue>& map) {
  TValue sum{};
  for (const auto& [key, value] : map) {
    sum += value;
  }
  return sum;
}

// ============================================================================
// Indexing and looking up
// ============================================================================

/**
 * @brief The elements by a key derived from each, the first one of equal keys
 *
 * @param elements Elements to index
 * @param key_fn Key of an element: a callable or a pointer to a data member
 * @return Map from each key to the first element with that key
 */
template <typename TElement, typename TKeyFn>
std::map<std::decay_t<std::invoke_result_t<TKeyFn, const TElement&>>, TElement> indexedBy(
    const std::vector<TElement>& elements, TKeyFn key_fn) {
  std::map<std::decay_t<std::invoke_result_t<TKeyFn, const TElement&>>, TElement> indexed;
  for (const TElement& element : elements) {
    indexed.emplace(std::invoke(key_fn, element), element);
  }
  return indexed;
}

/**
 * @brief The value at a key, or a fallback if the map has none
 *
 * @param map Map to look up
 * @param key Key to look up
 * @param fallback Value returned if key is absent
 * @return Copy of the value at key, or fallback
 */
template <typename TKey, typename TValue>
TValue valueOr(const std::map<TKey, TValue>& map, const TKey& key, const TValue& fallback) {
  const auto found = map.find(key);
  return found == map.end() ? std::move(fallback) : found->second;
}

/**
 * @brief The value at a key, if the map has one
 *
 * @param map Map to look up
 * @param key Key to look up
 * @return Copy of the value at key; nothing if the map has no such key
 */
template <typename TKey, typename TValue>
std::optional<TValue> valueAt(const std::map<TKey, TValue>& map, const TKey& key) {
  const auto found = map.find(key);
  if (found == map.end()) {
    return std::nullopt;
  }
  return found->second;
}

/**
 * @brief The key of a value: the first key, in key order, whose value equals it
 *
 * @param map Map to look up
 * @param value Value to look up
 * @return Copy of the first key holding value; nothing if no key holds it
 */
template <typename TKey, typename TValue>
std::optional<TKey> keyOf(const std::map<TKey, TValue>& map, const TValue& value) {
  for (const auto& [key, held] : map) {
    if (held == value) {
      return key;
    }
  }
  return std::nullopt;
}

/**
 * @brief The keys whose values satisfy a predicate, in key order
 *
 * @param map Map to select from
 * @param keep_fn Predicate on a value; its key is kept if it returns true
 * @return Copies of the keys kept, in key order
 */
template <typename TKey, typename TValue, typename TKeepFn>
std::vector<TKey> keysWhere(const std::map<TKey, TValue>& map, TKeepFn keep_fn) {
  std::vector<TKey> keys;
  for (const auto& [key, value] : map) {
    if (keep_fn(value)) {
      keys.push_back(key);
    }
  }
  return keys;
}

/**
 * @brief Key pairs of a map of maps, in key order
 *
 * @param map Map of maps
 * @return (outer key, inner key) of every inner entry, ordered by outer and then inner key
 */
template <typename TOuterKey, typename TInnerKey, typename TValue>
std::vector<std::pair<TOuterKey, TInnerKey>> nestedKeysOf(const std::map<TOuterKey, std::map<TInnerKey, TValue>>& map) {
  std::vector<std::pair<TOuterKey, TInnerKey>> keys;
  for (const auto& [outer_key, inner] : map) {
    for (const auto& [inner_key, value] : inner) {
      keys.emplace_back(outer_key, inner_key);
    }
  }
  return keys;
}

// ============================================================================
// Taking entries
// ============================================================================

/**
 * @brief Remove the entry at a key and return its value
 *
 * @param map Map to take from
 * @param key Key of the entry
 * @return Pair of (map without the entry, its value; nothing and the map unchanged if key is absent)
 */
template <typename TKey, typename TValue>
std::pair<std::map<TKey, TValue>, std::optional<TValue>> takeEntry(std::map<TKey, TValue> map, const TKey& key) {
  const auto found = map.find(key);
  if (found == map.end()) {
    return {std::move(map), std::nullopt};
  }
  std::optional<TValue> value = std::move(found->second);
  map.erase(found);
  return {std::move(map), std::move(value)};
}

/**
 * @brief Remove the entry at a key pair of a map of maps and return its value
 *
 * An inner map left empty is removed too, so no outer key maps to an empty map because of a take.
 *
 * @param map Map of maps to take from
 * @param outer_key Key of the inner map
 * @param inner_key Key of the entry in the inner map
 * @return Pair of (map without the entry, its value; nothing and the map unchanged if either key is absent)
 */
template <typename TOuterKey, typename TInnerKey, typename TValue>
std::pair<std::map<TOuterKey, std::map<TInnerKey, TValue>>, std::optional<TValue>> takeEntry(
    std::map<TOuterKey, std::map<TInnerKey, TValue>> map, const TOuterKey& outer_key, const TInnerKey& inner_key) {
  const auto inner = map.find(outer_key);
  if (inner == map.end()) {
    return {std::move(map), std::nullopt};
  }
  std::optional<TValue> value;
  std::tie(inner->second, value) = takeEntry(std::move(inner->second), inner_key);
  if (value && inner->second.empty()) {
    map.erase(inner);
  }
  return {std::move(map), std::move(value)};
}

// ============================================================================
// Comparing maps
// ============================================================================

/**
 * @brief Values of a later map that an earlier one lacks or holds differently, in key order
 *
 * Entries only the earlier map has are not reported.
 *
 * @param earlier Map before the change
 * @param later Map after the change
 * @return Value of every key of later that earlier lacks or maps to an unequal value, ordered by key
 */
template <typename TKey, typename TValue>
std::vector<TValue> changedValues(const std::map<TKey, TValue>& earlier, const std::map<TKey, TValue>& later) {
  std::vector<TValue> changed;
  for (const auto& [key, value] : later) {
    const auto found = earlier.find(key);
    if (found == earlier.end() || !(found->second == value)) {
      changed.push_back(value);
    }
  }
  return changed;
}

}  // namespace containers
}  // namespace snake
