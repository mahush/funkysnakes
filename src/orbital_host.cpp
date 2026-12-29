// Orbital Orders host: plays one game with the players' phones over the LAN.
//
// Platform code without meaning. It runs the WebSocket host and serves the phone page from a
// directory on the same port. As the shared screen it draws the game in the terminal from the views it receives, as
// orbital_snake does: before the game the QR code of the page's address and who has joined, then the board, the uplink
// and the players' panels, and after the conclusion the final board until Esc. No key controls the game.
//
// It logs what happens to a file, whose path it shows: the phones that join, the links that fail, the start and the
// conclusion. It logs, too, how far each phone's reading of the host game clock is off, as its clock probes show, and
// each step the host ran late; nothing the game does depends on these. The WebSocket library's warnings and errors go
// there too, so that nothing writes into the drawn screen. It ends on Esc or Ctrl-C, at once on a second Ctrl-C.
//
// The views arrive on the host's own thread and are drawn on the main thread: the host hands them over and goes on, so
// drawing never delays a step.
//
// It listens only on the address of the network interface it is told, and shows only that one. Without the name of one
// it lists the interfaces and ends.
//
// Usage: orbital_host --interface <name> [--port <port>] [--page <directory>] [--log <file>]

#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>

#include <array>
#include <charconv>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <random>
#include <sstream>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#include "domain/common/players.hpp"
#include "domain/orbital/game_boundary.hpp"
#include "ftxui/component/component.hpp"
#include "ftxui/component/event.hpp"
#include "ftxui/component/loop.hpp"
#include "ftxui/component/screen_interactive.hpp"
#include "ftxui/dom/elements.hpp"
#include "orbital_websocket/game_clock.hpp"
#include "orbital_websocket/link_server.hpp"
#include "orbital_websocket/step_timer.hpp"
#include "orbital_websocket/websocket_host.hpp"
#include "platform/orbital/seat_authority.hpp"
#include "platform/orbital/timing_assumption.hpp"
#include "qrcodegen.hpp"
#include "snake/nul_dropping_cout.hpp"
#include "snake/orbital_frame.hpp"
#include "snake/orbital_handover_flashes.hpp"
#include "snake/orbital_view.hpp"

