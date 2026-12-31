#include "snake/orbital_frame.hpp"

#include <algorithm>
#include <chrono>
#include <map>

#include "domain/common/snake_authority.hpp"

namespace snake {
namespace orbital_frame {

namespace {

using orbital::OrderTransmitted;
using orbital::StepId;
using orbital::arena_authority::Food;
using orbital::game_boundary::Views;

void put(CellGrid& cells, Point p, Cell cell) {
  if (p.y >= 0 && p.y < static_cast<int>(cells.size()) && p.x >= 0 && p.x < static_cast<int>(cells[p.y].size())) {
    cells[p.y][p.x] = std::move(cell);
  }
}

// Position after one move on a wrapping board
Point stepOn(Point p, Direction move, const Board& board) {
  switch (move) {
    case Direction::UP:
      return Point{p.x, (p.y - 1 + board.height) % board.height};
    case Direction::DOWN:
      return Point{p.x, (p.y + 1) % board.height};
    case Direction::LEFT:
      return Point{(p.x - 1 + board.width) % board.width, p.y};
    case Direction::RIGHT:
      return Point{(p.x + 1) % board.width, p.y};
  }
  return p;
}

void putRoute(CellGrid& cells,
              Point head,
              const std::vector<Direction>& route,
              const Board& board,
              CellRole role,
              const PlayerId& player) {
  Point p = head;
  for (const Direction move : route) {
    p = stepOn(p, move, board);
    put(cells, p, Cell{role, player});
  }
}

// Board cells, drawn lowest precedence first so that later cells cover earlier ones
CellGrid buildCells(const Views& views) {
  const Board& board = views.arena.board;
  CellGrid cells(board.height, std::vector<Cell>(board.width));

  for (const auto& [player, route] : views.selected_routes) {
    putRoute(
        cells, snake_authority::head(views.arena.snakes.at(player)), route, board, CellRole::SELECTED_ROUTE, player);
  }
  for (const auto& [player, route] : views.transmitted_routes) {
    putRoute(cells, snake_authority::head(views.arena.snakes.at(player)), route, board, CellRole::SENT_ROUTE, player);
  }
  for (const auto& [player, order] : views.arena.executing) {
    putRoute(cells,
             snake_authority::head(views.arena.snakes.at(player)),
             order.remaining_route,
             board,
             CellRole::ACTIVE_ROUTE,
             player);
  }
  for (const auto& [player, selection] : views.selections.selections) {
    put(cells, selection.order.target, Cell{CellRole::TARGET, player});
  }
  for (const OrderTransmitted& transmitted : views.transmitted_waiting) {
    put(cells, transmitted.target, Cell{CellRole::TARGET, transmitted.player});
  }
  for (const auto& [player, order] : views.arena.executing) {
    put(cells, order.target, Cell{CellRole::TARGET, player});
  }
  for (const auto& [player, snake] : views.arena.snakes) {
    for (const Point& segment : snake_authority::tail(snake)) {
      put(cells, segment, Cell{CellRole::SNAKE_BODY, player});
    }
    put(cells,
        snake_authority::head(snake),
        Cell{snake_authority::alive(snake) ? CellRole::SNAKE_HEAD : CellRole::DEAD_HEAD, player});
  }
  // Last, as players order by the id they read on the food
  for (const Food& food : views.arena.food) {
    put(cells, food.position, Cell{CellRole::FOOD, std::nullopt, food.id});
  }
  return cells;
}

PlayerPanel buildPanel(const Views& views, const PlayerId& player) {
  PlayerPanel panel;
  if (const auto score = views.game.players.find(player); score != views.game.players.end()) {
    panel.banked = score->second.banked;
    panel.held = score->second.held;
    panel.chain = score->second.chain_length;
    panel.next_handover = score->second.next_handover_bonus;
  }
  panel.alive = snake_authority::alive(views.arena.snakes.at(player));
  if (const auto executing = views.arena.executing.find(player); executing != views.arena.executing.end()) {
    panel.executing_target = executing->second.target;
  }
  for (const OrderTransmitted& transmitted : views.transmitted_waiting) {
    if (transmitted.player == player) {
      panel.transmitted_target = transmitted.target;
    }
  }
  if (const auto selection = views.selections.selections.find(player); selection != views.selections.selections.end()) {
    panel.selected_target = selection->second.order.target;
  }
  return panel;
}

std::vector<OverviewRow> buildOverview(const Views& views, int rows) {
  // A stretch holds the steps after from up to until
  const int last_step = views.arena.step.value;
  const int steps_of_game = views.last_step.value;
  // The next step to run, or the last step that ran once the game concluded and no step follows
  const int marked_step = views.game.result ? last_step : last_step + 1;
  std::vector<OverviewRow> overview(rows);
  for (int row = 0; row < rows; ++row) {
    const int from = steps_of_game * row / rows;
    const int until = steps_of_game * (row + 1) / rows;
    OverviewRow& stretch = overview[row];
    stretch.steps = until - from;
    stretch.opportunities = static_cast<int>(std::count_if(
        views.transmission_schedule.begin(), views.transmission_schedule.end(), [from, until](StepId opportunity) {
          return from < opportunity.value && opportunity.value <= until;
        }));
    stretch.now = from < marked_step && (marked_step <= until || row == rows - 1);
    // At the end the marked stretch shows where time stopped, so it never counts as elapsed
    stretch.elapsed = until <= last_step && !stretch.now;
  }
  return overview;
}

std::vector<LaneSlot> buildLane(const Views& views, int slots) {
  std::vector<LaneSlot> lane(slots);
  for (int slot = 0; slot < slots; ++slot) {
    const StepId step{views.arena.step.value + slot + 1};
    lane[slot].opportunity =
        std::binary_search(views.transmission_schedule.begin(), views.transmission_schedule.end(), step);
    for (const auto& [player, completion] : views.expected_completions) {
      if (step <= completion) {
        lane[slot].executing.insert(player);
      }
    }
  }
  return lane;
}

UplinkTimeline buildUplink(const Views& views) {
  const int rows = std::max(views.arena.board.height - UPLINK_LABEL_ROWS, 2);
  UplinkTimeline uplink;
  uplink.lane_span = views.step_interval * (2 * rows);
  uplink.overview = buildOverview(views, rows);
  uplink.lane = buildLane(views, 2 * rows);
  return uplink;
}

}  // namespace

Frame build(const Views& views, const std::map<PlayerId, int>& flashing_bonuses) {
  Frame frame;
  frame.cells = buildCells(views);
  frame.uplink = buildUplink(views);
  frame.remaining = views.step_interval * views.game.steps_to_time_limit;
  if (views.game.result) {
    frame.conclusion = Conclusion{views.game.result->winner};
  }
  for (const auto& [player, snake] : views.arena.snakes) {
    frame.players[player] = buildPanel(views, player);
    if (const auto outlook = views.handover_outlooks.find(player); outlook != views.handover_outlooks.end()) {
      frame.players[player].handover_outlook = outlook->second;
    }
    if (const auto flash = flashing_bonuses.find(player); flash != flashing_bonuses.end()) {
      frame.players[player].handover_flash = flash->second;
    }
  }
  return frame;
}

}  // namespace orbital_frame
}  // namespace snake
