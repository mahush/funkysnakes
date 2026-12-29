# funkysnakes Glossary

What this project's own words mean. *Classic snake* and *Orbital Orders* are its two games. The `glossary` skill says
what earns an entry and how to define, query and add one.

## Domain

**Activation**:
The **arena** taking a transmitted **order** into execution.

**Admission**:
Whether a **game** takes up what a player asks for at all.
_Avoid_: activation, which concerns transmitted orders

**Arena**:
The board with its snakes and food.

**Banked points**:
Points that count.

**Bite**:
A snake's **head** reaching a snake's body.

**Blocked food id**:
A **food id** that no food may take yet.

**Cadence**:
A recurring period of **game time** in classic snake that causes something.

**Cancellation**:
A player of classic snake taking back their **steering intentions**.

**Collection**:
A snake eating food in Orbital Orders.

**Completion**:
The **ending** of an **executing order** whose snake reached the **target**.

**Conclusion**:
The end of a **round**.
_Avoid_: game over, which ends a classic game

**Dropped points**:
**Held points** that are lost.

**Dropped segments**:
Segments that leave play.

**Elimination**:
The **ending** of an **executing order** because its snake died.

**Ending**:
How an **executing order** stops.

**Executing order**:
The activated **order** a snake currently follows.

**Food id**:
The short number by which players name a food.

**Game over**:
The end of a classic game.
_Avoid_: conclusion, which ends a round

**Game time**:
The time that counts for the game, as opposed to real time.

**Handover**:
A **successor** taking over from its **predecessor** in a way that earns a bonus.

**Handover chain**:
A player's consecutive **handovers**.

**Handover outlook**:
What a player can currently expect: no **handover**, one if they choose a **successor** now, or one with the successor
they already chose.

**Handover window**:
The time in which a **submission** can still lead to a **handover**.
_Avoid_: transmission window, which concerns the platform's timing

**Head** / **Tail**:
The first segment of a snake, and all the others behind it.

**Heading**:
The direction a snake currently moves in.

**Held points**:
Points that do not count yet.

**Interruption**:
The **ending** of an **executing order** because of a newer one.
_Avoid_: replacement, which concerns selections

**Opportunity**:
A **step** in which the **uplink** is open.

**Order**:
A player's instruction to move their snake to a **target**.

**Phase**:
Where a **game** stands: not started, running or concluded.

**Predecessor** / **Successor**:
The player's **order** that executed last, and the one that executes after it.

**Rejection**:
The answer that something a player or an **order** asked for does not happen.

**Replacement**:
A newer **submission** taking the place of a **selection**.
_Avoid_: interruption, which ends an executing order

**Replenish**:
To add food until the board holds its minimum again.

**Round** / **Game**:
One play of Orbital Orders, from start to **conclusion**. The two words are interchangeable.

**Route**:
The moves that lead a snake to its **target**.

**Scheduled step**:
The **step** in which a transmitted **order** is meant to reach the **arena**.

**Segment**:
One cell of a snake's body, its head included.

**Selection**:
The **order** a player currently has waiting for **transmission**.

**Settlement**:
The banking or dropping of **held points**.

**Shared screen**:
The one screen everybody around the **game** sees.

**Steering intention**:
A turn a player of classic snake asked for that their snake has not taken yet.

**Step**:
The unit of **game time**.

**Submission**:
The act by which a player issues an **order**.

**Target**:
The board position an **order** leads to.

**Transmission**:
The sending of a **selection** over the **uplink**.

**Transmission history**:
All **transmissions** of a **round**, in order.
_Avoid_: transmission schedule, which concerns opportunities

**Transmission schedule**:
All **opportunities** of a **round**.

**Uplink**:
The medium over which **selections** are transmitted.
_Avoid_: placement link, which connects host and phone

## Technical

**Checkpoint**:
The views at the end of a **step**.

**Conformance run**:
A **game** played in a realization and in the Domain Application, to compare the two.

**Declared correspondence**:
What is compared in a **conformance run**, when, and what is left out.

**Delay**:
How long a message is on its way.
_Avoid_: lateness, which concerns timers and steps

**Deviation**:
A **transmission** that did not reach the **arena** in its **scheduled step**.
_Avoid_: divergence, which a comparison finds

**Diagnosis**:
What the platform did during a run.

**Divergence**:
A difference between a realization and the Domain Application that is not permitted.
_Avoid_: deviation, which is allowed

**Engine** / **Manager**:
The actor that runs the **arena** of classic snake, and the one that runs a classic game's lifecycle.

**Fault**:
Something wrong on purpose in a run.

**Frame**:
What the Orbital terminal shows at one moment, without how it looks.

**Host**:
The **placement** that runs the **arena** and the **round**.

**Host game clock**:
The clock all times of a distributed **game** refer to.

**Lateness**:
How long after it fell due something ran.
_Avoid_: delay, which concerns messages

**Lobby**:
The time when no **game** runs on the **host**.

**Loopback**:
The realization in one process and simulated time.

**Observations**:
What a run showed the players and the **shared screen**.
_Avoid_: diagnosis, which is never compared

**Phone**:
The **placement** of one player.

**Phone fact**:
A **submission record** or **transmission record** that reached the **host**.

**Phone page**:
The web page on which a player plays Orbital Orders.

**Placement**:
Where a part of one realization runs.

**Placement link**:
The connection between the **host** and one **phone**.
_Avoid_: uplink, which is part of the game

**Platform Application**:
The **host** and all **phones** of the **loopback** put together.

**Player's side**:
The part of the players' end that belongs to one player.

**Production**:
The classic program made of actors, as opposed to its Domain Application.

**Random seed** / **Variation seed**:
The seed of the **game**'s randomness, and that of a run's timing.

**Reading**:
What a **phone** takes the **host game clock** to show.

**Seat**:
A player's place in a **game** on the **host**.

**Settled step**:
A **step** by whose **checkpoint** the **shared screen** had shown every record made so far.
_Avoid_: settlement, which concerns points

**Submission record** / **Transmission record**:
The published fact that a **submission** or a **transmission** happened.

**t0**:
The point in time when the **game** starts, on the **host game clock**.

**Tap**:
A planned input of a **conformance run** that causes a **submission**.

**Tie**:
Events of different sources due at the same time.

**Transmission timeline**:
The terminal's picture of the **transmission schedule**.

**Transmission window**:
The time from an **opportunity** to the **scheduled step**.
_Avoid_: handover window, which concerns the player's choice

**Virtual clock**:
The Domain Application's count of **game time**.
_Avoid_: host game clock, which times a distributed game
