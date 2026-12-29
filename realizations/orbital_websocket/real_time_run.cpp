#include "orbital_websocket/real_time_run.hpp"

#include <algorithm>
#include <cstddef>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>

#include "domain/orbital/pacing_policy.hpp"
#include "orbital_websocket/game_clock.hpp"
#include "orbital_websocket/real_time_wait.hpp"
#include "orbital_websocket/test_phone.hpp"
#include "orbital_websocket/websocket_host.hpp"

namespace snake {
namespace orbital {
namespace websocket {

namespace {

using conformance::Inputs;
using conformance::Observations;
using conformance::playersOfRun;
using conformance::Tap;
using std::chrono::milliseconds;
using std::chrono::steady_clock;
using PhoneByPlayer = std::map<PlayerId, std::unique_ptr<TestPhone>>;

std::vector<LinkTraffic> trafficOf(const std::map<PlayerId, LinkEndLog>& host_logs,
                                   const std::map<PlayerId, LinkEndLog>& phone_logs) {
  std::vector<LinkTraffic> links;
  for (const auto& [player, phone_log] : phone_logs) {
    const LinkEndLog& host_log = host_logs.at(player);
    links.push_back(LinkTraffic{player + " to host", phone_log.sent, host_log.received});
    links.push_back(LinkTraffic{"host to " + player, host_log.sent, phone_log.received});
  }
  return links;
}

std::map<PlayerId, LinkEndLog> linkLogsOf(const PhoneByPlayer& phones) {
  std::map<PlayerId, LinkEndLog> logs;
  for (const auto& [player, phone] : phones) {
    logs.emplace(player, phone->linkLog());
  }
  return logs;
}

std::map<PlayerId, LinkEndLog> linkLogsOf(const WebSocketHost& host) {
  std::map<PlayerId, LinkEndLog> logs;
  for (const auto& [player, log] : host.phoneLogs()) {
    logs.emplace(player, log.link);
  }
  return logs;
}

// How many messages reached an end, or were sent, over all links
std::size_t countOf(const std::map<PlayerId, LinkEndLog>& logs, std::vector<LoggedText> LinkEndLog::* texts) {
  std::size_t count = 0;
  for (const auto& [player, log] : logs) {
    count += (log.*texts).size();
  }
  return count;
}

// Whether nothing is on its way on any link. With the timers and taps over, only a message that arrives makes a
// placement send another. The arrivals are counted first: if as many were sent by the later count, none was on its way
// in between, and none will follow.
bool linksAreIdle(const WebSocketHost& host, const PhoneByPlayer& phones) {
  const std::size_t received =
      countOf(linkLogsOf(host), &LinkEndLog::received) + countOf(linkLogsOf(phones), &LinkEndLog::received);
  const std::size_t sent =
      countOf(linkLogsOf(host), &LinkEndLog::sent) + countOf(linkLogsOf(phones), &LinkEndLog::sent);
  return received == sent;
}

// The scripted players play their taps; returns the taps at the times they happened
std::vector<Tap> playTaps(const Inputs& script, const PhoneByPlayer& phones, const GameClock& clock, milliseconds t0) {
  std::vector<Tap> recorded;
  for (const Tap& tap : conformance::tapsWithinRun(script)) {
    std::this_thread::sleep_until(clock.realTimeOf(t0 + tap.at));
    const milliseconds tapped_at = clock.at(steady_clock::now());
    phones.at(tap.player)->tap(tap.target);
    recorded.push_back(Tap{tap.player, tap.target, tapped_at - t0});
  }
  return recorded;
}

// The scripted taps beside the recorded ones and the phones' readings, in the order played
std::vector<TapRecord> tapRecordsOf(const Inputs& script,
                                    const std::vector<Tap>& recorded,
                                    const PhoneByPlayer& phones,
                                    milliseconds t0) {
  const std::vector<Tap> scripted = conformance::tapsWithinRun(script);
  std::map<PlayerId, std::size_t> played;
  std::vector<TapRecord> records;
  for (std::size_t i = 0; i < recorded.size(); ++i) {
    const PlayerId& player = recorded[i].player;
    const milliseconds read_by_phone = phones.at(player)->tapTimes().at(played[player]++) - t0;
    records.push_back(TapRecord{player, scripted[i].at, recorded[i].at, read_by_phone});
  }
  return records;
}

// Which ends of the links failed, and why
std::vector<std::string> linkFailuresOf(const std::map<PlayerId, LinkEndLog>& host_logs,
                                        const std::map<PlayerId, LinkEndLog>& phone_logs) {
  std::vector<std::string> failures;
  for (const auto& [player, phone_log] : phone_logs) {
    if (const std::optional<std::string>& failure = host_logs.at(player).failure) {
      failures.push_back("the host's link to " + player + " failed: " + *failure);
    }
    if (phone_log.failure) {
      failures.push_back(player + "'s link to the host failed: " + *phone_log.failure);
    }
  }
  return failures;
}

// What the platform did, from what the host and the phones logged
RunDiagnosis makeRunDiagnosis(const WebSocketHost& host,
                              const PhoneByPlayer& phones,
                              const Inputs& script,
                              const std::vector<Tap>& recorded,
                              milliseconds t0) {
  const std::map<PlayerId, LinkEndLog> host_logs = linkLogsOf(host);
  const std::map<PlayerId, LinkEndLog> phone_logs = linkLogsOf(phones);
  RunDiagnosis diagnosis;
  diagnosis.t0 = t0;
  diagnosis.last_step = pacing_policy::stepAt(script.until);
  diagnosis.links = trafficOf(host_logs, phone_logs);
  diagnosis.link_failures = linkFailuresOf(host_logs, phone_logs);
  diagnosis.host_timer = TimerRecord{"the host's step timer", host.stepLateness()};
  for (const auto& [player, phone] : phones) {
    diagnosis.phone_timers.push_back(TimerRecord{"the opportunity timer of " + player, phone->opportunityLateness()});
  }
  diagnosis.taps = tapRecordsOf(script, recorded, phones, t0);
  return diagnosis;
}

}  // namespace

RealTimeRun playInRealTime(const Inputs& script, const Faults& faults) {
  const GameClock clock{steady_clock::now()};
  const StepId last_step = pacing_policy::stepAt(script.until);

  Observations observations = conformance::makeObservations(playersOfRun());
  const auto players_sides = conformance::makePlayersRecorders(observations, playersOfRun());
  conformance::SharedScreenRecorder shared_screen{observations.shared_screen};

  WebSocketHost host{shared_screen,
                     conformance::makeSeededRandom(script.random_seed),
                     clock,
                     ListenEndpoint{},
                     std::nullopt,
                     last_step,
                     faults.step_clock_ahead};
  PhoneByPlayer phones;
  for (const PlayerId& player : playersOfRun()) {
    phones[player] = std::make_unique<TestPhone>(
        player, *players_sides.at(player), host.port(), clock, last_step, faults.start_delay);
  }
  // The host and a phone each learn of their connection by themselves, in either order
  const bool connected = comesTrue([&host, &phones] {
    return host.freeSeats().empty() &&
           std::all_of(phones.begin(), phones.end(), [](const auto& phone) { return phone.second->connected(); });
  });
  if (!connected) {
    throw std::runtime_error{"the phones cannot connect to the host"};
  }

  phones.at(script.starter)->start(script.round);
  if (!comesTrue([&host] { return host.startedAt().has_value(); })) {
    std::string reason = "the game did not start";
    for (const std::string& failure : linkFailuresOf(linkLogsOf(host), linkLogsOf(phones))) {
      reason += "; " + failure;
    }
    throw std::runtime_error{reason};
  }
  const milliseconds t0 = *host.startedAt();
  Inputs recorded_inputs = script;
  recorded_inputs.taps = playTaps(script, phones, clock, t0);
  std::this_thread::sleep_until(clock.realTimeOf(t0 + script.until));
  comesTrue([&host, &phones] { return linksAreIdle(host, phones); });

  RunDiagnosis diagnosis = makeRunDiagnosis(host, phones, script, recorded_inputs.taps, t0);

  // The observations are read only once every thread that writes them has ended
  for (const auto& [player, phone] : phones) {
    phone->stop();
  }
  host.stop();
  return RealTimeRun{std::move(recorded_inputs), std::move(observations), std::move(diagnosis)};
}

}  // namespace websocket
}  // namespace orbital
}  // namespace snake
