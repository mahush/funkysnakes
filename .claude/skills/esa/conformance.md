# Histories and conformance

A **history** is a sequence of interactions and execution inputs in domain terms. As a test it comes with the expected
outcomes. How to write a test is in the `unit-tests` skill, which level answers which question in `tests/README.md`.
(CONF-03)

## Which test

- **Owner test:** the facts go in, the result is read through queries and outputs. Authorities run with the real Policy.
  When a Policy's value changes, its own tests change; an Authority's may see new numbers but check the same thing.
  (CONF-10 to CONF-12)
- **Whole-scope history:** only through the boundary and the execution interface, in domain terms, with time, entropy
  and order fixed. (CONF-02 to CONF-04)
- **Comparison:** the realization against the Domain Application. It replaces neither of the others, nor direct tests of
  each platform property the boundary does not show. (CONF-17, CONF-23)
- If a test needs a setup the product never offers, such as starting from a prepared state, put it into a test-only
  seam, outside the boundary and the execution interface. (CONF-18)

The accepted histories are the baseline. Work that preserves behavior keeps every outcome; work that changes it changes
the owner and the histories that show the difference together, and the rest stay. (CONF-06)

## Comparing

1. Declare first which histories correspond and which observations are compared, such as outcomes, rejections, settled
   values, how the run ends, required views. Both are fixed before a mismatch appears; loosening them afterwards is a
   decision for the developer, never a repair. (CONF-30, CONF-31, CONF-37, CHG-51)
2. Drop mechanics, such as how often a view is updated. Keep every declared order and intermediate observation.
   (CONF-32)
3. Align by events of the domain, not by wall clock. Give the reference each action at the time it happened, not when
   the realization received it. (CONF-33, CONF-36)
4. Include what the realization can produce within its declared guarantees and the reference does not: late, reordered,
   repeated. A passing reference history says nothing about these. What only a violated guarantee could produce is
   invalid input. Where a Platform Assumption is violated, test its defined outcome and claim no conformance for that
   run. (CONF-09, CONF-25, CONF-52)

## Reading a difference

| Difference | Call it |
|---|---|
| the domain permits several histories, or a violated Platform Assumption had its defined outcome | deviation |
| a Platform Guarantee was violated | platform defect |
| any other, after dropping mechanics | conformance failure |

(CONF-26)

- If the reference shows the intended behavior, look at the realization first. If the reference surprises, look at the
  owners and the Domain Application's wiring. (CONF-21)
- To locate a wrong value, feed the owner the known facts in one test. If it fails, the fault is behind that owner's
  contract; if it passes, follow the facts back. (CONF-15)
- An action that took effect at another step is another history. Aligning observations cannot repair that. (CONF-34)

**Before you finish,** check that the evidence names its assumptions and bounds: it covers the histories that ran, and
shows that the stated meaning is kept, not that it is the right one. (CONF-70, CONF-71)
