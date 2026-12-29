#include "orbital_loopback/event_queue.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>

#include "orbital_conformance/uniform_int.hpp"

namespace snake {
namespace orbital {
namespace loopback {

using std::chrono::milliseconds;

// ----------------------------------------------------------------------------
// EventQueue
// ----------------------------------------------------------------------------

milliseconds EventQueue::now() const { return now_; }

bool EventQueue::empty() const {
  return std::all_of(sources_.begin(), sources_.end(), [](const auto& source) { return source.second.events.empty(); });
}

milliseconds EventQueue::add(const EventSource& source, milliseconds at, std::function<void()> action_fn) {
  SourceQueue& queue = sources_[source];
  const milliseconds time = std::max({at, queue.last, now_});
  queue.last = time;
  queue.events.push_back(Event{time, std::move(action_fn)});
  return time;
}

std::vector<EventSource> EventQueue::candidates() const {
  std::vector<EventSource> candidates;
  milliseconds earliest{0};
  for (const auto& [source, queue] : sources_) {
    if (queue.events.empty()) {
      continue;
    }
    const milliseconds at = queue.events.front().at;
    if (candidates.empty() || at < earliest) {
      candidates.clear();
      earliest = at;
    }
    if (at == earliest) {
      candidates.push_back(source);
    }
  }
  return candidates;
}

void EventQueue::runFirstEventOf(const EventSource& source) {
  const std::vector<EventSource> due = candidates();
  if (std::find(due.begin(), due.end(), source) == due.end()) {
    throw std::invalid_argument{"only a candidate's first event may happen next"};
  }
  std::deque<Event>& events = sources_.at(source).events;
  const Event event = std::move(events.front());
  events.pop_front();
  now_ = event.at;
  event.action_fn();
}

// ----------------------------------------------------------------------------
// TieBreaker
// ----------------------------------------------------------------------------

TieBreaker::TieBreaker(bool seeded, unsigned variation_seed, std::vector<std::size_t> picks)
    : seeded_{seeded},
      engine_{
          [variation_seed] {
            // A stream of its own, apart from the other draws started with the same seed
            std::seed_seq seed{variation_seed, 1U};
            return std::mt19937{seed};
          }(),
      },
      picks_{std::move(picks)} {}

TieBreaker TieBreaker::seeded(unsigned variation_seed) { return TieBreaker{true, variation_seed, {}}; }

TieBreaker TieBreaker::following(std::vector<std::size_t> picks) { return TieBreaker{false, 0, std::move(picks)}; }

std::size_t TieBreaker::breakTie(std::size_t among) {
  if (among == 0) {
    throw std::invalid_argument{"a tie needs a candidate"};
  }
  if (among == 1) {
    return 0;
  }
  std::size_t picked = 0;
  if (seeded_) {
    picked = static_cast<std::size_t>(conformance::uniformInt(engine_, 0, static_cast<std::int64_t>(among) - 1));
  } else if (tie_breaks_.size() < picks_.size()) {
    picked = picks_[tie_breaks_.size()];
    if (picked >= among) {
      throw std::out_of_range{"a given pick names no candidate"};
    }
  }
  tie_breaks_.push_back(TieBreak{picked, among});
  return picked;
}

const std::vector<TieBreak>& TieBreaker::tieBreaks() const { return tie_breaks_; }

std::optional<TieBreaker> TieBreaker::nextOrder() const {
  if (seeded_) {
    throw std::logic_error{"a seeded tie-breaker does not enumerate the orders"};
  }
  std::size_t position = tie_breaks_.size();
  while (position > 0 && tie_breaks_[position - 1].picked + 1 >= tie_breaks_[position - 1].among) {
    --position;
  }
  if (position == 0) {
    return std::nullopt;
  }
  std::vector<std::size_t> picks;
  picks.reserve(position);
  for (std::size_t i = 0; i < position; ++i) {
    picks.push_back(tie_breaks_[i].picked);
  }
  ++picks.back();
  return following(std::move(picks));
}

}  // namespace loopback
}  // namespace orbital
}  // namespace snake
