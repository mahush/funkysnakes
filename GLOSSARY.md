# funkysnakes Glossary

The project's own vocabulary: the words of its two games and of the parts that realize, show and test them. In *classic
snake* two players steer their snakes turn by turn at a rising speed; in *Orbital Orders* they send their snakes to
positions, over a connection that is open only at times. One word per concept, in code, comments, commits and
conversations.

- **Status:** derived from the code by the `glossary-bootstrap` skill. A definition is inferred unless its entry has a
  `_Confirmed_` line. The *FunkyPosts Blog Glossary* named there is the author's terminology note.
- **Levels:** domain terms say what the games mean and use no technical term; technical terms say how the project
  realizes them.
- **Layout:** that of the `domain-modeling` skill. The two levels and the `_Code_`, `_Open_` and `_Confirmed_` lines are
  deliberate additions; keep them when editing.
- **Owners and guarantees by name** (*Round Authority*, *Routing Policy*) have no entry: the code declares them with
  `@esa role`, and the `esa-explore` skill finds them and what each decides.
- **More on some technical terms:** `esa` and `esa-explore` skills (Executable Semantic Architecture),
  `functional-programming` skill (lens, view and decorator names), `actor-patterns` skill (actors and topics),
  `README.md` and `architecture_concepts.md` (functional core, opaque state).

## Domain

### Both games

**Direction**:
One of the four ways a snake can go: up, down, left or right.
_Avoid_: heading, which is the one the snake goes now
_Code_: `Direction`

**Turn**:
A change of the **heading** to the left or right. Going on in the same **direction** or straight back is none.
_Avoid_: move, which is one step forward
_Code_: `Steer`

**Eat**:
To reach food with the **head**: the food disappears and the snake grows. Classic snake pays points for it at once.
_Avoid_: collection, which in Orbital Orders also says under which order it happened
_Code_: `FoodEaten`, `handleFoodEating`

**Player**:
One of the two people who play, each with a snake of their own. A player still belongs to the game after their snake
died.
_Avoid_: user, client
_Code_: `PlayerId`, `PLAYER_A`, `PLAYER_B`

**Snake**:
What a player controls: a head and the connected **segments** behind it. It lives or is dead, and a dead snake never
moves again.
_Code_: `Snake`, `snake_authority`

**Head** / **Tail**:
The first **segment** of a snake, which alone can eat and **bite**, and all the others behind it. A snake always has a
head; its tail can be empty.
_Avoid_: body for the tail; the body includes the head
_Code_: `head`, `tail`

**Board**:
The rectangle of **cells** a game takes place on. Its size is fixed for the whole game.
_Avoid_: field, map
_Code_: `Board`, `BOARD`

**Cell**:
One place on the **board**. It holds at most one **food**.
_Avoid_: tile, square
_Code_: `Point`

**Food**:
What a snake eats to grow and to earn points. It lies on one **cell** and never moves by itself.
_Avoid_: item, apple
_Code_: `FoodPositions`, `food_positions`

**Free cell**:
A **cell** with neither a snake nor **food**; new food is only placed there.
_Code_: `generateRandomFoodPosition`

**Grow**:
To move one **step** without giving up the last **segment**, which happens when the **head** reaches **food**.
_Code_: `grow`

**Move**:
To advance the **head** by one **cell** while the last **segment** follows; every living snake does it once per
**step**.
_Code_: `moveSnakes`, `move`

**Kill**:
To end a snake's life for good. Only a **bite** does it.
_Code_: `kill`, `alive`

**Arena**:
The world of a game: the board with its snakes and food, and what they do to each other. In classic snake the scores
belong to it, in Orbital Orders they do not.

**Step**:
The unit of **game time**: the snakes move once, and everything until their next movement belongs to that step. In
Orbital Orders, step 0 spans the time from the start to the first movement.
_Avoid_: tick
_Code_: `StepId`, `stepReported`, `tick`
_Open_: Step or tick?

**Step interval**:
The **game time** from one **step** to the next. It is constant in Orbital Orders and shrinks with the **level** in
classic snake.
_Avoid_: tick rate, speed; interval alone
_Code_: `STEP_INTERVAL`, `stepIntervalMs`

**Arena event**:
A fact about what happened in the **arena** during a **step**, such as a **bite** or eaten food. It says nothing about
what that is worth.
_Code_: `ArenaEvent`

**Bite**:
A snake's head reaching a body. The bitten snake is **cut** and lives on; biting oneself, or each other in the same
**step**, kills.
_Avoid_: collision, which covers every kind of bite
_Code_: `Bitten`, `SelfBitten`, `MutualBite`

**Victim** / **Biter**:
The two snakes of a one-sided **bite**. Only the victim loses anything by it.
_Code_: `Bitten`

**Cut**:
To shorten a snake at the bitten point. The **segments** cut off leave play and become food.
_Code_: `cutAt`

**Dropped segments**:
What leaves play in a **step** and becomes food: the **segments** **cut** off, and the whole body of a snake that dies
in it.
_Avoid_: dropped alone, which is said of points
_Code_: `dropSegmentsAsFood`

**Segment**:
One cell of a snake's body, the head included.
_Code_: `length`

**Heading**:
The **direction** a snake currently moves in.
_Code_: `heading`, `currentDirection`

**Reversal**:
A turn straight back along the own body. A snake of more than one **segment** ignores it and keeps its **heading**.
_Avoid_: opposite direction, which also exists between two turns that wait
_Code_: `is_opposite`

**Wrap**:
To leave the board at one edge and enter it at the opposite one; no edge ever stops a snake.

**Start layout**:
The board together with where, how long and with which **heading** every snake starts on it.
_Avoid_: setup, which also has the food
_Code_: `StartLayout`, `SnakeSetup`

**Replenish**:
To add food at the end of a **step** until the board holds its minimum again. The minimum is no maximum:
**dropped segments** can bring more.
_Avoid_: respawn
_Code_: `replenishFood`, `MIN_FOOD_COUNT`

**Penalty**:
Points lost by a **bite**: by its **victim**, and by every snake that dies of one.
_Code_: `COLLISION_PENALTY`

**Game variant**:
One of the two games built on the same rules for snakes and food: Orbital Orders and classic snake.
_Avoid_: version, mode
_Code_: `orbital`, `classic`

**Game time**:
The time that counts for the game. It starts with the game, stands still during a **pause** and ends with the game.
_Avoid_: real time, which goes on regardless
_Code_: `TimeElapsed`

**Collision**:
A **head** entering a **cell** where a snake already is, its own or another. Each collision is some kind of **bite**.
_Avoid_: crash, hit
_Code_: `CollisionEvent`, `handleCollisions`

### Orbital Orders: game and round

**Game**:
What the players play, from the start to the **conclusion**. Today one game is one **round**.
_Avoid_: round, which is the word for the identity and the owned state
_Confirmed_: FunkyPosts Blog Glossary

**Round**:
The identity and the run of one world. **Orders**, **steps** and the **result** belong to a round.
_Avoid_: session; game, which is what the players play
_Code_: `RoundId`, `startRound`, `RoundConcluded`
_Confirmed_: FunkyPosts Blog Glossary

**Phase**:
Where a **game** stands: not started, running or concluded. The phase alone decides whether a start or a
**submission** is admitted.
_Avoid_: state; status, which classic snake tells its players
_Code_: `GamePhase`

**Conclusion**:
The end of a **round**, with its last **step** or once no snake is alive. It fixes the **result**, and no step follows
it.
_Avoid_: game over, which is the end of a classic game
_Code_: `RoundConcluded`, `CONCLUDED`
_Open_: Conclusion or game over?

