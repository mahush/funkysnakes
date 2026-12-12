#pragma once

// A functional extended finite state machine: a stateless declaration of named transitions, one per pair of a
// state and an event, applied to values. Data that every state shares travels beside a variant of the current
// state; each transition takes both with the event and returns the updated data with the next state, which it
// can only choose from the states its signature declares. The machine knows nothing of any domain: the states,
// events, transitions and every rule in their bodies are the choices of whoever declares it.
//
// It lies beneath a delegation boundary. Each guarantee is stated with its type. The guarantees of applying a machine
// and of making a transition's result are pinned by tests/test_state_machine.cpp, the oracle of this machine; the
// checks of a machine's declaration are static_asserts, each with its own message, and have no compile-failure tests.
// An implementation may change freely as long as every guarantee holds, without a review of the machines declared
// with it. Changing a guarantee or its test changes a contract that users rely on, and needs their review.

#include <algorithm>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>

namespace snake {
namespace fsm {

// ============================================================================
// Values a machine is applied to and a transition returns
// ============================================================================

/**
 * @brief Extended state of a machine: the data every state shares, beside the current state
 *
 * @tparam TData Data that every state shares
 * @tparam TStateVariant std::variant of the states, each carrying its own data
 */
template <typename TData, typename TStateVariant>
struct ExtendedState {
  TData data;
  TStateVariant state;
};

namespace detail {

template <typename T, typename... TCandidates>
inline constexpr bool is_one_of_v = (std::is_same_v<T, TCandidates> || ...);

template <typename... Ts>
struct AreDistinct : std::true_type {};
template <typename TFirst, typename... TRest>
struct AreDistinct<TFirst, TRest...>
    : std::bool_constant<!is_one_of_v<TFirst, TRest...> && AreDistinct<TRest...>::value> {};

}  // namespace detail

template <typename TData, typename TStateVariant, typename TEventVariant, typename... TTransitions>
class StateMachine;

/**
 * @brief What a transition returns: the updated data and one of the states its signature declares as next state
 *
 * Made only from the data and a value of one of TStates, so a transition cannot move to a state it does not declare,
 * nor pass on a state it did not choose. Only the machine reads it.
 *
 * @tparam TData Data that every state shares
 * @tparam TStates Every state the transition may move to, each once
 */
template <typename TData, typename... TStates>
class DataAndOneOf {
  static_assert(sizeof...(TStates) > 0, "fsm::DataAndOneOf: a transition moves to at least one state");
  static_assert(detail::AreDistinct<TStates...>::value, "fsm::DataAndOneOf: each next state is declared once");

 public:
  template <typename TState, typename = std::enable_if_t<detail::is_one_of_v<std::decay_t<TState>, TStates...>>>
  DataAndOneOf(TData data, TState&& state) : data_{std::move(data)}, state_{std::forward<TState>(state)} {}

 private:
  template <typename, typename, typename, typename...>
  friend class StateMachine;

  TData data_;
  std::variant<TStates...> state_;
};

// ============================================================================
// Declaring a machine
// ============================================================================

namespace detail {

// The roles a transition function's signature declares; matches only the signature of a transition function
template <typename TFn>
struct TransitionSignature {
  static constexpr bool matches = false;
};

template <typename TData, typename TSource, typename TEvent, typename... TTargets>
struct TransitionSignature<DataAndOneOf<TData, TTargets...> (*)(TData, const TSource&, const TEvent&)> {
  static constexpr bool matches = true;
  using Data = TData;
  using Source = TSource;
  using Trigger = TEvent;
  using Targets = std::tuple<TTargets...>;
};

}  // namespace detail

/**
 * @brief A named transition function, declared for the state it starts from and the event it processes
 *
 * The function has the signature `DataAndOneOf<D, T...> (D, const TSource&, const TEvent&)`: it takes the data every
 * state shares, the current state and the event, in this order, and returns the updated data with one of the next
 * states T.
 *
 * @tparam TSource State the transition starts from
 * @tparam TEvent Event the transition processes
 * @tparam TFn Transition function
 */
template <typename TSource, typename TEvent, auto TFn>
struct Transition {
 private:
  using Signature = detail::TransitionSignature<decltype(TFn)>;
  static_assert(Signature::matches,
                "fsm::Transition: the function must take (D, const S&, const E&) and return DataAndOneOf<D, T...>");

 public:
  using Source = TSource;
  using Trigger = TEvent;
  using Data = typename Signature::Data;
  using Targets = typename Signature::Targets;

  static_assert(std::is_same_v<TSource, typename Signature::Source>,
                "fsm::Transition: the function's current state is not the declared source state");
  static_assert(std::is_same_v<TEvent, typename Signature::Trigger>,
                "fsm::Transition: the function's event is not the declared event");

