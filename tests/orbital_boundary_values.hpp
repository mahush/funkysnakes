#pragma once

#include <chrono>
#include <optional>

#include "domain/common/game_primitives.hpp"
#include "domain/common/players.hpp"
#include "domain/orbital/arena_authority.hpp"
#include "domain/orbital/game_boundary.hpp"
#include "domain/orbital/order.hpp"

namespace snake {
namespace orbital {

// A submission record of one of A's orders
inline OrderSubmitted makeOrderSubmitted(int order, int submitted_at) {
  return OrderSubmitted{RoundId{1}, OrderNumber{order}, PLAYER_A, Point{12, 8}, StepId{submitted_at}, std::nullopt};
}

// A transmission record of one of A's orders, submitted in the step before
inline OrderTransmitted makeOrderTransmitted(int order, int transmitted_at) {
  return OrderTransmitted{RoundId{1},
                          OrderNumber{order},
                          PLAYER_A,
                          Point{12, 8},
                          StepId{transmitted_at - 1},
                          StepId{transmitted_at},
                          std::nullopt};
}

// A report of a step in which nothing happened
inline game_boundary::StepReport makeStepReport(int step) {
  return game_boundary::StepReport{StepId{step}, {}, {}, {}};
}

// Views of an empty board
inline game_boundary::Views makeViews() {
  return game_boundary::Views{arena_authority::View{Board{40, 30}, {}, {}, {}, StepId{1}, false},
                              {},
                              {},
                              {},
                              std::chrono::milliseconds{100},
                              StepId{600},
                              {},
                              {},
                              {},
                              {},
                              {}};
}

}  // namespace orbital
}  // namespace snake
