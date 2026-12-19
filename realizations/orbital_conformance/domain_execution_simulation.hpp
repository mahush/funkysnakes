#pragma once

#include "orbital_conformance/observations.hpp"
#include "orbital_conformance/run_inputs.hpp"

namespace snake {
namespace orbital {
namespace conformance {

/**
 * Domain execution simulation: what runs the Domain Application, simulated in one process. It plays a run's inputs
 * through the Domain Application and supplies its execution interface: time passing, on one logical clock, and the
 * randomness, drawn from the run's seed
 *
 * Platform code: test tooling that decides nothing of the product. Unlike a realization's platform it has no
 * placements, no links and no timing to vary: the Domain Application has one clock and takes the interactions in the
 * order of the calls.
 */

/**
 * @brief Play the inputs through the Domain Application in simulated time
 *
 * Time passes up to each tap and each step's time in turn, so every step has its checkpoint; a tap at a step's time
 * comes after the step.
 */
Observations simulateDomainExecution(const Inputs& inputs);

}  // namespace conformance
}  // namespace orbital
}  // namespace snake