**Result**:
Who has the most **banked** points at the **conclusion**, or a draw. Surviving alone does not win.
_Avoid_: outcome, which is what became of a single request
_Code_: `Result`, `winner`

**Rejection**:
The **game**'s answer that something a player or an **order** asked for does not happen: a start or a **submission** in
the wrong **phase**, or an **activation** that is impossible.
_Avoid_: refusal, which is a phone fact the host does not take
_Code_: `StartRejected`, `SubmissionRejected`, `OrderRejected`
_Open_: Rejected or refused?

**Shared screen**:
The one screen everybody around the **game** sees. It shows and never asks for anything.
_Avoid_: TV, display
_Code_: `SharedScreenEndOutbound`

**Start**:
A player's request to begin the **game**. Either player may make it, and it counts for both.
_Avoid_: join, ready
_Code_: `Start`, `startRound`

**Admission**:
Whether a **game** takes up a **start** or a **submission** in its **phase** at all. What it then does is a second
question.
_Avoid_: validation
_Code_: `admission_policy`

**Last step**:
The **step** in which the **time limit** of the **round** is reached. It still counts in full before the **conclusion**.
_Avoid_: timeout, final step
_Code_: `LAST_STEP`, `last_step`

**Remaining steps**:
How many **steps** the **round** can still have up to its **last step**; what the clock on the **shared screen** shows.
_Code_: `remaining_steps`

**Draw**:
A **result** without a winner, because the highest **banked** points are equal.
_Avoid_: tie, which is two events at the same time
_Code_: `Result`

**World**:
The **arena** of a **round** with all that goes on in it: also the **executing orders** and the **food ids**.
_Avoid_: map
_Code_: `arena_authority::State`

**Time limit**:
How long a **round** lasts at most. If every snake dies earlier, the round ends earlier.
_Avoid_: timeout, deadline
_Code_: `GAME_DURATION`

**Starting player**:
The one player whose **start** began the **game**. It gives them no advantage.
_Avoid_: host, which is where the game runs
_Code_: `starter`

### Orbital Orders: the life of an order

**Order**:
A player's instruction to move their snake to a **target**. Within a **round** it is identified by the player and its
**order number**, never by its target.
_Avoid_: command
_Code_: `Order`

**Order number**:
The count of a player's accepted **submissions** in a **round**, from 1. Two players' **orders** can have the same
number; of one player's, the higher number is the newer.
_Avoid_: order id
_Code_: `OrderNumber`

**Target**:
The board position an **order** leads to. It is a position, not a food: food disappearing there changes nothing.
_Code_: `target`

**Submission**:
A player's choice of a **target**, which becomes their **selection** at once. Correcting it is a new submission.
_Avoid_: commitment; tap, which is the gesture that causes it
_Code_: `Submit`, `OrderSubmitted`
_Confirmed_: FunkyPosts Blog Glossary

**Selection**:
A player's one **order** that is submitted but not transmitted. It lasts until its **transmission**, a **replacement**
or the **conclusion**.
_Avoid_: pending order
_Code_: `Selection`

**Replacement**:
A newer **submission** taking the place of the player's **selection**, which is then never transmitted.
_Avoid_: interruption, which ends an order already under way
_Code_: `OrderSubmitted::replaced`, `OrderTransmitted::replaced`
_Open_: Replaced or interrupted?

**Orbital link**:
The connection from the players to the **arena**, which is open only at **opportunities**. It is a rule of the **game**,
not a network.
_Avoid_: placement link, which is the network connection of host and phone; uplink
_Code_: `transmission_schedule_policy`

**Opportunity**:
A **step** in which the **orbital link** sends every player's **selection**; in full, *transmission opportunity*. It
comes after the step's movement and before the step's **submissions**.
_Avoid_: window, which is a span of time
_Code_: `isOpportunity`, `opportunitiesOfRound`
_Confirmed_: FunkyPosts Blog Glossary

**Transmission schedule**:
All **opportunities** of a **round**, known from its start. They come closer together as the round goes on.
_Code_: `transmission_schedule`, `opportunitiesOfRound`

**Transmission**:
The sending of a **selection** at an **opportunity**. From then on the **order** is irrevocable, but it does not act
yet.
_Avoid_: release; sent, except on screens
_Code_: `OrderTransmitted`, `transmitted_at`
_Confirmed_: FunkyPosts Blog Glossary

**Scheduled step**:
The **step** a transmitted **order** is meant to **take part** in: the one after its **opportunity**.
_Avoid_: deadline, release time
_Code_: `scheduledStepOf`

**Take part**:
Of a transmitted **order**: to be put to the **arena** in a **step**, before the movement. Whether it is activated is a
second question.
_Avoid_: be released
_Code_: `takesPartIn`

**Activation**:
The **arena** taking a transmitted **order** into execution at the start of a **step**, before its movement. Without it,
whatever was executing goes on.
_Code_: `OrderActivated`
_Confirmed_: FunkyPosts Blog Glossary

**Executing order**:
The one activated **order** a snake currently follows. Without one the snake moves straight on.
_Avoid_: running order
_Code_: `ActiveOrder`
_Open_: Executing or active?

**Route**:
The moves that lead a snake to its **target**, planned once at **activation** and taken one per **step**.
_Avoid_: path, pursuit
_Code_: `planRoute`, `remaining_route`

**Ending**:
How an **executing order** stops: **completion**, **interruption**, **elimination** or with the **round**. An **order**
that was never activated has no ending.
_Code_: `OrderEnded`, `EndReason`

**Completion**:
The **ending** of an **order** whose snake reached the **target** and survived the **step**.
_Avoid_: fulfillment; arrival, which is reaching the target and can be lethal
_Code_: `COMPLETED`

**Interruption**:
The **ending** of an **executing order** because a newer one of the same player was activated.
_Avoid_: replacement, which concerns selections
_Code_: `INTERRUPTED`

**Elimination**:
The **ending** of an **executing order** because its snake died, also if it died on the **target**.
_Avoid_: failure
_Code_: `ELIMINATED`

**Expected completion**:
The **step** in which an **executing order** will complete if nothing intervenes. A prediction, not a promise.
_Avoid_: expected arrival
_Code_: `expectedCompletionStep`

**Submission step**:
The **step** in which an **order** was submitted. It stays the same however late the order is sent or heard of.
_Code_: `submitted_at`

**Selected** / **Transmitted**:
The two states an **order** passes before it can act: chosen and still replaceable, then sent and irrevocable.
_Avoid_: pending, for either of them
_Code_: `selected`, `transmitted`

**Straight on**:
How a snake moves without an **executing order**: on along its **heading**.
_Code_: `takeNextMoves`

**Collection**:
A snake eating food in Orbital Orders, noted with the **order** that was executing at that moment, if any.
_Avoid_: pickup
_Code_: `FoodCollected`

**Movement**:
The first part of a **step**: **orders** activate, the snakes move and what follows from it happens. The **opportunity**
and the **submissions** of the step come after it.
_Avoid_: step, which goes on until the next movement
_Code_: `tick`

**Rejection reason**:
Why the game did not do what was asked: for a **start** or **submission** the **phase**, for an **order** a dead snake,
a **target** off the board or a **round** that ended.
_Avoid_: error
_Code_: `RejectionReason`, `StartRejectionReason`, `SubmissionRejectionReason`

### Orbital Orders: points and handovers

**Held**:
Points that wait for the **ending** of the **executing order** they were earned with, from food as well as from a
**handover**.
_Avoid_: unbanked, pending
_Code_: `Hold`
_Open_: Do held and banked cover all points?

