#pragma once

#include <string>
#include <vector>

#include "orbital_conformance/observations.hpp"

namespace snake {
namespace orbital {
namespace conformance {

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
 * Settled at a step: the realization's devices' records, at the shared screen's checkpoint of the step (its views
 * after the step and every input before the next). Before the checkpoint's views, the shared screen showed per player
 * the records the devices made of the step or earlier, as they made them, and none of a later step. From step C on
 * the records are settled: the conclusion fixes which of them took effect, and clears every selection. Without a
 * checkpoint of the step, the records were not settled. Only the steps records carry and the order of what one end
 * was shown count, never the order across ends.
 *
 * Players' end: a side per player in both runs; each player's side is compared with the same player's, whichever
 * player its facts name.
 * - Start rejections: equal, in order.
 * - Submission outcomes: one per tap, equal; a tap the device accepted from step C on is set aside.
 * - Submission and transmission records: in one order across both kinds, equal; the device's from step C on are set
 *   aside.
 * - Conclusion: once, equal; a device reports the conclusion it learned from the host.
 * - Views of the player's selection before step C, one to one in order: as many in both runs; the step, the
 *   opportunity and the step interval equal; the selection equal if the view's step is settled. A device's views
 *   after it learned the conclusion are set aside: it learns the conclusion late and labels its view of the
 *   conclusion with the latest step its clock reached.
 * - Handover prospects: the view holding at the end of each step before C that either run told one from, the last
 *   told from that step or earlier: its player and prospect equal if the step is settled. A prospect names the
 *   step from which it holds, so when it reached the device does not matter.
 * - Food views: one to one in order, as many in both runs, each equal; none is set aside. They depend on no
 *   selection, and the steps that change them are the same in both runs.
 *
 * Shared screen's end:
 * - Submission and transmission records: per player, in one order across both kinds, equal; the realization's from
 *   step C on are set aside if the player's device made them. The realization's shared screen shows each record a
 *   device made. Records it never showed are acceptable only as the device's last ones, cut off by the conclusion: a
 *   submission record of step C - 1 or later, as under the Timing Assumption a record arrives within the transmission
 *   window of being made, which is one step interval, and a transmission record from step C on, as it has no step left
 * to take part in; their counterparts on the reference's shared screen are set aside. Without a conclusion, none is cut
 * off. Another record never shown diverges, and one never shown before a shown one of the same device was skipped.
 * - Transmission records shown in time: the realization's shared screen shows each before the step it is scheduled
 *   to take part in (Transmission Schedule Policy); one it shows only after that step, or never shows by a scheduled
 *   step up to C, diverges.
 * - Steps: the same steps, each shown once and in order; per step and player, the activations, events and handovers
 *   concerning that player, in order. Orders ended with the round, per player, and the conclusion equal.
 * - Views at each step's checkpoint (the views after the step and every input before the next): the world (board,
 *   snakes, food with its ids, executing orders and their expected completions, step), the round view and the waiting
 *   transmissions made up to the step. Views that depend on selections (selections, their routes, handover prospects)
 *   are compared only at a settled step.
 */

/**
 * @brief The differences between the observations of two runs, and the facts set aside as declared
 */
struct Comparison {
  std::vector<std::string> divergences;
  // The realization's facts from the concluding step on, on a device or the shared screen, and the reference's
  // counterparts of the records the conclusion cut off
  std::vector<std::string> set_aside;

  bool agrees() const { return divergences.empty(); }
};

/**
 * @brief Compare a realization's observations with the reference's as declared above
 *
 * @param reference What the Domain Application reported
 * @param realization What the realization's devices and shared screen reported
 */
Comparison compare(const Observations& reference, const Observations& realization);

/**
 * @brief Whether the devices' records were settled at the realization's checkpoint of the step, as declared above
 *
 * @param step Step of the shared screen's checkpoint
 * @param realization What the realization's devices and shared screen reported
 */
bool settled(StepId step, const Observations& realization);

}  // namespace conformance
}  // namespace orbital
}  // namespace snake
