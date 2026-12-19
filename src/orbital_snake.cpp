// Orbital Orders in the terminal: a thin shell around the Orbital Game Domain Application.
//
// The shell uses both interfaces of the Domain Application: through the execution interface it supplies
// a seeded random engine and real time as passing game time; at the boundary it turns the players' keys
// into submissions and, as the shared screen, draws the views it receives. Every game decision stays in
// the Domain Application.

#include <algorithm>
#include <chrono>
#include <iostream>
#include <iterator>
#include <map>
#include <optional>
#include <random>
#include <streambuf>
#include <string>
#include <thread>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

#include "domain/orbital/orbital_game_domain_application.hpp"
#include "ftxui/component/component.hpp"
#include "ftxui/component/event.hpp"
#include "ftxui/component/loop.hpp"
#include "ftxui/component/screen_interactive.hpp"
#include "ftxui/dom/elements.hpp"
#include "snake/key.hpp"
#include "snake/orbital_controls.hpp"
#include "snake/orbital_frame.hpp"
#include "snake/orbital_view.hpp"

namespace {

using snake::Key;
using snake::RandomIntGeneratorFn;
using snake::SpecialKey;
namespace orbital = snake::orbital;
namespace orbital_controls = snake::orbital_controls;
namespace orbital_frame = snake::orbital_frame;
namespace orbital_view = snake::orbital_view;
namespace app = orbital::orbital_game_domain_application;
using orbital::game_boundary::FoodView;
using orbital::game_boundary::Submit;
using orbital::game_boundary::Views;

constexpr std::chrono::milliseconds FRAME_INTERVAL{50};
constexpr std::chrono::milliseconds HANDOVER_FLASH_DURATION{800};  // How long a granted handover lights up

// Drops the NUL byte FTXUI appends to every frame as a flush marker for the web. Terminals ignore it,
// but vim's :terminal prints it in the bottom right corner and scrolls the frame by a line.
class NulDroppingBuffer : public std::streambuf {
 public:
  explicit NulDroppingBuffer(std::streambuf* target) : target_{target} {}

 protected:
  int_type overflow(int_type ch) override {
    if (traits_type::eq_int_type(ch, traits_type::eof()) || traits_type::to_char_type(ch) == '\0') {
      return traits_type::not_eof(ch);
    }
    return target_->sputc(traits_type::to_char_type(ch));
  }

  std::streamsize xsputn(const char* text, std::streamsize count) override {
    const char* begin = text;
    const char* const end = text + count;
    while (begin != end) {
      const char* nul = std::find(begin, end, '\0');
      if (target_->sputn(begin, nul - begin) != nul - begin) {
        return begin - text;
      }
      begin = nul == end ? end : nul + 1;
    }
    return count;
  }

  int sync() override { return target_->pubsync(); }

 private:
  std::streambuf* target_;
};

// Routes std::cout through a NulDroppingBuffer for the lifetime of this object
class NulDroppingCout {
 public:
  NulDroppingCout() : original_{std::cout.rdbuf()}, buffer_{original_} { std::cout.rdbuf(&buffer_); }
  ~NulDroppingCout() {
    std::cout.flush();
    std::cout.rdbuf(original_);
  }
  NulDroppingCout(const NulDroppingCout&) = delete;
  NulDroppingCout& operator=(const NulDroppingCout&) = delete;
  NulDroppingCout(NulDroppingCout&&) = delete;
  NulDroppingCout& operator=(NulDroppingCout&&) = delete;

 private:
  std::streambuf* original_;
  NulDroppingBuffer buffer_;
};

// One player's side in the terminal: the player watches the shared screen, which shows every outcome in its views, so
// only the food they can name by id is kept
class TerminalPlayer : public orbital::game_boundary::PlayersEndOutbound {
 public:
  void startRejected(const orbital::game_boundary::StartRejected& /* rejected */) override {}
  void submissionOutcome(const orbital::game_boundary::SubmissionOutcome& /* outcome */) override {}
  void orderSubmitted(const orbital::OrderSubmitted& /* submitted */) override {}
  void orderTransmitted(const orbital::OrderTransmitted& /* transmitted */) override {}
  void concluded(const orbital::round_authority::RoundConcluded& /* concluded */) override {}
  void selectionViewUpdated(const orbital::game_boundary::SelectionView& /* view */) override {}
  void handoverProspectUpdated(const orbital::game_boundary::HandoverProspectView& /* view */) override {}
  void foodViewUpdated(const FoodView& view) override { food_view_ = view; }

  const FoodView& foodView() const { return food_view_; }

 private:
  FoodView food_view_;
};

// The shared screen in the terminal: it shows the game through its views and lights up granted handovers
class TerminalSharedScreen : public orbital::game_boundary::SharedScreenEndOutbound {
 public:
  void orderSubmitted(const orbital::OrderSubmitted& /* submitted */) override {}
  void stepReported(const orbital::game_boundary::StepReport& step) override {
    for (const orbital::round_authority::HandoverGranted& handover : step.handovers) {
      granted_[handover.player] = handover.bonus;
    }
  }
  void orderTransmitted(const orbital::OrderTransmitted& /* transmitted */) override {}
  void ordersEndedWithRound(const orbital::ArenaEvents& /* events */) override {}
  void concluded(const orbital::round_authority::RoundConcluded& /* concluded */) override {}
  void viewsUpdated(const Views& views) override { views_ = views; }

