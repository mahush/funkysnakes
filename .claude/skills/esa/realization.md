# Realization

## Which wiring starts to decide

In the Domain Application, interactions take effect one at a time, in order, exactly once and in time. A distributed
realization does not keep this by itself. For each wire it reuses or replaces, name which of the four leaves the wire no
choice. If the realization keeps it, the wire stays mechanics. If not, name the new inputs and give each choice they
open an owner: a Platform Policy, a Platform Authority where deciding needs memory, or a domain rule. (REAL-16, REAL-33
to REAL-36)

## What a platform owner may decide

- It establishes guarantees, decides what follows from a violated Platform Assumption unless the domain defines it, and
  decides what the boundary does not mention because only the realization has it: devices and connections. The boundary
  knows a user who acts, not the device or connection this arrives on. (REAL-52)
- Within the declared guarantees and assumptions, a consequence that changes allowed outcomes is the domain's. (REAL-15)
- Example: whether a connection that was lost and restored still stands for the same user is platform. Ignoring a start
  because a user is missing gives an ordinary action a new outcome, so it needs a domain owner, or a declared stage
  outside the scope with its own (APP-50).

## The Platform Application

Where a realization has one, it routes facts between domain and platform owners and, where feasible, leaves clocks,
scheduling and transport to a driver outside. A simulated driver then runs the topology deterministically, to be
compared with the Domain Application. (REAL-39, REAL-40)

## Guarantee or assumption

- Classify each property others rely on by what its violation means (rule 16). A run in which an assumption was violated
  need not match the reference. (REAL-51)
- What an owner asks is a Policy; what it relies on is a guarantee. Where keeping the property needs state, such as
  sequence numbers or resending, a Platform Authority keeps it. (REAL-53)
- State it once if several rely on it: what it binds, what it promises and does not, what follows from a violation.
  (REAL-38)
- A delivery setting or an adapter does not create an end-to-end guarantee. Test the property itself. (REAL-14, REAL-47)

## Lateness

Decide first which case it is (REAL-20):

- **Learned late:** the action happened as required, and someone hears of it later. The receiving owner reconciles with
  identities and its own rules, and its results stay provisional until then. (REAL-21)
- **Happened late**, not at all, or in another order: reconciling cannot undo it. Keep the timing, for example by
  deciding where the clock runs, or have the domain permit the other history. If a Platform Assumption covers it, its
  violation has the defined outcome. (REAL-22)

Decide which moment counts, the action's or its receipt. An owner states every tolerated lateness. A time the domain
fixes, such as when an owner established a fact, keeps its meaning whenever others receive it. Each device calls its
owners with its own clock; what an interval means stays the Policy's. (REAL-17, REAL-18, REAL-21)

## Owners on different devices

List what crosses between them (REAL-25):

- **One-way fact:** send it over a link with a declared guarantee; the receiver has a result for every arrival it can
  see. Facts that wait there are state: a Platform Authority keeps them and decides which take effect, wait or are
  refused, and a Platform Policy whether a late one still takes part. (REAL-26, REAL-35)
- **Two-way**, one side needs an answer to go on: first check whether an owner straddles the line and its rules split
  into independent sets. If so, split it so that only a fact crosses. Otherwise wait for the answer, keep a replica,
  restrict operation or change the contract. (REAL-27)
- A **replica**, a copy of another device's owner state kept nearby, is platform; the original owner stays primary. One
  that restates the owner's rules is a sign of a missed split. (REAL-31, REAL-32)

## When the realization cannot keep the contract

Choose explicitly: strengthen the realization, restrict operation with a defined visible behavior, or change the domain
contract. The domain's needs decide, and commitments already given are kept. A changed contract is a domain change, made
in the owners and the Domain Application first. (REAL-11 to REAL-13)

## Libraries and components

Using a component does not make its behavior mechanical. The project's choice and settings of it are Platform Policies;
the behavior it relies on is a referenced guarantee or an assumption. Settle every setting that changes an outcome,
defaults included. Retry, timeout or lifecycle rules the project adds around it need an owner; state inside the
component does not. (REAL-42 to REAL-46)

**Before you finish,** check, for what you changed, that two realizations that keep all stated choices, guarantees and
assumptions could not differ in a way anyone cares about, permitted histories aside. (REAL-48)
