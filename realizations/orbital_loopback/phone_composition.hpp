#pragma once

#include <chrono>
#include <cstddef>
#include <deque>
#include <optional>
#include <variant>

#include "domain/common/game_primitives.hpp"
#include "domain/common/players.hpp"
#include "domain/orbital/admission_policy.hpp"
#include "domain/orbital/game_boundary.hpp"
#include "domain/orbital/order_selection_authority.hpp"
#include "domain/orbital/round_authority.hpp"
#include "orbital_loopback/placement_link.hpp"

namespace snake {
namespace orbital {
namespace loopback {

/**
 * Phone composition - one player's device: the player's Order Selection Authority, whose facts it routes as the Domain
 * Application does, with a composition of its own
 *
 * Platform code without meaning, free of clocks and transport: whoever runs the device supplies the times, on the
 * host's game clock, and delivers the messages. Of the Domain System Boundary it reports what the realization places on
 * the device: its player's refused starts, submission outcomes, submission records, transmission records, the
 * conclusion and the player's view; the rest is the host's.
 * - The player's start is forwarded to the host, which decides whether it is admitted; a refused start, which the host
 *   tells the device, is reported.
 * - A submission is admitted as the Admission Policy decides for the phase the host reported, gets the step its time
 *   falls in (Pacing Policy) and becomes the player's selection; its outcome and OrderSubmitted are reported, and the
 *   OrderSubmitted is forwarded.
 * - At each opportunity of the Transmission Schedule Policy the selection is transmitted; its OrderTransmitted is
 *   reported and forwarded. An opportunity takes place when its time is reached, so before a submission at or after
 *   that time.
 * - At the conclusion the selection is cancelled, no opportunity takes place any more, and the conclusion is reported.
 *   Only the first conclusion of a game that started counts.
 * - The player's view is reported after every input that comes with the device's reading of the host game clock, once
 *   the game started, while the host's last word is that the player has a handover prospect: the player's selection
 *   (the device's Order Selection Authority), the prospect the host told last (Round Authority), the step the reading
 *   falls in (Pacing Policy) and the opportunity that sends a selection made then (Transmission Schedule Policy).
 *
 * Every call reports and forwards what it caused before the next call takes effect. A call made while the device is
 * reporting or forwarding, from within a callback of the player's side or of the host, is the next input: it takes
 * effect once the current one is complete. The callbacks must not throw: an exception is a bug, and the device is not
 * to be used after it.
 */
class PhoneComposition {
 public:
  /**
   * @param player The player this device belongs to
   * @param players The player's side of what the device reports; must outlive the composition, its callbacks must not
   *                throw
   * @param host Where the device forwards its Order Selection Authority's facts; must outlive the composition
   */
  PhoneComposition(PlayerId player, game_boundary::PlayersEndOutbound& players, placement_link::PhoneToHost& host);

  /**
   * @brief The host started the game; only the first start counts, a device plays one game
   */
  void gameStarted(const placement_link::GameStarted& started);

  /**
   * @brief The player starts the game; forwarded to the host
   *
   * @param start A start of the device's player
   */
  void start(const game_boundary::Start& start);

  /**
   * @brief The host refused the player's start; reported to the player's side
   */
  void startRejected(const game_boundary::StartRejected& rejected);

  /**
   * @brief The host told the player's handover prospect, or that the player has none; reports the player's view
   *
   * @param updated The prospect
   * @param host_time The device's reading of the host game clock when the prospect arrived
   */
  void handoverProspectUpdated(const placement_link::HandoverProspectUpdated& updated,
                               std::chrono::milliseconds host_time);

  /**
   * @brief The host concluded the game; from now on no opportunity takes place and no submission is admitted
   */
  void concluded(const round_authority::RoundConcluded& concluded);

  /**
   * @brief Transmit at every opportunity whose time has come by host_time and that has not taken place yet
   *
   * Each opportunity transmits with its own step, in step order: normally one, several if the device was held up.
   * Calling it again for the same or an earlier time does nothing.
   *
   * @param host_time The device's reading of the host game clock
   */
  void transmitAtDueOpportunities(std::chrono::milliseconds host_time);

  /**
   * @brief The player submits a target
   *
   * Transmits at the opportunities due by host_time first, so the submission comes after them. Reports the outcome
   * and, for an accepted submission, its submission record, in that order as in the Domain Application.
   *
   * @param target Board position
   * @param host_time The device's reading of the host game clock when the player submitted
   */
  void submit(Point target, std::chrono::milliseconds host_time);

 private:
  // The opportunities due by a host time are to take place
  struct DueOpportunitiesAt {
    std::chrono::milliseconds host_time;
  };

  // The player submitted a target at a host time
  struct SubmitAt {
    Point target;
    std::chrono::milliseconds host_time;
  };

  // The host's prospect arrived at a host time
  struct ProspectAt {
    placement_link::HandoverProspectUpdated updated;
    std::chrono::milliseconds host_time;
  };

  // An input waiting to take effect
  using Input = std::variant<game_boundary::Start,
                             placement_link::GameStarted,
                             game_boundary::StartRejected,
                             round_authority::RoundConcluded,
                             DueOpportunitiesAt,
                             SubmitAt,
                             ProspectAt>;

  // Let the input take effect, report and forward it, after every earlier input
  void take(Input input);

  // What each input does
  void takeGameStarted(const placement_link::GameStarted& started);
  void takeConcluded(const round_authority::RoundConcluded& concluded);
  void takeDueOpportunities(std::chrono::milliseconds host_time);
  void takeSubmission(Point target, std::chrono::milliseconds host_time);

  // Report the player's view at a host time, once the game started and while the host's last word is that the player
  // has a handover prospect
  void reportViewAt(std::chrono::milliseconds host_time);

  PlayerId player_;
  game_boundary::PlayersEndOutbound& players_;
  placement_link::PhoneToHost& host_;
  admission_policy::GamePhase phase_{admission_policy::GamePhase::NOT_STARTED};
  std::optional<placement_link::GameStarted> game_;
  std::optional<order_selection_authority::State> selections_;
  // The handover prospect the host told last, with the start or later; empty before it told one and after it told that
  // there is none
  std::optional<round_authority::HandoverProspect> prospect_;
  std::size_t next_opportunity_{0};  // Index in the game's opportunities of the next one to take place
  std::deque<Input> waiting_;        // Inputs that arrived during a report or forwarding, oldest first
  bool reporting_{false};            // Whether inputs are being taken, reported and forwarded
};

}  // namespace loopback
}  // namespace orbital
}  // namespace snake