**Banked**:
Points that count for the player whatever becomes of their **orders**: counted at once, or **held** until
**completion**. A **penalty** is banked too.
_Avoid_: credited, scored
_Code_: `Bank`, `bonus_banked`
_Open_: Do held and banked cover all points?

**Dropped**:
**Held** points lost because their **order** had any other **ending** than **completion**.
_Avoid_: forfeited
_Code_: `Settlement::DROP`
_Confirmed_: FunkyPosts Blog Glossary

**Settlement**:
What becomes of an **order**'s **held** points at its **ending**: they are **banked** or **dropped**.
_Code_: `Settlement`, `settlementOf`

**Handover**:
A **successor** taking over from its completed **predecessor** after being chosen around that **completion**, which
earns a bonus. An **order** that merely follows another is no handover.
_Avoid_: handing over, which is passing something on
_Code_: `HandoverGranted`, `handover_authority`

**Predecessor** / **Successor**:
The player's **order** that executed last, and the one that activates after it. Whether they form a **handover** is
decided when the successor activates.
_Code_: `SUCCESSOR_READY`

**Handover chain**:
A player's consecutive **handovers**; the longer it is, the more the next one is worth. An **activation** without a
handover, an **ending** other than **completion** and the snake's death break it.
_Avoid_: combo, streak
_Code_: `Chain`, `PlayerChain`

**Handover window**:
The time in which a **submission** can still become the **successor** in a **handover**.
_Avoid_: window alone; transmission window, which is a limit on the platform's delay
_Open_: When does the handover window open?

**Handover prospect**:
What choosing a **successor** would earn a player now: nothing, a **handover** if they choose now, or one their
**selection** already brings if all goes as expected.
_Avoid_: hint, prompt
_Code_: `HandoverProspect`

**Handover bonus**:
The points a **handover** earns. The first of a **handover chain** earns the base, each further one double, up to a cap.
_Avoid_: combo bonus
_Code_: `handoverBonus`, `HANDOVER_BONUS_BASE`, `HANDOVER_BONUS_CAP`
_Open_: What earns the handover bonus?

**Break**:
To end a **handover chain**, so that the next **handover** earns the base again. Points already **banked** stay.
_Avoid_: reset
_Code_: `breakChain`

**Idle gap**:
The time between the **completion** of the **predecessor** and the **activation** of its **successor**. It does not
prevent a **handover**.
_Avoid_: pause, which stops a classic game

**Take over**:
Of a **successor**: to become the **executing order** in place of its **predecessor**. Only under the conditions of a
**handover** is it one.
_Code_: `last_execution`

**Qualifying selection**:
A **selection** that will be a **handover** if it takes over as expected: it replaced nothing and was submitted no
earlier than the **predecessor** was activated.
_Code_: `SUCCESSOR_READY`

### Orbital Orders: food ids

**Food id**:
The short number by which players name a food. It names that food while it lies on the board and may name another later.
_Avoid_: food number
_Code_: `FoodId`

**Resting id**:
The **food id** of an eaten food while no food may take it, so that a player who still has it in mind names no food
rather than the wrong one.
_Avoid_: free id, which a food may take at once
_Code_: `resting_until_`, `FOOD_ID_REUSE_GAP`

**Identified food**:
Food that has a **food id** right now. Food beyond the number of ids has none and cannot be named until one is
available.
_Code_: `identifiedFood`, `FOOD_ID_COUNT`

**Reuse gap**:
How many **steps** a **resting id** rests before other food may take it.
_Avoid_: cooldown
_Code_: `FOOD_ID_REUSE_GAP`

### Classic snake

**Steering intention**:
A turn a player asked for that their snake has not taken yet. A few wait in order, one is taken per **step**, and asking
for the opposite of the first one cancels them.
_Avoid_: direction change, input
_Code_: `Steer`, `steering_authority`

**Level**:
The stage of difficulty, which sets the **step interval**. It rises with **game time**, never with points.
_Code_: `level`

**Cadence**:
A recurring period of **game time** that causes something: a higher **level**, or a **reposition**. It stands still
while the game is paused.
_Avoid_: timer, which is what carries it out
_Code_: `LEVEL_PERIOD`, `REPOSITION_PERIOD`, `CadenceIntent`

**Reposition**:
To move one food to another **free cell**. Only classic snake does this; in Orbital Orders food never moves.
_Avoid_: replenish, which adds food
_Code_: `requestFoodReposition`

**Game over**:
The end of a classic game, once no snake is alive. A snake that survives alone plays on.
_Avoid_: conclusion, which is the end of a round
_Code_: `GameOver`, `over`, `ConcludeIntent`
_Open_: Conclusion or game over?

**Score**:
A player's points in classic snake, a single number that every **arena event** changes at once.
_Avoid_: banked, which is one of two kinds of points in Orbital Orders
_Code_: `PerPlayerScores`, `ScoreChange`

**Starting level**:
The **level** a classic game begins with, and with it the speed.
_Code_: `starting_level`

**Pause**:
A classic game standing still on a player's request. No **step** runs and no **cadence** advances until it is resumed.
_Avoid_: stop, freeze
_Code_: `TogglePause`, `paused`

**Same-instant order**:
Which comes first when a **step** and the end of a **cadence** fall due at the same time: the step, so a death counts
before a higher **level**.
_Avoid_: priority
_Code_: `SAME_INSTANT_ORDER`

**Collision mode**:
What becomes of the **segments** that leave play: they turn into food, or they vanish. Only the first is ever used.
_Code_: `CollisionMode`

**Status**:
What the players of classic snake are told besides the **arena**: the **level**, and whether the game is paused.
_Avoid_: metadata; phase, which is Orbital Orders' word for where a game stands
_Code_: `Status`, `GameStateMetadataMsg`

**Cancellation**:
A player taking back their **steering intentions** by asking for the opposite of the first one. It holds even if the new
**turn** itself is not accepted.
_Avoid_: undo
_Code_: `try_add`

## Technical

### Executable Semantic Architecture

**Executable Semantic Architecture**:
The architecture of this project, ESA for short: every decision about what the product does has one executable home,
apart from the code that carries it out. Read on in the `esa` and `esa-explore` skills.
_Code_: `semantic_artifacts`

**Semantic artifact**:
Any executable unit of meaning: an **owner**, a **Domain Application**, a **Domain System Boundary** or an
**execution interface**. Each declares its role in its header.
_Avoid_: component, module
_Code_: `semantic_artifacts`

**Owner**:
The one place that decides a concern: an Authority for state, a Policy for a stateless choice.
_Avoid_: controller; manager, which is an actor of classic snake
_Code_: `@esa role`
_Confirmed_: FunkyPosts Blog Glossary

**Domain Authority**:
The **owner** of how one part of the game's state may evolve: it sets the state up, defines its transitions and keeps
its invariants.
_Avoid_: class, service
_Code_: `Domain Authority`
_Confirmed_: FunkyPosts Blog Glossary

**Domain Policy**:
The **owner** of a stateless product decision for which another answer would change the game. It answers and applies
nothing itself.
_Avoid_: rule, configuration
_Code_: `Domain Policy`
_Confirmed_: FunkyPosts Blog Glossary

**Platform Authority** / **Platform Policy**:
**Owners** like the **Domain Authority** and the **Domain Policy**, for concerns that exist only because the game runs
in several places.
_Code_: `Platform Authority`, `Platform Policy`

**Platform Guarantee**:
What the platform promises and others rely on. Breaking it is a defect.
_Avoid_: platform assumption, which may be violated with a defined outcome
_Code_: `Platform Guarantee`

