#pragma once

#include <chrono>
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <variant>
#include <vector>

#include "domain/common/players.hpp"
#include "domain/common/random_source.hpp"
#include "domain/orbital/arena_authority.hpp"
#include "domain/orbital/game_boundary.hpp"
#include "domain/orbital/order.hpp"
#include "domain/orbital/order_selection_authority.hpp"
#include "domain/orbital/round_authority.hpp"
#include "orbital_placements/placement_link.hpp"
#include "platform/orbital/phone_fact_reception_authority.hpp"

namespace snake {
namespace orbital {
namespace placements {

/**
 * @brief What became of a transmission that reached the host
 */
struct TransmissionReceipt {
  OrderTransmitted transmitted;
  std::optional<platform::phone_fact_reception_authority::Rejection> rejection;  // Empty if it was received
  // Handovers the Round Authority counted on learning it, which it does only for a received transmission; none under
  // the admitted input, where a transmission is learned before the step that activates its order, so its handovers come
  // with that step's report
  std::vector<round_authority::HandoverGranted> handovers;

  bool operator==(const TransmissionReceipt& other) const noexcept {
    return transmitted == other.transmitted && rejection == other.rejection && handovers == other.handovers;
  }
};

/**
 * @brief What became of a submission record that reached the host
 */
struct SubmissionReceipt {
  OrderSubmitted submitted;
  std::optional<platform::phone_fact_reception_authority::Rejection> rejection;  // Empty if it was received

  bool operator==(const SubmissionReceipt& other) const noexcept {
    return submitted == other.submitted && rejection == other.rejection;
  }
};

/**
 * @brief What the host recorded beside its reports, each list in order of occurrence
 */
struct Record {
  std::vector<SubmissionReceipt> submission_receipts;
  std::vector<TransmissionReceipt> receipts;
  std::vector<platform::phone_fact_reception_authority::LateTransmission> late;
  std::vector<platform::phone_fact_reception_authority::SupersededTransmission> superseded;
  std::vector<platform::phone_fact_reception_authority::DiscardedTransmission> discarded;
};

/**
 * Host composition - the host of a distributed Orbital realization: Arena, Round and Phone Fact Reception
 * Authorities and a selection view projected from the players' phones, with a composition of its own
 *
 * Platform code without meaning, free of clocks and transport: whoever runs the host supplies the host time and the
 * randomness and delivers the messages; each step runs once the host time reaches it, as the Pacing Policy times the
 * steps from the start. It routes the owners' facts as the Domain Application does, but shares no code with it. Of the
 * Domain System Boundary it reports the whole shared screen's end and nothing at the players' end, which is the
 * phones'. A phone's record reaches the host after it was made, a transmission record after its step, and the shared
 * screen shows it once received.
 *
 * - start: as the Admission Policy admits it, the owners start their round and every phone learns that the game
 *   started; a rejected start is told to the starting player's phone.
 * - A forwarded record takes effect as the Phone Fact Reception Authority receives it; its receipt is recorded, and a
 *   received record is shown on the shared screen.
 * - A received submission record shows the order in the selection view.
 * - A received transmission ends showing the player's selection, waits for its step (Phone Fact Reception
 *   Authority) and is learned (Round Authority).
 * - Each step: the orders that take part (Phone Fact Reception Authority) → step (Arena Authority) → score, advance
 *   handover chains and check end (Round Authority) → if concluded: end execution (Arena Authority) → clear the
 *   selection view → discard what still waits (Phone Fact Reception Authority); late, superseded and discarded
 *   transmissions are recorded. After the conclusion's report, every phone learns of it.
 *
 * Every call shows what it caused on the shared screen in order of occurrence, followed by the views once the game
 * started, and then tells each phone its player's handover outlook (Round Authority), from the last step on, where it
 * changed since the start or since the phone was last told, and the food view (Arena Authority) after every step that
 * ran and after the call, oldest first, where it changed since the start or since the phone was last told. A call made
 * while the host is reporting, from within a callback of the shared screen or a phone, is the next input: it takes
 * effect once the current report is complete. The callbacks must not throw, and under the admitted input no owner
 * throws: an exception is a bug, and the host is not to be used after it.
 *
 * Admitted input: the phones' records as the Phone Fact Reception Authority admits them, and once the game started
 * only of the round the host started; a host plays one round. A start names a player who has a phone.
 */
class HostComposition {
 public:
  /**
   * @param shared_screen The shared screen; must outlive the composition, its callbacks must not throw
   * @param phones The players' phones, told of the start, their player's rejected start and handover outlook, the
   *               food view and the conclusion; must outlive the composition, their callbacks must not throw
   * @param random_int_fn Random number source the owners draw from
   * @throws std::invalid_argument if the random number source is empty
   */
  HostComposition(game_boundary::SharedScreenEndOutbound& shared_screen,
                  placement_link::HostToPhoneByPlayer phones,
                  RandomIntGeneratorFn random_int_fn);