  static constexpr auto function = TFn;
};

namespace detail {

template <typename T>
struct IsTransition : std::false_type {};
template <typename TSource, typename TEvent, auto TFn>
struct IsTransition<Transition<TSource, TEvent, TFn>> : std::true_type {};

template <typename TVariant>
struct Alternatives;
template <typename... TAlternatives>
struct Alternatives<std::variant<TAlternatives...>> {
  template <typename T>
  static constexpr bool contain = is_one_of_v<T, TAlternatives...>;
};

template <typename TVariant, typename TTargets>
struct ContainsAll;
template <typename TVariant, typename... TTargets>
struct ContainsAll<TVariant, std::tuple<TTargets...>>
    : std::bool_constant<(Alternatives<TVariant>::template contain<TTargets> && ...)> {};

// Number of the transitions declared for the pair of a source state and an event
template <typename TSource, typename TEvent, typename... TTransitions>
inline constexpr int transition_count_v = (0 + ... +
                                           static_cast<int>(std::is_same_v<TSource, typename TTransitions::Source> &&
                                                            std::is_same_v<TEvent, typename TTransitions::Trigger>));

template <typename TSource, typename TEventVariant, typename... TTransitions>
struct TransitionCountsOfSource;
template <typename TSource, typename... TEvents, typename... TTransitions>
struct TransitionCountsOfSource<TSource, std::variant<TEvents...>, TTransitions...> {
  static constexpr int least = std::min({transition_count_v<TSource, TEvents, TTransitions...>...});
  static constexpr int most = std::max({transition_count_v<TSource, TEvents, TTransitions...>...});
};

// Least and most transitions declared for any pair of a state and an event
template <typename TStateVariant, typename TEventVariant, typename... TTransitions>
struct TransitionCountsOfPairs;
template <typename... TStates, typename TEventVariant, typename... TTransitions>
struct TransitionCountsOfPairs<std::variant<TStates...>, TEventVariant, TTransitions...> {
  static constexpr int least = std::min({TransitionCountsOfSource<TStates, TEventVariant, TTransitions...>::least...});
  static constexpr int most = std::max({TransitionCountsOfSource<TStates, TEventVariant, TTransitions...>::most...});
};

// The transition declared for the pair of a source state and an event
template <typename TSource, typename TEvent, typename... TTransitions>
struct TransitionFor;
template <typename TSource, typename TEvent, typename TFirst, typename... TRest>
struct TransitionFor<TSource, TEvent, TFirst, TRest...>
    : std::conditional_t<std::is_same_v<TSource, typename TFirst::Source> &&
                             std::is_same_v<TEvent, typename TFirst::Trigger>,
                         std::common_type<TFirst>,
                         TransitionFor<TSource, TEvent, TRest...>> {};

template <typename TVariant>
inline constexpr bool is_variant_v = false;
template <typename... TAlternatives>
inline constexpr bool is_variant_v<std::variant<TAlternatives...>> = true;

}  // namespace detail

/**
 * @brief A machine declared by its shared data, its states, its events and one transition per pair of them
 *
 * Stateless: it holds no data and no current state, and is applied to the values it is given. Declaring it with a
 * transition for a state or an event outside TStateVariant or TEventVariant, for other data, to a next
 * state outside TStateVariant, or with no transition or more than one for a pair of a state and an event does not
 * compile once the machine is applied.
 *
 * @tparam TData Data that every state shares
 * @tparam TStateVariant std::variant of the states, each carrying its own data
 * @tparam TEventVariant std::variant of the events
 * @tparam TTransitions fsm::Transition for each pair of a state and an event
 */
template <typename TData, typename TStateVariant, typename TEventVariant, typename... TTransitions>
class StateMachine {
  static_assert(detail::is_variant_v<TStateVariant>, "fsm::StateMachine: the states are a std::variant");
  static_assert(detail::is_variant_v<TEventVariant>, "fsm::StateMachine: the events are a std::variant");
  static_assert((detail::IsTransition<TTransitions>::value && ...),
                "fsm::StateMachine: each transition is an fsm::Transition");
  static_assert((detail::Alternatives<TStateVariant>::template contain<typename TTransitions::Source> && ...),
                "fsm::StateMachine: a transition starts from a state that is not one of the machine's states");
  static_assert((detail::Alternatives<TEventVariant>::template contain<typename TTransitions::Trigger> && ...),
                "fsm::StateMachine: a transition processes an event that is not one of the machine's events");
  static_assert((detail::ContainsAll<TStateVariant, typename TTransitions::Targets>::value && ...),
                "fsm::StateMachine: a transition moves to a state that is not one of the machine's states");
  static_assert((std::is_same_v<TData, typename TTransitions::Data> && ...),
                "fsm::StateMachine: a transition takes data other than the machine's");
  static_assert(detail::TransitionCountsOfPairs<TStateVariant, TEventVariant, TTransitions...>::least > 0,
                "fsm::StateMachine: a pair of a state and an event has no transition");
  static_assert(detail::TransitionCountsOfPairs<TStateVariant, TEventVariant, TTransitions...>::most < 2,
                "fsm::StateMachine: a pair of a state and an event has more than one transition");

 public:
  /**
   * @brief Process an event: the transition declared for the current state and the event moves the machine
   *
   * @param extended_state Data every state shares and the current state
   * @param event Event to process
   * @return Data as the transition returns it, beside the next state as the transition chose it
   */
  static ExtendedState<TData, TStateVariant> process(ExtendedState<TData, TStateVariant> extended_state,
                                                     const TEventVariant& event) {
    auto transition_fn = [&extended_state](const auto& source, const auto& trigger) {
      using Source = std::decay_t<decltype(source)>;
      using Trigger = std::decay_t<decltype(trigger)>;
      using Declared = typename detail::TransitionFor<Source, Trigger, TTransitions...>::type;
      auto result = Declared::function(std::move(extended_state.data), source, trigger);
      auto widen_fn = [](auto&& chosen) { return TStateVariant{std::forward<decltype(chosen)>(chosen)}; };
      return ExtendedState<TData, TStateVariant>{std::move(result.data_),
                                                 std::visit(widen_fn, std::move(result.state_))};
    };
    return std::visit(transition_fn, extended_state.state, event);
  }
};

}  // namespace fsm
}  // namespace snake