**Platform Assumption**:
What has to hold for a **realization** to behave like the **reference**. Violating it is no defect, and its outcome is
defined.
_Avoid_: platform guarantee, which may not be broken
_Code_: `Platform Assumption`

**Domain System Boundary**:
The game's interactions with players and **shared screen**, as what is meant and observed rather than devices and
messages.
_Avoid_: API; boundary for the extent of an owner
_Code_: `game_boundary`

**Execution interface**:
What a game needs from whoever runs it and no player controls: time passing and randomness.
_Avoid_: Domain System Boundary, which is for the players and the shared screen
_Code_: `ExecutionInterface`, `elapse`

**Domain Application**:
The whole game in one process, put together from its **owners** without timers, network or drawing. It decides nothing
of its own.
_Avoid_: engine, which is an actor of classic snake
_Code_: `orbital_game_domain_application`, `classic_game_domain_application`

**Nested Authority**:
An Authority whose state another one holds and which only that one drives.
_Avoid_: sub-authority

**Apply**:
Of an Authority: to use a Policy's answer in its own transition. The Policy decides, the Authority changes the state.
_Avoid_: delegate

**Public contract**:
What an **owner** offers others: its **construction**, **transitions** and **queries**, with their **admitted input**.
_Confirmed_: FunkyPosts Blog Glossary

**Transition** / **Query**:
A function of an Authority that returns the next state, and one that only reads it.
_Avoid_: setter, getter; update
_Confirmed_: FunkyPosts Blog Glossary

**Mechanics**:
Code of an **owner** that introduces no decision, kept in a header of its own.
_Avoid_: helpers, utils
_Code_: `mechanics`

**Delegation boundary**:
The line below which code is checked only against its stated guarantees and tests, not reviewed for meaning.
_Code_: `container_utils`

**Domain / Platform**:
The two scopes of decisions: those that would still exist with the whole product in one process, and those that would
not.
_Code_: `domain`, `platform`

### Boundary and contracts

**Players' end** / **Shared screen's end**:
The two sides of the game's boundary: where the players act and learn what concerns them, and where the
**shared screen** is told what to show.
_Avoid_: client, frontend
_Code_: `PlayersEndInbound`, `PlayersEndOutbound`, `SharedScreenEndOutbound`

**Player's side**:
The part of the **players' end** that belongs to one player. It learns that player's **facts** and those that concern
everyone.
_Code_: `PlayersEndOutboundByPlayer`

**Submission record** / **Transmission record**:
The published **fact** that a **submission** or a **transmission** happened, complete in itself and valid however late
it arrives.
_Avoid_: record alone
_Code_: `OrderSubmitted`, `OrderTransmitted`, `OrderRecord`

**Step report**:
Everything that happened in one **step**, as the **shared screen's end** is told it.
_Code_: `StepReport`

**Projection**:
A view put together from what **owners** answer. It has no meaning of its own, so nothing may be decided in it.
_Code_: `View`, `Views`

**Selection view** / **Food view**:
The **projections** a **player's side** gets: of its **selection** and the next **opportunity** to send one, and of the
food by **food id**. Each holds until the next one arrives.
_Code_: `SelectionView`, `FoodView`

**Intent**:
What an **owner** decided should happen outside its own state, returned for others to carry out.
_Avoid_: command, which is the message a realization makes of it
_Code_: `ClockIntent`, `ConcludeIntent`, `RoundConcluded`

**Point effect**:
What one **arena event** does to a player's points, as the scoring rules answer it before anything is applied.
_Avoid_: effect alone, which is what a shell carries out
_Code_: `PointEffect`

**Admitted input**:
The part of a contract that says which calls it covers. Beyond it the callee promises nothing and need not check.
_Avoid_: precondition; admission, which is the game's answer to a player

**Without meaning**:
Said of code that carries out, shows or transports decisions and makes none about the game. Changing it must not change
what the game does.
_Avoid_: trivial, dumb

**Pinned behavior**:
Behavior that looks unintended but is kept on purpose, with a test, until someone decides the rule.
_Avoid_: known bug

**Virtual clock**:
The **Domain Application**'s count of the **game time** it was given. It tells which **steps** and **cadences** fall due
and never reads real time.
_Avoid_: host game clock, which placements read
_Code_: `VirtualClock`

**Test setup seam**:
The way tests start a **game** in a hand-picked world. Games started through it cannot be compared with a
**realization**, which can only start as players do.
_Avoid_: backdoor
_Code_: `TestAccess`

**Inbound** / **Outbound**:
The two directions of the boundary, seen from the game: what it is asked, and what it reports.
_Code_: `PlayersEndInbound`, `PlayersEndOutbound`

**Submission outcome** / **Activation outcome**:
What became of a request: accepted with its **order number** or rejected, and activated or rejected.
_Avoid_: result, which is how a round ended
_Code_: `SubmissionOutcome`, `ActivationOutcome`

**Observe** / **Learn**:
Of an Authority: to follow a **step** that happened elsewhere, exactly once and in order; and to be told of a
**transmission**, possibly late and out of order.
_Avoid_: receive, which is what the host does with a phone fact
_Code_: `observeStep`, `observeTransmission`, `ObservedStep`

**Fall due**:
Of a **step**, an **opportunity** or a **cadence**: to have its time come. Something due may still run late.
_Code_: `DueWork`, `runDueSteps`

**Random source**:
Where the game's randomness comes from, supplied by whoever runs the game, so that a seed can repeat it.
_Avoid_: generator
_Code_: `RandomIntGeneratorFn`

**Round setup**:
The **start layout** of a **round** together with its identity and the food that lies there first.
_Avoid_: start layout, which has no food
_Code_: `RoundSetup`

**Interaction**:
What a player does to the game, or the game tells a player or the **shared screen**, at the **Domain System Boundary**.
_Avoid_: event, call
_Code_: `game_boundary`

**Execution input**:
What whoever runs the game supplies through the **execution interface**, rather than a player: passing time and
randomness.
_Avoid_: interaction, which comes from a player
_Code_: `TimeElapsed`, `randomIntFn`

**Elapse**:
To let **game time** pass. Everything that falls due in that time happens before the call returns, or, in a distributed
game, when its **placement** gets to it.
_Avoid_: tick, wait
_Code_: `elapse`, `TimeElapsed`

**Construction**:
The function of an Authority that sets up its first valid state; the only way to get one.
_Avoid_: constructor, initialization
_Code_: `initial`, `startRound`
_Confirmed_: FunkyPosts Blog Glossary

**Derivation**:
The computing of a **handover chain** anew from all **steps** and **transmissions** known so far, so that it does not
matter when they became known.
_Avoid_: update
_Code_: `Derivation`, `rederiveChains`

**Fact**:
What is true of the game at one moment, or what has just changed, as its **owner** established it. Whoever receives a fact
knows it; that makes them no **owner** of it.
_Avoid_: message, which is one way to carry a fact; truth
_Code_: `OrderSubmitted`, `ArenaEvent`
_Confirmed_: FunkyPosts Blog Glossary

**Counterpart**:
Whoever stands outside the game and shares in its **interactions**: the players and the **shared screen**.
_Avoid_: client; actor, which is a part of the classic program

### Functional style

**Lens**:
A function that applies an operation to one part of a state and returns the whole new state; named `over_`. Read on in
the `functional-programming` skill.
_Code_: `lens`, `over_arena`

**View decorator**:
A function that hands parts of a state to an operation that only reads them; named `view_`.
_Avoid_: view alone, which is a projection
_Code_: `view_board_and_snakes`

