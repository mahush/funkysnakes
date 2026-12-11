#pragma once

#include <chrono>
#include <cstddef>
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <random>
#include <tuple>
#include <vector>

#include "domain/common/players.hpp"

namespace snake {
namespace orbital {
namespace loopback {

/**
 * Event queue of the loopback platform simulation, and the tie-breaker that orders events due at the same time
 *
 * Platform code without meaning. Every event comes from a source and happens at a time, a millisecond of simulated
 * time. The rule:
 *
 *   Events happen in the order of their times. Events with the same time happen in any order if they come from
 *   different sources, and in the order their source produced them if they come from one source.
 *
 * Within one source the order is fixed as in reality: a link delivers in the order it was sent (Link Delivery
 * Guarantee), a player taps one tap after another, a timer or the host's step loop fires one call after the next.
 * Across sources nothing fixes the order of events at the same time, so a run may take any of them.
 *
 *   a) Several sources, one event each, same time: any order
 *
 *      time | step loop | timer A | A to host
 *      5400 | step 22   | fire    | deliver #1        possible: all 6 orders
 *
 *   b) One source, several events, same time: the source's order
 *
 *      time | A to host
 *      5400 | deliver #1
 *      5400 | deliver #2                              possible: #1, #2 only
 *
 *   c) Several sources, several events each, same time: any interleaving that keeps each source's order
 *
 *      time | step loop | A to host
 *      5400 | step 22   | deliver #1
 *      5400 |           | deliver #2                  possible: step #1 #2, #1 step #2, #1 #2 step
 *                                                     never:    #2 before #1
 *
 * A run is this loop:
 *
 *   while events are left:
 *     candidates = the sources whose first event is due earliest      (EventQueue::candidates)
 *     source     = one of them, picked by the tie-breaker if several  (TieBreaker::breakTie)
 *     the first event of that source happens                          (EventQueue::runFirstEventOf)
 *
 * So the events happen in time order, and the events of one time in one of the orders the cases above allow. The
 * tie-breaker decides which: it draws its picks from a seed, or follows picks it is given.
 */

/**
 * @brief Where an event comes from
 */
struct EventSource {
  enum class Kind {
    STEP_LOOP,      // The host's step loop: every step
    TIMER,          // A phone's opportunity timer
    TAPS,           // A player's taps: the start, the starting player's, and every submission
    LINK_TO_HOST,   // A phone's link to the host
    LINK_TO_PHONE,  // The host's link to a phone
  };

  Kind kind;
  PlayerId player;  // The phone or player; empty for the step loop

  bool operator<(const EventSource& other) const { return std::tie(kind, player) < std::tie(other.kind, other.player); }
  bool operator==(const EventSource& other) const { return kind == other.kind && player == other.player; }
};

/**
 * @brief The events of a run, one queue per source
 */
class EventQueue {
 public:
  /**
   * @brief Time of the event that happened last, or happens now while it runs; zero before any
   */
  std::chrono::milliseconds now() const;

  /**
   * @brief Whether every event has happened
   */
  bool empty() const;

  /**
   * @brief File an event of a source
   *
   * Neither a run nor a source goes back in time: the event happens no earlier than now and no earlier than the
   * source's previous one.
   *
   * @return The time the event happens at
   */
  std::chrono::milliseconds add(const EventSource& source,
                                std::chrono::milliseconds at,
                                std::function<void()> action_fn);

  /**
   * @brief The sources whose first event is due earliest, in source order; empty once every event has happened
   */
  std::vector<EventSource> candidates() const;

  /**
   * @brief Let the first event of a candidate happen: time moves to it, its action runs, and the source offers its next
   *
   * @param source One of the candidates
   */
  void runFirstEventOf(const EventSource& source);

 private:
  struct Event {
    std::chrono::milliseconds at;
    std::function<void()> action_fn;
  };

  struct SourceQueue {
    std::deque<Event> events;           // In the order the source produced them
    std::chrono::milliseconds last{0};  // Time of the source's latest event
  };

  std::map<EventSource, SourceQueue> sources_;
  std::chrono::milliseconds now_{0};
};

/**
 * @brief A tie that was broken: which of how many candidates was picked
 */
struct TieBreak {
  std::size_t picked;
  std::size_t among;

  bool operator==(const TieBreak& other) const { return picked == other.picked && among == other.among; }
};

/**
 * @brief Picks which of several candidates goes next, and keeps every tie it broke
 */
class TieBreaker {
 public:
  /**
   * @brief Picks drawn from a generator started with the seed: the same seed gives the same picks
   */
  static TieBreaker seeded(unsigned variation_seed);

  /**
   * @brief The given picks, in order, then the first candidate for every further tie
   */
  static TieBreaker following(std::vector<std::size_t> picks);

  /**
   * @brief Pick one of the candidates
   *
   * @param among Number of candidates, at least one; a single candidate is no tie and is not kept
   * @return Index of the picked candidate, below among
   */
  std::size_t breakTie(std::size_t among);

  /**
   * @brief Every tie broken so far, in order
   */
  const std::vector<TieBreak>& tieBreaks() const;

  /**
   * @brief The tie-breaker for the next order of an enumeration that tries the candidates of each tie in turn
   *
   * It follows the ties broken so far up to the last one with an untried candidate, takes that candidate, and the first
   * candidate for every tie after it.
   *
   * @return Empty once every tie broken so far has tried all its candidates
   * @throws std::logic_error for a seeded tie-breaker, whose drawn picks are no point of an enumeration
   */
  std::optional<TieBreaker> nextOrder() const;

 private:
  TieBreaker(bool seeded, unsigned variation_seed, std::vector<std::size_t> picks);

  bool seeded_;
  std::mt19937 engine_;
  std::vector<std::size_t> picks_;  // To follow before taking the first candidate
  std::vector<TieBreak> tie_breaks_;
};

}  // namespace loopback
}  // namespace orbital
}  // namespace snake
