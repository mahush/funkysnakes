#ifndef SNAKE_FUNCTIONAL_UTILS_HPP
#define SNAKE_FUNCTIONAL_UTILS_HPP

#include <cstddef>
#include <functional>
#include <tuple>
#include <utility>

namespace snake {

namespace impl {

// Helper to get the Nth argument from a parameter pack
template <std::size_t N>
struct GetArgAt {
  template <typename... TArgs>
  static decltype(auto) get(TArgs&&... args) {
    return std::get<N>(std::forward_as_tuple(std::forward<TArgs>(args)...));
  }
};

}  // namespace impl

/**
 * @brief Conditional function application helper
 *
 * Applies a function only if a predicate is satisfied, otherwise returns the first argument.
 * Inspired by ramda's `when` function (see funkypipes roadmap #5).
 *
 * Can be parameterized by argument index to check a specific argument with the predicate.
 *
 * Type signatures:
 * - when():      (a... -> Bool) -> (a... -> a0) -> a... -> a0
 * - when<N>():   (aN -> Bool) -> (a... -> a0) -> a... -> a0
 *
 * @tparam ArgIndex Optional: which argument to test with predicate (default: all args)
 * @tparam TPredicate Function type: (a) -> bool or (a...) -> bool
 * @tparam TFn Function type: (a...) -> a0
 * @param pred_fn Predicate to test the value(s)
 * @param fn Function to apply if predicate is true
 * @return Function that conditionally applies fn
 *
 * Examples:
 *   // All arguments to predicate:
 *   auto both_even_fn = [](int x, int y) { return x % 2 == 0 && y % 2 == 0; };
 *   auto sum_if_both_even_fn = when(both_even_fn, [](int x, int y) { return x + y; });
 *   sum_if_both_even_fn(2, 4);  // returns 6
 *   sum_if_both_even_fn(2, 3);  // returns 2 (first arg)
 *
 *   // Check specific argument:
 *   auto is_even_fn = [](int x) { return x % 2 == 0; };
 *   auto process_if_first_even_fn = when<0>(is_even_fn, [](int x, int y) { return x + y; });
 *   process_if_first_even_fn(2, 3);  // returns 5
 *   process_if_first_even_fn(3, 2);  // returns 3 (first arg)
 */
template <std::size_t ArgIndex = std::size_t(-1), typename TPredicate, typename TFn>
auto when(TPredicate pred_fn, TFn fn) {
  return [pred_fn = std::move(pred_fn), fn = std::move(fn)](auto&&... args) mutable {
    // Get first argument for return value when predicate is false
    auto get_first_fn = [](auto&& first, auto&&...) -> decltype(auto) { return std::forward<decltype(first)>(first); };

    // Check the predicate
    bool condition = false;
    if constexpr (ArgIndex == std::size_t(-1)) {
      // No index specified: pass all args to predicate
      condition = pred_fn(std::forward<decltype(args)>(args)...);
    } else {
      // Index specified: pass only that arg to predicate
      condition = pred_fn(impl::GetArgAt<ArgIndex>::get(std::forward<decltype(args)>(args)...));
    }

    if (condition) {
      return fn(std::forward<decltype(args)>(args)...);
    }
    return get_first_fn(std::forward<decltype(args)>(args)...);
  };
}

/**
 * @brief Binary composition producing f_fn(a, g_fn(a, b))
 *
 * Composes two functions where the second function takes two arguments
 * and its result is passed as the second argument to the first function.
 *
 * @tparam TF Function type for f_fn
 * @tparam TG Function type for g_fn
 * @param f_fn First function
 * @param g_fn Second function
 * @return Composed function
 */
template <typename TF, typename TG>
auto compose2(TF f_fn, TG g_fn) {
  return [=](auto&& a, auto&& b) { return f_fn(a, g_fn(a, b)); };
}

/**
 * @brief Case for conditional composition
 *
 * Represents a predicate-action pair used by the cond combinator.
 *
 * @tparam TInput Input type
 */
template <typename TInput>
using Case = std::pair<std::function<bool(const TInput&)>,  // predicate
                       std::function<TInput(TInput)>>;      // transformer

/**
 * @brief Conditional composition combinator (analogous to Ramda's cond)
 *
 * Takes an otherwise/default function and a variadic list of Cases.
 * Returns a function that applies the first matching case's transformer,
 * or the otherwise function if no cases match.
 *
 * @tparam TOtherwiseFn Type of default function
 * @tparam TCases Variadic case types
 * @param otherwise_fn Default transformation when no cases match
 * @param cases Variadic list of predicate-action pairs
 * @return Function that applies conditional logic
 */
template <typename TOtherwiseFn, typename... TCases>
auto cond(TOtherwiseFn&& otherwise_fn, TCases&&... cases) {
  return [=](auto&& x) {
    for (auto&& [predicate_fn, transformer_fn] : {cases...}) {
      if (predicate_fn(x)) {
        return transformer_fn(x);
      }
    }
    return otherwise_fn(x);
  };
}

}  // namespace snake

#endif  // SNAKE_FUNCTIONAL_UTILS_HPP