**Decorator**:
A function that adds behavior to another one; named `with_`.
_Code_: `with_effect_handling`

**Pipeline**:
Functions composed into one, each taking what the one before returned. The classic **step** is one pipeline.
_Code_: `makePipe`

**Effect**:
Something a pure function wants to happen outside, returned as a value for the shell to carry out.
_Avoid_: point effect, which changes points
_Code_: `processEventWithState`, `with_effect_handling`

**Effect handler**:
The part of an actor that carries out the **effects** its functions returned.
_Code_: `GameEngineEffectHandler`

**Functional core** / **Imperative shell**:
The code that only computes, and the thin code around it that does input, output and timing. Read on in `README.md`.
_Avoid_: business logic

**Opaque state**:
State that callers store and pass on without looking inside; only its module reads and changes it. Read on in
`architecture_concepts.md`.
_Code_: `State`

**Container operation**:
A generic operation on lists and maps with a stated guarantee, below the **delegation boundary**. What the caller passes to
it carries the decision.
_Avoid_: helper
_Code_: `containers`

### Distributed realization

**Realization**:
One way the same game is run, such as in one process, over the **loopback** or over WebSocket. It may differ in timing,
not in rules.
_Avoid_: implementation, version

**Placement**:
Where a part of one **realization** runs: the **host** or a player's **phone**. No placement can play the **game**
alone.
_Avoid_: node, sub-system
_Code_: `placements`
_Confirmed_: FunkyPosts Blog Glossary

**Composition**:
The code that connects **owners** by routing their **facts**, and decides nothing. The **host** and the **phone** have
one each; the **Domain Application** is the one for everything.
_Avoid_: controller; manager, which is an actor of classic snake
_Code_: `HostComposition`, `PhoneComposition`

**Host**:
The **placement** that runs the **arena** and the **round** and serves the **shared screen's end**.
_Avoid_: server, which is only the host's end of the network
_Code_: `HostComposition`, `WebSocketHost`

**Phone**:
The **placement** of one player, which holds their **selection** and transmits it.
_Avoid_: client, controller, device
_Code_: `PhoneComposition`, `JsonPhone`
_Open_: Phone or device?

**Test phone**:
A **phone** in C++ that takes the place of the browser's in tests.
_Code_: `TestPhone`

**Phone page**:
The browser page that contains a **phone** and connects it to the player and the **host**.
_Avoid_: app
_Code_: `phone_page`, `PhoneSession`

**Placement link**:
The connection between the **host** and one **phone**. It carries **facts** and owns none, and it is no system boundary,
since both ends belong to the same **game**.
_Avoid_: orbital link, which is a rule of the game
_Code_: `placement_link`, `LinkMessage`
_Confirmed_: FunkyPosts Blog Glossary

**Forward**:
To pass a **fact** made on a **phone** on to the **host**. A **transmission** has already happened when it is forwarded.
_Avoid_: transmit, submit
_Code_: `PhoneToHost::forward`

**Phone fact**:
A **submission record** or **transmission record** that reached the **host**. It takes effect only while the **round**
runs.
_Code_: `phone_fact_reception_authority`

**Receipt**:
The **host**'s note of what became of a **phone fact**: received, or a **refusal**.
_Avoid_: acknowledgement; nothing is sent back
_Code_: `SubmissionReceipt`, `TransmissionReceipt`

**Refusal**:
The reason a **phone fact** has no effect: the **round** has not started or has concluded.
_Avoid_: rejection, which is a decision of the game
_Code_: `Refusal`
_Open_: Rejected or refused?

**Waiting transmission**:
A **transmission** whose **scheduled step** has not come yet. The **Domain Application** keeps it until then, and in a
distributed game the **host** does.
_Avoid_: pending order
_Code_: `waiting`, `Waits`

**Deviation**:
A **transmission** that did not **take part** in its **scheduled step**: *late*, *superseded* by a newer **order**, or
*discarded* at the **conclusion**. It is allowed behavior, not an error.
_Avoid_: error; divergence, which is a result of the comparison
_Code_: `LateTransmission`, `SupersededTransmission`, `DiscardedTransmission`
_Confirmed_: FunkyPosts Blog Glossary

**Provisional**:
Said of points and **handover chains** shown before every **transmission** is known. A late one can still change them.
_Avoid_: held, which is a rule of the game

**Host game clock**:
The one clock all times of a distributed **game** refer to. A **phone** only has a *reading* of it, which can be off.
_Avoid_: server time; virtual clock, which is the Domain Application's
_Code_: `GameClock`, `host_time`

**t0**:
What the **host game clock** read when the start reached the **host**, not when the player pressed it. All **steps** are
timed from it.
_Code_: `t0`

**Host clock anchor**:
The moment from which a **phone page** reads the **host game clock**: the arrival of the message that tells **t0**.
_Avoid_: synchronization; the page never corrects its reading
_Code_: `HostClockAnchor`

**Clock probe**:
The **host**'s measurement of how far a **phone**'s reading of the **host game clock** is off. The **game** never
depends on it.
_Avoid_: ping, clock synchronization
_Code_: `ClockProbeAnswer`, `MeasuredOffset`

**Step loop** / **Opportunity timer**:
What makes the **host** run the **steps** that are due, and what makes a **phone** transmit at the **opportunities**
that are due. Both may fire late, never early.
_Code_: `runDueSteps`, `transmitAtDueOpportunities`, `StepTimer`

**Lateness**:
How long after it fell due something ran.
_Avoid_: delay, which is how long a message is on its way; latency
_Code_: `FiringLateness`, `max_timer_lateness`

**Transmission window**:
The time from an **opportunity** to the **scheduled step** of what it sent. **Lateness** and delay together must stay
below it.
_Avoid_: window alone; handover window, which is a chance for the player
_Code_: `transmissionWindow`

**Link failure**:
The permanent end of a **placement link** after a message was lost or could not be read. The link stays closed, because
going on would skip a message.
_Avoid_: disconnect
_Code_: `LinkEndLog`

**Clock connection**:
A **phone**'s second connection, only for the **clock probe**. Its end leaves the **placement link** untouched.
_Code_: `ClockConnection`

**Seat**:
A player's place in a **game** on the **host**, also while no **phone** has taken it. An idle seat's snake moves on
without **orders**.

**Link message**:
One **fact** on a **placement link**, in one direction.
_Avoid_: packet, event
_Code_: `LinkMessage`, `PhoneToHostMessage`, `HostToPhoneMessage`

**Link end**:
What the **host** or a **phone** has of a **placement link**: where it hands messages over and gets them.
_Avoid_: uplink, downlink outside their classes
_Code_: `Uplink`, `Downlink`, `LinkEndLog`

**Link server** / **Link client**:
The **link ends** over WebSocket: the host's, for all **phones**, and the one of a **test phone**. The **phone page**
uses the browser's own.
_Code_: `LinkServer`, `LinkClient`

**Link message codec**:
What turns **link messages** into JSON text and back. Text it cannot read fails the link.
_Avoid_: serializer, parser
_Code_: `link_message_codec`, `DecodingError`

**JSON phone**:
A **phone** that takes and gives its messages as text, so that a browser can run it.
_Code_: `JsonPhone`

**Phone report**:
What a **phone** tells its **player's side** and never sends to the **host**.
_Avoid_: link message, which goes to the host or comes from it
_Code_: `PhoneReport`

**Phone session**:
The **phone** of one player on the **phone page** during one game, from the connection to its end.
_Code_: `PhoneSession`

**Placement thread**:
The one thread on which a **placement** does everything, so that it needs no locks.
_Avoid_: strand, which is what an actor has
_Code_: `PlacementThread`

