#pragma once

#include <chrono>
#include <functional>
#include <map>
#include <optional>
#include <variant>
#include <vector>

#include "domain/common/game_primitives.hpp"
#include "domain/common/players.hpp"
#include "domain/orbital/arena_authority.hpp"
#include "domain/orbital/arena_events.hpp"
#include "domain/orbital/identities.hpp"
#include "domain/orbital/order.hpp"
#include "domain/orbital/order_selection_authority.hpp"
#include "domain/orbital/round_authority.hpp"

namespace snake {
namespace orbital {
namespace game_boundary {

/**
 * Domain System Boundary of Orbital Orders - declares how the players and the shared screen interact with the game
 *
 * It does not decide which interactions a game admits (Admission Policy) or what an admitted one does (the Authorities
 * it reaches). Time passing and randomness are no interactions: they reach the game through its execution interface.
 *
 * The order of calls across the two ends, and across the players' sides, carries no meaning.
 *
 * @esa role Domain System Boundary
 */

// ============================================================================
// Domain System Boundary - players end, inbound
// ============================================================================

struct Start {
  PlayerId player;
  RoundId round;
};

struct Submit {
  PlayerId player;
  Point target;
};

// ============================================================================
// Domain System Boundary - players end and shared screen end, outbound
// ============================================================================

enum class StartRejectionReason {
  ALREADY_STARTED,
};

struct StartRejected {
  PlayerId player;
  StartRejectionReason reason;
};

struct SubmissionAccepted {
  PlayerId player;
  OrderNumber order;
  StepId submitted_at;
};

enum class SubmissionRejectionReason {
  NOT_STARTED,
  CONCLUDED,
};

struct SubmissionRejected {
  PlayerId player;
  SubmissionRejectionReason reason;
};

using SubmissionOutcome = std::variant<SubmissionAccepted, SubmissionRejected>;

/**
 * Within each list, the items that concern one player keep the order in which they happened; an item naming two
 * players, such as a bite, concerns both. Across players the order carries no meaning.
 */
struct StepReport {
  StepId step;
  std::vector<ActivationOutcome> activations;
  ArenaEvents events;
  std::vector<round_authority::HandoverGranted> handovers;
};

/**
 * The order of the waiting transmissions across players carries no meaning.
 */
struct Views {
  arena_authority::View arena;
  order_selection_authority::View selections;
  std::vector<OrderTransmitted> transmitted_waiting;
  round_authority::View game;
  std::chrono::milliseconds step_interval;
  StepId last_step;
  std::vector<StepId> transmission_schedule;
  std::map<PlayerId, StepId> expected_completions;
  std::map<PlayerId, std::vector<Direction>> selected_routes;
  std::map<PlayerId, std::vector<Direction>> transmitted_routes;
  std::map<PlayerId, round_authority::HandoverOutlook> handover_outlooks;
};

struct SelectionView {
  PlayerId player;
  std::optional<order_selection_authority::Selection> selection;
  StepId holds_since;
  StepId opportunity_of_submission;
  std::chrono::milliseconds step_interval;

  bool operator==(const SelectionView& other) const {
    return player == other.player && selection == other.selection && holds_since == other.holds_since &&
           opportunity_of_submission == other.opportunity_of_submission && step_interval == other.step_interval;
  }
};

struct HandoverOutlookView {
  PlayerId player;
  StepId holds_since{};
  round_authority::HandoverOutlook outlook{};

  bool operator==(const HandoverOutlookView& other) const {
    return player == other.player && holds_since == other.holds_since && outlook == other.outlook;
  }
};

/**
 * It names no step, because what it tells does not depend on when it is read: a food never moves and keeps its id while
 * it lies on the board.
 */
struct FoodView {
  std::map<FoodId, Point> food;

  bool operator==(const FoodView& other) const { return food == other.food; }
};

// ============================================================================
// Domain System Boundary - players end, interfaces
// ============================================================================

/**
 * Implemented by the game. An interaction the game does not admit is reported through PlayersEndOutbound.
 */
class PlayersEndInbound {
 public:
  virtual ~PlayersEndInbound() = default;

  /**
   * Throws std::invalid_argument if the starting player is no player of the game; nothing takes effect then.
   */
  virtual void start(const Start& start) = 0;

  /**
   * Throws std::invalid_argument if the submitting player is no player of the game; nothing takes effect then.
   */
  virtual void submit(const Submit& submit) = 0;
};

/**
 * Implemented by a player's side. For each interaction or execution input, the game calls these in order of occurrence:
 * a rejected start, the submission outcome, the submission record, the orders transmitted at the end of every step that
 * ran (oldest first), the conclusion, the changed views of the selection (oldest first), a changed handover outlook and
 * finally the changed food views (oldest first).
 */
class PlayersEndOutbound {
 public:
  virtual ~PlayersEndOutbound() = default;

  virtual void startRejected(const StartRejected& rejected) = 0;

  virtual void submissionOutcome(const SubmissionOutcome& outcome) = 0;

  virtual void orderSubmitted(const OrderSubmitted& submitted) = 0;

  virtual void orderTransmitted(const OrderTransmitted& transmitted) = 0;

  virtual void concluded(const round_authority::RoundConcluded& concluded) = 0;

  /**
   * Called with the start, then for each view whose selection or opportunity changed, also within the steps one input
   * runs.
   */
  virtual void selectionViewUpdated(const SelectionView& view) = 0;

  /**
   * Called with the start, then for each change.
   */
  virtual void handoverOutlookUpdated(const HandoverOutlookView& view) = 0;

  /**
   * Called with the start, then for each view whose food or ids changed, also within the steps one input runs; for
   * every player's side, also a player's without a snake.
   */
  virtual void foodViewUpdated(const FoodView& view) = 0;
};

/**
 * One side per player of the game. A fact that names a player is reported to that player's side; the conclusion and the
 * food view are reported to every side.
 */
using PlayersEndOutboundByPlayer = std::map<PlayerId, std::reference_wrapper<PlayersEndOutbound>>;

// ============================================================================
// Domain System Boundary - shared screen end
// ============================================================================

/**
 * Implemented by the shared screen. For each interaction or execution input, the game calls these in order of
 * occurrence: the submission record, every step that ran (oldest first, each followed by the orders transmitted at its
 * end), the orders that ended with the round, the conclusion, and finally the views.
 */
class SharedScreenEndOutbound {
 public:
  virtual ~SharedScreenEndOutbound() = default;

  virtual void orderSubmitted(const OrderSubmitted& submitted) = 0;

  virtual void stepReported(const StepReport& step) = 0;

  virtual void orderTransmitted(const OrderTransmitted& transmitted) = 0;

  /**
   * Called only when there were any.
   */
  virtual void ordersEndedWithRound(const ArenaEvents& events) = 0;

  virtual void concluded(const round_authority::RoundConcluded& concluded) = 0;

  /**
   * Called after every interaction and execution input once the game started.
   */
  virtual void viewsUpdated(const Views& views) = 0;
};

}  // namespace game_boundary
}  // namespace orbital
}  // namespace snake
