# The food view names no step

`FoodView` tells which food the players can name by id. Unlike `SelectionView` and `HandoverOutlookView`, it doesn't say
since which step it holds.

## Why

- **What it tells doesn't depend on when it is read.** A food never moves and keeps its id while it lies on the board.
- **An outdated view doesn't name the wrong food for a while.** An eaten food's id is blocked before other food takes
  it, so until then the id names no food rather than another.