  // Views of the current game; the game reports them once it started
  const Views& views() const { return *views_; }

  // Handovers granted since the last call: the bonus per player
  std::map<snake::PlayerId, int> takeGrantedHandovers() { return std::exchange(granted_, {}); }

 private:
  std::optional<Views> views_;
  std::map<snake::PlayerId, int> granted_;
};

// Handovers that light up, each until its time runs out
struct HandoverFlash {
  int bonus;
  std::chrono::steady_clock::time_point until;
};

// Key of a terminal event, if the shell has a use for it
std::optional<Key> tryKey(const ftxui::Event& event) {
  if (event == ftxui::Event::ArrowUp) {
    return Key{SpecialKey::ARROW_UP};
  }
  if (event == ftxui::Event::ArrowDown) {
    return Key{SpecialKey::ARROW_DOWN};
  }
  if (event == ftxui::Event::ArrowLeft) {
    return Key{SpecialKey::ARROW_LEFT};
  }
  if (event == ftxui::Event::ArrowRight) {
    return Key{SpecialKey::ARROW_RIGHT};
  }
  if (event == ftxui::Event::Return) {
    return Key{'\n'};
  }
  if (event.is_character() && event.character().size() == 1) {
    return Key{event.character().front()};
  }
  return std::nullopt;
}

}  // namespace

int main() {
  std::mt19937 engine{std::random_device{}()};
  RandomIntGeneratorFn random_int_fn = [&engine](int min, int max) {
    return std::uniform_int_distribution<int>{min, max}(engine);
  };

  TerminalPlayer player_a;
  TerminalPlayer player_b;
  TerminalSharedScreen shared_screen;
  int round = 0;
  std::optional<app::DomainApplication> game;
  // One Domain Application plays one game, so every game starts in a fresh one
  auto start_new_game = [&] {
    game.emplace(
        orbital::game_boundary::PlayersEndOutboundByPlayer{{snake::PLAYER_A, player_a}, {snake::PLAYER_B, player_b}},
        shared_screen,
        random_int_fn);
    // The players share one keyboard and its new-game key, which starts the game as player A
    game->start(app::Start{snake::PLAYER_A, orbital::RoundId{++round}});
  };
  start_new_game();
  orbital_controls::Cursors cursors = orbital_controls::makeCursors(shared_screen.views());

  const NulDroppingCout nul_dropping_cout;  // Outlives the screen, which writes on teardown too
  auto screen = ftxui::ScreenInteractive::FullscreenAlternateScreen();
  std::map<snake::PlayerId, HandoverFlash> flashes;
  auto on_key = [&](const Key& key) {
    auto [next_cursors, intent] =
        orbital_controls::interpretKey(shared_screen.views().arena.board, std::move(cursors), key);
    cursors = std::move(next_cursors);
    if (!intent) {
      return;
    }
    if (const auto* submit = std::get_if<Submit>(&*intent)) {
      game->submit(*submit);
    } else if (std::holds_alternative<orbital_controls::NewGame>(*intent)) {
      start_new_game();
      cursors = orbital_controls::makeCursors(shared_screen.views());
      flashes.clear();  // A handover of the previous game does not light up the new one
    } else {
      screen.Exit();
    }
  };
  auto component =
      ftxui::CatchEvent(ftxui::Renderer([&] {
                          std::map<snake::PlayerId, int> flashing;
                          for (const auto& [player, flash] : flashes) {
                            flashing[player] = flash.bonus;
                          }
                          return orbital_view::draw(orbital_frame::build(shared_screen.views(), cursors, flashing));
                        }),
                        [&](const ftxui::Event& event) {
                          if (auto key = tryKey(event)) {
                            on_key(*key);
                            return true;
                          }
                          return false;
                        });

  ftxui::Loop loop{&screen, component};
  auto last = std::chrono::steady_clock::now();
  while (!loop.HasQuitted()) {
    const auto now = std::chrono::steady_clock::now();
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - last);
    last += elapsed;  // Keep the sub-millisecond remainder for the next frame
    game->elapse(app::TimeElapsed{elapsed});
    for (const auto& [player, bonus] : shared_screen.takeGrantedHandovers()) {
      flashes[player] = HandoverFlash{bonus, now + HANDOVER_FLASH_DURATION};
    }
    for (auto it = flashes.begin(); it != flashes.end();) {
      it = it->second.until <= now ? flashes.erase(it) : std::next(it);
    }

    screen.PostEvent(ftxui::Event::Custom);  // Redraw even without keys
    loop.RunOnce();                          // Handles the pending keys, then draws
    std::this_thread::sleep_for(FRAME_INTERVAL);
  }
  return 0;
}