namespace {

using snake::PLAYER_A;
using snake::PLAYER_B;
using snake::PlayerId;
using snake::RandomIntGeneratorFn;
using snake::orbital::ArenaEvents;
using snake::orbital::OrderSubmitted;
using snake::orbital::OrderTransmitted;
using snake::orbital::platform::seat_authority::PhoneId;
using snake::orbital::websocket::FiringLateness;
using snake::orbital::websocket::GameClock;
using snake::orbital::websocket::ListenEndpoint;
using snake::orbital::websocket::MeasuredOffset;
using snake::orbital::websocket::PhoneLog;
using snake::orbital::websocket::WebSocketHost;
namespace game_boundary = snake::orbital::game_boundary;
namespace round_authority = snake::orbital::round_authority;
namespace orbital_frame = snake::orbital_frame;
namespace orbital_handover_flashes = snake::orbital_handover_flashes;
namespace orbital_view = snake::orbital_view;

constexpr std::uint16_t DEFAULT_PORT = 8080;
constexpr const char* DEFAULT_LOG_PATH = "orbital_host.log";
// How late a step must run to be logged; later than the steps run on an idle machine, well within a step interval
constexpr std::chrono::milliseconds LOGGED_STEP_LATENESS{10};
// How often the screen is drawn
constexpr std::chrono::milliseconds FRAME_INTERVAL{50};
// How often the log looks for what changed; each look reads on the host's thread
constexpr std::chrono::milliseconds LOG_INTERVAL{100};
// Time the last messages get to reach the phones before the host closes the connections
constexpr std::chrono::seconds LAST_MESSAGES_TIME{1};

volatile std::sig_atomic_t interrupted = 0;

// Only the host's own keys: none controls the game
orbital_view::KeyHelp makeKeyHelp() { return {{std::nullopt, "Esc quit"}}; }

/**
 * @brief What the command line asks for
 */
struct Options {
  std::string interface_name;  // Empty if none is named
  std::uint16_t port{DEFAULT_PORT};
  std::optional<std::filesystem::path> page_directory;
  std::filesystem::path log_path{DEFAULT_LOG_PATH};
};

// The options of the command line; empty if it is not understood
std::optional<Options> parseOptions(int argc, char* const* argv) {
  Options options;
  for (int i = 1; i < argc; i += 2) {
    const std::string name = argv[i];
    if (i + 1 >= argc) {
      return std::nullopt;
    }
    const std::string value = argv[i + 1];
    if (name == "--interface") {
      options.interface_name = value;
    } else if (name == "--port") {
      int port = 0;
      const char* end = value.data() + value.size();
      const std::from_chars_result parsed = std::from_chars(value.data(), end, port);
      if (parsed.ec != std::errc{} || parsed.ptr != end || port < 1 || port > 65535) {
        return std::nullopt;
      }
      options.port = static_cast<std::uint16_t>(port);
    } else if (name == "--page") {
      options.page_directory = value;
    } else if (name == "--log") {
      options.log_path = value;
    } else {
      return std::nullopt;
    }
  }
  return options;
}

/**
 * @brief An IPv4 address of this machine by the name of its network interface
 */
using AddressByInterface = std::map<std::string, std::string>;

// The interfaces that are up and running (with a link), loopback included; of several addresses of one, the first
AddressByInterface addressByInterface() {
  AddressByInterface addresses;
  ifaddrs* interfaces = nullptr;
  if (getifaddrs(&interfaces) != 0) {
    return addresses;
  }
  for (const ifaddrs* interface = interfaces; interface != nullptr; interface = interface->ifa_next) {
    const bool usable = interface->ifa_addr != nullptr && interface->ifa_addr->sa_family == AF_INET &&
                        (interface->ifa_flags & IFF_UP) != 0 && (interface->ifa_flags & IFF_RUNNING) != 0;
    if (usable) {
      std::array<char, INET_ADDRSTRLEN> text{};
      // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): the sockets API hands IPv4 addresses as sockaddr
      const auto* address = reinterpret_cast<const sockaddr_in*>(interface->ifa_addr);
      if (inet_ntop(AF_INET, &address->sin_addr, text.data(), text.size()) != nullptr) {
        addresses.emplace(interface->ifa_name, text.data());
      }
    }
  }
  freeifaddrs(interfaces);
  return addresses;
}

// The network interfaces to choose from, line by line
std::string describe(const AddressByInterface& addresses) {
  if (addresses.empty()) {
    return "This machine has no network interface with an IPv4 address\n";
  }
  std::string text = "Name the network interface to listen on with --interface:\n";
  for (const auto& [name, address] : addresses) {
    text += "  " + name + " (" + address + ")\n";
  }
  return text;
}

// The modules of a text's QR code
orbital_view::QrModules qrModulesOf(const std::string& text) {
  constexpr int MARGIN = 4;  // Light modules the QR code standard asks for on each side
  const qrcodegen::QrCode code = qrcodegen::QrCode::encodeText(text.c_str(), qrcodegen::QrCode::Ecc::LOW);
  const int size = code.getSize() + (2 * MARGIN);
  orbital_view::QrModules modules(size, std::vector<bool>(size));
  for (int row = 0; row < size; ++row) {
    for (int column = 0; column < size; ++column) {
      modules[row][column] = code.getModule(column - MARGIN, row - MARGIN);  // Light outside the code
    }
  }
  return modules;
}

// The lobby screen before anyone joined: where the players open the page, or where their phones connect if no page is
// served
orbital_view::LobbyScreen makeLobbyScreen(const std::string& address_and_port,
                                          bool page_served,
                                          const std::string& log_path) {
  orbital_view::LobbyScreen lobby_screen;
  lobby_screen.notes = {"The host logs to " + log_path};
  if (page_served) {
    const std::string page_address = "http://" + address_and_port + "/";
    lobby_screen.page_code = qrModulesOf(page_address);
    lobby_screen.address_lines = {page_address};
  } else {
    lobby_screen.address_lines = {"No page is served (--page).", "Phones connect at:", "ws://" + address_and_port};
    lobby_screen.notes.insert(lobby_screen.notes.begin(), "A phone's link is /link?player=<player>");
  }
  return lobby_screen;
}

orbital_view::LobbyScreen withSeats(orbital_view::LobbyScreen lobby_screen, std::vector<PlayerId> free_seats) {
  lobby_screen.joined = {PLAYER_A, PLAYER_B};
  for (const PlayerId& player : free_seats) {
    lobby_screen.joined.erase(player);
  }
  lobby_screen.awaited = std::move(free_seats);
  return lobby_screen;
}

/**
 * @brief The shared screen of the host: hands the views and the granted handovers over to the thread that draws them
 *
 * Called on the host's thread, taken from on any other. The host's thread copies each update of the views, before it
 * takes the lock, and goes on; that copy is the cost the hand-over adds to a step. Both sides hold the lock only to
 * move a pointer to the views and the few granted bonuses, so drawing never delays a step for longer than that.
 */
class HandingOverSharedScreen : public game_boundary::SharedScreenEndOutbound {
 public:
  /**
   * @brief What arrived since the last take
   */
  struct Arrived {
    std::shared_ptr<const game_boundary::Views> views;  // The latest views, if any arrived
    orbital_handover_flashes::GrantedBonuses granted;
  };

