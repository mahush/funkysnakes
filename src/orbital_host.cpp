// Orbital Orders host: plays one game with the players' phones over the LAN.
//
// Platform code without meaning. It runs the WebSocket host for Player A and Player B, serves the phone page from a
// directory on the same port, and logs what happens: the addresses to open the page at, the phones that connect, the
// links that fail, the start and the conclusion. It logs, too, how far each phone's reading of the host game clock is
// off, as its clock probes show, and each step the host ran late; nothing the game does depends on these. It ends after
// the conclusion, or on Ctrl-C.
//
// A start before every phone connected leaves a seat idle: its link fails when the game starts, as its phone misses
// the start, and its snake moves on without orders. Nothing refuses such a start yet.
//
// Usage: orbital_host [--port <port>] [--page <directory>]

#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>

#include <array>
#include <atomic>
#include <cctype>
#include <charconv>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <map>
#include <optional>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

#include "domain/common/players.hpp"
#include "domain/orbital/game_boundary.hpp"
#include "orbital_websocket/game_clock.hpp"
#include "orbital_websocket/link_server.hpp"
#include "orbital_websocket/step_timer.hpp"
#include "orbital_websocket/websocket_host.hpp"
#include "platform/orbital/timing_assumption.hpp"

namespace {

using snake::PLAYER_A;
using snake::PLAYER_B;
using snake::PlayerId;
using snake::RandomIntGeneratorFn;
using snake::orbital::ArenaEvents;
using snake::orbital::OrderSubmitted;
using snake::orbital::OrderTransmitted;
using snake::orbital::websocket::FiringLateness;
using snake::orbital::websocket::GameClock;
using snake::orbital::websocket::ListenEndpoint;
using snake::orbital::websocket::MeasuredOffset;
using snake::orbital::websocket::WebSocketHost;
namespace game_boundary = snake::orbital::game_boundary;
namespace round_authority = snake::orbital::round_authority;

constexpr std::uint16_t DEFAULT_PORT = 8080;
// How late a step must run to be logged; later than the steps run on an idle machine, well within a step interval
constexpr std::chrono::milliseconds LOGGED_STEP_LATENESS{10};
// How often the log looks for what changed
constexpr std::chrono::milliseconds LOG_INTERVAL{100};
// Time the last messages get to reach the phones before the host closes the connections
constexpr std::chrono::seconds LAST_MESSAGES_TIME{1};

volatile std::sig_atomic_t interrupted = 0;

/**
 * @brief What the command line asks for
 */
struct Options {
  std::uint16_t port{DEFAULT_PORT};
  std::optional<std::filesystem::path> page_directory;
};

// The options of the command line; empty if it is not understood
std::optional<Options> parseOptions(int argc, char** argv) {
  Options options;
  for (int i = 1; i < argc; i += 2) {
    const std::string name = argv[i];
    if (i + 1 >= argc) {
      return std::nullopt;
    }
    const std::string value = argv[i + 1];
    if (name == "--port") {
      int port = 0;
      const char* end = value.data() + value.size();
      const std::from_chars_result parsed = std::from_chars(value.data(), end, port);
      if (parsed.ec != std::errc{} || parsed.ptr != end || port < 1 || port > 65535) {
        return std::nullopt;
      }
      options.port = static_cast<std::uint16_t>(port);
    } else if (name == "--page") {
      options.page_directory = value;
    } else {
      return std::nullopt;
    }
  }
  return options;
}

// The IPv4 addresses of this machine that other devices may reach it at: of interfaces that are up and running (with a
// link), not loopback
std::vector<std::string> lanAddresses() {
  std::vector<std::string> addresses;
  ifaddrs* interfaces = nullptr;
  if (getifaddrs(&interfaces) != 0) {
    return addresses;
  }
  for (const ifaddrs* interface = interfaces; interface != nullptr; interface = interface->ifa_next) {
    const bool reachable = interface->ifa_addr != nullptr && interface->ifa_addr->sa_family == AF_INET &&
                           (interface->ifa_flags & IFF_UP) != 0 && (interface->ifa_flags & IFF_RUNNING) != 0 &&
                           (interface->ifa_flags & IFF_LOOPBACK) == 0;
    if (reachable) {
      std::array<char, INET_ADDRSTRLEN> text{};
      const auto* address = reinterpret_cast<const sockaddr_in*>(interface->ifa_addr);
      if (inet_ntop(AF_INET, &address->sin_addr, text.data(), text.size()) != nullptr) {
        addresses.emplace_back(text.data());
      }
    }
  }
  freeifaddrs(interfaces);
  return addresses;
}

// A player's id as it goes into a URL query: every byte but the unreserved characters percent-encoded (RFC 3986)
std::string queryValueOf(const PlayerId& player) {
  constexpr const char* HEX_DIGITS = "0123456789ABCDEF";
  std::string value;
  for (const char c : player) {
    const auto byte = static_cast<unsigned char>(c);
    if (std::isalnum(byte) != 0 || c == '-' || c == '.' || c == '_' || c == '~') {
      value += c;
    } else {
      value += '%';
      value += HEX_DIGITS[byte / 16];
      value += HEX_DIGITS[byte % 16];
    }
  }
  return value;
}

// Print where the players open the page, or where their phones connect if no page is served
void printAddresses(const std::vector<PlayerId>& players, std::uint16_t port, bool page_served) {
  const std::vector<std::string> addresses = lanAddresses();
  if (addresses.empty()) {
    std::cout << "This machine has no IPv4 address on a network, so no other device reaches it" << std::endl;
    return;
  }
  if (!page_served) {
    std::cout << "No page is served (--page); phones connect at ws://<address>:" << port
              << "/link?player=<player>, at:" << std::endl;
    for (const std::string& address : addresses) {
      std::cout << "  " << address << std::endl;
    }
    return;
  }
  std::cout << "Open the page for a player at:" << std::endl;
  for (const std::string& address : addresses) {
    for (const PlayerId& player : players) {
      std::cout << "  " << player << ": http://" << address << ":" << port << "/?player=" << queryValueOf(player)
                << std::endl;
    }
  }
}

/**
 * @brief The shared screen of a host that has none to show: logs the conclusion and the banked points
 *
 * Called on the host's thread; whether the game concluded is read from any.
 */
class LoggingSharedScreen : public game_boundary::SharedScreenEndOutbound {
 public:
  void orderSubmitted(const OrderSubmitted& /* submitted */) override {}
  void stepReported(const game_boundary::StepReport& /* step */) override {}
  void orderTransmitted(const OrderTransmitted& /* transmitted */) override {}
  void ordersEndedWithRound(const ArenaEvents& /* events */) override {}
  void concluded(const round_authority::RoundConcluded& /* concluded */) override {}