**Page directory**:
The directory whose files the **host** serves to the players' browsers.
_Code_: `page_directory`

**Reading**:
What a **phone** takes the **host game clock** to show. It decides in which **step** the phone puts a **submission**.
_Avoid_: timestamp
_Code_: `ClockReading`, `readClock`

**Tell**:
Of the **host**: to send a **phone** what its player has to know. A phone never tells; it **forwards**.
_Avoid_: notify, publish
_Code_: `HostToPhone`

**Game started**:
The message by which the **host** tells every **phone** the **round**, **t0** and the first views. Before it, a phone
admits no **submission**.
_Avoid_: start, which is the player's request
_Code_: `GameStarted`

**Participation**:
What becomes of a **waiting transmission** in a **step** about to run: it goes on waiting, takes part, takes part late,
or is superseded.
_Avoid_: activation, which the arena decides afterwards
_Code_: `Participation`, `TakesPart`, `TakesPartLate`

**Delay**:
How long a message is on its way over a **placement link**.
_Avoid_: lateness, which is how long after its time something ran; latency
_Code_: `max_link_delay`, `LinkDelayFn`

**Order outcome**:
What the **phone page** answers a player who ordered a food by its **food id**: the position submitted, or why nothing
was.
_Avoid_: submission outcome, which is the game's answer
_Code_: `OrderOutcome`

**WebAssembly phone**:
The **JSON phone** built as a module that a browser can run.
_Avoid_: web app
_Code_: `OrbitalPhoneModule`

**Host record**:
What the **host** notes beside its reports: the **receipts** and the **deviations**.
_Avoid_: log; record alone, which is a submission or transmission record
_Code_: `Record`, `describeHostRecord`

**Clock offset**:
How far a **phone**'s **reading** is ahead of the **host game clock**, as one **clock probe** shows.
_Avoid_: lateness, which is about timers and steps
_Code_: `MeasuredOffset`

### Conformance and simulation

**Reference**:
The **Domain Application** as the measure of what every **realization** must do.
_Avoid_: expected output, golden run

**Conformance run**:
One **game** played with the same **run inputs** in a **realization** and in the **reference**, to compare the two.
_Code_: `playInPlatformApplication`, `playInDomainApplication`

**Run inputs**:
Everything a run is given: the **round**, the **random seed**, the **taps**, who starts and how long it lasts.
_Avoid_: input alone
_Code_: `Inputs`

**Tap**:
A player's timed gesture that causes a **submission**. It is recorded before any code of the **phone** sees it, so it
can reveal the phone's mistakes.
_Code_: `Tap`, `RecordedTap`

**Recorded inputs**:
The **run inputs** of a **game** that was really played, as far as they are known, for replaying it in the
**reference**.
_Code_: `RecordedInputs`, `recorded_inputs`

**Observations**:
What a run showed at the **players' end** and at the **shared screen's end**. Only this is compared.
_Avoid_: trace, which is printed; diagnosis, which is never compared
_Code_: `Observations`

**Declared correspondence**:
What is compared, when, and what is **set aside**, fixed before any run is compared.
_Avoid_: tolerance

**Checkpoint**:
The views at the end of a **step**: the last ones before the next step runs.
_Avoid_: snapshot
_Code_: `Checkpoint`

**Settled step**:
A **step** by whose **checkpoint** the **shared screen** had shown every record the **phones** made up to then. Views
that depend on a **selection** are compared only there.
_Avoid_: settlement, which concerns points
_Code_: `settled`

**Concluding step**:
The last **step** of a **realization**, called C in the comparison. A **phone** learns of it late, so what it did from
then on is **set aside**.
_Code_: `ConcludingStep`

**Divergence**:
A difference between the **observations** of a **realization** and of the **reference** that the
**declared correspondence** does not permit.
_Avoid_: deviation, which is allowed behavior and can cause a divergence
_Code_: `divergences`

**Set aside**:
To leave a **fact** out of the comparison because it was declared to have no match.
_Avoid_: ignored
_Code_: `set_aside`

**Loopback**:
The **realization** in one process and **simulated time**, with **placement links** that need no network.
_Avoid_: mock
_Code_: `loopback`

**Platform Application**:
The **compositions** of the **host** and all **phones** of the **loopback** put together, so that one driver can play it
like the **Domain Application**.
_Avoid_: Domain Application, which is the reference
_Code_: `PlatformApplication`

**Platform simulation**:
What runs the **Platform Application**: time, timers, **taps** and links, all simulated and with varied timing.
_Code_: `simulateLoopbackPlatform`

**Domain execution simulation**:
What runs the **Domain Application** in a **conformance run**: it only lets time pass to each **tap** and **step**.
_Code_: `simulateDomainExecution`

**Event source**:
Where an event of the **platform simulation** comes from, such as a link or a timer. Events of one source keep their
order; those of different sources at the same time have none.
_Code_: `EventSource`

**Tie**:
Events of different **event sources** due at the same time. Any order of them is possible, so every order must give the
same **game**.
_Avoid_: draw, which is a result; race
_Code_: `TieBreaker`, `TieBreak`

**Timing contract**:
When a run of the **loopback** has to agree with the **reference**: the timing stays within its bounds, and no **fault**
was built in.
_Code_: `keepsTimingContract`

**Fault**:
Something wrong on purpose in a run, to show that the checks reveal it.
_Avoid_: bug
_Code_: `Faults`, `step_clock_ahead`

**Diagnosis**:
What the platform did during a run besides the **observations**, such as **lateness** and **link traffic**. It explains
a **divergence** and is never compared.
_Code_: `RunDiagnosis`, `PlatformDiagnosis`

**Conformance**:
Agreement of a **realization** with the **reference** for the same **run inputs**.
_Avoid_: correctness, which the reference's own tests show
_Code_: `conformance`

**Run**:
One game played by a program or a test from prepared inputs.
_Avoid_: round, which is the game's own word
_Code_: `LoopbackRun`, `RealTimeRun`

**Real-time run**:
A **conformance run** over WebSocket with real clocks. It takes as long as the game does.
_Code_: `RealTimeRun`, `playInRealTime`

**Simulated time**:
Time that a test or a simulation moves forward itself, so that a whole game takes moments.
_Avoid_: fake time
_Code_: `EventQueue`

**Script**:
The **run inputs** planned for a **real-time run**. The **recorded inputs** then say what really happened.
_Code_: `script`

**Variation seed**:
The seed of a run's **lateness**, delays and **ties**; the game's own randomness has another one.
_Avoid_: random seed, which is the game's
_Code_: `variation_seed`, `random_seed`

**Event queue**:
What holds the events of every **event source** and lets them happen in time order.
_Code_: `EventQueue`

**Link transport**:
What carries the **link messages** of the **Platform Application**; the simulation supplies it.
_Code_: `LinkTransport`

**Recorder**:
A stand-in for a player or the **shared screen** that writes down the **observations** of a run.
_Avoid_: mock
_Code_: `ObservationsRecorder`, `SharedScreenRecorder`

**Delivery violation** / **Timing violation**:
How a **real-time run** broke the **platform guarantee** on delivery or the **platform assumption** on timing. A run is
compared only without either.
_Avoid_: divergence, which the comparison finds
_Code_: `deliveryViolations`, `timingViolations`

**Margin**:
How far the timing of a **real-time run** stayed from the limits that the **platform assumption** on timing sets.
_Code_: `describeMargins`

**History**:
A whole course of interactions played through the **Domain Application**, to show or test how its rules work together.
_Avoid_: scenario
_Code_: `orbital_domain_runner`

