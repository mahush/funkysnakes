// Orbital Orders in the terminal: a thin shell around the Orbital Game Domain Application.
//
// The shell uses both interfaces of the Domain Application: through the execution interface it supplies
// a seeded random engine and real time as passing game time; at the boundary it turns the players' keys
// into submissions and, as the shared screen, draws the views it receives. Every game decision stays in
// the Domain Application.

#include <chrono>
#include <iostream>
#include <optional>
#include <random>
#include <string>
#include <thread>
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
#include "snake/nul_dropping_cout.hpp"
#include "snake/orbital_controls.hpp"
#include "snake/orbital_frame.hpp"
#include "snake/orbital_handover_flashes.hpp"
#include "snake/orbital_view.hpp"

namespace {

using snake::Key;
using snake::RandomIntGeneratorFn;
namespace orbital = snake::orbital;
namespace orbital_controls = snake::orbital_controls;
namespace orbital_frame = snake::orbital_frame;
namespace orbital_handover_flashes = snake::orbital_handover_flashes;
namespace orbital_view = snake::orbital_view;
namespace app = orbital::orbital_game_domain_application;
using orbital::game_boundary::FoodView;
using orbital::game_boundary::Submit;
using orbital::game_boundary::Views;

constexpr std::chrono::milliseconds FRAME_INTERVAL{50};

// The keys of both players on the shared keyboard, and those of the game
orbital_view::KeyHelp makeKeyHelp() {
  return {
      {snake::PLAYER_A, "1 to 0"},
      {snake::PLAYER_B, "q to p"},
      {std::nullopt, "n new"},
      {std::nullopt, "Esc quit"},
  };
}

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
  void handoverOutlookUpdated(const orbital::game_boundary::HandoverOutlookView& /* view */) override {}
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
    granted_ = orbital_handover_flashes::collectGranted(std::move(granted_), step);
  }
  void orderTransmitted(const orbital::OrderTransmitted& /* transmitted */) override {}
  void ordersEndedWithRound(const orbital::ArenaEvents& /* events */) override {}
  void concluded(const orbital::round_authority::RoundConcluded& /* concluded */) override {}
  void viewsUpdated(const Views& views) override { views_ = views; }

  // Views of the current game; the game reports them once it started
  const Views& views() const { return *views_; }

  // Handovers granted since the last call: the bonus per player
  orbital_handover_flashes::GrantedBonuses takeGrantedHandovers() { return std::exchange(granted_, {}); }

 private:
  std::optional<Views> views_;
  orbital_handover_flashes::GrantedBonuses granted_;
};

// Key of a terminal event, if the shell has a use for it
std::optional<Key> tryKey(const ftxui::Event& event) {
  if (event == ftxui::Event::Escape) {
    return Key{snake::ESCAPE};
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

  const snake::NulDroppingCout nul_dropping_cout;  // Outlives the screen, which writes on teardown too
  auto screen = ftxui::ScreenInteractive::FullscreenAlternateScreen();
  orbital_handover_flashes::HandoverFlashes flashes;
  auto on_key = [&](const Key& key) {
    const std::optional<orbital_controls::Intent> intent = orbital_controls::interpretKey(
        {{snake::PLAYER_A, player_a.foodView()}, {snake::PLAYER_B, player_b.foodView()}}, key);
    if (!intent) {
      return;
    }
    if (const auto* submit = std::get_if<Submit>(&*intent)) {
      game->submit(*submit);
    } else if (std::holds_alternative<orbital_controls::NewGame>(*intent)) {
      start_new_game();
      flashes.clear();  // A handover of the previous game does not light up the new one
    } else {
      screen.Exit();
    }
  };
  const orbital_view::KeyHelp key_help = makeKeyHelp();
  const auto component = ftxui::CatchEvent(
      ftxui::Renderer([&] {
        return orbital_view::draw(
            orbital_frame::build(shared_screen.views(), orbital_handover_flashes::bonusesOf(flashes)), key_help);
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
    flashes = orbital_handover_flashes::dropGoneOut(
        orbital_handover_flashes::lightUp(std::move(flashes), shared_screen.takeGrantedHandovers(), now), now);

    screen.PostEvent(ftxui::Event::Custom);  // Redraw even without keys
    loop.RunOnce();                          // Handles the pending keys, then draws
    std::this_thread::sleep_for(FRAME_INTERVAL);
  }
  return 0;
}
