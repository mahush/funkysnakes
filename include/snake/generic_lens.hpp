#ifndef SNAKE_GENERIC_LENS_HPP
#define SNAKE_GENERIC_LENS_HPP

#include <functional>
#include <tuple>
#include <utility>

namespace snake {

// ============================================================================
// Generic Lens Library - Configurable field access patterns
// ============================================================================
// Enables declarative composition of state transformations with:
// - Mutable fields (extracted, passed by value, returned, written back)
// - Readonly fields (passed by const reference)
// - Pipeline arguments (forwarded through)
// - Additional outputs (threaded to next stage)
//
// C++17 compliant implementation

// Tags and type traits keep the snake_case names of the standard library, which readers of them expect
// NOLINTBEGIN(readability-identifier-naming)
// Tag types for configuration
template <auto... Members>
struct mutate_t {};

template <auto... Members>
struct read_t {};

// Helper aliases for clean syntax
template <auto... Members>
inline constexpr mutate_t<Members...> mutate{};

template <auto... Members>
inline constexpr read_t<Members...> read{};
// NOLINTEND(readability-identifier-naming)

// ============================================================================
// Implementation Details
// ============================================================================

namespace detail {

// Tags and type traits keep the snake_case names of the standard library, which readers of them expect
// NOLINTBEGIN(readability-identifier-naming)

// Helper: Extract class type from member pointer type
template <typename TMemberPtr>
struct member_ptr_to_class;

template <typename TClass, typename TMember>
struct member_ptr_to_class<TMember TClass::*> {
  using type = TClass;
};

// Helper: Get member pointer at index I from parameter pack
template <std::size_t I>
struct get_member {
  template <auto First, auto... Rest>
  static constexpr auto value() {
    if constexpr (I == 0) {
      return First;
    } else {
      return get_member<I - 1>::template value<Rest...>();
    }
  }
};

// Helper: Write tuple elements back to state members
template <auto... Members>
struct write_back_helper {
  template <typename TState, typename TTuple, std::size_t... Is>
  static void apply(TState& state, TTuple&& result, std::index_sequence<Is...> /*indices*/) {
    ((state.*(get_member<Is>::template value<Members...>()) = std::move(std::get<Is>(result))), ...);
  }
};

// Helper: Extract additional outputs (beyond mutated fields)
template <std::size_t Offset, std::size_t... Is, typename TTuple>
auto extractAdditional(TTuple&& result, std::index_sequence<Is...> /*indices*/) {
  return std::make_tuple(std::move(std::get<Offset + Is>(result))...);
}

// Helper: Check if a type is a tuple
template <typename TCandidate>
struct is_tuple : std::false_type {};

template <typename... TElements>
struct is_tuple<std::tuple<TElements...>> : std::true_type {};

template <typename TCandidate>
inline constexpr bool is_tuple_v = is_tuple<std::decay_t<TCandidate>>::value;

// Helper for dependent static_assert in if constexpr branches
// (workaround for clang < 17 evaluating static_assert in discarded branches)
template <typename>
inline constexpr bool dependent_true = true;

// NOLINTEND(readability-identifier-naming)

}  // namespace detail

// ============================================================================
// Generic Lens - Main Implementation
// ============================================================================

/**
 * @brief Generic lens for flexible state transformations
 *
 * Creates a state transformer that:
 * 1. Extracts specified mutable fields from state
 * 2. Passes them with readonly fields and pipeline args to operation
 * 3. Writes back the mutated fields
 * 4. Threads through any additional outputs to the next stage
 *
 * @tparam MutableMembers Member pointers to fields that will be mutated
 * @tparam ReadMembers Member pointers to fields that are read-only
 * @tparam Op Operation type
 *
 * Operation signature:
 *   (mutable_fields..., readonly_fields..., pipeline_args...)
 *     -> (new_mutable_fields...) or (new_mutable_fields..., additional_outputs...)
 *
 * Example usage:
 *   // Updates snakes & scores, reads board, threads dropped_segments output
 *   auto op_fn = lens(mutate<&State::snakes, &State::scores>,
 *                  read<>,
 *                  handleCollisions);
 *
 *   // Updates snakes, reads board & food
 *   auto op_fn = lens(mutate<&State::snakes>,
 *                  read<&State::board, &State::food_positions>,
 *                  moveSnakes);
 *
 * @param mutate_tag Tag specifying mutable fields
 * @param read_tag Tag specifying readonly fields
 * @param op_fn Operation to apply
 * @return State transformer compatible with funkypipes
 */
template <auto... MutableMembers, auto... ReadMembers, typename TOpFn>
auto lens(mutate_t<MutableMembers...> /*mutate*/, read_t<ReadMembers...> /*read*/, TOpFn op_fn) {
  // Helper struct to deduce State type from first member pointer
  using FirstMemberPtr = decltype(detail::get_member<0>::template value<MutableMembers...>());
  using TState = typename detail::member_ptr_to_class<FirstMemberPtr>::type;

  return [op_fn = std::move(op_fn)](TState state, auto&&... pipeline_args) mutable {
    // Extract mutable fields and call operation
    auto result = std::invoke(op_fn,                                                     // Function/functor
                              std::move(state.*MutableMembers)...,                       // Mutable fields
                              std::as_const(state.*ReadMembers)...,                      // Readonly fields
                              std::forward<decltype(pipeline_args)>(pipeline_args)...);  // Pipeline args

    constexpr std::size_t NUM_MUTABLE = sizeof...(MutableMembers);

    // Handle different result types
    if constexpr (!detail::is_tuple_v<decltype(result)>) {
      // Single return value - must have single mutable field
      // Note: dependent_true makes this assert dependent on result type (clang < 17 workaround)
      static_assert(detail::dependent_true<decltype(result)> && NUM_MUTABLE == 1,
                    "Single return requires exactly one mutable field");
      state.*(detail::get_member<0>::template value<MutableMembers...>()) = std::move(result);
      return state;

    } else {
      constexpr std::size_t RESULT_SIZE = std::tuple_size_v<std::decay_t<decltype(result)>>;

      static_assert(RESULT_SIZE >= NUM_MUTABLE, "Operation must return at least the mutated fields");

      // Write back mutated fields
      detail::write_back_helper<MutableMembers...>::apply(state, result, std::make_index_sequence<NUM_MUTABLE>{});

      if constexpr (RESULT_SIZE == NUM_MUTABLE) {
        // Simple case: only mutated fields returned
        return state;
      } else {
        // Extended case: mutated fields + additional outputs
        auto additional = detail::extractAdditional<NUM_MUTABLE>(std::move(result),
                                                                 std::make_index_sequence<RESULT_SIZE - NUM_MUTABLE>{});

        if constexpr (RESULT_SIZE == NUM_MUTABLE + 1) {
          // Single additional output - unwrap from tuple
          return std::make_tuple(std::move(state), std::move(std::get<0>(additional)));
        } else {
          // Multiple additional outputs - keep as tuple
          return std::tuple_cat(std::make_tuple(std::move(state)), std::move(additional));
        }
      }
    }
  };
}

}  // namespace snake

#endif  // SNAKE_GENERIC_LENS_HPP
