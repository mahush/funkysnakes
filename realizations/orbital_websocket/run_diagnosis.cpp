#include "orbital_websocket/run_diagnosis.hpp"

#include <algorithm>
#include <cstddef>

#include "domain/orbital/pacing_policy.hpp"
#include "platform/orbital/link_delivery_guarantee.hpp"
#include "platform/orbital/timing_assumption.hpp"

namespace snake {
namespace orbital {
namespace websocket {

namespace {

using std::chrono::milliseconds;
namespace link_delivery_guarantee = platform::link_delivery_guarantee;
namespace timing_assumption = platform::timing_assumption;

std::string describe(milliseconds time) { return std::to_string(time.count()) + " ms"; }

// For each received text, its position in the order sent: that of the first equal text not received before. A text that
// was not sent gets the position after the last, which no delivery may have.
std::vector<std::size_t> deliveredPositions(const LinkTraffic& link) {
  std::vector<bool> matched(link.sent.size(), false);
  std::vector<std::size_t> positions;
  for (const LoggedText& received : link.received) {
    std::size_t position = 0;
    while (position < link.sent.size() && (matched[position] || link.sent[position].text != received.text)) {
      ++position;
    }
    if (position < link.sent.size()) {
      matched[position] = true;
    }
    positions.push_back(position);
  }
  return positions;
}

// How much of what the Timing Assumption allows something took, a timer's lateness or a message's delay, and the line
// that says what it was, when it was due and when it came
struct Margin {
  milliseconds used{0};
  std::string description;
};

Margin larger(const Margin& one, const Margin& other) { return one.used < other.used ? other : one; }

Margin latestFiringOf(const TimerRecord& timer) {
  Margin latest;
  for (const FiringLateness& firing : timer.firings) {
    const milliseconds due = pacing_policy::timeOfStep(firing.step);
    latest = larger(latest,
                    Margin{
                        firing.late_by,
                        timer.name + " fired for step " + std::to_string(firing.step.value) + " at " +
                            describe(due + firing.late_by) + ", due at " + describe(due),
                    });
  }
  return latest;
}

Margin latestPhoneFiring(const RunDiagnosis& diagnosis) {
  Margin latest;
  for (const TimerRecord& timer : diagnosis.phone_timers) {
    latest = larger(latest, latestFiringOf(timer));
  }
  return latest;
}

// The message that was on its way for longest; allowed_delay is what its line gives as due
Margin slowestMessage(const RunDiagnosis& diagnosis, milliseconds allowed_delay) {
  Margin slowest;
  for (const LinkTraffic& link : diagnosis.links) {
    for (std::size_t i = 0; i < std::min(link.sent.size(), link.received.size()); ++i) {
      const milliseconds sent = link.sent[i].at - diagnosis.t0;
      const milliseconds received = link.received[i].at - diagnosis.t0;
      slowest =
          larger(slowest,
                 Margin{
                     received - sent,
                     link.name + ": sent at " + describe(sent) + ", due before " + describe(sent + allowed_delay) +
                         ", received at " + describe(received) + ": " + link.sent[i].text,
                 });
    }
  }
  return slowest;
}

// Whether the timer fired for the run's last step or a firing stood for it
bool firedForLastStep(const TimerRecord& timer, StepId last_step) {
  return !timer.firings.empty() && !(pacing_policy::stepAt(pacing_policy::timeOfStep(timer.firings.back().step) +
                                                           timer.firings.back().late_by) < last_step);
}

}  // namespace

std::vector<std::string> deliveryViolations(const RunDiagnosis& diagnosis) {
  std::vector<std::string> violations = diagnosis.link_failures;
  for (const LinkTraffic& link : diagnosis.links) {
    const std::vector<std::size_t> positions = deliveredPositions(link);
    if (!link_delivery_guarantee::isKept(link.sent.size(), positions)) {
      std::size_t kept = 0;
      while (positions[kept] == kept && kept < link.sent.size()) {
        ++kept;
      }
      violations.push_back(link.name + ": broke the Link Delivery Guarantee, message " + std::to_string(kept + 1) +
                           " received is not message " + std::to_string(kept + 1) +
                           " sent: " + link.received[kept].text);
    } else if (positions.size() < link.sent.size()) {
      violations.push_back(link.name + ": " + std::to_string(link.sent.size() - positions.size()) +
                           " messages never arrived, the first: " + link.sent[positions.size()].text);
    }
  }
  return violations;
}

std::vector<std::string> timingViolations(const RunDiagnosis& diagnosis) {
  std::vector<std::string> violations;

  const Margin host_firing = latestFiringOf(diagnosis.host_timer);
  const Margin phone_firing = latestPhoneFiring(diagnosis);
  const Margin message = slowestMessage(diagnosis, timing_assumption::shortestTransmissionWindow() - phone_firing.used);
  const milliseconds none{0};
  if (!timing_assumption::holds(timing_assumption::Bounds{none, none, host_firing.used})) {
    violations.push_back("broke the Timing Assumption: " + host_firing.description);
  }
  if (!timing_assumption::holds(timing_assumption::Bounds{phone_firing.used, message.used, none})) {
    // The two share one limit, so either may be the cause
    violations.push_back("broke the Timing Assumption: " + message.description);
    if (phone_firing.used > none) {
      violations.push_back("with it, as both share one limit: " + phone_firing.description);
    }
  }

  std::vector<TimerRecord> timers = diagnosis.phone_timers;
  timers.push_back(diagnosis.host_timer);
  for (const TimerRecord& timer : timers) {
    if (!firedForLastStep(timer, diagnosis.last_step)) {
      violations.push_back(timer.name + " never fired for the last step " + std::to_string(diagnosis.last_step.value) +
                           ", due at " + describe(pacing_policy::timeOfStep(diagnosis.last_step)));
    }
  }

  for (const TapRecord& tap : diagnosis.taps) {
    const StepId step = pacing_policy::stepAt(tap.scripted);
    if (!(pacing_policy::stepAt(tap.tapped) == step) || !(pacing_policy::stepAt(tap.read_by_phone) == step)) {
      violations.push_back("a tap of " + tap.player + " due at " + describe(tap.scripted) + " came at " +
                           describe(tap.tapped) + " and reached the phone at " + describe(tap.read_by_phone) +
                           ", not all in step " + std::to_string(step.value));
    }
  }
  return violations;
}

std::string describeMargins(const RunDiagnosis& diagnosis) {
  return "latest step " + describe(latestFiringOf(diagnosis.host_timer).used) + " of less than " +
         describe(pacing_policy::STEP_INTERVAL) + "; latest opportunity " +
         describe(latestPhoneFiring(diagnosis).used) + " and slowest message " +
         describe(slowestMessage(diagnosis, milliseconds{0}).used) + ", together of less than " +
         describe(timing_assumption::shortestTransmissionWindow());
}

}  // namespace websocket
}  // namespace orbital
}  // namespace snake
