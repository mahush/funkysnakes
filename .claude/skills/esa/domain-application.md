# Domain Application, boundary and wiring

## Scope and boundary

- A **scope**, or Domain System, is the part of the product one Domain Application runs. Choose it by what should be
  reasoned about together; it says nothing about processes or devices. One instance of the Domain Application is one run
  of the scope; a series of runs is a larger scope with its own owner. (APP-01 to APP-04)
- What happens before a scope, such as who plays which role, can be a declared stage outside it. Once that stage has
  real alternatives it is a scope of its own. (APP-50)
- The boundary declares interactions in domain terms and is the same for every realization. Payloads, polling and
  transport correlation stay in adapters. (APP-08, APP-09)
- It has one **end** per counterpart, or per group of counterparts that interact in exactly the same way. (APP-11)
- Outbound, it carries the outcome of every inbound interaction, what the scope did, and views with the owner-derived
  values a counterpart needs, so that no front end has to ask or imitate an owner. A front end performs effects and
  decides nothing. (APP-13, APP-47)
- Changing the boundary is a structural change: see [change.md](change.md).

## Execution inputs

- What a counterpart does is an interaction. What running at all requires is an **execution input**: elapsed time and
  entropy, through the execution interface beside the boundary, the delivery order, through the order of calls, and
  identities where several places generate them. (APP-16, APP-18, APP-19)
- Only the passing time and the random numbers come from outside. What they mean is decided by Policies: how long a
  delay lasts, or that a new item may appear only in a free place and each free place is equally likely. (APP-17)
- One logical clock that only moves forward by the time it is given. (APP-21)
- One run is one valid order of events, not a promise that others cannot occur. (APP-27)

## Wiring

Wiring may create owners and connect their contracts, route an output to a matching input, ask a Policy and pass its
answer on, filter by an owner's answer to exactly the question the routing asks, and carry out an intent. (APP-35 to
APP-37)

- If a wire needs domain knowledge to be understood, or combines facts into a trigger ("X happened and mode is Y"), move
  the combination into a Policy or behind an Authority's input. (APP-38)
- An owner states an order, timing or cadence that changes behavior; wiring carries it out. (APP-39)
- Keep the reference's wiring in the Domain Application and a realization's in its own compositions, readable as the
  overview of the system: types, order, conditions. (APP-33, APP-49, REAL-39)

## Phases and admission

A **phase** is a stage one run of the scope passes through. **Admission** is whether an interaction is accepted in the
current phase, such as a bid before the auction opened.

- Every inbound interaction reaches an owner in every phase, such as before the start, running and ended. Whether it is
  admitted is part of that owner's answer. (APP-41, APP-44)
- The Authority answers where admission must agree with its rules; otherwise an Admission Policy answers from the phase,
  which wiring derives from queries. (APP-44, APP-45)
- A rejection reason that reports a phase names that phase. (APP-46)
- Look at the edges first: an interaction before the start, time passing before the start or after the end, a
  second start. Wiring tends to answer these silently. Handling of elapsed time without a product choice, such as
  ignoring time before the start, is stated in the execution interface. (APP-20, APP-43)

**Before you finish,** check each interaction, execution input or phase you added or changed: in every phase the outcome
is defined, an interaction's by an owner, with a test for each. A table of inputs against phases shows gaps. (APP-20,
APP-42)
