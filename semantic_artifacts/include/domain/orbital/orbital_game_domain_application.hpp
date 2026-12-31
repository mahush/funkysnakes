#pragma once

#include <chrono>
#include <deque>
#include <map>
#include <optional>
#include <stdexcept>
#include <utility>
#include <variant>

#include "domain/common/random_source.hpp"
#include "domain/orbital/arena_authority.hpp"
#include "domain/orbital/game_boundary.hpp"
#include "domain/orbital/game_execution_interface.hpp"
#include "domain/orbital/order_selection_authority.hpp"
#include "domain/orbital/pacing_policy.hpp"
#include "domain/orbital/round_authority.hpp"

namespace snake {
namespace orbital {
namespace orbital_game_domain_application {

// The players' interactions, from the Domain System Boundary
using game_boundary::Start;
using game_boundary::Submit;

// What whoever runs the game supplies, from the game's execution interface
using game_execution_interface::ExecutionInterface;
using game_execution_interface::TimeElapsed;

/**
 * Orbital Game Domain Application - canonical single-process realization of Orbital Orders
 *
 * Composes the Arena, Order Selection and Round Authorities and their Policies without actors, timers,
 * networking or rendering. The owners hold all of the game's meaning and stay pure; the Domain
 * Application keeps the game's state, routes interactions and Authority outputs mechanically through
 * pure composition, and makes no gameplay decision of its own. Its only effects are calls of the
 * outbound interfaces, which its caller supplies, so a run stays deterministic.
 *
 * It has two interfaces. The Domain System Boundary carries the interactions with the players and the
 * shared screen: it implements game_boundary::PlayersEndInbound and reports through
 * game_boundary::PlayersEndOutbound and game_boundary::SharedScreenEndOutbound. The
 * ExecutionInterface carries what no counterpart controls and whoever runs the Domain Application
 * supplies: randomness, given at construction, and time passing. A test simulates both; a front end
 * measures real time and seeds an engine. A third execution input is implicit: interactions take
 * effect one at a time, in the order of the calls, so the caller fixes their delivery order.
 * Observations caused by execution inputs, such as step reports, the conclusion and the views, still
 * go out through the boundary.
 *
 * Starting in a hand-picked world is neither an interaction nor an execution input; it is the test
 * setup seam TestAccess (orbital_game_domain_application_test_access.hpp), outside both interfaces.
 *
 * One Domain Application plays one game. Which interaction it admits in which phase of the game (not
 * started, running, concluded) is the Admission Policy's answer, which it passes on as the outcome.
 *
 * One logical clock drives the round; steps fall due at the Pacing Policy's step interval. A
 * submission is selected (Order Selection Authority) in the step the clock is in (Pacing Policy). Each step that
 * falls due runs:
 *   transmitted orders that take part in the step (Transmission Schedule Policy) → step (Arena Authority)
 *   → score, advance handover chains and check end (Round Authority)
 *   → if concluded: end execution (Arena Authority) → cancel the selections (Order Selection Authority)
 *   → otherwise, at an opportunity of the Transmission Schedule Policy: transmit the selections
 *     (Order Selection Authority) → learn the transmissions (Round Authority)
 * So a transmitted order is tried at the step after its transmission, before that step's movement, and
 * the Arena Authority decides its outcome in that step. No transmitted order is left at the conclusion.
 * Which step a submission belongs to is the Pacing Policy's answer for the clock's time (see pacing_policy::stepAt).
 *
 * @esa role Domain Application
 */

// ============================================================================
// Domain Application
// ============================================================================

/**
 * @brief Virtual clock of the round
 *
 * Mechanics only: it accumulates elapsed game time and reports when steps fall due.
 */
struct VirtualClock {
  std::chrono::milliseconds now{0};
  std::chrono::milliseconds next_step{pacing_policy::STEP_INTERVAL};
};

/**
 * @brief State of the Domain Application
 */
struct State {
  std::optional<arena_authority::State> arena;  // Empty until a game started
  std::optional<order_selection_authority::State> selections;
  std::vector<OrderTransmitted> transmitted_waiting;  // Transmitted orders that have not yet taken part in a step
  std::optional<round_authority::State> game;
  VirtualClock clock;
};

/**
 * @brief The Orbital Orders game in one process, before any game has started
 *
 * Every call reports what it caused to the outbound interfaces before it returns, in order of
 * occurrence at each, first to the players' sides and then to the shared screen. A call made while the game is
 * reporting, from within an outbound callback, is the next interaction: it takes effect once the
 * current report is complete, so a report never mixes two interactions and the last views reported are
 * always the current ones. If a callback throws, the exception propagates: the input being reported has
 * taken effect, the rest of its report and the calls still waiting are dropped, and later calls are
 * taken as usual. A call that is refused, such as one of a player without a side, throws at the call,
 * also from within a callback, where it ends the report under way like any exception of the callback.
 * If an owner throws while an input takes effect, such as a random source that fails, that input takes
 * no effect and nothing of it is reported.
 */
class DomainApplication : public game_boundary::PlayersEndInbound, public ExecutionInterface {
 public:
  /**
   * @param players Each player's side: one for every player of the Board Setup Policy's start layout and none for
   *                anyone else, so the players with a side are the players of the game; the sides
   *                must outlive the Domain Application
   * @param shared_screen The shared screen; must outlive the Domain Application
   * @param random_int_fn Random number source the owners draw from
   * @throws std::invalid_argument if the players with a side are not exactly the players of the start layout, or the
   *         random number source is empty
   */
  DomainApplication(game_boundary::PlayersEndOutboundByPlayer players,
                    game_boundary::SharedScreenEndOutbound& shared_screen,
                    RandomIntGeneratorFn random_int_fn);

