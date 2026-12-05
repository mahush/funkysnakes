// Tests for the event queue and the tie-breaker of the loopback platform simulation: events happen in time order,
// events of one time from different sources in any order, and those of one source in its order.

#include <gtest/gtest.h>

#include <chrono>
#include <cstddef>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#include "orbital_loopback/event_queue.hpp"

namespace snake {
namespace orbital {
namespace loopback {

using std::chrono::milliseconds;

namespace {

const EventSource STEP_LOOP{EventSource::Kind::STEP_LOOP, {}};
const EventSource TIMER_A{EventSource::Kind::TIMER, PLAYER_A};
const EventSource A_TO_HOST{EventSource::Kind::LINK_TO_HOST, PLAYER_A};

// Run every event, breaking ties as the tie-breaker picks; returns the tie-breaker with the ties it broke
TieBreaker runAll(EventQueue queue, TieBreaker tie_breaker) {
  while (!queue.empty()) {
    const std::vector<EventSource> candidates = queue.candidates();
    queue.runFirstEventOf(candidates[tie_breaker.breakTie(candidates.size())]);
  }
  return tie_breaker;
}

}  // namespace

/// @section EventQueue::candidates

/// @brief Case a: of several sources due at the same time, every one may go next
TEST(OrbitalLoopbackEventQueue, OffersEverySourceDueAtTheSameTime) {
  // Given: one event of each of three sources at 5400 ms
  EventQueue queue;
  queue.add(A_TO_HOST, milliseconds{5400}, [] {});
  queue.add(TIMER_A, milliseconds{5400}, [] {});
  queue.add(STEP_LOOP, milliseconds{5400}, [] {});

  // When: the queue names its candidates
  const std::vector<EventSource> candidates = queue.candidates();

  // Then: all three, in source order
  EXPECT_EQ(candidates, (std::vector<EventSource>{STEP_LOOP, TIMER_A, A_TO_HOST}));
}

TEST(OrbitalLoopbackEventQueue, OffersOnlySourcesDueEarliest) {
  // Given: an event at 5400 ms and one at 5300 ms
  EventQueue queue;
  queue.add(STEP_LOOP, milliseconds{5400}, [] {});
  queue.add(A_TO_HOST, milliseconds{5300}, [] {});

  // When: the queue names its candidates
  const std::vector<EventSource> candidates = queue.candidates();

  // Then: only the earlier one
  EXPECT_EQ(candidates, (std::vector<EventSource>{A_TO_HOST}));
}

/// @section EventQueue::runFirstEventOf

/// @brief Case b: one source's events at the same time happen in the order the source produced them
TEST(OrbitalLoopbackEventQueue, RunsOneSourcesEventsInItsOrder) {
  // Given: two deliveries of one link at 5400 ms
  std::vector<std::string> happened;
  EventQueue queue;
  queue.add(A_TO_HOST, milliseconds{5400}, [&happened] { happened.push_back("#1"); });
  queue.add(A_TO_HOST, milliseconds{5400}, [&happened] { happened.push_back("#2"); });

  // When: every event runs
  const TieBreaker tie_breaker = runAll(queue, TieBreaker::following({}));

  // Then: #1 before #2, with no tie to break
  EXPECT_EQ(happened, (std::vector<std::string>{"#1", "#2"}));
  EXPECT_TRUE(tie_breaker.tieBreaks().empty());
}

/// @brief Case c: the events of one time come in every interleaving of the sources that keeps each source's order,
///        and in no other
TEST(OrbitalLoopbackEventQueue, AllowsEveryInterleavingThatKeepsEachSourcesOrder) {
  // When: a step of the step loop and two deliveries of one link, all at 5400 ms, run once for each way of breaking
  //       the ties
  auto make_queue_fn = [](std::vector<std::string>& happened) {
    EventQueue queue;
    queue.add(STEP_LOOP, milliseconds{5400}, [&happened] { happened.push_back("step"); });
    queue.add(A_TO_HOST, milliseconds{5400}, [&happened] { happened.push_back("#1"); });
    queue.add(A_TO_HOST, milliseconds{5400}, [&happened] { happened.push_back("#2"); });
    return queue;
  };
  std::set<std::vector<std::string>> orders;
  for (const std::vector<std::size_t>& picks : {std::vector<std::size_t>{0}, {1, 0}, {1, 1}}) {
    std::vector<std::string> happened;
    runAll(make_queue_fn(happened), TieBreaker::following(picks));
    orders.insert(happened);
  }

  // Then: exactly the three orders that keep #1 before #2
  EXPECT_EQ(orders,
            (std::set<std::vector<std::string>>{{"step", "#1", "#2"}, {"#1", "step", "#2"}, {"#1", "#2", "step"}}));
}

TEST(OrbitalLoopbackEventQueue, RunsEventsInTimeOrder) {
  // Given: events filed latest first
  std::vector<std::string> happened;
  EventQueue queue;
  queue.add(STEP_LOOP, milliseconds{5600}, [&happened] { happened.push_back("5600"); });
  queue.add(TIMER_A, milliseconds{5500}, [&happened] { happened.push_back("5500"); });
  queue.add(A_TO_HOST, milliseconds{5400}, [&happened] { happened.push_back("5400"); });

  // When: every event runs
  runAll(queue, TieBreaker::following({}));

  // Then: earliest first
  EXPECT_EQ(happened, (std::vector<std::string>{"5400", "5500", "5600"}));
}

TEST(OrbitalLoopbackEventQueue, MovesTimeToTheEventThatHappens) {
  // Given: an event at 5400 ms that notes the time it sees
  EventQueue queue;
  milliseconds seen{0};
  queue.add(STEP_LOOP, milliseconds{5400}, [&queue, &seen] { seen = queue.now(); });

  // When: it runs
  queue.runFirstEventOf(STEP_LOOP);

  // Then: it saw its own time
  EXPECT_EQ(seen, milliseconds{5400});
}

TEST(OrbitalLoopbackEventQueue, RefusesToRunASourceThatIsNoCandidate) {
  // Given: an event at 5400 ms and a later one of another source
  EventQueue queue;
  queue.add(STEP_LOOP, milliseconds{5400}, [] {});
  queue.add(A_TO_HOST, milliseconds{5500}, [] {});

  // When/Then: the later source's event may not happen first
  EXPECT_THROW(queue.runFirstEventOf(A_TO_HOST), std::invalid_argument);
}

/// @section EventQueue::add

/// @brief A source never goes back in time: a link's later message never overtakes an earlier one
TEST(OrbitalLoopbackEventQueue, FilesEventNoEarlierThanItsSourcesPreviousOne) {
  // Given: a delivery at 5400 ms
  EventQueue queue;
  queue.add(A_TO_HOST, milliseconds{5400}, [] {});

  // When: the same link files a delivery for 5300 ms
  const milliseconds at = queue.add(A_TO_HOST, milliseconds{5300}, [] {});

  // Then: it happens at 5400 ms
  EXPECT_EQ(at, milliseconds{5400});
}

/// @brief A run never goes back in time: a message with a negative delay arrives no earlier than it was sent
TEST(OrbitalLoopbackEventQueue, FilesEventNoEarlierThanNow) {
  // Given: the step loop's event at 5400 ms has happened
  EventQueue queue;
  queue.add(STEP_LOOP, milliseconds{5400}, [] {});
  queue.runFirstEventOf(STEP_LOOP);

  // When: a link that has filed nothing yet files a delivery for 5300 ms
  const milliseconds at = queue.add(A_TO_HOST, milliseconds{5300}, [] {});

  // Then: it happens at 5400 ms
  EXPECT_EQ(at, milliseconds{5400});
}

/// @section TieBreaker::breakTie

TEST(OrbitalLoopbackTieBreaker, FollowsGivenPicksThenTakesTheFirstCandidate) {
  // When: a tie-breaker following the pick 2 breaks a tie among three, then one among two
  TieBreaker tie_breaker = TieBreaker::following({2});
  const std::size_t first = tie_breaker.breakTie(3);
  const std::size_t second = tie_breaker.breakTie(2);

  // Then: it picked 2, then the first; it kept both ties
  EXPECT_EQ(first, 2U);
  EXPECT_EQ(second, 0U);
  EXPECT_EQ(tie_breaker.tieBreaks(), (std::vector<TieBreak>{{2, 3}, {0, 2}}));
}

TEST(OrbitalLoopbackTieBreaker, KeepsNoTieForASingleCandidate) {
  // When: a tie-breaker is asked to pick among one candidate
  TieBreaker tie_breaker = TieBreaker::seeded(3);
  const std::size_t picked = tie_breaker.breakTie(1);

  // Then: it takes it and keeps no tie
  EXPECT_EQ(picked, 0U);
  EXPECT_TRUE(tie_breaker.tieBreaks().empty());
}

/// @brief A failing seed replays exactly
TEST(OrbitalLoopbackTieBreaker, PicksTheSameForTheSameSeed) {
  // When: two tie-breakers with the same seed break the same ties
  TieBreaker first = TieBreaker::seeded(7);
  TieBreaker second = TieBreaker::seeded(7);
  for (std::size_t among = 2; among < 12; ++among) {
    first.breakTie(among);
    second.breakTie(among);
  }

  // Then: they picked the same
  EXPECT_EQ(second.tieBreaks(), first.tieBreaks());
}

/// @section TieBreaker::nextOrder

TEST(OrbitalLoopbackTieBreaker, TriesTheNextCandidateOfTheLastTie) {
  // Given: a tie among three and then one among two were broken with their first candidates
  TieBreaker tie_breaker = TieBreaker::following({});
  tie_breaker.breakTie(3);
  tie_breaker.breakTie(2);

  // When: the next order is taken
  std::optional<TieBreaker> next = tie_breaker.nextOrder();

  // Then: it keeps the first pick and takes the second candidate of the last tie
  ASSERT_TRUE(next.has_value());
  EXPECT_EQ((std::vector<std::size_t>{next->breakTie(3), next->breakTie(2)}), (std::vector<std::size_t>{0, 1}));
}

/// @brief A later tie starts over at its first candidate once an earlier tie moves on
TEST(OrbitalLoopbackTieBreaker, MovesOnAtAnEarlierTieOnceTheLastTriedAllItsCandidates) {
  // Given: a tie among three was broken with its first candidate, then one among two with its last
  TieBreaker tie_breaker = TieBreaker::following({0, 1});
  tie_breaker.breakTie(3);
  tie_breaker.breakTie(2);

  // When: the next order is taken
  std::optional<TieBreaker> next = tie_breaker.nextOrder();

  // Then: it takes the second candidate of the first tie and the first candidate of the tie after it
  ASSERT_TRUE(next.has_value());
  EXPECT_EQ((std::vector<std::size_t>{next->breakTie(3), next->breakTie(2)}), (std::vector<std::size_t>{1, 0}));
}

/// @brief Continuing from drawn picks would start the enumeration at an arbitrary point and miss orders
TEST(OrbitalLoopbackTieBreaker, RefusesNextOrderOfSeededTieBreaker) {
  // Given: a seeded tie-breaker broke a tie
  TieBreaker tie_breaker = TieBreaker::seeded(7);
  tie_breaker.breakTie(3);

  // When/Then: taking the next order is refused
  EXPECT_THROW(tie_breaker.nextOrder(), std::logic_error);
}

TEST(OrbitalLoopbackTieBreaker, EndsOnceEveryTieTriedAllItsCandidates) {
  // Given: a tie among three and then one among two were broken with their last candidates
  TieBreaker tie_breaker = TieBreaker::following({2, 1});
  tie_breaker.breakTie(3);
  tie_breaker.breakTie(2);

  // When: the next order is taken
  std::optional<TieBreaker> next = tie_breaker.nextOrder();

  // Then: there is none
  EXPECT_FALSE(next.has_value());
}

}  // namespace loopback
}  // namespace orbital
}  // namespace snake
