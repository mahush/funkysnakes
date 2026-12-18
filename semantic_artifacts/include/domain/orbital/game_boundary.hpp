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
 * Domain System Boundary of Orbital Orders
 *
 * The game's external interactions, expressed as intents and observations rather than devices or
 * messages. Every realization offers the same interactions. The boundary owns no rules: which
 * interaction a game admits in which phase is the Admission Policy's decision, and what an admitted
 * interaction does is decided by the Authorities it reaches.
 *
 * Its counterparts are the players and the shared screen that shows the game to everyone around it.
 * Each has an end: the players' end has an interface per direction, PlayersEndInbound, implemented by
 * the game, and PlayersEndOutbound, implemented by a side per player of the game
 * (PlayersEndOutboundByPlayer); the shared screen takes no part in play, so its end is outbound only,
 * SharedScreenEndOutbound, implemented by the shared screen. The order of calls across the two ends,
 * and across the players' sides, carries no meaning: a realization may report to them in another
 * order. Time passing and randomness are no interactions: no counterpart controls them, so they reach
 * the game as execution inputs from whoever runs it. What they cause, such as steps, the conclusion and
 * the views, still goes out through the outbound interfaces.
 *
 * @esa role Domain System Boundary
 */

// ============================================================================
// Domain System Boundary - players end, inbound
// ============================================================================

/**
 * @brief A player begins a new game (one round)
 */
struct Start {
  PlayerId player;
  RoundId round;
};

/**
 * @brief A player orders their snake to a board position
 */
struct Submit {
  PlayerId player;
  Point target;
};

// ============================================================================
// Domain System Boundary - players end and shared screen end, outbound
// ============================================================================

/**
 * @brief Why a start was refused
 */
enum class StartRejectionReason {
  ALREADY_STARTED  // A game has already started; a new game needs a new Domain Application
};

/**
 * @brief A player's start was refused; the game that already started is unchanged
 */
struct StartRejected {
  PlayerId player;
  StartRejectionReason reason;
};

/**
 * @brief A submission became the player's selected order
 *
 * The player and the number together identify the order.
 */
struct SubmissionAccepted {
  PlayerId player;
  OrderNumber order;
  StepId submitted_at;
};

/**
 * @brief Why a submission was refused
 */
enum class SubmissionRejectionReason {
  NOT_STARTED,  // No game has started yet
  CONCLUDED     // The game has concluded
};

/**
 * @brief A player's submission was refused
 */
struct SubmissionRejected {
  PlayerId player;
  SubmissionRejectionReason reason;
};

using SubmissionOutcome = std::variant<SubmissionAccepted, SubmissionRejected>;

/**
 * @brief What happened in one arena step
 *
 * Within each list, the items that concern one player keep the order in which they happened, e.g. an
 * interruption before a collection; an item naming two players, such as a bite, concerns both. Across
 * players the order carries no meaning: a realization may report different players' items in another order.
 */
struct StepReport {
  StepId step;
  std::vector<ActivationOutcome> activations;
  ArenaEvents events;
  std::vector<round_authority::HandoverGranted> handovers;  // Handovers the Round Authority counted with the step
};

/**
 * @brief Current views of the three Authorities, the game's steps and the orbital link condition
 *
 * An order shows in one place at a time: selected (Order Selection Authority), transmitted and waiting
 * for its step, or executing (Arena Authority's active orders). The link condition is what the
 * Transmission Schedule Policy decides: every transmission opportunity of the game. The step interval
 * and the last step are the Pacing Policy's. A combined presentation is a projection of these views; it
 * owns no meaning of its own and does not ask the Authorities or Policies itself. The order of the
 * listed transmitted orders across players carries no meaning.
 */
