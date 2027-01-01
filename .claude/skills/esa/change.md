# Classifying, reviewing and delegating a change

## Classify

Ask which meaning the change can alter: decisions, rules of state, guarantees, assumptions, the boundary. Where it sits
is a first clue. How many lines changed and who wrote them say nothing about it. (CHG-01, CHG-02, CHG-11)

| Class | Example | Review asks |
|---|---|---|
| Mechanics | a faster lookup, an owner restructured inside | did meaning slip in, and does the evidence show that nothing meaningful changed? (CHG-25) |
| Local rule | a price, a delay | is this how the product should behave? (CHG-17) |
| Structural | owners added or split, boundary changed, domain and platform reclassified | is the line in the right place, and who is affected? (CHG-07) |
| Precedent, control | a pattern others will copy, a harness, a generator | what will follow from it, and what if it is wrong? (CHG-08, CHG-30) |

- A mixed change is split, or takes the strictest class of its parts. Uncertainty raises the scrutiny. (CHG-12, CHG-13)
- An upgrade, a setting or a swapped component is classified by what it does to relied-on behavior. (CHG-11)
- A changed guarantee or assumption changes meaning even if no owner changes: check everyone who relies on it. (CHG-31,
  REAL-38)
- Operational risk is judged separately: a mechanical change to startup or stored data can still be dangerous. (CHG-09)

## Review

1. Present the intended decision first, then changed meaning, ownership, impact, evidence and its limits. (CHG-22)
2. **Behind the contract** the change concerns its owner alone: do the rules still agree with each other, and does the
   contract hold? **Through the contract** it reaches every user of it. (CHG-16, CHG-17)
3. By kind of owner:
   - Policy: which alternatives exist, why this one, which outcomes changed? (CHG-26)
   - Authority: are states, guards and invariants coherent, and does every input have a result? (CHG-27)
   - Platform owner: also, does each violated assumption have an outcome, and does an ordinary action get an outcome the
     Domain Application does not have? Do the affected domain rules still hold? (CHG-05, CHG-31)
   - Boundary or scope: did a rule or a transport detail leak in? (CHG-29)
   - Wiring: the wiring test for every condition. (CHG-23)
4. Whether the whole product still behaves well is a question for histories and playing, not for the owner's review.
   (CHG-19)

## Order of work

- A rule change that needs two owners becomes one change per owner, plus the fact that connects them. (CHG-18)
- A structural change comes alone, in the owners and the Domain Application before any realization. (CHG-21)
- When moving an existing rule, keep its behavior; fix it in a second change. (ADOPT-03)

## Delegating

Rule 17 says what an agent may settle. A delegated task names the owners it may change and starts from the accepted
histories. Several AI reviews do not add up to one independent human judgment. (CHG-41, CHG-46)

**Before you finish,** check that each part has a class with its reason, and every "only mechanics" has evidence.
(CHG-10, CHG-43)
