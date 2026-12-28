#include "snake/renderer_actor.hpp"

#include <algorithm>
#include <chrono>
#include <funkyactors/timer/timer.hpp>
#include <iomanip>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

#include "domain/common/snake_authority.hpp"
#include "snake/control_messages.hpp"
#include "snake/process_helpers.hpp"

namespace snake {

using funkyactors::make_periodic_command;

RendererActor::RendererActor(ActorContext ctx,
                             TopicPtr<RenderableStateMsg> state_topic,
                             TopicPtr<GameOverMsg> gameover_topic,
                             TopicPtr<GameStateMetadataMsg> metadata_topic,
                             TimerFactoryPtr timer_factory)
    : Actor{ctx},
      state_sub_{create_sub(std::move(state_topic))},
      gameover_sub_{create_sub(std::move(gameover_topic))},
      metadata_sub_{create_sub(std::move(metadata_topic))},
      flash_timer_{create_timer<FlashTimer>(std::move(timer_factory))} {}

void RendererActor::processInputs() {
  // Process all pending state updates
  while (auto msg = state_sub_->tryTakeMessage()) {
    onRenderableState(*msg);
  }

  // Process game over messages
  while (auto msg = gameover_sub_->tryTakeMessage()) {
    onGameOver(*msg);
  }

  // Process game state metadata (level, pause state)
  while (auto msg = metadata_sub_->tryTakeMessage()) {
    onGameStateMetadata(*msg);
  }

  // Process flash timer events
  processEvent(flash_timer_, [&](const FlashTimerElapsedEvent&) { onFlashTimer(); });
}

void RendererActor::onRenderableState(const RenderableStateMsg& msg) {
  last_state_ = msg.view;
  renderBoard(*last_state_, false, status_.paused);
}

void RendererActor::onGameStateMetadata(const GameStateMetadataMsg& msg) {
  game_id_ = msg.game_id;
  status_ = msg.status;
  // Re-render if we have state (to show updated level/pause state)
  if (last_state_ && !last_state_->snakes.empty()) {
    renderBoard(*last_state_, game_over_active_, status_.paused);
  }
}

void RendererActor::renderBoard(const game_boundary::ArenaView& state, bool show_game_over, bool show_paused) {
  // Clear screen (simple version - just add newlines)
  std::cout << "\n\n";

  // Calculate separator width based on board width
  const int board_width = state.board.width;
  const int separator_width = board_width;  // Match the board width

  // Create separator line with box drawing characters
  std::string separator;
  for (int i = 0; i < separator_width; ++i) {
    separator += "═";
  }

  // Header box with title
  const std::string title = " SNAKE GAME ";
  const int padding_left = (separator_width - static_cast<int>(title.length())) / 2;
  const int padding_right = separator_width - static_cast<int>(title.length()) - padding_left;
  std::string title_padding_left;
  std::string title_padding_right;
  for (int i = 0; i < padding_left; ++i) {
    title_padding_left += "═";
  }
  for (int i = 0; i < padding_right; ++i) {
    title_padding_right += "═";
  }
  std::cout << "╔" << title_padding_left << title << title_padding_right << "╗\n";

  // Create info line with left-aligned game ID and right-aligned level
  const std::string game_text = "Game: " + game_id_;
  const std::string level_text = "Level: " + std::to_string(status_.level);
  const int padding = separator_width - static_cast<int>(game_text.length()) - static_cast<int>(level_text.length());

  std::cout << "║" << game_text << std::string(std::max(padding, 0), ' ') << level_text << "║\n";
  std::cout << "╚" << separator << "╝\n";

  // Create board
  std::vector<std::vector<char>> board(state.board.height, std::vector<char>(state.board.width, '.'));

  // Draw food items
  for (const Point& food : state.food_positions) {
    if (food.y >= 0 && food.y < state.board.height && food.x >= 0 && food.x < state.board.width) {
      board[food.y][food.x] = '*';
    }
  }

  // Draw snakes (drawn after food so snakes appear on top)
  for (const auto& [player_id, snake] : state.snakes) {
    if (snake_authority::alive(snake)) {
      // Draw head
      const Point h = snake_authority::head(snake);
      if (h.y >= 0 && h.y < state.board.height && h.x >= 0 && h.x < state.board.width) {
        board[h.y][h.x] = (player_id == PLAYER_A) ? 'A' : 'B';
      }

      // Draw tail
      for (const Point& segment : snake_authority::tail(snake)) {
        if (segment.y >= 0 && segment.y < state.board.height && segment.x >= 0 && segment.x < state.board.width) {
          board[segment.y][segment.x] = (player_id == PLAYER_A) ? 'a' : 'b';
        }
      }
    }
  }

  // Overlay "GAME OVER" ASCII art if game over and flash is visible
  if (show_game_over && flash_visible_) {
    // ASCII art for "GAME OVER" (5 lines, ~50 chars wide)
    // clang-format off
    std::vector<std::string> game_over_text = {
        " ####    ##   #   # ####     ####  #   # #### ####  ",
        "#       #  #  ## ## #       #    # #   # #    #   # ",
        "#  ##  ###### # # # ###     #    # #   # ###  ####  ",
        "#   #  #    # #   # #       #    #  # #  #    #  #  ",
        " ####  #    # #   # ####     ####    #   #### #   # "
    };
    // clang-format on

    // Calculate starting position to center the text
    const int text_height = static_cast<int>(game_over_text.size());
    const int text_width = static_cast<int>(game_over_text[0].length());
    const int start_y = (state.board.height - text_height) / 2;
    const int start_x = (state.board.width - text_width) / 2;

    // Add padding for the background box
    const int padding = 2;
    const int box_start_y = start_y - padding;
    const int box_end_y = start_y + text_height + padding - 1;
    const int box_start_x = start_x - padding;
    const int box_end_x = start_x + text_width + padding - 1;

    // First, draw a background box (clear the area)
    for (int y = box_start_y; y <= box_end_y; ++y) {
      if (y >= 0 && y < state.board.height) {
        for (int x = box_start_x; x <= box_end_x; ++x) {
          if (x >= 0 && x < state.board.width) {
            board[y][x] = ' ';
          }
        }
      }
    }

    // Then overlay the text on top
    for (size_t i = 0; i < game_over_text.size(); ++i) {
      const int y = start_y + static_cast<int>(i);
      if (y >= 0 && y < state.board.height) {
        for (size_t j = 0; j < game_over_text[i].length(); ++j) {
          const int x = start_x + static_cast<int>(j);
          if (x >= 0 && x < state.board.width && game_over_text[i][j] != ' ') {
            board[y][x] = game_over_text[i][j];
          }
        }
      }
    }
  }

  // Overlay pause symbol if game is paused
  if (show_paused) {
    // Pause symbol: two vertical bars using ASCII
    // clang-format off
    std::vector<std::string> pause_symbol = {
        "|||||||  |||||||",
        "|||||||  |||||||",
        "|||||||  |||||||",
        "|||||||  |||||||",
        "|||||||  |||||||",
        "|||||||  |||||||",
        "|||||||  |||||||"
    };
    // clang-format on

    // Calculate starting position to center the symbol
    const int symbol_height = static_cast<int>(pause_symbol.size());
    const int symbol_width = static_cast<int>(pause_symbol[0].length());
    const int start_y = (state.board.height - symbol_height) / 2;
    const int start_x = (state.board.width - symbol_width) / 2;

    // Add padding for the background box (horizontal more than vertical)
    const int padding_horizontal = 3;
    const int padding_vertical = 1;
    const int box_start_y = start_y - padding_vertical;
    const int box_end_y = start_y + symbol_height + padding_vertical - 1;
    const int box_start_x = start_x - padding_horizontal;
    const int box_end_x = start_x + symbol_width + padding_horizontal - 1;

    // First, draw a background box (clear the area)
    for (int y = box_start_y; y <= box_end_y; ++y) {
      if (y >= 0 && y < state.board.height) {
        for (int x = box_start_x; x <= box_end_x; ++x) {
          if (x >= 0 && x < state.board.width) {
            board[y][x] = ' ';
          }
        }
      }
    }

    // Then overlay the pause symbol on top
    for (size_t i = 0; i < pause_symbol.size(); ++i) {
      const int y = start_y + static_cast<int>(i);
      if (y >= 0 && y < state.board.height) {
        for (size_t j = 0; j < pause_symbol[i].length(); ++j) {
          const int x = start_x + static_cast<int>(j);
          if (x >= 0 && x < state.board.width && pause_symbol[i][j] != ' ') {
            board[y][x] = pause_symbol[i][j];
          }
        }
      }
    }
  }

  // Print board with box borders
  std::string horizontal_line;
  for (int i = 0; i < board_width; ++i) {
    horizontal_line += "─";
  }
  std::cout << "┌" << horizontal_line << "┐\n";
  for (int y = 0; y < state.board.height; ++y) {
    std::cout << "│";
    for (int x = 0; x < state.board.width; ++x) {
      std::cout << board[y][x];
    }
    std::cout << "│\n";
  }
  std::cout << "└" << horizontal_line << "┘\n";

  // Print player info in a box with header
  // Column widths: Player(10) State(5) Score(5) Length(6) Head(rest)
  std::cout << "╔" << separator << "╗\n";
  std::cout << "║" << std::left << std::setw(10) << "Player" << " │ " << std::setw(5) << "State"
            << " │ " << std::right << std::setw(5) << "Score"
            << " │ " << std::setw(6) << "Length"
            << " │ " << std::left << std::setw(22) << "Head"
            << "║\n";
  // Create separator: 10+3+5+3+5+3+6+3+22 = 60
  std::cout << "╟───────────┼───────┼───────┼────────┼───────────────────────╢\n";
  for (const auto& [player_id, snake] : state.snakes) {
    int score = 0;
    auto score_it = state.scores.find(player_id);
    if (score_it != state.scores.end()) {
      score = score_it->second;
    }
    std::cout << "║";
    std::cout << std::left << std::setw(10) << player_id << " │ " << std::setw(5)
              << (snake_authority::alive(snake) ? "ALIVE" : "DEAD") << " │ " << std::right << std::setw(5) << score
              << " │ " << std::setw(6) << snake_authority::length(snake) << " │ " << std::setw(2)
              << snake_authority::head(snake).x << "," << std::left << std::setw(2) << snake_authority::head(snake).y
              << std::string(17, ' ');
    std::cout << "║\n";
  }
  std::cout << "╚" << separator << "╝\n";
}

void RendererActor::onGameOver(const GameOverMsg& /* msg */) {
  game_over_active_ = true;
  flash_visible_ = true;

  // Start flash timer (750ms interval for flashing effect)
  flash_timer_->execute_command(make_periodic_command<FlashTimerTag>(std::chrono::milliseconds(750)));

  // Re-render the last state with "GAME OVER" overlay; there is nothing to draw before the first state
  if (last_state_) {
    renderBoard(*last_state_, true, status_.paused);
  }
}

void RendererActor::onFlashTimer() {
  if (!game_over_active_) {
    return;
  }

  // Toggle flash visibility
  flash_visible_ = !flash_visible_;

  // Re-render with current flash state
  if (last_state_) {
    renderBoard(*last_state_, true, status_.paused);
  }
}

}  // namespace snake
