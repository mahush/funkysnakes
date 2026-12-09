#include <gtest/gtest.h>

#include <chrono>
#include <optional>
#include <vector>

#include "domain/common/game_primitives.hpp"
#include "domain/common/players.hpp"
#include "domain/orbital/arena_authority.hpp"
#include "domain/orbital/game_boundary.hpp"
#include "orbital_loopback/observations.hpp"

using namespace snake;
using namespace snake::orbital;
using namespace snake::orbital::loopback;

namespace {

OrderSubmitted makeOrderSubmitted(int order, int submitted_at) {
  return OrderSubmitted{RoundId{1}, OrderNumber{order}, PLAYER_A, Point{12, 8}, StepId{submitted_at}, std::nullopt};
}

OrderTransmitted makeOrderTransmitted(int order, int transmitted_at) {
  return OrderTransmitted{RoundId{1},
                          OrderNumber{order},
                          PLAYER_A,
                          Point{12, 8},
                          StepId{transmitted_at - 1},
                          StepId{transmitted_at},
                          std::nullopt};
}

game_boundary::StepReport makeStepReport(int step) { return game_boundary::StepReport{StepId{step}, {}, {}, {}}; }

game_boundary::Views makeViews() {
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

}  // namespace

/// @section ObservationsRecorder::orderSubmitted, ObservationsRecorder::orderTransmitted

/// @brief Within one end the order of the calls counts, also across the two kinds of record
TEST(OrbitalLoopbackObservations, KeepsRecordsOfSideInOrderTold) {
  // When: the side is told a transmission record, then a submission record
  Observations observations = makeObservations({PLAYER_A});
  ObservationsRecorder side{observations, PLAYER_A};
  side.orderTransmitted(makeOrderTransmitted(1, 3));
  side.orderSubmitted(makeOrderSubmitted(2, 4));

  // Then: it keeps both in that order
  EXPECT_EQ(observations.devices.at(PLAYER_A).records,
            (std::vector<OrderRecord>{makeOrderTransmitted(1, 3), makeOrderSubmitted(2, 4)}));
}

/// @section SharedScreenRecorder::orderSubmitted, SharedScreenRecorder::orderTransmitted

TEST(OrbitalLoopbackObservations, KeepsRecordsShownWithLastStepShownBefore) {
  // When: the shared screen shows a submission record, step 1, then a transmission record
  SharedScreenObservations observations;
  SharedScreenRecorder shared_screen{observations, true};
  shared_screen.orderSubmitted(makeOrderSubmitted(1, 0));
  shared_screen.stepReported(makeStepReport(1));
  shared_screen.orderTransmitted(makeOrderTransmitted(1, 1));

  // Then: it keeps the records in that order, the first after step 0 and the second after step 1
  ASSERT_EQ(observations.records.size(), 2U);
  EXPECT_EQ(observations.records[0].record, OrderRecord{makeOrderSubmitted(1, 0)});
  EXPECT_EQ(observations.records[0].after_step, StepId{0});
  EXPECT_EQ(observations.records[1].record, OrderRecord{makeOrderTransmitted(1, 1)});
  EXPECT_EQ(observations.records[1].after_step, StepId{1});
}

/// @section SharedScreenRecorder::viewsUpdated

TEST(OrbitalLoopbackObservations, CountsRecordsShownBeforeCheckpointViews) {
  // When: the shared screen shows a submission record, step 1, views, then a transmission record
  SharedScreenObservations observations;
  SharedScreenRecorder shared_screen{observations, true};
  shared_screen.orderSubmitted(makeOrderSubmitted(1, 0));
  shared_screen.stepReported(makeStepReport(1));
  shared_screen.viewsUpdated(makeViews());
  shared_screen.orderTransmitted(makeOrderTransmitted(1, 1));

  // Then: the checkpoint of step 1 follows one record, and the views shown last as well
  EXPECT_EQ(observations.checkpoints.at(StepId{1}).records_before, 1U);
  EXPECT_EQ(shared_screen.latest()->records_before, 1U);
}
