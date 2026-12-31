# Product reasons

Why Orbital Orders behaves as it does, as far as the code can't say it. The rules and values themselves are in the
semantic artifacts.

## Points

- **Food and collision values follow classic snake**, except for food without an order.
- **Food without an order is worth less than food during one**, because eating during an order risks its points. It has
  to be worth more than eating while driving straight.
- **The handover bonus is capped**, so that a long chain doesn't decide the round alone.
- **Base and cap of the handover bonus are provisional** tuning values.

## Board

- **The board is square** (28 × 28). It looks square in the terminal, where each cell is drawn two columns wide.

## Food ids

- **An eaten food's id stays blocked for a while**, so that a player who read it has time to notice that it no longer
  names that food before it names another.

## Uplink

- **The opportunities are known in advance**, so that players can plan around the coming ones.