struct Views {
  arena_authority::View arena;
  order_selection_authority::View selections;
  std::vector<OrderTransmitted> transmitted;  // Transmitted orders that have not yet taken part in a step
  round_authority::View game;
  std::chrono::milliseconds step_interval;                        // Interval between arena steps (Pacing Policy)
  StepId last_step;                                               // Last step of the game (Pacing Policy)
  std::vector<StepId> transmission_schedule;                      // Every opportunity of the game, in step order
  std::map<PlayerId, StepId> expected_completions;                // Step each executing order is expected to complete
  std::map<PlayerId, std::vector<Direction>> selected_routes;     // Route each selected order would get now
  std::map<PlayerId, std::vector<Direction>> transmitted_routes;  // Route each transmitted order would get now
  std::map<PlayerId, round_authority::HandoverProspect> handover_prospects;  // What choosing a successor earns now
};

/**
 * @brief View of one player's selection from a step on, until a later view of the player: the selection and when the
 *        next opportunity sends a selection made then
 *
 * Each field is one owner's answer for the player. A presentation, such as a countdown to the opportunity, is a
 * projection of this view; it owns no meaning of its own and does not ask the Authorities or Policies itself.
 */
struct SelectionView {
  PlayerId player;
  std::optional<order_selection_authority::Selection> selection;  // The player's selection, if any
  StepId step;                       // Last step that ran when the view began to hold (Arena Authority)
  StepId opportunity_of_submission;  // Opportunity that sends a selection made then (Transmission Schedule Policy)
  std::chrono::milliseconds step_interval;  // Interval between arena steps (Pacing Policy)

  bool operator==(const SelectionView& other) const {
    return player == other.player && selection == other.selection && step == other.step &&
           opportunity_of_submission == other.opportunity_of_submission && step_interval == other.step_interval;
  }
};

/**
 * @brief What choosing a successor earns one player from a step on, until a later view of the player
 *
 * A presentation is a projection of this view; it owns no meaning of its own and does not ask the Round Authority
 * itself.
 */
struct HandoverProspectView {
  PlayerId player;
  StepId step;                                 // Last step that ran when the prospect began to hold (Arena Authority)
  round_authority::HandoverProspect prospect;  // What choosing a successor earns (Round Authority)

  bool operator==(const HandoverProspectView& other) const {
    return player == other.player && step == other.step && prospect == other.prospect;
  }
};

/**
 * @brief The food the players can name by id, until a later food view
 *
 * It names no step, unlike SelectionView and HandoverProspectView, because what it tells does not depend on when it
 * is read: a food never moves and keeps its id while it lies on the board. An eaten food's id rests before other
 * food takes it (Food Policy), so for a while an id a player still has in mind names no food rather than another.
 * A presentation, such as looking up a position by id, is a projection of this view; it owns no meaning of its own
 * and does not ask the Arena Authority itself.
 */
struct FoodView {
  std::map<FoodId, Point> food;  // Position of the food holding each given id (Arena Authority)

  bool operator==(const FoodView& other) const { return food == other.food; }
};

/**
 * @brief Position of the food a view knows by an id
 *
 * @param view A food view
 * @param id Any food id, also one no food holds
 * @return Position of the food holding the id in the view; nothing if no food in the view holds it
 */
std::optional<Point> positionOf(const FoodView& view, FoodId id);

// ============================================================================
// Domain System Boundary - players end, interfaces
// ============================================================================

/**
 * @brief The players' end, inbound: what the game offers the players
 *
 * Implemented by the game. Whether an interaction is admitted is the Admission Policy's answer; a
 * refused one is reported through PlayersEndOutbound like any other outcome.
 */
class PlayersEndInbound {
 public:
  virtual ~PlayersEndInbound() = default;

  /**
   * @brief Begin the game
   *
   * @param start The start interaction
   * @throws std::invalid_argument if the starting player is no player of the game; nothing takes effect
   */
  virtual void start(const Start& start) = 0;

  /**
   * @brief Submit an order
   *
   * @param submit The submission
   * @throws std::invalid_argument if the submitting player is no player of the game; nothing takes effect
   */
  virtual void submit(const Submit& submit) = 0;
};

/**
 * @brief The players' end, outbound: what a player learns from the game
 *
 * Implemented by a player's side, which learns the facts that name its player, the conclusion, the player's views and
 * the food view. For each interaction or execution input, the game calls these in order of occurrence: a refused
 * start, the submission outcome, the submission record, the orders transmitted at the end of every step that ran
 * (oldest first), the conclusion, the changed views of the selection (oldest first), a changed handover prospect and
 * finally the changed food views (oldest first). Steps, the orders that ended with the round and the views of the
 * whole game are the shared screen's.
 */