**Trace**:
The printed course of a **history**, step by step.
_Avoid_: log
_Code_: `TraceNames`

**Runner**:
A program that plays prepared games and prints them; nobody can **take part**.
_Code_: `orbital_domain_runner`, `orbital_loopback_runner`

**Owner test**:
A test of one **owner** through its **public contract**, one rule at a time. The other levels are in
`tests/README.md`.
_Avoid_: unit test

**Comparison**:
The search for **divergences** between the **observations** of a **realization** and those of the **reference**. It
never judges which of the two is right.
_Code_: `Comparison`, `compare`

**Device observations**:
The part of the **observations** that one **player's side** was told.
_Code_: `DeviceObservations`
_Open_: Phone or device?

**Unshown record**:
A record a **phone** made that the **shared screen** never showed. Only the last ones may be missing, **cut** off by the
**conclusion**.
_Avoid_: lost record
_Code_: `UnshownRecords`

**Timing**:
How a run of the **loopback** varies its **lateness**, **delays** and **ties**.
_Code_: `Timing`

**Jitter**:
**Timing** with random **lateness** and **delay** that still keeps the **timing contract**.
_Avoid_: noise
_Code_: `jitter`

**Candidate**:
One of the **event sources** in a **tie** whose event could happen next. The tie-breaker *picks* one.
_Code_: `candidates`, `picks`

**Link traffic**:
What a **placement link** carried during a run: what was sent, and what of it arrived.
_Code_: `LinkTraffic`

**Random seed**:
The number that determines the randomness of the game itself in a **run**.
_Avoid_: variation seed, which moves only the timing
_Code_: `random_seed`

### Classic snake's actors

**Engine** / **Manager**:
The actor that runs the **arena**, and the one that carries out what the lifecycle rules decide about start, pause,
**level** and end.
_Avoid_: session
_Code_: `GameEngineActor`, `GameManagerActor`

**Clock command**:
The message by which the **manager** has the **engine** start, stop, pause or resume its **steps**; a carried-out
**intent**.
_Code_: `GameClockCommandMsg`

**Alive states**:
Which snakes live, as the **engine** tells the **manager**, which sees nothing else of the **arena** while a game runs.
_Code_: `PlayerAliveStatesMsg`, `PerPlayerAliveStates`

**Summary**:
The final scores the **manager** asks the **engine** for when a game ends. It exists only because the two are separate.
_Code_: `GameStateSummaryRequestMsg`, `GameStateSummaryResponseMsg`

**Actor**:
A part of the classic program that works alone on its own **strand** and shares nothing but messages. Read on in the
`actor-patterns` skill.
_Avoid_: thread, service
_Code_: `Actor`

**Topic**:
A channel for one kind of message. A *publisher* puts messages in, and every *subscription* gets each of them.
_Avoid_: queue, event bus
_Code_: `Topic`, `Publisher`, `Subscription`

**Strand**:
What makes the work of one **actor** run one piece after another, without locks.
_Code_: `strand`

**Input actor** / **Renderer actor**:
The **actors** that turn **keys** into players' requests, and that draw the classic game.
_Code_: `InputActor`, `RendererActor`

**Arena view**:
What the players of classic snake see after a **step**: board, snakes, food and scores.
_Code_: `ArenaView`, `RenderableStateMsg`

**Game id**:
The name by which classic snake's **actors** drop messages of an earlier game. The rules of the game do not know it.
_Avoid_: round id, which is part of Orbital Orders' rules
_Code_: `GameId`, `game_id`

**Production**:
The classic program made of **actors**, as opposed to its **Domain Application**.
_Avoid_: live system, release build
_Code_: `snake_actors`

**Input source**:
Whatever an **actor** takes its waiting work from: a subscription, a timer or the keyboard.
_Avoid_: event source, which belongs to the simulation
_Code_: `InputSource`

### ESA model

**ESA model**:
The tool that answers from the code which **semantic artifacts** exist and how they are related. It tells what to read,
not what the code means. Read on in `tools/esa_model/README.md`.
_Avoid_: domain model
_Code_: `esa_model`

**Role declaration**:
The line in a header that names the ESA role of its **semantic artifact**, such as **Domain Policy**.
_Avoid_: annotation, tag
_Code_: `@esa role`

**Statement**:
The first sentence of an **owner**'s header, which says what it decides.
_Avoid_: description
_Code_: `statement`

**Relation**:
What a **code reference** between two **semantic artifacts** means, given their roles: composes, applies, builds on,
nests, exposes or uses.
_Avoid_: dependency, which has a direction but no meaning
_Code_: `RELATIONS`

**Code reference**:
A place where the code of one **semantic artifact** calls, names or holds something of another one.
_Avoid_: reference, which is the Domain Application in a comparison
_Code_: `evidence`

**Composition site**:
A place in the **Domain Application** where an **owner** is used. It shows in which order facts reach the owner.
_Avoid_: call site
_Code_: `composition_sites`

**Call tree**:
The functions an **owner** or a function calls, **level** by level, for finding the one that decides.
_Avoid_: call graph, which holds the calls of the whole project
_Code_: `call_tree`

**Extracted facts**:
What the **ESA model** extracted from the code and keeps until the code changes.
_Avoid_: facts alone, which are those of the game
_Code_: `facts.json`

**Include check**:
The **step** of every build that fails if one directory includes another it must not depend on, such as domain code
including platform code.
_Code_: `check_includes`

### Front ends

**Front end**:
A program that shows a game or takes its input and decides nothing about it.

**Frame**:
What the Orbital terminal shows at one moment, without how it looks.
_Code_: `Frame`, `orbital_frame`

**Player panel**:
The part of a **frame** about one player: points, **orders** and **handover chain**.
_Code_: `PlayerPanel`

**Transmission timeline**:
The terminal's picture of the coming **opportunities**, at two scales: the *overview*, divided into equal *stretches* of
the whole **game**, and the *lane*, which shows the next **steps** one by one.
_Avoid_: uplink, which is a phone's way to the host
_Code_: `UplinkTimeline`, `OverviewRow`, `LaneSlot`
_Open_: Uplink or transmission timeline?

**Handover flash**:
The highlight of a **handover** that was just counted, in its player's **player panel**.
_Code_: `HandoverFlash`

**Controls**:
Which **key** means what for which player. Another program could choose other keys and the game would be the same.
_Avoid_: input
_Code_: `orbital_controls`

**Key**:
What a player pressed, once the terminal's bytes have been put together: a character or an arrow.
_Avoid_: input, byte
_Code_: `Key`, `SpecialKey`

**Key help**:
The line that tells the **keys** and what they do.
_Code_: `KeyHelp`

**Terminal view**:
How a **frame** looks: symbols, colors and layout.
_Avoid_: view alone; frame, which is what it shows
_Code_: `orbital_view`

**Cell role**:
What one **cell** of a **frame** shows. Where several would fit, one takes precedence.
_Code_: `CellRole`

**Host log**:
The file in which the host program notes what happened: connections, failures, late **steps** and **clock offsets**.
_Code_: `HostLogger`

**Control intent**:
What a pressed **key** asks the terminal program to do: order food, start a new game or quit.
_Avoid_: intent alone, which an Authority announces
_Code_: `orbital_controls`, `NewGame`

## Overloaded words