  void viewsUpdated(const game_boundary::Views& views) override {
    if (!views.game.result || concluded_) {
      return;
    }
    std::cout << "The game concluded: "
              << (views.game.result->winner ? *views.game.result->winner + " won" : std::string{"a draw"});
    for (const auto& [player, score] : views.game.players) {
      std::cout << ", " << player << " banked " << score.banked;
    }
    std::cout << std::endl;
    concluded_ = true;
  }

  bool gameConcluded() const { return concluded_; }

 private:
  std::atomic<bool> concluded_{false};
};

/**
 * @brief How far a phone's reading is off, as one answer to a probe shows it
 */
std::string describe(const PlayerId& player, const MeasuredOffset& measured) {
  const double offset = measured.offset.count();
  // Half the round trip, and a millisecond for the host's whole milliseconds
  const double uncertainty = measured.round_trip.count() / 2 + 1;
  const char* direction = offset < 0 ? "behind" : "ahead";
  std::ostringstream text;
  text << std::fixed << std::setprecision(1);
  if (measured.reads_host_clock) {
    text << "The phone of " << player << " reads the host game clock " << std::abs(offset) << " ms " << direction;
  } else {
    text << "The clock of " << player << "'s phone, before it reads the host game clock, is " << std::abs(offset)
         << " ms " << (offset < 0 ? "behind it" : "ahead of it");
  }
  text << ", within " << uncertainty << " ms (round trip " << measured.round_trip.count() << " ms)";
  return text.str();
}

/**
 * @brief How late the host ran a step, and whether that keeps the Timing Assumption
 */
std::string describe(const FiringLateness& lateness) {
  namespace timing_assumption = snake::orbital::platform::timing_assumption;
  const bool keeps_timing_assumption = timing_assumption::holds(timing_assumption::Bounds{{}, {}, lateness.late_by});
  return "The host ran step " + std::to_string(lateness.step.value) + " " + std::to_string(lateness.late_by.count()) +
         " ms late" + (keeps_timing_assumption ? "" : ", beyond the Timing Assumption");
}

/**
 * @brief Logs what changed at the host since it looked last
 */
class HostLogger {
 public:
  explicit HostLogger(const WebSocketHost& host) : host_{host} {}

