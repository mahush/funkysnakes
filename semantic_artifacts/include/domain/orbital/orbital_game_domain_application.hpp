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

using game_boundary::Start;
using game_boundary::Submit;

using game_execution_interface::ExecutionInterface;
using game_execution_interface::TimeElapsed;

/**
 * Orbital Game Domain Application - the reference for Orbital Orders: runs its Authorities and Policies in one process
 *
 * It makes no gameplay decision; it connects the owners and reports what they establish.
 *
 * @esa role Domain Application
 */

// ============================================================================
// Domain Application
// ============================================================================

struct VirtualClock {
  std::chrono::milliseconds now{0};
  std::chrono::milliseconds next_step{pacing_policy::STEP_INTERVAL};
};

struct State {
  std::optional<arena_authority::State> arena;
  std::optional<order_selection_authority::State> selections;
  std::vector<OrderTransmitted> transmitted_waiting;
  std::optional<round_authority::State> game;
  VirtualClock clock;
};

/**
 * Every call reports what it caused before it returns, first to the players' sides and then to the shared screen. A
 * call made from within an outbound callback takes effect once the current report is complete.
 *
 * If a callback throws, the exception propagates: the input being reported has taken effect, the rest of its report and
 * the calls still waiting are dropped, and later calls are taken as usual. A call that is refused throws at the call,
 * also from within a callback. If an owner throws while an input takes effect, the input takes no effect and nothing of
 * it is reported.
 */
class DomainApplication : public game_boundary::PlayersEndInbound, public ExecutionInterface {
 public:
  /**
   * The players with a side are exactly the players of the Board Setup Policy's start layout. The sides and the shared
   * screen must outlive the Domain Application.
   */
  DomainApplication(game_boundary::PlayersEndOutboundByPlayer players,
                    game_boundary::SharedScreenEndOutbound& shared_screen,
                    RandomIntGeneratorFn random_int_fn);

  ~DomainApplication() override = default;
  DomainApplication(const DomainApplication&) = delete;
  DomainApplication& operator=(const DomainApplication&) = delete;
  DomainApplication(DomainApplication&&) = delete;
  DomainApplication& operator=(DomainApplication&&) = delete;

  void start(const Start& start) override;

  void submit(const Submit& submit) override;

  void elapse(const TimeElapsed& elapsed) override;

 private:
  friend struct TestAccess;

  struct StartWithSetup {
    PlayerId player;
    arena_authority::RoundSetup setup;
  };

  using Input = std::variant<Start, Submit, TimeElapsed, StartWithSetup>;

  void take(Input input);

  void requireSidesOfExactlyPlayersOf(const StartLayout& layout) const;

  void requireSideOf(const PlayerId& player) const;

  void reportChangedSelectionViews(const std::vector<game_boundary::SelectionView>& views);

  void reportChangedOutlooks(const std::vector<game_boundary::HandoverOutlookView>& views);

  void reportChangedFoodViews(const std::vector<game_boundary::FoodView>& views);

  const game_boundary::PlayersEndOutboundByPlayer players_;
  game_boundary::SharedScreenEndOutbound& shared_screen_;
  State state_;
  std::deque<Input> waiting_;
  bool reporting_{false};
  std::map<PlayerId, game_boundary::SelectionView> reported_selection_views_;
  std::map<PlayerId, round_authority::HandoverOutlook> reported_outlooks_;
  std::map<PlayerId, game_boundary::FoodView> reported_food_views_;
};

}  // namespace orbital_game_domain_application
}  // namespace orbital
}  // namespace snake
