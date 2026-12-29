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

namespace {

using Cells = std::vector<std::vector<char>>;

std::string repeated(const std::string& text, int count) {
  std::string result;
  for (int i = 0; i < count; ++i) {
    result += text;
  }
  return result;
}

// Header box with the title, and an info line with left-aligned game ID and right-aligned level
void printHeader(const std::string& separator, int width, const std::string& game_id, int level) {
  const std::string title = " SNAKE GAME ";
  const int padding_left = (width - static_cast<int>(title.length())) / 2;
  const int padding_right = width - static_cast<int>(title.length()) - padding_left;
  std::cout << "╔" << repeated("═", padding_left) << title << repeated("═", padding_right) << "╗\n";

  const std::string game_text = "Game: " + game_id;
  const std::string level_text = "Level: " + std::to_string(level);
  const int padding = width - static_cast<int>(game_text.length()) - static_cast<int>(level_text.length());
  std::cout << "║" << game_text << std::string(std::max(padding, 0), ' ') << level_text << "║\n";
  std::cout << "╚" << separator << "╝\n";
}

bool isInside(const Cells& cells, int x, int y) {
  return y >= 0 && y < static_cast<int>(cells.size()) && x >= 0 && x < static_cast<int>(cells[y].size());
}

// The board with its food and the alive snakes, drawn after the food so that they appear on top
Cells cellsOf(const game_boundary::ArenaView& state) {
  Cells cells(state.board.height, std::vector<char>(state.board.width, '.'));
  const auto draw_fn = [&cells](const Point& point, char cell) {
    if (isInside(cells, point.x, point.y)) {
      cells[point.y][point.x] = cell;
    }
  };
  for (const Point& food : state.food_positions) {
    draw_fn(food, '*');
  }
  for (const auto& [player_id, snake] : state.snakes) {
    if (snake_authority::alive(snake)) {
      draw_fn(snake_authority::head(snake), (player_id == PLAYER_A) ? 'A' : 'B');
      for (const Point& segment : snake_authority::tail(snake)) {
        draw_fn(segment, (player_id == PLAYER_A) ? 'a' : 'b');
      }
    }
  }
  return cells;
}

// The art centered on the cells, on a cleared box that extends the art by the paddings; its spaces show the box
Cells overlaid(Cells cells, const std::vector<std::string>& art, int padding_x, int padding_y) {
  const int height = static_cast<int>(cells.size());
  const int width = cells.empty() ? 0 : static_cast<int>(cells[0].size());
  const int art_height = static_cast<int>(art.size());
  const int art_width = static_cast<int>(art[0].length());
  const int start_y = (height - art_height) / 2;
  const int start_x = (width - art_width) / 2;

  for (int y = start_y - padding_y; y < start_y + art_height + padding_y; ++y) {
    for (int x = start_x - padding_x; x < start_x + art_width + padding_x; ++x) {
      if (isInside(cells, x, y)) {
        cells[y][x] = ' ';
      }
    }
  }
  for (int row = 0; row < art_height; ++row) {
    for (int column = 0; column < static_cast<int>(art[row].length()); ++column) {
      const int y = start_y + row;
      const int x = start_x + column;
      if (isInside(cells, x, y) && art[row][column] != ' ') {
        cells[y][x] = art[row][column];
      }
    }
  }
  return cells;
}

// The cells with box borders
void printCells(const Cells& cells, int width) {
  const std::string horizontal_line = repeated("─", width);
  std::cout << "┌" << horizontal_line << "┐\n";
  for (const std::vector<char>& row : cells) {
    std::cout << "│";
    for (const char cell : row) {
      std::cout << cell;
    }
    std::cout << "│\n";
  }
  std::cout << "└" << horizontal_line << "┘\n";
}

// Player info in a box with header; column widths: Player(10) State(5) Score(5) Length(6) Head(rest)
void printPlayers(const game_boundary::ArenaView& state, const std::string& separator) {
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
    const auto score_it = state.scores.find(player_id);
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

}  // namespace

void RendererActor::renderBoard(const game_boundary::ArenaView& state, bool show_game_over, bool show_paused) {
  // Clear screen (simple version - just add newlines)
  std::cout << "\n\n";

  // The separator matches the board width
  const std::string separator = repeated("═", state.board.width);
  printHeader(separator, state.board.width, game_id_, status_.level);

  Cells cells = cellsOf(state);
  // Overlay "GAME OVER" ASCII art if game over and flash is visible
  if (show_game_over && flash_visible_) {
    // clang-format off
    const std::vector<std::string> game_over_text = {
        " ####    ##   #   # ####     ####  #   # #### ####  ",
        "#       #  #  ## ## #       #    # #   # #    #   # ",
        "#  ##  ###### # # # ###     #    # #   # ###  ####  ",
        "#   #  #    # #   # #       #    #  # #  #    #  #  ",
        " ####  #    # #   # ####     ####    #   #### #   # ",
    };
    // clang-format on
    cells = overlaid(std::move(cells), game_over_text, 2, 2);
  }
  // Overlay pause symbol if game is paused: two vertical bars, padded more horizontally than vertically
  if (show_paused) {
    // clang-format off
    const std::vector<std::string> pause_symbol = {
        "|||||||  |||||||",
        "|||||||  |||||||",
        "|||||||  |||||||",
        "|||||||  |||||||",
        "|||||||  |||||||",
        "|||||||  |||||||",
        "|||||||  |||||||",
    };
    // clang-format on
    cells = overlaid(std::move(cells), pause_symbol, 3, 1);
  }

  printCells(cells, state.board.width);
  printPlayers(state, separator);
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
