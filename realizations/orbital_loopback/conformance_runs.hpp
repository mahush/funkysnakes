#pragma once

#include <cstddef>
#include <functional>
#include <utility>

#include "orbital_conformance/domain_execution_simulation.hpp"
#include "orbital_conformance/observations.hpp"
#include "orbital_conformance/run_inputs.hpp"
#include "orbital_loopback/loopback_platform_simulation.hpp"

namespace snake {
namespace orbital {
namespace loopback {

/**
 * Conformance runs of the loopback realization: play a run's inputs in the Platform Application over the loopback
 * platform simulation and in the Domain Application over the domain execution simulation, so the observations of both
 * runs can be compared
 *
 * Platform code: test tooling that plays inputs and decides nothing of the product.
 */

/**
 * @brief Play the inputs in the Domain Application over the domain execution simulation (simulateDomainExecution)
 */
conformance::Observations playInDomainApplication(const conformance::Inputs& inputs);

/**
 * @brief Play the inputs in the Platform Application over the loopback platform simulation, with the timing varied as
 *        given and the ties drawn from its variation seed (simulateLoopbackPlatform)
 */
conformance::Observations playInPlatformApplication(const conformance::Inputs& inputs, const Timing& timing);

/**
 * @brief Play the inputs as playInPlatformApplication does, and also keep what the platform did beside what its ends
 *        showed
 */
std::pair<conformance::Observations, PlatformDiagnosis> playInPlatformApplicationWithDiagnosis(
    const conformance::Inputs& inputs, const Timing& timing);

/**
 * @brief Play the inputs in the Platform Application over the loopback platform simulation once for every way of
 *        breaking the ties among events due at the same time, at most max_runs times
 *
 * Each run follows the tie-breaks of the one before up to its last tie that has an untried candidate, takes that
 * candidate, and the first candidate for every tie after it, until no tie has an untried candidate. Meant for inputs
 * over a short time. The timing must not vary: lateness and delays are drawn in the order of the events, so under
 * another order of ties later events would get other timing and meet other ties than the picks were made for. The
 * seeded tie-breaks of the timing are not used.
 *
 * @param on_run_fn Called with each run's observations as soon as the run ends; none of them is kept, as there may be
 *                  up to max_runs runs
 * @return Whether every order was played within max_runs
 * @throws std::invalid_argument if the timing has lateness, a range of link delays or a delay hook
 */
bool playInPlatformApplicationInEveryOrder(const conformance::Inputs& inputs,
                                           const Timing& timing,
                                           std::size_t max_runs,
                                           const std::function<void(const conformance::Observations&)>& on_run_fn);

}  // namespace loopback
}  // namespace orbital
}  // namespace snake
