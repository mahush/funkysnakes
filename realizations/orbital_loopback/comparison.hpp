#pragma once

#include <string>
#include <vector>

#include "orbital_loopback/observations.hpp"

namespace snake {
namespace orbital {
namespace loopback {

/**
 * Comparison of what a realization and the Domain Application observably did with the same inputs
 *
 * Platform code. It holds the observations of two runs side by side as declared below and reports every difference;
 * which outcome is right is the owners' answer, carried by the reference. The declared correspondence is platform
 * semantics: it decides how the platform may behave, by what it compares, when, and what it sets aside. It is not
 * production code, but states the context in which production code runs.
 *
 * Declared correspondence, fixed before any run compares under it. The realization's game starts when its host starts
 * it, as the starting player's start reaches the host, and the reference's at its start; a run's times count from that
 * start in both, so the players tap at the same game times whatever delay the start took. Within a player the order
 * counts, across players it does not. The realization's game concludes in step C, the last step its shared screen
 * shows; a phone learns of that late, so its facts from step C on have no counterpart in the reference and are not
 * compared but set aside.
 *
 * Players' end: a side per player in both runs; each player's side is compared with the same player's, whichever
 * player its facts name.
 * - Start refusals: equal, in order.
 * - Submission outcomes: one per tap, equal; a tap the device accepted from step C on is set aside.
 * - Submission records: in order, equal; the device's from step C on are set aside. On the host, every record is
 *   received or refused as concluded; a refused one is set aside, whatever its step: a record has no step to arrive
 *   by, and the conclusion clears the selection it would show in both runs.
 * - Transmission records: in order, equal; the device's from step C on are set aside, each of which the host refused
 *   as concluded or discarded at the conclusion. On the host, a record before step C is received, with no handover
 *   counted on its arrival.
 * - Conclusion: once, equal; a device reports the conclusion it learned from the host.
 * - Views of the player's selection at each step's checkpoint (the last view of the step), at the steps before C of
 *   which both runs show one: a device shows a view after each of its inputs that come with its clock reading, so it
 *   may show none of a step. The step, the opportunity and the step interval: equal. The selection: equal once the
 *   devices' facts were settled at the shared screen's checkpoint of the step. A player the reference has no device of
 *   is shown none before C.
 * - Handover prospects: the view holding at the end of each step before C that either run told one from, the last
 *   told from that step or earlier: its player and prospect equal once the devices' facts were settled at the shared
 *   screen's checkpoint of the step. A prospect names the step from which it holds, so when it reached the device
 *   does not matter.
 *
 * Shared screen's end:
 * - Submission and transmission records: per player, in order, equal; the realization's from step C on are set aside.
 *   The host shows a record once received, so a submission record it refused as concluded is never shown, and the
 *   reference's counterpart is set aside.
 * - Steps: the same steps, each shown once and in order; per step and player, the activations, events and handovers
 *   concerning that player, in order. Orders ended with the round, per player, and the conclusion equal.
 * - Views at each step's checkpoint (the views after the step and every input before the next): the world (board,
 *   snakes, food, executing orders and their expected completions, step), the round view and the waiting
 *   transmissions made up to the step. Views that depend on selections (selections, their routes, handover prospects)
 *   are compared only once the devices' facts are settled: none in flight and none arrived from a later step; at C,
 *   facts from step C on do not count.
 *
 * Host:
 * - Receipts: per player, the host received every submission and transmission record the device made, each once and
 *   in the device's order, those from step C on included (transport guarantee).
 * - Deviations: every late or superseded transmission is a divergence, and every discarded one before step C.
 */

/**
 * @brief The differences between the observations of two runs, and the facts set aside as declared
 */
struct Comparison {
  std::vector<std::string> divergences;
  // A device's facts from the concluding step on, with what the host made of them, and their counterparts on the shared
  // screens
  std::vector<std::string> set_aside;

  bool agrees() const { return divergences.empty(); }
};

/**
 * @brief Compare a realization's observations with the reference's as declared above
 *
 * @param reference What the Domain Application reported
 * @param realization What the realization's devices and host reported
 */
Comparison compare(const Observations& reference, const Observations& realization);

}  // namespace loopback
}  // namespace orbital
}  // namespace snake
