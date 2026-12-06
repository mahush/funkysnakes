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
 * Declared correspondence, fixed before any run and amended once with the author (2026-11-28), when a run within the
 * timing contract showed a submission record refused at the conclusion. Within a player the order counts, across
 * players it does not. The realization's game concludes in step C, its host's last step; a phone learns of that late,
 * so its facts from step C on have no counterpart in the reference and are not compared but set aside:
 * - Submission outcomes: per player, one per tap, equal; a tap the device accepted from step C on is set aside.
 * - Submission records: per player, in order, equal; the device's from step C on are set aside. On the host, every
 *   record is received or refused as concluded; a refused one is set aside, whatever its step: a record has no step to
 *   arrive by, and the conclusion clears the selection it would show in both runs.
 * - Transmission records: per player, in order, equal; the device's from step C on are set aside, each of which the
 *   host refused as concluded or discarded at the conclusion. On the host, a record before step C is received, with
 *   no handover counted on its arrival.
 * - Receipts: per player, the host received every submission and transmission record the device made, each once and
 *   in the device's order, those from step C on included (transport guarantee).
 * - Steps: the same steps, each shown once and in order; per step and player, the activations, events and handovers
 *   concerning that player, in order. Orders ended with the round, per player, equal; the conclusions equal at each
 *   end.
 * - Deviations: every late or superseded transmission is a divergence, and every discarded one before step C.
 * - Views at each step's checkpoint (the views after the step and every input before the next): the world (board,
 *   snakes, food, executing orders and their expected completions, step), the round view and the waiting
 *   transmissions made up to the step. Views that depend on selections (selections, their routes, handover prospects)
 *   are compared only once the devices' facts are settled: none in flight and none arrived from a later step; at C,
 *   facts from step C on do not count.
 *
 * Amended with the author when the shared screen became a counterpart with an end of its own, each rule before any run
 * compared it:
 * - Ends (2026-12-05): steps, the orders ended with the round and the views are shown on the shared screen only, so
 *   they are compared there; the players' end keeps the devices' facts. A device's facts are those it reported,
 *   whichever player they name.
 * - Shared screen's records (2026-12-05): its submission and transmission records per player, in order, equal; the
 *   realization's from step C on are set aside. The host shows a record once received, so a submission record it
 *   refused as concluded is never shown, and the reference's counterpart is set aside.
 * - Conclusion (2026-12-06): each device reports the conclusion it learned from the host, once, equal to the
 *   reference's.
 * - Players' sides (2026-12-06, PR #41 review): the players' end has a side per player in both runs; the reference
 *   reports a fact to the side of the player it names and the conclusion to every side, a device to its player's
 *   side. Each player's side is compared with the same player's.
 * - Start refusals (2026-12-06, PR #41 review): shown on the shared screen while the game is started where the screen
 *   is; equal, in order.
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
