#pragma once

#include <funkyactors/actor.hpp>
#include <funkyactors/topic.hpp>
#include <memory>
#include <optional>

#include "snake/game_messages.hpp"
#include "snake/key.hpp"
#include "snake/stdin_reader.hpp"

namespace snake {

// Import actor_core types into snake namespace for convenience
using funkyactors::Actor;
using funkyactors::PublisherPtr;
using funkyactors::TopicPtr;

/**
 * @brief Captures and processes user input
 *
 * InputActor receives input events, tags them with player ID,
 * and translates them into DirectionMsg commands.
 * Follows the imperative shell / functional core pattern:
 * - Imperative shell: processInputs() pulls chars and applies effects
 * - Functional core: pure state transformations
 */
class InputActor : public Actor<InputActor> {
 public:
  /**
   * @brief Construct a new Input Actor
   * @param ctx Actor execution context
   * @param stdin_reader Shared stdin reader (like a topic)
   * @param direction_topic Topic to publish direction changes
   * @param pause_topic Topic to publish pause toggle requests
   * @param quit_topic Topic to publish quit requests
   * @param game_id The current game ID
   */
  InputActor(ActorContext ctx,
             std::shared_ptr<StdinReader> stdin_reader,
             TopicPtr<DirectionMsg> direction_topic,
             TopicPtr<PauseToggleMsg> pause_topic,
             TopicPtr<QuitMsg> quit_topic,
             GameId game_id);

  /**
   * @brief Check if quit was requested
   */
  bool quitRequested() const { return quit_requested_; }

  /**
   * @brief Process pending input characters (imperative shell)
   *
   * Symmetric to GameEngineActor::processInputs()!
   */
  void processInputs() override;

 private:
  // Key parser state
  enum class KeyParseState {
    NORMAL,       // Waiting for any key
    SAW_ESC,      // Saw ESC (27), waiting for '['
    SAW_BRACKET,  // Saw ESC + '[', waiting for arrow key code
  };

  // Imperative shell: apply effects
  void applyEffects(std::optional<DirectionMsg> direction,
                    std::optional<PauseToggleMsg> pause,
                    std::optional<QuitMsg> quit);

  // Stage 1: Char stream → Keys (context-free parsing)
  static std::pair<std::optional<Key>, KeyParseState> tryParseKey(char ch, KeyParseState state);

  // Stage 2: Keys → Game messages (game-specific interpretation)
  std::optional<DirectionMsg> tryConvertKeyToDirectionMsg(const Key& key) const;
  std::optional<PauseToggleMsg> tryConvertKeyToPauseToggle(const Key& key) const;
  static std::optional<QuitMsg> tryConvertKeyToQuit(const Key& key);

  std::shared_ptr<StdinReader> stdin_reader_;  // Like a subscription
  PublisherPtr<DirectionMsg> direction_pub_;
  PublisherPtr<PauseToggleMsg> pause_pub_;
  PublisherPtr<QuitMsg> quit_pub_;
  GameId game_id_;

  // Actor state (like game engine state)
  KeyParseState key_parser_state_{KeyParseState::NORMAL};
  bool quit_requested_{false};
};

}  // namespace snake
