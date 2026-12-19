#include <gtest/gtest.h>

#include <vector>

#include "domain/common/players.hpp"
#include "orbital_boundary_values.hpp"
#include "orbital_conformance/observations.hpp"

using namespace snake;
using namespace snake::orbital;
using namespace snake::orbital::conformance;

/// @section ObservationsRecorder::orderSubmitted, ObservationsRecorder::orderTransmitted

/// @brief Within one end the order of the calls counts, also across the two kinds of record
TEST(OrbitalConformanceObservations, KeepsRecordsOfSideInOrderTold) {
  // When: the side is told a transmission record, then a submission record
  Observations observations = makeObservations({PLAYER_A});
  ObservationsRecorder side{observations, PLAYER_A};
  side.orderTransmitted(makeOrderTransmitted(1, 3));
  side.orderSubmitted(makeOrderSubmitted(2, 4));

  // Then: it keeps both in that order
  EXPECT_EQ(observations.devices.at(PLAYER_A).records,
            (std::vector<OrderRecord>{makeOrderTransmitted(1, 3), makeOrderSubmitted(2, 4)}));
}

/// @section ObservationsRecorder::foodViewUpdated

/// @brief Food views name no step, so their order is all that tells them apart
TEST(OrbitalConformanceObservations, KeepsFoodViewsOfSideInOrderTold) {
  // When: the side is told food at (3,4) holding 0, then food at (5,6) holding 1
  Observations observations = makeObservations({PLAYER_A});
  ObservationsRecorder side{observations, PLAYER_A};
  side.foodViewUpdated(game_boundary::FoodView{{{FoodId{0}, Point{3, 4}}}});
  side.foodViewUpdated(game_boundary::FoodView{{{FoodId{1}, Point{5, 6}}}});

  // Then: it keeps both in that order
  EXPECT_EQ(observations.devices.at(PLAYER_A).food_views,
            (std::vector<game_boundary::FoodView>{{{{FoodId{0}, Point{3, 4}}}}, {{{FoodId{1}, Point{5, 6}}}}}));
}

/// @section SharedScreenRecorder::orderSubmitted, SharedScreenRecorder::orderTransmitted

TEST(OrbitalConformanceObservations, KeepsRecordsShownWithLastStepShownBefore) {
  // When: the shared screen shows a submission record, step 1, then a transmission record
  SharedScreenObservations observations;
  SharedScreenRecorder shared_screen{observations};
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

TEST(OrbitalConformanceObservations, CountsRecordsShownBeforeCheckpointViews) {
  // When: the shared screen shows a submission record, step 1, views, then a transmission record
  SharedScreenObservations observations;
  SharedScreenRecorder shared_screen{observations};
  shared_screen.orderSubmitted(makeOrderSubmitted(1, 0));
  shared_screen.stepReported(makeStepReport(1));
  shared_screen.viewsUpdated(makeViews());
  shared_screen.orderTransmitted(makeOrderTransmitted(1, 1));

  // Then: the checkpoint of step 1 follows one record
  EXPECT_EQ(observations.checkpoints.at(StepId{1}).records_before, 1U);
}