class PlayersEndOutbound {
 public:
  virtual ~PlayersEndOutbound() = default;

  /**
   * @brief The player's start was refused
   *
   * @param rejected Why
   */
  virtual void startRejected(const StartRejected& rejected) = 0;

  /**
   * @brief Outcome of a submission: selected as an order, or refused
   *
   * @param outcome The outcome
   */
  virtual void submissionOutcome(const SubmissionOutcome& outcome) = 0;

  /**
   * @brief The Order Selection Authority's submission record of an accepted submission
   *
   * @param submitted The submission record
   */
  virtual void orderSubmitted(const OrderSubmitted& submitted) = 0;

  /**
   * @brief The Order Selection Authority's transmission record of an order transmitted at an opportunity
   *
   * @param transmitted The transmission record
   */
  virtual void orderTransmitted(const OrderTransmitted& transmitted) = 0;

  /**
   * @brief The game concluded
   *
   * @param concluded Its result
   */
  virtual void concluded(const round_authority::RoundConcluded& concluded) = 0;

  /**
   * @brief The view of the player's selection, once the game started: the first with the start, then each one whose
   *        selection or opportunity changed, also within the steps one input runs
   *
   * @param view The view and the step from which it holds
   */
  virtual void selectionViewUpdated(const SelectionView& view) = 0;

  /**
   * @brief The player's handover prospect, once the game started: the first with the start, then each change
   *
   * @param view The prospect and the step from which it holds
   */
  virtual void handoverProspectUpdated(const HandoverProspectView& view) = 0;

  /**
   * @brief The food the players can name by id, once the game started: the first with the start, then each one whose
   *        food or ids changed, also within the steps one input runs
   *
   * Told to every player's side, also a player's without a snake.
   *
   * @param view The food by id
   */
  virtual void foodViewUpdated(const FoodView& view) = 0;
};

/**
 * @brief The players' end, outbound, as one side per player of the game
 *
 * A fact that names a player is reported to that player's side; the conclusion and the food view concern every
 * player and are reported to each side.
 */
using PlayersEndOutboundByPlayer = std::map<PlayerId, std::reference_wrapper<PlayersEndOutbound>>;

// ============================================================================
// Domain System Boundary - shared screen end
// ============================================================================

/**
 * @brief The shared screen's end, outbound: what the game shows to everyone around it
 *
 * Implemented by the shared screen. For each interaction or execution input, the game calls these in
 * order of occurrence: the submission record, every step that ran (oldest first, each followed by the
 * orders transmitted at its end), the orders that ended with the round, the conclusion, and finally the
 * views. Outcomes of the players' starts and submissions are the players' alone.
 */
class SharedScreenEndOutbound {
 public:
  virtual ~SharedScreenEndOutbound() = default;

  /**
   * @brief The Order Selection Authority's submission record of an accepted submission
   *
   * @param submitted The submission record
   */
  virtual void orderSubmitted(const OrderSubmitted& submitted) = 0;

  /**
   * @brief One arena step ran
   *
   * @param step What happened in it
   */
  virtual void stepReported(const StepReport& step) = 0;

  /**
   * @brief The Order Selection Authority's transmission record of an order transmitted at an opportunity
   *
   * @param transmitted The transmission record
   */
  virtual void orderTransmitted(const OrderTransmitted& transmitted) = 0;

  /**
   * @brief Executing orders ended because the game concluded; called only when there were any
   *
   * @param events Their endings
   */
  virtual void ordersEndedWithRound(const ArenaEvents& events) = 0;

  /**
   * @brief The game concluded
   *
   * @param concluded Its result
   */
  virtual void concluded(const round_authority::RoundConcluded& concluded) = 0;

  /**
   * @brief Views after an interaction or execution input, once the game started
   *
   * @param views The current views
   */
  virtual void viewsUpdated(const Views& views) = 0;
};

}  // namespace game_boundary
}  // namespace orbital
}  // namespace snake