  // One game reporting to its players' sides and one shared screen: neither copied nor moved
  ~DomainApplication() override = default;
  DomainApplication(const DomainApplication&) = delete;
  DomainApplication& operator=(const DomainApplication&) = delete;
  DomainApplication(DomainApplication&&) = delete;
  DomainApplication& operator=(DomainApplication&&) = delete;

  /**
   * @brief Begin the game with the start layout of the Board Setup Policy
   *
   * Admitted as the Admission Policy decides: only before a game has started. A rejected start
   * leaves the game unchanged: the starting player's side learns it as StartRejected, and the shared
   * screen shows the views of the game that already started.
   *
   * @throws std::invalid_argument if the starting player has no side; nothing takes effect
   */
  void start(const Start& start) override;

  /**
   * @brief Submit an order
   *
   * Admitted as the Admission Policy decides: only while the game is running; otherwise it is
   * rejected with the Policy's reason and the game is unchanged.
   *
   * @throws std::invalid_argument if the submitting player has no side; nothing takes effect
   */
  void submit(const Submit& submit) override;

  /**
   * @brief Let game time pass: run every arena step that falls due
   *
   * Carries out the Round Authority's conclusion (see round_authority::RoundConcluded): the clock stops
   * at the step that concluded the game, and time passing afterwards changes nothing. Before a game
   * has started there is no game time: nothing changes and nothing is reported. A negative elapsed
   * time is refused before anything changes.
   */
  void elapse(const TimeElapsed& elapsed) override;

 private:
  // Test setup seam: starts the game in a hand-picked world
  friend struct TestAccess;

  // A player's start through the test setup seam, in a given world
  struct StartWithSetup {
    PlayerId player;
    arena_authority::RoundSetup setup;
  };

  // An interaction, an execution input or a start through the test setup seam, waiting to take effect
  using Input = std::variant<Start, Submit, TimeElapsed, StartWithSetup>;

  // Let the input take effect and report it, after every earlier input has been reported
  void take(Input input);

  // Refuse a layout whose players are not exactly the players with a side
  void requireSidesOfExactlyPlayersOf(const StartLayout& layout) const;

  // Refuse a call from a player who has no side, and so is no player of the game
  void requireSideOf(const PlayerId& player) const;

  // Report each view of a selection whose selection or opportunity differs from the one last reported to its player
  void reportChangedSelectionViews(const std::vector<game_boundary::SelectionView>& views);

  // Report each outlook that differs from the one last reported to its player
  void reportChangedOutlooks(const std::vector<game_boundary::HandoverOutlookView>& views);

  // Report each food view that differs from the one last reported to a player, to every player, oldest first
  void reportChangedFoodViews(const std::vector<game_boundary::FoodView>& views);

  const game_boundary::PlayersEndOutboundByPlayer players_;
  game_boundary::SharedScreenEndOutbound& shared_screen_;
  State state_;
  std::deque<Input> waiting_;  // Inputs that arrived during a report, oldest first
  bool reporting_{false};      // Whether inputs are being taken and reported
  // View of the selection last reported to each player; a report that failed leaves it as it was, so the next input
  // reports again
  std::map<PlayerId, game_boundary::SelectionView> reported_selection_views_;
  // Outlook last reported to each player; a report that failed leaves it as it was, so the next input reports again
  std::map<PlayerId, round_authority::HandoverOutlook> reported_outlooks_;
  // Food view last reported to each player; a report that failed leaves it as it was, so the next input reports again
  std::map<PlayerId, game_boundary::FoodView> reported_food_views_;
};

}  // namespace orbital_game_domain_application
}  // namespace orbital
}  // namespace snake
