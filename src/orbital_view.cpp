#include "snake/orbital_view.hpp"

#include <algorithm>
#include <cstddef>
#include <iomanip>
#include <iterator>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "domain/common/game_primitives.hpp"
#include "domain/orbital/board_setup_policy.hpp"
#include "domain/orbital/food_policy.hpp"

namespace snake {
namespace orbital_view {

namespace {

using orbital::round_authority::HandoverOutlook;
using orbital_frame::Cell;
using orbital_frame::CellGrid;
using orbital_frame::CellRole;
using orbital_frame::Frame;
using orbital_frame::LaneSlot;
using orbital_frame::OverviewRow;
using orbital_frame::PlayerPanel;
using orbital_frame::UplinkTimeline;

// Gruvbox dark palette
namespace gruvbox {
ftxui::Color bg0() { return ftxui::Color::RGB(0x28, 0x28, 0x28); }
ftxui::Color bg2() { return ftxui::Color::RGB(0x50, 0x49, 0x45); }
ftxui::Color gray() { return ftxui::Color::RGB(0x92, 0x83, 0x74); }
ftxui::Color fg4() { return ftxui::Color::RGB(0xa8, 0x99, 0x84); }
ftxui::Color fg() { return ftxui::Color::RGB(0xeb, 0xdb, 0xb2); }
ftxui::Color green() { return ftxui::Color::RGB(0xb8, 0xbb, 0x26); }
ftxui::Color yellow() { return ftxui::Color::RGB(0xfa, 0xbd, 0x2f); }
ftxui::Color purple() { return ftxui::Color::RGB(0xd3, 0x86, 0x9b); }
ftxui::Color blue() { return ftxui::Color::RGB(0x83, 0xa5, 0x98); }
ftxui::Color fadedPurple() { return ftxui::Color::RGB(0x8f, 0x3f, 0x71); }
ftxui::Color fadedYellow() { return ftxui::Color::RGB(0xb5, 0x76, 0x14); }
}  // namespace gruvbox

ftxui::Color borderColor() { return gruvbox::blue(); }
ftxui::Color textColor() { return gruvbox::fg(); }
ftxui::Color labelColor() { return gruvbox::gray(); }
ftxui::Color foodColor() { return gruvbox::green(); }
ftxui::Color uplinkColor() { return gruvbox::fg4(); }
ftxui::Color flashTextColor() { return gruvbox::bg0(); }
ftxui::Color elapsedColor() { return gruvbox::bg2(); }

ftxui::Color playerColor(const PlayerId& player) { return player == PLAYER_A ? gruvbox::purple() : gruvbox::yellow(); }

// Faded variant of the player colour, for marks that should recede; a blend towards the background
// would turn grey in a 256 colour terminal
ftxui::Color dimmed(const PlayerId& player) {
  return player == PLAYER_A ? gruvbox::fadedPurple() : gruvbox::fadedYellow();
}

// A food's id is drawn as one digit in the second column of its cell
static_assert(orbital::food_policy::FOOD_ID_COUNT <= 10, "food ids must fit in one digit");

// Symbol of a board cell; a cell is two terminal columns wide, so that a square board looks square
std::string cellSymbol(const Cell& cell) {
  switch (cell.role) {
    case CellRole::EMPTY:
      return "  ";
    case CellRole::SELECTED_ROUTE:
    case CellRole::SENT_ROUTE:
      return "· ";
    case CellRole::ACTIVE_ROUTE:
      return "• ";
    case CellRole::FOOD:
      // Food with an id shows its digit in the second column, next to the food symbol
      return cell.food_id ? "◆" + std::to_string(cell.food_id->value) : "◆ ";
    case CellRole::TARGET:
      return "◎ ";
    case CellRole::SNAKE_BODY:
      return "● ";
    case CellRole::SNAKE_HEAD:
      return "⬤ ";
    case CellRole::DEAD_HEAD:
      return "✖ ";
  }
  return "  ";
}

ftxui::Element cellElement(const Cell& cell) {
  ftxui::Element symbol = ftxui::text(cellSymbol(cell));
  if (cell.role == CellRole::FOOD) {
    return symbol | ftxui::color(foodColor());
  }
  if (!cell.player) {
    return symbol;
  }
  if (cell.role == CellRole::SELECTED_ROUTE) {
    return symbol | ftxui::color(dimmed(*cell.player));
  }
  if (cell.role == CellRole::SNAKE_HEAD) {
    return symbol | ftxui::color(playerColor(*cell.player)) | ftxui::bold;
  }
  return symbol | ftxui::color(playerColor(*cell.player));
}

// Seconds with one decimal and no unit, e.g. "0.6"
std::string decimalSeconds(std::chrono::milliseconds duration) {
  std::ostringstream text;
  text.setf(std::ios::fixed);
  text.precision(1);
  text << static_cast<double>(duration.count()) / 1000.0;
  return text.str();
}

// Seconds with one decimal, e.g. "0.6s"
std::string seconds(std::chrono::milliseconds duration) { return decimalSeconds(duration) + "s"; }

// Minutes and seconds, e.g. "1:45"
std::string clock(std::chrono::milliseconds duration) {
  const auto total = std::chrono::duration_cast<std::chrono::seconds>(duration).count();
  std::ostringstream text;
  text << total / 60 << ":" << std::setw(2) << std::setfill('0') << total % 60;
  return text.str();
}

// One column of space between a box's border and its content
ftxui::Element padded(ftxui::Element content) {
  return ftxui::hbox({ftxui::text(" "), std::move(content), ftxui::text(" ")});
}

// Rounded box whose title starts after one line character of the top border, e.g. "╭─ Title ───╮"
// The border is drawn in a muted colour; title and content are drawn over it in the text colour,
// where their own colours, such as the snakes', take precedence
ftxui::Element box(ftxui::Element title,
                   ftxui::Element content,
                   ftxui::Color border = borderColor(),
                   ftxui::Color text = textColor()) {
  ftxui::Element framed_title =
      ftxui::hbox({ftxui::text("─ "), std::move(title) | ftxui::color(text), ftxui::text(" ")});
  return ftxui::window(std::move(framed_title), padded(std::move(content) | ftxui::color(text))) | ftxui::color(border);
}

// Player whose just granted handover lights up the board, if any
std::optional<PlayerId> flashingPlayer(const Frame& frame) {
  for (const auto& [player, panel] : frame.players) {
    if (panel.handover_flash) {
      return player;
    }
  }
  return std::nullopt;
}

std::string targetText(Point target) { return "(" + std::to_string(target.x) + "," + std::to_string(target.y) + ")"; }

std::string statusText(const Frame& frame) {
  if (!frame.conclusion) {
    return clock(frame.remaining) + " left";
  }
  if (!frame.conclusion->winner) {
    return "Game over: draw";
  }
  return "Game over: " + *frame.conclusion->winner + " wins";
}

// The board in its box
ftxui::Element board(const std::string& title, const CellGrid& grid, ftxui::Color border) {
  std::vector<ftxui::Element> rows;
  for (const auto& row : grid) {
    std::vector<ftxui::Element> cells;
    cells.reserve(row.size());
    for (const Cell& cell : row) {
      cells.push_back(cellElement(cell));
    }
    rows.push_back(ftxui::hbox(std::move(cells)));
  }
  return box(ftxui::text(title), ftxui::vbox(std::move(rows)), border);
}

ftxui::Element board(const Frame& frame) {
  const std::optional<PlayerId> flashing = flashingPlayer(frame);
  return board("Orbital Orders · " + statusText(frame), frame.cells, flashing ? playerColor(*flashing) : borderColor());
}

ftxui::Element emptyBoard() {
  using orbital::board_setup_policy::BOARD;
  return board("Orbital Orders", CellGrid(BOARD.height, std::vector<Cell>(BOARD.width)), borderColor());
}

// A QR code, one row of modules per line of text and two columns per module, so that a module looks square. Drawn from
// background colour only: a terminal fills a cell's background exactly, but may draw a half block such as '▀' short of
// half the cell, which cuts the modules apart so that a camera reads no code (Terminal.app). Always black on white,
// whatever the terminal's colours: many scanners read no light code on a dark ground.
ftxui::Element qrCode(const QrModules& modules) {
  const auto color_of_module = [](bool dark) {
    return dark ? ftxui::Color::RGB(0, 0, 0) : ftxui::Color::RGB(255, 255, 255);
  };
  std::vector<ftxui::Element> lines;
  lines.reserve(modules.size());
  for (const std::vector<bool>& row : modules) {
    std::vector<ftxui::Element> line;
    line.reserve(row.size());
    for (const bool dark : row) {
      line.push_back(ftxui::text("  ") | ftxui::bgcolor(color_of_module(dark)));
    }
    lines.push_back(ftxui::hbox(std::move(line)));
  }
  return ftxui::vbox(std::move(lines));
}

ftxui::Element textLines(const std::vector<std::string>& lines) {
  std::vector<ftxui::Element> elements;
  elements.reserve(lines.size());
  for (const std::string& line : lines) {
    elements.push_back(ftxui::text(line));
  }
  return ftxui::vbox(std::move(elements));
}

// Who has joined and whom the game waits for, a line per player
ftxui::Element seatLines(const LobbyScreen& lobby_screen) {
  std::vector<ftxui::Element> lines;
  const auto add_line_fn = [&lines](const PlayerId& player, const std::string& text) {
    lines.push_back(ftxui::hbox({ftxui::text("● ") | ftxui::color(playerColor(player)), ftxui::text(text)}));
  };
  for (const PlayerId& player : lobby_screen.joined) {
    add_line_fn(player, player + " has joined");
  }
  for (const PlayerId& player : lobby_screen.awaited) {
    add_line_fn(player, "Waiting for " + player);
  }
  return ftxui::vbox(std::move(lines));
}

// Shade of an overview stretch by the share of its steps that are opportunities, e.g. "▓▓"
std::string densityShade(const OverviewRow& row) {
  if (row.opportunities == 0 || row.steps == 0) {
    return "  ";
  }
  const int share = 100 * row.opportunities / row.steps;
  if (share >= 75) {
    return "██";
  }
  if (share >= 40) {
    return "▓▓";
  }
  if (share >= 20) {
    return "▒▒";
  }
  return "░░";
}

// Half block for two steps sharing a cell: the earlier step in the lower half, the later in the upper
std::string halfBlock(bool lower, bool upper) {
  if (lower && upper) {
    return "█";
  }
  if (lower) {
    return "▄";
  }
  if (upper) {
    return "▀";
  }
  return " ";
}

// Bar for steps an executing order still runs, two steps sharing a cell as in halfBlock
std::string barLine(bool lower, bool upper) {
  if (lower && upper) {
    return "┃";
  }
  if (lower) {
    return "╻";
  }
  if (upper) {
    return "╹";
  }
  return " ";
}

// A player's lane cell: the remaining execution of the player's order as a bar up to its expected arrival
ftxui::Element playerLaneCell(const PlayerId& player, const LaneSlot& lower, const LaneSlot& upper) {
  return ftxui::text(barLine(lower.executing.count(player) > 0, upper.executing.count(player) > 0)) |
         ftxui::color(playerColor(player));
}

// One timeline row: the overview stretch with the now marker, the separator, and the lane cell with
// the opportunities and each player's expected arrival, e.g. "▶▓▓ ┆ █ ▄  "
ftxui::Element timelineRow(const OverviewRow& stretch,
                           const LaneSlot& lower,
                           const LaneSlot& upper,
                           const std::vector<PlayerId>& players) {
  std::vector<ftxui::Element> parts{
      ftxui::text(stretch.now ? "▶" : " ") | ftxui::color(textColor()) | ftxui::bold,
      ftxui::text(densityShade(stretch)) | ftxui::color(stretch.elapsed ? elapsedColor() : uplinkColor()),
      ftxui::text(" ┆ ") | ftxui::color(labelColor()),
      ftxui::text(halfBlock(lower.opportunity, upper.opportunity) + halfBlock(lower.opportunity, upper.opportunity)) |
          ftxui::color(textColor()),
  };
  for (const PlayerId& player : players) {
    parts.push_back(ftxui::text(" "));
    parts.push_back(playerLaneCell(player, lower, upper));
  }
  return ftxui::hbox(std::move(parts));
}

// The uplink: the whole game from bottom to top beside the coming steps from bottom to top, a step per half row
ftxui::Element uplink(const UplinkTimeline& timeline, const std::vector<PlayerId>& players) {
  std::vector<ftxui::Element> rows{
      ftxui::text("end ┆ +" + seconds(timeline.lane_span)) | ftxui::color(labelColor()),
  };
  const int timeline_rows = static_cast<int>(timeline.overview.size());
  for (int row = timeline_rows - 1; row >= 0; --row) {
    rows.push_back(timelineRow(timeline.overview.at(row),
                               timeline.lane.at(2 * static_cast<std::size_t>(row)),
                               timeline.lane.at((2 * static_cast<std::size_t>(row)) + 1),
                               players));
  }
  rows.push_back(ftxui::text("0:00┆ now") | ftxui::color(labelColor()));
  return box(ftxui::text("Transmission"), ftxui::vbox(std::move(rows)));
}

// The player's orders, latest stage first: the one executing, the one sent, the one waiting to be sent
std::vector<ftxui::Element> orderLines(const PlayerPanel& panel, ftxui::Color selected_color) {
  if (!panel.alive) {
    return {ftxui::text("dead")};
  }
  std::vector<ftxui::Element> lines{
      ftxui::text(panel.executing_target ? "active   " + targetText(*panel.executing_target) : "no active order"),
  };
  if (panel.transmitted_target) {
    lines.push_back(ftxui::text("sent     " + targetText(*panel.transmitted_target)));
  }
  if (panel.selected_target) {
    lines.push_back(ftxui::text("selected " + targetText(*panel.selected_target)) | ftxui::color(selected_color));
  }
  if (panel.handover_outlook == HandoverOutlook::CHOOSE_NOW) {
    lines.push_back(ftxui::text("handover window: choose now") | ftxui::bold);
  } else if (panel.handover_outlook == HandoverOutlook::SUCCESSOR_READY) {
    lines.push_back(ftxui::text("successor ready") | ftxui::bold);
  }
  return lines;
}

ftxui::Element playerPanel(const PlayerId& player, const PlayerPanel& panel, int width) {
  std::vector<ftxui::Element> lines{
      ftxui::text(std::to_string(panel.banked) + " pts   +" + std::to_string(panel.held) + " held"),
      ftxui::text("chain " + std::to_string(panel.chain) + "   next handover +" + std::to_string(panel.next_handover)),
  };
  // A just granted handover lights the panel up in the player's colour, with all text dark on it
  const bool flashing = panel.handover_flash.has_value();
  for (ftxui::Element& line : orderLines(panel, flashing ? flashTextColor() : labelColor())) {
    lines.push_back(std::move(line));
  }
  if (flashing) {
    lines.push_back(ftxui::text("HANDOVER +" + std::to_string(*panel.handover_flash)) | ftxui::bold);
    ftxui::Element title = ftxui::text("● " + player) | ftxui::bold;
    return box(std::move(title), ftxui::vbox(std::move(lines)), playerColor(player), flashTextColor()) |
           ftxui::bgcolor(playerColor(player)) | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, width);
  }
  ftxui::Element title = ftxui::hbox({
      ftxui::text("●") | ftxui::color(playerColor(player)),
      ftxui::text(" " + player),
  });
  return box(std::move(title), ftxui::vbox(std::move(lines))) | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, width);
}

ftxui::Element keyHelpLine(const KeyHelp& key_help) {
  std::vector<ftxui::Element> parts{ftxui::text(" ")};
  for (auto entry = key_help.begin(); entry != key_help.end(); ++entry) {
    if (entry->player) {
      parts.push_back(ftxui::text("●") | ftxui::color(playerColor(*entry->player)));
      parts.push_back(ftxui::text(" "));
    }
    parts.push_back(ftxui::text(entry->text));
    if (std::next(entry) != key_help.end()) {
      parts.push_back(ftxui::text(entry->player ? "     " : "   "));
    }
  }
  return ftxui::hbox(std::move(parts)) | ftxui::color(labelColor());
}

}  // namespace

