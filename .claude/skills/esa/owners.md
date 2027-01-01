# Owners

## Where the line runs

- **Separate** two states when each means something on its own and each has rules that need not agree with the other's.
  Check it in both directions: change one side's rules, and the other side reads as before, with other facts at most.
  (OWN-05, OWN-06)
- **Keep together** rules whose outcomes are decided together, including their order: one transition of one owner.
  (OWN-07)
- Ownership follows state. Entities, status enums, classes and devices are places to look, not units of ownership. A
  topology may reveal a split, which then still has to pass the check above. (OWN-03, OWN-09, OWN-10)
- Keep apart what is **intended**, what **happened** and what someone has **learned** of it. Each can have an owner of
  its own. (CORE-25)
- **Nested Authority:** one whose state another Authority holds and drives. The outer one decides which inner
  transitions happen and when; the inner one defines what each does. Outsiders ask the outer one. (OWN-11)
- Each owner costs a contract that covers every input. A nested state earns its own owner when its rules have real
  alternatives the team would discuss; a calculation without a meaningful alternative earns none. (OWN-36, OWN-65,
  OWN-66)

## Authority or Policy

Ask in this order (OWN-35, CORE-27):

1. Would a reasonable alternative change the product? No: a calculation.
2. Does it establish valid state or define its evolution? Yes: Authority.
3. Must it agree with the rules of the state it is applied to? Yes: a rule of that state's Authority.
4. Otherwise: a Policy, whoever asks it. One constant is enough. (OWN-37)

- A Policy's facts are all explicit inputs, read through queries, never the Authority's state itself. (OWN-39, OWN-40)
- Choices that must agree with each other share one Policy, as sibling functions if they are asked at different times.
  (OWN-45, OWN-46)
- An Authority depends on the set of answers a Policy allows. A new value stays behind the Policy; a new kind of answer
  changes the contract. (OWN-50)
- A choice that starts to need memory, such as retries, freshness or escalation, has become an Authority's. (OWN-43)
- Platform choices take the same path and become Platform Policies or Platform Authorities. (OWN-55)
- A correspondence between independently owned histories that no Policy and no legitimate higher Authority can own might
  need a Protocol Contract. Describe it and take it to the developer. (OWN-58)

## The contract

The **public contract** is the set of operations at which an owner meets its users: an Authority's construction,
transitions and queries, a Policy's answers. (OWN-13, OWN-39)

- **Construction** turns a given setup into valid state, or refuses it. Choosing the setup is a Policy's answer that
  composition passes in. (OWN-14, OWN-51)
- **Transitions** depend only on state and explicit input, and keep the invariants. They return the new state plus what
  it does not encode: an intent, a rejection with its reason, a fact for others. An **intent** tells others to act and
  is emitted once, by the transition that causes it. (OWN-16 to OWN-19)
- **Queries** return an observation someone needs and leave the state as it is. (OWN-20, OWN-22)
- Aim for a small contract in front of much meaning. A user who has to read the implementation is missing a query or an
  outcome. (OWN-71, OWN-72)

## Inputs

- "Can arrive" is wider than "is accepted". Each stale, duplicate, unknown or out-of-scope input gets a result the
  owner's rules choose: a rejection, a no-op, a record. (OWN-28, OWN-29)
- Inputs carry the identities needed to classify them, such as round, step or order. (OWN-30)
- An actual outcome belongs to its own request, also after a newer one replaced it. (OWN-31)
- Inputs that only a violated Platform Assumption produces need a result; those that only a violated Platform Guarantee
  produces do not. (OWN-33)

**Before you finish,** check, for the owners you touched, that a split you made passes the check in both directions,
each input you added or changed has a result with a test, and the header states what the owner decides and what it
leaves to others.