| Word | Meanings | Say |
|---|---|---|
| **active** | `ActiveOrder` and the terminal's label, the order that executes; an activated order in general | *executing order* |
| **candidate** | An event source in a tie; a transmission whose participation is asked for | *candidate* only for the first |
| **clock** | The Domain Application's count of time; the host's clock; the engine's stepping, which clock commands control | *virtual clock*; *host game clock*; *clock command* |
| **direction** | Where a snake moves or is asked to move; in `LinkMessage`, to the host or to the phone | *direction*; *link direction* |
| **dropped** | Held points that are lost; segments that become food | *dropped points*; *dropped segments* |
| **draw** | A result without a winner; what a program does with a frame | *draw* only for the first in rules and names |
| **effect** | `PointEffect`, what an event does to points; what an actor's shell carries out | *point effect*; *effect* |
| **end** | A side of the boundary; one end of a placement link; how an order stops | *players' end*; *link end*; *ending* |
| **event** | What happened in the arena; an event of the loopback simulation; a timer event of an actor | *arena event*; *simulation event*; *timer event* |
| **fact** | What is true of the game; what the ESA model read from the code | *fact*; *extracted fact* |
| **game** | What is played; in some identifiers the round (see *Round or game in identifiers?*) | *round* for identity, owner and duration |
| **hand over** | A successor's handover; passing orders on to the arena; the host program passing views to its drawing thread | *handover* only for the first; *pass on* |
| **history** | A course of interactions played to show or test the rules; the facts of a round in their order, as in *transmission history* | *history*; *transmission history* |
| **input** | What a run is given; what a contract covers; what a player types; time and randomness given to a game | *run inputs*; *admitted input*; *player input*; *execution input* |
| **intent** | What an Authority announces; what a pressed key asks for | *intent*; *control intent* |
| **interval** | Time between steps; steps between opportunities; time between clock probes | *step interval*; *interval between opportunities*; *probe interval* |
| **link** | The game's connection, open at opportunities; the network connection of host and phone | *orbital link*; *placement link* |
| **observations** | What a run showed, for comparing; in both Domain Applications and the host, what one call reports | *observations*; *report* |
| **placement** | Where a part of a realization runs; putting food on the board, as in *placement order* | *placement*; *food placement* |
| **record** | A submission or transmission record; the host's `Record` of receipts and deviations; a page's recorded inputs | Always with its qualifier |
| **reference** | The Domain Application in a comparison; a place in the code that uses something | *reference*; *code reference* |
| **refused**, **rejected** | A decision of the game; a phone fact without effect; an invalid call that throws | *rejected*; *refusal*; *invalid* |
| **release** | Passing orders to the arena for a step; formerly the time an order became due | *put to the arena*; never for a transmission |
| **replaced** | In records, the selection that was never sent; in `OrderActivated`, the executing order that is interrupted | *replaced selection*; *interrupted order* |
| **run** | A game played from prepared inputs; the execution of a step or a program | *run*; *run a step* |
| **status** | What classic snake tells besides the arena; in general, how something stands | *status*; *phase* in Orbital Orders |
| **settled** | Said of an ended order's points; of a step whose records were all shown | *settlement*; *settled step* |
| **start** | A player's request; the beginning of a round; the start layout; the clock command `START` | *start*; *round start*; *start layout*; *clock command* |
| **successor** | The order that follows another; in the coding conventions, the new value a function returns | *successor*; *next state* |
| **timeline** | The terminal's transmission timeline; a run's observations printed in order | *transmission timeline*; *run timeline* |
| **uplink** | The terminal's transmission timeline; the `Uplink` classes, a phone's sending end | *transmission timeline*; *link end* |
| **view** | A projection; a read-only `view_*` decorator; `orbital_view`, how the terminal looks | *view*; *view decorator*; *terminal view* |
| **window** | When a handover can still be chosen; how long a transmission may take | *handover window*; *transmission window* |
| `LinkTraffic` | Message counts in the loopback; logged texts in the WebSocket realization | Name the realization |
| `scoring_policy`, `food_policy`, `board_setup_policy`, `game_boundary` | One in each game | *classic* or *Orbital* before the name |

## Open questions

- **Phone or device?** Types and the reception say *phone* (`PhoneComposition`, `PhoneToHost`); the comments of
  `realizations/orbital_placements/` and all of `realizations/orbital_conformance/` say *device* (`DeviceObservations`),
  for the same thing. Recommendation: *phone*.
- **Round or game in identifiers?** The Game Authority became the Round Authority, but `Views::game` in
  `game_boundary.hpp` and `State::game` in `host_composition.hpp` still hold its view and state, and the round's time
  limit in `pacing_policy.hpp` is `GAME_DURATION`. Recommendation: rename them after the round.
- **Step or tick?** Orbital Orders says *step* everywhere but in `arena_authority::tick` and the comments of
  `routing_policy.hpp`; classic snake uses both, also in `TickRateChangeMsg`. Recommendation: *step*, with `tick` at
  most as the name of the arena's transition.
- **Executing or active?** Contracts and end reasons say *executing*; the type is `ActiveOrder` in
  `arena_authority.hpp`, and the terminal shows *active* in `orbital_view.cpp`. Recommendation: *executing*, also in the
  type.
- **Conclusion or game over?** Each game uses both words: classic snake's lifecycle has a `ConcludeIntent` in
  `classic_game_lifecycle_authority.hpp`, and the Orbital terminal has a `GameOver` in `orbital_frame.hpp` and shows
  *Game over*. Recommendation: *conclusion* in Orbital Orders and *game over* in classic snake; on screen either is
  fine.
- **Replaced or interrupted?** `OrderActivated::replaced` in `order.hpp` names the interrupted order, while the same
  field of the two records names a selection that was never sent. Recommendation: `interrupted` in `OrderActivated`.
- **Rejected or refused?** The game's types say *rejected*, their comments in `game_boundary.hpp` say *refused*, and
  `Refusal` in `phone_fact_reception_authority.hpp` is something else. Recommendation: *rejected* for the game's
  decisions and *refusal* only for phone facts.
- **What replaces release?** The timing rule it came from is gone, but `released` remains in `arena_authority.hpp` and
  `release` in `phone_fact_reception_authority.hpp`. Recommendation: name them after *taking part* in a step.
- **Uplink or transmission timeline?** The terminal titles the box *Transmission*, `orbital_frame.hpp` calls it
  *uplink*, and `Uplink` is also a phone's sending end in the realizations. Recommendation: *transmission timeline*.
- **Handover hint or handover prospect?** `HandoverHint` in `orbital_frame.hpp` is only an alias of `HandoverProspect`.
  Recommendation: drop the alias.
- **Do held and banked cover all points?** The Blog Glossary describes them for the points of an executing order; in
  `scoring_policy.hpp` and `round_authority.cpp` a handover bonus is held too, and penalties and food eaten without an
  order are banked at once. Recommendation: the wider meaning, as defined here.
- **When does the handover window open?** `handover_authority.hpp` says that a completion opens it. In
  `handover_authority.cpp` a successor can be chosen before the expected completion already, and the test
  `PromptsHandoverBeforeExpectedCompletion` pins that. Recommendation: keep the behavior and correct the comment.
- **What earns the handover bonus?** `orbital/scoring_policy.hpp` calls it the worth of a completion that takes over; the
  Handover Authority grants it when the successor activates and banks it with that successor's completion.
  Recommendation: say that taking over earns it and completion banks it.
- **Link delivery guarantee or transport guarantee?** The first is the name in `link_delivery_guarantee.hpp`, the second
  that of the Blog Glossary. Recommendation: the code's name.
- **Do game effects still exist?** Nothing includes `include/snake/state_with_effect.hpp`, which defines `GameEffect`
  and `StateWithEffect`, yet `README.md` presents it as how effects are described. Recommendation: remove both, so
  *effect* keeps one meaning in the actors.