ftxui::Element draw(const LobbyScreen& lobby_screen, const KeyHelp& key_help) {
  ftxui::Element joining = ftxui::vbox({
      qrCode(lobby_screen.page_code),
      ftxui::text(""),
      textLines(lobby_screen.address_lines),
      ftxui::text(""),
      seatLines(lobby_screen),
  });
  return ftxui::vbox({
      ftxui::hbox({emptyBoard(), std::move(joining)}),
      textLines(lobby_screen.notes),
      keyHelpLine(key_help),
  });
}

ftxui::Element draw(const Frame& frame, const KeyHelp& key_help) {
  std::vector<PlayerId> players;
  players.reserve(frame.players.size());
  for (const auto& [player, panel] : frame.players) {
    players.push_back(player);
  }
  ftxui::Element top = ftxui::hbox({board(frame), uplink(frame.uplink, players)});
  top->ComputeRequirement();

  // The player panels share the width of the board and uplink; the last one takes the
  // remainder, so that they end exactly below the uplink
  const int total_width = top->requirement().min_x;
  const int panel_count = std::max(static_cast<int>(frame.players.size()), 1);
  const int panel_width = total_width / panel_count;
  std::vector<ftxui::Element> panels;
  int index = 0;
  for (const auto& [player, panel] : frame.players) {
    const bool is_last = ++index == panel_count;
    panels.push_back(
        playerPanel(player, panel, is_last ? total_width - (panel_width * (panel_count - 1)) : panel_width));
  }
  return ftxui::vbox({
      std::move(top),
      ftxui::hbox(std::move(panels)),
      keyHelpLine(key_help),
  });
}

}  // namespace orbital_view
}  // namespace snake
