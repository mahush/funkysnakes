#pragma once

#include <asio.hpp>
#include <chrono>
#include <funkyactors/actor.hpp>
#include <funkyactors/subscription.hpp>
#include <funkyactors/timer/timer.hpp>
#include <funkyactors/topic.hpp>
#include <memory>
#include <optional>

#include "domain/classic/classic_game_lifecycle_authority.hpp"
#include "snake/control_messages.hpp"
#include "snake/engine_manager_messages.hpp"
#include "snake/game_messages.hpp"

namespace snake {

// Import actor_core types into snake namespace for convenience
using funkyactors::Actor;
using funkyactors::make_cancel_command;
using funkyactors::make_periodic_command;
using funkyactors::make_single_shot_command;
using funkyactors::PublisherPtr;
using funkyactors::SubscriptionPtr;
using funkyactors::Timer;
using funkyactors::TimerCommand;
using funkyactors::TimerElapsedEvent;
using funkyactors::TimerFactoryPtr;
using funkyactors::TopicPtr;

// Timer type definitions for GameManagerActor
struct RepositionTimerTag {};
using RepositionTimerElapsedEvent = TimerElapsedEvent<RepositionTimerTag>;
using RepositionTimerCommand = TimerCommand<RepositionTimerTag>;
using RepositionTimer = Timer<RepositionTimerElapsedEvent, RepositionTimerCommand>;
using RepositionTimerPtr = std::shared_ptr<RepositionTimer>;

struct LevelTimerTag {};
using LevelTimerElapsedEvent = TimerElapsedEvent<LevelTimerTag>;
using LevelTimerCommand = TimerCommand<LevelTimerTag>;
using LevelTimer = Timer<LevelTimerElapsedEvent, LevelTimerCommand>;
using LevelTimerPtr = std::shared_ptr<LevelTimer>;

/**
 * @brief Coordinates game lifecycle and sessions
 *
 * GameManagerActor realizes the Classic Game Lifecycle Authority: it feeds messages and
 * cadence timer events into the Authority's transitions and carries out the returned
 * intents (clock commands, tick rate changes, reposition triggers, game over).
 */
class GameManagerActor : public Actor<GameManagerActor> {
 public:
  /**
   * @brief Construct a new Game Manager
   * @param ctx Actor execution context
   * @param clock_topic Topic to publish game clock control commands
   * @param startgame_topic Topic to subscribe for start game commands
   * @param reposition_topic Topic to publish food reposition triggers
   * @param metadata_topic Topic to publish game state metadata (level, pause state)
   * @param tickrate_topic Topic to publish tick rate changes
   * @param alivests_topic Topic to subscribe for player alive states
   * @param summary_req_topic Topic to publish game state summary requests
   * @param summary_resp_topic Topic to subscribe for game state summary responses
   * @param gameover_topic Topic to publish game over notifications
   * @param pause_topic Topic to subscribe for pause toggle requests
   * @param timer_factory Factory for creating timers
   */
  GameManagerActor(ActorContext ctx,
                   TopicPtr<GameClockCommandMsg> clock_topic,
                   TopicPtr<StartGameMsg> startgame_topic,
                   TopicPtr<FoodRepositionTriggerMsg> reposition_topic,
                   TopicPtr<GameStateMetadataMsg> metadata_topic,
                   TopicPtr<TickRateChangeMsg> tickrate_topic,
                   TopicPtr<PlayerAliveStatesMsg> alivests_topic,
                   TopicPtr<GameStateSummaryRequestMsg> summary_req_topic,
                   TopicPtr<GameStateSummaryResponseMsg> summary_resp_topic,
                   TopicPtr<GameOverMsg> gameover_topic,
                   TopicPtr<PauseToggleMsg> pause_topic,
                   const TimerFactoryPtr& timer_factory);

  // Process messages from subscribed topics
  void processInputs() override;

 private:
  void onStartGame(const StartGameMsg& msg);
  void onPlayerAliveStates(const PlayerAliveStatesMsg& msg);
  void onSummaryResponse(const GameStateSummaryResponseMsg& response);
  void onPauseToggle(const PauseToggleMsg& msg);
  void onRepositionTimer();
  void onLevelTimer();
  void publishMetadata();
  void executeClockIntent(classic_game_lifecycle_authority::ClockIntent clock,
                          std::optional<classic_game_lifecycle_authority::StepIntervalIntent> interval = std::nullopt);
  void executeCadenceIntent(classic_game_lifecycle_authority::CadenceIntent cadence);
  void freezeCadences();
  void resumeCadences();

  // Publishers for sending messages
  PublisherPtr<GameClockCommandMsg> clock_pub_;
  PublisherPtr<FoodRepositionTriggerMsg> reposition_pub_;
  PublisherPtr<GameStateMetadataMsg> metadata_pub_;
  PublisherPtr<TickRateChangeMsg> tickrate_pub_;
  PublisherPtr<GameStateSummaryRequestMsg> summary_req_pub_;
  PublisherPtr<GameOverMsg> gameover_pub_;

  // Subscriptions for pulling messages
  SubscriptionPtr<StartGameMsg> startgame_sub_;
  SubscriptionPtr<PlayerAliveStatesMsg> alive_states_sub_;
  SubscriptionPtr<GameStateSummaryResponseMsg> summary_resp_sub_;
  SubscriptionPtr<PauseToggleMsg> pause_sub_;

  // Timers
  RepositionTimerPtr reposition_timer_;
  LevelTimerPtr level_timer_;

  // Cadence bookkeeping: game time stops while paused, so the remaining part of each
  // period is kept across a pause (the timers cannot report it themselves)
  using Clock = std::chrono::steady_clock;
  Clock::time_point level_period_start_;
  Clock::time_point reposition_period_start_;
  std::chrono::milliseconds level_period_remaining_{0};
  std::chrono::milliseconds reposition_period_remaining_{0};

  // Lifecycle state owned by the Classic Game Lifecycle Authority
  classic_game_lifecycle_authority::State lifecycle_;

  // Realization state: message routing and the conclusion awaiting the engine's final scores
  GameId game_id_;
  std::optional<classic_game_lifecycle_authority::ConcludeIntent> pending_conclusion_;
};

}  // namespace snake
