#pragma once

#include <optional>
#include <set>
#include <string>
#include <vector>

#include "domain/common/players.hpp"
#include "ftxui/dom/elements.hpp"
#include "snake/orbital_frame.hpp"

namespace snake {
namespace orbital_view {

/**
 * Orbital View - how the Orbital Orders terminal looks
 *
 * Imperative-shell helper without game meaning: it draws an Orbital Frame as FTXUI elements.
 * Layout: the board, titled with the time left or the result; right of it the uplink: two timelines
 * from bottom to top: the whole game, each row shaded by the share of its steps that are opportunities
 * ('░▒▓█', elapsed rows dimmed, '▶' at now), and beside it the coming steps, a step per half row,
 * with '▀▄█' for opportunities and, in the players' colours, a bar '┃' for the remaining execution of
 * their orders up to the expected arrival; below them a panel per player and the key help the caller supplies. Each
 * board cell is two columns wide, so that a square board looks square. Colours come from the Gruvbox dark palette: blue
 * borders, a grey uplink, purple and yellow snakes. Cell symbols, in the colour of their player: '●' snake, '⬤' head,
 * '✖' head of a dead snake, '·' selected route (faded), '·' sent route, '•' executing route, '◎' target; '◆' food in
 * green, followed by its id if it has one, e.g. '◆3'.
 */

/**
 * @brief Keys and what they do, marked in the colour of the player they belong to, if any
 */
struct KeyHelpEntry {
  std::optional<PlayerId> player;
  std::string text;  // e.g. "1 to 0" or "Esc quit"
};

/**
 * @brief The key help, in the order it is shown; a player's entry stands further apart from the next
 */
using KeyHelp = std::vector<KeyHelpEntry>;

/**
 * @brief Whether each module of a QR code is dark, row by row, with the light margin a scanner needs around it
 */
using QrModules = std::vector<std::vector<bool>>;

/**
 * @brief What the screen shows in the lobby before the game starts, while there is no frame to draw
 */
struct LobbyScreen {
  QrModules page_code;                     // Empty if there is no page to open
  std::vector<std::string> address_lines;  // Where to join, below the code
  std::set<PlayerId> joined;
  std::vector<PlayerId> awaited;
  std::vector<std::string> notes;  // Lines of text below the board
};

/**
 * @brief Draw the screen of the lobby before the game starts
 *
 * @param lobby_screen What to show
 * @param key_help Key help below the notes, as a frame shows it
 * @return The whole screen: the empty board, right of it in place of the uplink the code, the address and who has
 *         joined, below them the notes and the key help
 */
ftxui::Element draw(const LobbyScreen& lobby_screen, const KeyHelp& key_help);

/**
 * @brief Draw one frame
 *
 * @param frame Frame to draw
 * @param key_help Key help below the player panels
 * @return The whole screen: board with uplink, player panels and key help
 */
ftxui::Element draw(const orbital_frame::Frame& frame, const KeyHelp& key_help);

}  // namespace orbital_view
}  // namespace snake
