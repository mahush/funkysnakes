// Tests for the delivery order of Orbital Orders: the same history, delivered to an owner in another order than the
// canonical Domain Application delivers it, leads to the same outcome.
//
// The canonical history comes from the Domain Application: started in a hand-picked world through the test setup seam,
// then driven through its two interfaces and observed through what its players' side received. The owner under test is
// fed those observations in the other order.

#include <gtest/gtest.h>

#include <chrono>
#include <tuple>
#include <utility>
#include <vector>

#include "domain/orbital/orbital_game_domain_application.hpp"
#include "domain/orbital/orbital_game_domain_application_test_access.hpp"
#include "domain/orbital/round_authority.hpp"
#include "orbital_lanes.hpp"
#include "orbital_recording_ends.hpp"

namespace snake {
namespace orbital {

using std::chrono::milliseconds;

namespace {

namespace app = orbital_game_domain_application;

}  // namespace

/// @section round_authority::observeTransmission

/// @brief Distributed ordering: the Round Authority learns the successor's transmission only after its completion
TEST(OrbitalDeliveryOrder, ReachesCanonicalScoreWhenTransmissionReachesGameAuthorityAfterCompletion) {
  // Given: the canonical history, in which F completes at 3400 ms, G is submitted at 3000 ms, transmitted at 4200 ms
  //        and completes at 5200 ms
  RecordingPlayers players;
  RecordingPlayers player_b;
  RecordingSharedScreen shared_screen;
  app::DomainApplication canonical{game_boundary::PlayersEndOutboundByPlayer{{PLAYER_A, players}, {PLAYER_B, player_b}},
                                   shared_screen,
                                   makeCornerRandom()};
  const arena_authority::RoundSetup setup = makeLanes({Point{5, 2}, Point{7, 2}});
  app::TestAccess::startWithSetup(canonical, PLAYER_A, setup);
  canonical.submit(app::Submit{PLAYER_A, Point{19, 2}});
  canonical.elapse(app::TimeElapsed{milliseconds{3000}});
  canonical.submit(app::Submit{PLAYER_A, Point{4, 6}});
  canonical.elapse(app::TimeElapsed{milliseconds{2200}});
  //        and a Round Authority that learns F's transmission and all steps of that history first
  round_authority::State game = std::get<0>(round_authority::observeTransmission(
      round_authority::startRound(setup.round, {PLAYER_A, PLAYER_B}), players.transmitted.at(0)));
  for (const game_boundary::StepReport& report : shared_screen.steps) {
    game = std::get<0>(round_authority::observeStep(
        std::move(game), report.step, report.activations, report.events, {PLAYER_A, PLAYER_B}));
  }

  // When: G's transmission record reaches that Round Authority after G's completion
  game = std::get<0>(round_authority::observeTransmission(std::move(game), players.transmitted.at(1)));

  // Then: its score and chain equal those of the canonical history, which banked F's points and G's handover bonus
  const round_authority::PlayerScore& canonical_score = shared_screen.views->game.players.at(PLAYER_A);
  const round_authority::PlayerScore late_score = round_authority::view(game).players.at(PLAYER_A);
  EXPECT_EQ(late_score.banked, canonical_score.banked);
  EXPECT_EQ(late_score.chain_length, canonical_score.chain_length);
  EXPECT_EQ(canonical_score.banked, 20 + 10);
}

}  // namespace orbital
}  // namespace snake