  void logChanges() {
    for (const PlayerId& player : host_.playersWhosePhoneConnected()) {
      if (connected_.insert(player).second) {
        std::cout << "The phone of " << player << " connected" << std::endl;
      }
    }
    if (!started_ && host_.startedAt()) {
      started_ = true;
      std::cout << "The game started" << std::endl;
    }
    for (const auto& [player, log] : host_.linkLogs()) {
      if (log.failure && failed_.insert(player).second) {
        std::cout << "The link to " << player << "'s phone failed: " << *log.failure << std::endl;
      }
    }
    const std::vector<FiringLateness> step_lateness = host_.stepLateness();
    for (; firings_looked_at_ < step_lateness.size(); ++firings_looked_at_) {
      if (step_lateness[firings_looked_at_].late_by >= LOGGED_STEP_LATENESS) {
        std::cout << describe(step_lateness[firings_looked_at_]) << std::endl;
      }
    }
    for (const auto& [player, log] : host_.clockProbeLogs()) {
      std::size_t& logged = offsets_logged_[player];
      for (; logged < log.measured_offsets.size(); ++logged) {
        std::cout << describe(player, log.measured_offsets[logged]) << std::endl;
      }
      if (log.failure && probes_ended_.insert(player).second) {
        std::cout << "The clock probes of " << player << "'s phone ended: " << *log.failure << std::endl;
      }
    }
  }

 private:
  const WebSocketHost& host_;
  std::set<PlayerId> connected_;
  bool started_{false};
  std::set<PlayerId> failed_;
  std::size_t firings_looked_at_{0};
  std::map<PlayerId, std::size_t> offsets_logged_;
  std::set<PlayerId> probes_ended_;
};

}  // namespace

int main(int argc, char** argv) {
  const std::optional<Options> options = parseOptions(argc, argv);
  if (!options) {
    std::cerr << "Usage: orbital_host [--port <port>] [--page <directory>]" << std::endl;
    return 2;
  }
  if (options->page_directory && !std::filesystem::is_regular_file(*options->page_directory / "index.html")) {
    std::cerr << "The page directory " << *options->page_directory << " holds no index.html" << std::endl;
    return 2;
  }

  std::mt19937 engine{std::random_device{}()};
  RandomIntGeneratorFn random_int_fn = [&engine](int min, int max) {
    return std::uniform_int_distribution<int>{min, max}(engine);
  };
  const std::vector<PlayerId> players{PLAYER_A, PLAYER_B};

  LoggingSharedScreen shared_screen;
  std::optional<WebSocketHost> host;
  try {
    host.emplace(shared_screen,
                 players,
                 random_int_fn,
                 GameClock{std::chrono::steady_clock::now()},
                 ListenEndpoint{"0.0.0.0", options->port},
                 options->page_directory);
  } catch (const std::exception& error) {
    std::cerr << "The host cannot accept connections on port " << options->port << ": " << error.what() << std::endl;
    return 1;
  }
  // A second Ctrl-C ends the host at once, also if ending it the orderly way hangs
  std::signal(SIGINT, [](int /* signal */) {
    interrupted = 1;
    std::signal(SIGINT, SIG_DFL);
  });

  printAddresses(players, host->port(), options->page_directory.has_value());

  HostLogger logger{*host};
  while (interrupted == 0 && !shared_screen.gameConcluded()) {
    logger.logChanges();
    std::this_thread::sleep_for(LOG_INTERVAL);
  }
  if (shared_screen.gameConcluded()) {
    std::this_thread::sleep_for(LAST_MESSAGES_TIME);
  }
  logger.logChanges();
  host->stop();
  return 0;
}
