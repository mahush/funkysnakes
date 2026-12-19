#pragma once

#include <chrono>
#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "orbital_conformance/observations.hpp"
#include "orbital_conformance/run_inputs.hpp"
#include "orbital_loopback/event_queue.hpp"
#include "orbital_placements/placement_link.hpp"

namespace snake {
namespace orbital {
namespace loopback {

/**
 * Loopback platform simulation: the platform of the loopback realization, simulated in one process. It plays a run's
 * inputs (the round, the seed of the owners' randomness, the players' taps at given times and how long the run lasts)
 * in simulated time through the Platform Application, with the timing varied as configured
 *
 * Platform code. It plays the host's step loop, the phones' opportunity timers and the players' taps, carries the
 * Platform Application's link messages, and supplies the host game clock and the randomness; every decision of the
 * product stays with the compositions and their owners. The timing contract (keepsTimingContract) states when a run is
 * to give the Domain Application's observations: the platform keeps the Timing Assumption, which states how late the
 * platform may be, and the run meets the simulation's own conditions. Every placement reads the same host game clock:
 * clock offsets between devices are not simulated.
 *
 * Everything happens as events of an EventQueue, each from a source (event_queue.hpp has the rule and its cases):
 * - The starting player's taps: the player starts the game at START_TIME on their phone. The host starts the game when
 *   the start reaches it, at t0, and the run's times count from there: the game's times as the Pacing Policy gives
 *   them, the taps' times and how long the run lasts.
 * - Host's step loop: calls runDueSteps at each step's time, up to the configured lateness later.
 * - Each phone's opportunity timer: calls transmitAtDueOpportunities at each opportunity's time, up to the configured
 *   lateness later.
 * - Each player's taps: a tap submits at its exact time.
 * - Each link, one per phone and direction: a message is delivered after a delay of its own. A source never goes back
 *   in time and keeps its order, so a link delivers its messages in the order they were sent and each once, whatever
 *   the delays: it keeps the Link Delivery Guarantee.
 * Of events due at the same time, a TieBreaker picks the next: drawn from the variation seed, or following the picks
 * of an enumeration. A handover prospect or a food view the host tells a phone takes part in no tie: due at the same
 * time as other events, it arrives first. Its order against them changes no observation compared: neither changes
 * anything else the phone does, a prospect names the step from which it holds, whenever it arrives, and food views are
 * compared only in their own order.
 */

/**
 * @brief Host game clock when the starting player starts the game; the host starts it when the start reaches it
 */
constexpr std::chrono::milliseconds START_TIME{1000};

/**
 * @brief Delay of a message in place of the drawn one, or empty to keep the drawn one
 *
 * A run works on its own copy: state the hook holds by value starts afresh in every run, state it shares across copies
 * (e.g. through a shared_ptr) carries over to the next run.
 */
using LinkDelayFn =
    std::function<std::optional<std::chrono::milliseconds>(const placements::placement_link::LinkMessage&)>;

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
 * The timing is well formed and keeps the Timing Assumption with its largest lateness and delay, so every
 * transmission reaches the host before its step and every step has its checkpoint. Beyond the assumption, the start
 * reaches the phones before the first tap the run plays, no delay is overridden, and the integration is correct.
 */
bool keepsTimingContract(const conformance::Inputs& inputs, const Timing& timing);

/**
 * @brief One link of a run: the phone at its other end and the direction it carries
 */
struct LinkId {
  PlayerId phone;
  placements::placement_link::LinkMessage::Direction direction;

  bool operator<(const LinkId& other) const noexcept {
    return std::tie(phone, direction) < std::tie(other.phone, other.direction);
  }
};

/**
 * @brief What one link carried, in the terms of the Link Delivery Guarantee
 */
struct LinkTraffic {
  std::size_t sent{0};  // How many messages the link was given to send
  std::vector<std::size_t>
      delivered;  // For each message delivered, in order of delivery, its position in the order sent
};

/**
 * @brief What a run of the Platform Application did beside what its ends showed; never compared
 */
struct PlatformDiagnosis {
  placements::Record host;              // What the host recorded beside its reports
  std::vector<std::string> link_log;    // When each link message was sent and delivered
  std::map<LinkId, LinkTraffic> links;  // What each link that was given a message carried
};

/**
 * @brief A run of the Platform Application over the loopback platform simulation
 */
struct LoopbackRun {
  conformance::Observations observations;
  PlatformDiagnosis diagnosis;
  TieBreaker tie_breaker;  // The tie-breaker after the run, holding every tie it broke
};

/**
 * @brief Play the inputs through the Platform Application in simulated time, with the timing varied as given and the
 *        ties among events due at the same time broken by the tie-breaker
 *
 * After the run's last step, timer and tap, the links deliver what is still in flight.
 */
LoopbackRun simulateLoopbackPlatform(const conformance::Inputs& inputs, const Timing& timing, TieBreaker tie_breaker);

}  // namespace loopback
}  // namespace orbital
}  // namespace snake
