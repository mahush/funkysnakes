#pragma once

#include <chrono>
#include <cstddef>
#include <functional>
#include <optional>
#include <variant>
#include <vector>

#include "domain/common/game_primitives.hpp"
#include "domain/common/players.hpp"
#include "domain/orbital/identities.hpp"
#include "domain/orbital/order.hpp"
#include "domain/orbital/pacing_policy.hpp"
#include "domain/orbital/round_authority.hpp"
#include "orbital_loopback/observations.hpp"
#include "orbital_loopback/placement_link.hpp"

namespace snake {
namespace orbital {
namespace loopback {

/**
 * Simulated driver of the loopback realization: plays a run's inputs (the round, the seed of the owners' randomness,
 * the players' taps at given times and how long the run lasts) in simulated time through the host composition and one
 * phone composition per player, with the timing varied as configured, and plays the same inputs in the Domain
 * Application, so the observations of both runs can be compared
 *
 * Platform code. It plays the host's step loop, the phones' opportunity timers, the players' taps and the placement
 * links, and supplies the host game clock and the randomness; every decision of the product stays with the
 * compositions and their owners. The timing contract (keepsTimingContract) is platform semantics: it decides how the
 * platform may behave for a run to give the Domain Application's observations. It is not production code, but states
 * the context in which production code runs. Every placement reads the same host game clock: clock offsets between
 * devices are not simulated.
 *
 * Everything happens as events of an EventQueue, each from a source (event_queue.hpp has the rule and its cases):
 * - Host's step loop: starts the game at START_TIME and calls runDueSteps at each step's time, up to the configured
 *   lateness later.
 * - Each phone's opportunity timer: calls transmitAtDueOpportunities at each opportunity's time, up to the configured
 *   lateness later.
 * - Each player's taps: a tap submits at its exact time.
 * - Each link, one per phone and direction: a message is delivered after a delay of its own. A source never goes back
 *   in time and keeps its order, so a link delivers its messages in the order they were sent and each once (transport
 *   guarantee), whatever the delays.
 * Of events due at the same time, a TieBreaker picks the next: drawn from the variation seed, or following the picks
 * of an enumeration.
 */

/**
 * @brief Host game clock when the host starts the game
 */
constexpr std::chrono::milliseconds START_TIME{1000};

/**
 * @brief A player taps a target
 */
struct Tap {
  PlayerId player;
  Point target;
  std::chrono::milliseconds at;  // Since the start of the game
};

/**
 * @brief The predefined inputs of a run
 */
struct Inputs {
  RoundId round;
  unsigned random_seed;                                           // Of the randomness the owners draw from
  std::vector<Tap> taps;                                          // Played in time order, whatever their order here
  std::chrono::milliseconds until{pacing_policy::GAME_DURATION};  // How long after the start the run lasts; a tap
                                                                  // after that is not played
};

/**
 * @brief A message on a placement link
 */
struct LinkMessage {
  enum class Direction { TO_HOST, TO_PHONE };

  PlayerId phone;  // The phone at the link's other end
  Direction direction;
  std::variant<OrderSubmitted, OrderTransmitted, placement_link::GameStarted, round_authority::RoundConcluded> message;
};

/**
 * @brief Delay of a message in place of the drawn one, or empty to keep the drawn one
 *
 * A run works on its own copy: state the hook holds by value starts afresh in every run, state it shares across copies
 * (e.g. through a shared_ptr) carries over to the next run.
 */
using LinkDelayFn = std::function<std::optional<std::chrono::milliseconds>(const LinkMessage&)>;

/**
 * @brief How the timing of a run varies
 */
struct Timing {
  unsigned variation_seed{0};                       // Of the variation: lateness, delays and the tie-breaks
  std::chrono::milliseconds max_timer_lateness{0};  // An opportunity timer fires up to this much late
  std::chrono::milliseconds max_step_lateness{0};   // The host's step loop calls up to this much late
  std::chrono::milliseconds min_link_delay{0};      // Range of the delay each message draws
  std::chrono::milliseconds max_link_delay{0};
  LinkDelayFn link_delay_fn;  // If set, decides the delay of the messages it answers for

  // An integration fault, for showing that the comparison reveals one: the host's step loop reads the host game clock
  // this much ahead of the clock it started the game with; zero in a correct integration
  std::chrono::milliseconds step_clock_ahead{0};
};

/**
 * @brief Whether a run keeps the timing contract, under which it is to give the Domain Application's observations
 *
 * Every transmission reaches the host before the step it takes part in: timer lateness and link delay stay below one
 * step interval. The start reaches the phones before the first tap the run plays. No delay is overridden, and the
 * integration is correct. The host's step loop stays less than a step interval late, so every step has its checkpoint.
 */
bool keepsTimingContract(const Inputs& inputs, const Timing& timing);

/**
 * @brief Play the inputs in the Domain Application, with the same randomness
 *
 * Time passes up to each tap and each step's time in turn; a tap at a step's time comes after the step.
 */
Observations playInDomainApplication(const Inputs& inputs);

/**
 * @brief Play the inputs through the loopback realization in simulated time, with the timing varied as given
 *
 * After the run's last step, timer and tap, the links deliver what is still in flight.
 */
Observations playOverSimulatedLoopback(const Inputs& inputs, const Timing& timing);

/**
 * @brief Play the inputs over the loopback realization once for every way of breaking the ties among events due at
 *        the same time, at most max_runs times
 *
 * Each run follows the tie-breaks of the one before up to its last tie that has an untried candidate, takes that
 * candidate, and the first candidate for every tie after it, until no tie has an untried candidate. Meant for inputs
 * over a short time, with zero lateness and delays, where the timing varies only by the tie-breaks; the seeded
 * tie-breaks of the timing are not used.
 *
 * @param on_run_fn Called with each run's observations as soon as the run ends; none of them is kept, as there may be
 *                  up to max_runs runs
 * @return Whether every order was played within max_runs
 */
bool playInEveryOrderOverSimulatedLoopback(const Inputs& inputs,
                                           const Timing& timing,
                                           std::size_t max_runs,
                                           const std::function<void(const Observations&)>& on_run_fn);

}  // namespace loopback
}  // namespace orbital
}  // namespace snake