  // One game reporting to one shared screen: neither copied nor moved
  ~HostComposition() = default;
  HostComposition(const HostComposition&) = delete;
  HostComposition& operator=(const HostComposition&) = delete;
  HostComposition(HostComposition&&) = delete;
  HostComposition& operator=(HostComposition&&) = delete;

  /**
   * @brief Begin the game with the start layout of the Board Setup Policy
   *
   * Admitted as the Admission Policy decides: only before a game has started. A rejected start leaves the game
   * unchanged: the starting player's phone is told of it as StartRejected, after the shared screen showed the views of
   * the game that already started; no other phone is told.
   *
   * @param start A player's start, as it reached the host
   * @param t0 Host game clock when the start reached the host, so the game starts; the steps are timed from it
   */
  void start(const game_boundary::Start& start, std::chrono::milliseconds t0);

  /**
   * @brief Run every step that is due by the given host time
   *
   * Runs, in step order, every step that has not run yet and whose time (Pacing Policy, from t0) the host time has
   * reached. Carries out the Round Authority's conclusion (see round_authority::RoundConcluded): no step runs after the
   * step that concluded the game. A time by which no further step is due, also one earlier than before, runs no step.
   * Before a game has started nothing changes and nothing is reported.
   *
   * @param host_time Host game clock, the clock t0 is read from
   */
  void runDueSteps(std::chrono::milliseconds host_time);

  /**
   * @brief A phone forwarded its Order Selection Authority's submission record
   *
   * Shown in the selection view as far as the Phone Fact Reception Authority receives it; its receipt is recorded.
   */
  void forward(const OrderSubmitted& submitted);

  /**
   * @brief A phone forwarded its Order Selection Authority's transmission record
   *
   * Takes effect as far as the Phone Fact Reception Authority receives it; its receipt is recorded.
   */
  void forward(const OrderTransmitted& transmitted);

  /**
   * @brief What the host recorded so far
   */
  const Record& record() const;

  /**
   * @brief State of the host composition
   */
  struct State {
    std::optional<arena_authority::State> arena;  // Empty until a game started
    std::optional<round_authority::State> game;
    platform::phone_fact_reception_authority::State reception{platform::phone_fact_reception_authority::initial()};
    order_selection_authority::View selections;  // Projected from the phones' records
    std::chrono::milliseconds t0{0};             // Host game clock when the game started
    Record record;
  };

 private:
  // A start with its time, as the host takes it
  struct StartAt {
    game_boundary::Start start;
    std::chrono::milliseconds t0;
  };

  // The steps due by a host time are to run
  struct DueStepsAt {
    std::chrono::milliseconds host_time;
  };

  // An input waiting to take effect
  using Input = std::variant<StartAt, DueStepsAt, OrderSubmitted, OrderTransmitted>;

  // Let the input take effect and report it, after every earlier input has been reported
  void take(Input input);

  game_boundary::SharedScreenEndOutbound& shared_screen_;
  const placement_link::HostToPhoneByPlayer phones_;
  const RandomIntGeneratorFn random_int_fn_;
  State state_;
  // What each phone was told last of its player's handover outlook; a phone not yet told has no entry
  std::map<PlayerId, round_authority::HandoverOutlook> told_outlooks_;
  // What each phone was told last of the food view; a phone not yet told has no entry
  std::map<PlayerId, game_boundary::FoodView> told_food_views_;
  std::deque<Input> waiting_;  // Inputs that arrived during a report, oldest first
  bool reporting_{false};      // Whether inputs are being taken and reported
};

}  // namespace placements
}  // namespace orbital
}  // namespace snake
