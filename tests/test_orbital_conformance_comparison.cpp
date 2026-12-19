#include <gtest/gtest.h>

#include "domain/common/players.hpp"
#include "domain/orbital/round_authority.hpp"
#include "orbital_boundary_values.hpp"
#include "orbital_conformance/comparison.hpp"
#include "orbital_conformance/observations.hpp"

using namespace snake;
using namespace snake::orbital;
using namespace snake::orbital::conformance;

namespace {

// A realization's run with A's device and the shared screen, each recording what it is told
class SettledTest : public ::testing::Test {
 protected:
  SettledTest()
      : realization_{makeObservations({PLAYER_A})},
        device_a_{realization_, PLAYER_A},
        shared_screen_{realization_.shared_screen} {}

  Observations realization_;
  ObservationsRecorder device_a_;
  SharedScreenRecorder shared_screen_;
};

}  // namespace

/// @section settled
///
/// Whether the devices' records were settled at a checkpoint is read from the boundary alone: from the steps the
/// records carry and from the order in which the shared screen showed records, steps and views

TEST_F(SettledTest, SettlesCheckpointShownAfterEveryRecordOfItsStep) {
  // Given: A's device made a submission record in step 2; the shared screen showed it, then step 2 and its views
  device_a_.orderSubmitted(makeOrderSubmitted(1, 2));
  shared_screen_.orderSubmitted(makeOrderSubmitted(1, 2));
  shared_screen_.stepReported(makeStepReport(2));
  shared_screen_.viewsUpdated(makeViews());

  // When: asked whether the checkpoint of step 2 was settled
  const bool is_settled = settled(StepId{2}, realization_);

  // Then: it was
  EXPECT_TRUE(is_settled);
}

/// @brief A record of the step still on its way may change what the views depend on
TEST_F(SettledTest, LeavesCheckpointUnsettledWhileRecordOfItsStepIsNotShown) {
  // Given: A's device made a submission record in step 2; the shared screen showed step 2 and its views, then the
  //        record
  device_a_.orderSubmitted(makeOrderSubmitted(1, 2));
  shared_screen_.stepReported(makeStepReport(2));
  shared_screen_.viewsUpdated(makeViews());
  shared_screen_.orderSubmitted(makeOrderSubmitted(1, 2));

  // When: asked whether the checkpoint of step 2 was settled
  const bool is_settled = settled(StepId{2}, realization_);

  // Then: it was not
  EXPECT_FALSE(is_settled);
}

/// @brief A record of a later step shown early makes the views depend on a fact the reference has not yet learned
TEST_F(SettledTest, LeavesCheckpointUnsettledWhenRecordOfLaterStepWasShownBeforeIt) {
  // Given: A's device made submission records in steps 2 and 3; the shared screen showed both, then step 2 and its
  //        views
  device_a_.orderSubmitted(makeOrderSubmitted(1, 2));
  device_a_.orderSubmitted(makeOrderSubmitted(2, 3));
  shared_screen_.orderSubmitted(makeOrderSubmitted(1, 2));
  shared_screen_.orderSubmitted(makeOrderSubmitted(2, 3));
  shared_screen_.stepReported(makeStepReport(2));
  shared_screen_.viewsUpdated(makeViews());

  // When: asked whether the checkpoint of step 2 was settled
  const bool is_settled = settled(StepId{2}, realization_);

  // Then: it was not
  EXPECT_FALSE(is_settled);
}

/// @brief The conclusion fixes which records took effect and clears every selection, whatever is still on its way
TEST_F(SettledTest, SettlesFromConcludingStepOn) {
  // Given: A's device made a submission record in step 2, never shown; the shared screen showed step 3, the
  //        conclusion and the views
  device_a_.orderSubmitted(makeOrderSubmitted(1, 2));
  shared_screen_.stepReported(makeStepReport(3));
  shared_screen_.concluded(round_authority::RoundConcluded{RoundId{1}, {}});
  shared_screen_.viewsUpdated(makeViews());

  // When: asked whether the checkpoint of the concluding step 3 was settled
  const bool is_settled = settled(StepId{3}, realization_);

  // Then: it was
  EXPECT_TRUE(is_settled);
}

TEST_F(SettledTest, LeavesStepWithoutCheckpointUnsettled) {
  // Given: the shared screen showed steps 2 and 3, and views only after step 3
  shared_screen_.stepReported(makeStepReport(2));
  shared_screen_.stepReported(makeStepReport(3));
  shared_screen_.viewsUpdated(makeViews());

  // When: asked whether step 2 was settled
  const bool is_settled = settled(StepId{2}, realization_);

  // Then: it was not
  EXPECT_FALSE(is_settled);
}