  void orderSubmitted(const OrderSubmitted& /* submitted */) override {}
  void stepReported(const game_boundary::StepReport& step) override {
    const std::scoped_lock lock{mutex_};
    arrived_.granted = orbital_handover_flashes::collectGranted(std::move(arrived_.granted), step);
  }
  void orderTransmitted(const OrderTransmitted& /* transmitted */) override {}
  void ordersEndedWithRound(const ArenaEvents& /* events */) override {}
  void concluded(const round_authority::RoundConcluded& /* concluded */) override {}
  void viewsUpdated(const game_boundary::Views& views) override {
    auto latest = std::make_shared<const game_boundary::Views>(views);
    const std::scoped_lock lock{mutex_};
    arrived_.views = std::move(latest);
  }

  // What arrived since the last call
  Arrived takeArrived() {
    const std::scoped_lock lock{mutex_};
    return std::exchange(arrived_, {});
  }

 private:
  std::mutex mutex_;
  Arrived arrived_;
};

/**
 * @brief How a concluded game ended: the winner and the banked points
 */
std::string describeConclusion(const game_boundary::Views& views) {
  std::string text = "The game concluded: " +
                     (views.game.result->winner ? *views.game.result->winner + " won" : std::string{"a draw"});
  for (const auto& [player, score] : views.game.players) {
    text += ", " + player + " banked " + std::to_string(score.banked);
  }
  return text;
}

/**
 * @brief How far a phone's reading is off, as one answer to a probe shows it
 */
std::string describe(const PlayerId& player, const MeasuredOffset& measured) {
  const double offset = measured.offset.count();
  // Half the round trip, and a millisecond for the host's whole milliseconds
  const double uncertainty = (measured.round_trip.count() / 2) + 1;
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
 * @brief The host's log file: takes whole lines from any thread
 */
class LogFile {
 public:
  explicit LogFile(const std::filesystem::path& path) : file_{path} {}

  bool isOpen() const { return file_.is_open(); }

  void writeLine(const std::string& line) {
    const std::scoped_lock lock{mutex_};
    file_ << line << '\n' << std::flush;
  }

 private:
  std::mutex mutex_;
  std::ofstream file_;
};

/**
 * @brief Logs what changed at the host since it looked last
 */
class HostLogger {
 public:
  HostLogger(const WebSocketHost& host, LogFile& log) : host_{host}, log_{log} {}

  void logChanges() {
    const std::map<PlayerId, PhoneLog> phone_logs = host_.phoneLogs();
    for (const auto& [player, log] : phone_logs) {
      const auto logged = logged_.find(player);
      if (logged == logged_.end() || logged->second.phone != log.phone) {
        logged_.insert_or_assign(player, LoggedOfPhone{log.phone});
        log_.writeLine("The phone of " + player + " joined");
      }
    }
    if (!started_ && host_.startedAt()) {
      started_ = true;
      log_.writeLine("The game started");
    }
    const std::vector<FiringLateness> step_lateness = host_.stepLateness();
    for (; firings_looked_at_ < step_lateness.size(); ++firings_looked_at_) {
      if (step_lateness[firings_looked_at_].late_by >= LOGGED_STEP_LATENESS) {
        log_.writeLine(describe(step_lateness[firings_looked_at_]));
      }
    }
    for (const auto& [player, log] : phone_logs) {
      LoggedOfPhone& logged = logged_.at(player);
      if (log.link.failure && !logged.link_failure) {
        logged.link_failure = true;
        log_.writeLine("The link to " + player + "'s phone failed: " + *log.link.failure);
      }
      for (; logged.offsets < log.clock_probes.measured_offsets.size(); ++logged.offsets) {
        log_.writeLine(describe(player, log.clock_probes.measured_offsets[logged.offsets]));
      }
      if (log.clock_probes.failure && !logged.probes_end) {
        logged.probes_end = true;
        log_.writeLine("The clock probes of " + player + "'s phone ended: " + *log.clock_probes.failure);
      }
    }
  }

  void logConclusion(const game_boundary::Views& views) { log_.writeLine(describeConclusion(views)); }

 private:
  // What it logged of one phone
  struct LoggedOfPhone {
    PhoneId phone;
    bool link_failure{false};
    std::size_t offsets{0};
    bool probes_end{false};
  };

  const WebSocketHost& host_;
  LogFile& log_;
  bool started_{false};
  std::size_t firings_looked_at_{0};
  std::map<PlayerId, LoggedOfPhone> logged_;
};

}  // namespace

// NOLINTNEXTLINE(misc-const-correctness): the standard fixes the signature of main
int main(int argc, char** argv) {
  const std::optional<Options> options = parseOptions(argc, argv);
  if (!options) {
    std::cerr << "Usage: orbital_host --interface <name> [--port <port>] [--page <directory>] [--log <file>]\n";
    return 2;
  }
  const AddressByInterface addresses = addressByInterface();
  const auto address = addresses.find(options->interface_name);
  if (address == addresses.end()) {
    std::cerr << describe(addresses);
    return 2;
  }
  if (options->page_directory && !std::filesystem::is_regular_file(*options->page_directory / "index.html")) {
    std::cerr << "The page directory " << *options->page_directory << " holds no index.html\n";
    return 2;
  }
  LogFile log{options->log_path};
  if (!log.isOpen()) {
    std::cerr << "The log file " << options->log_path << " cannot be written\n";
    return 2;
  }
  const std::string log_path = std::filesystem::absolute(options->log_path).string();

  snake::orbital::websocket::routeLibraryLog([&log](const std::string& line) { log.writeLine(line); });

  std::mt19937 engine{std::random_device{}()};
  RandomIntGeneratorFn random_int_fn = [&engine](int min, int max) {
    return std::uniform_int_distribution<int>{min, max}(engine);
  };

  HandingOverSharedScreen shared_screen;
  std::optional<WebSocketHost> host;
  try {
    host.emplace(shared_screen,
                 random_int_fn,
                 GameClock{std::chrono::steady_clock::now()},
                 ListenEndpoint{address->second, options->port},
                 options->page_directory);
  } catch (const std::exception& error) {
    std::cerr << "The host cannot accept connections at " << address->second << ":" << options->port << ": "
              << error.what() << '\n';
    return 1;
  }
  // A second Ctrl-C ends the host at once, also if ending it the orderly way hangs. The screen takes the first one
  // while it runs and raises it again here once it closed.
  static_cast<void>(std::signal(SIGINT, [](int /* signal */) {
    interrupted = 1;
    static_cast<void>(std::signal(SIGINT, SIG_DFL));
  }));

  const orbital_view::LobbyScreen lobby_screen = makeLobbyScreen(
      address->second + ":" + std::to_string(host->port()), options->page_directory.has_value(), log_path);

  HostLogger logger{*host, log};
  std::shared_ptr<const game_boundary::Views> views;
  orbital_handover_flashes::HandoverFlashes flashes;
  std::optional<std::chrono::steady_clock::time_point> concluded_at;
  std::chrono::steady_clock::time_point next_log_at = std::chrono::steady_clock::now();
  const orbital_view::KeyHelp key_help = makeKeyHelp();
  {
    const snake::NulDroppingCout nul_dropping_cout;  // Outlives the screen, which writes on teardown too
    auto screen = ftxui::ScreenInteractive::FullscreenAlternateScreen();
    const auto component =
        ftxui::CatchEvent(ftxui::Renderer([&] {
                            if (!views) {
                              return orbital_view::draw(withSeats(lobby_screen, host->freeSeats()), key_help);
                            }
                            return orbital_view::draw(
                                orbital_frame::build(*views, orbital_handover_flashes::bonusesOf(flashes)), key_help);
                          }),
                          [&](const ftxui::Event& event) {
                            if (event == ftxui::Event::Escape) {
                              screen.Exit();
                              return true;
                            }
                            return false;
                          });

    ftxui::Loop loop{&screen, component};
    while (interrupted == 0 && !loop.HasQuitted()) {
      const auto now = std::chrono::steady_clock::now();
      if (now >= next_log_at) {
        logger.logChanges();
        next_log_at = now + LOG_INTERVAL;
      }
      HandingOverSharedScreen::Arrived arrived = shared_screen.takeArrived();
      if (arrived.views) {
        views = std::move(arrived.views);
      }
      flashes = orbital_handover_flashes::dropGoneOut(
          orbital_handover_flashes::lightUp(std::move(flashes), arrived.granted, now), now);
      if (views && views->game.result && !concluded_at) {
        concluded_at = now;
        logger.logConclusion(*views);
      }

      screen.PostEvent(ftxui::Event::Custom);  // Redraw even without keys
      loop.RunOnce();                          // Handles the pending keys, then draws
      std::this_thread::sleep_for(FRAME_INTERVAL);
    }
  }

  if (concluded_at) {
    std::this_thread::sleep_until(*concluded_at + LAST_MESSAGES_TIME);
  }
  logger.logChanges();
  host->stop();
  std::cout << "The host logged to " << log_path << '\n';
  return 0;
}
