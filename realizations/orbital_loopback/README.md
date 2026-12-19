# Orbital loopback realization

Orbital Orders played by a host and one device per player in one process, connected by in-process links. The
Platform Application composes the host and the phones for this topology, free of transport, and offers the same two
interfaces as the Domain Application; the loopback platform simulation supplies it time and carries its link messages
under varied timing. Its counterpart, the domain
execution simulation, lets time pass for the Domain Application. Conformance runs play the same inputs over both, and a
comparison reports where their observations differ.

The parts every realization shares live beside this directory: the host, the phones and their link in
[`orbital_placements`](../orbital_placements), and what states, observes and compares runs in
[`orbital_conformance`](../orbital_conformance).

This page is an overview only. The rules and their reasons are stated in the header comments it points to.

```
                  inputs: round, random seed, taps at given times, duration
                                        |
              +-------------------------+-------------------------------------------+
              | playInPlatformApplication                                           | playInDomainApplication
              v                                                                     v
  +- loopback platform simulation -----------------------------+    +- domain execution simulation ---+
  | host time, step loop, phone timers, taps,                  |    | time passes to each tap and     |
  | link delays, tie-breaks: one event queue                   |    | each step; taps in time order   |
  |                                                            |    |                                 |
  | +- Platform Application ---------------------------------+ |    | +- Domain Application --------+ |
  | | phone A <--- link ---> host <--- link ---> phone B     | |    | | one process, no links,      | |
  | | no transport                                           | |    | | one logical clock           | |
  | +--------------------------------------------------------+ |    | +-----------------------------+ |
  |                                                            |    |                                 |
  +------------------------------------------------------------+    +---------------------------------+
              | reports at both ends                                                | reports at both ends
              v                                                                     v
         observations                                                          observations
              |                                                                     |
              +-------------------------------> comparison <------------------------+
                                                    |
                                                    v
                                      divergences, facts set aside
```

Every event of a run over the loopback platform simulation, from the host's step loop, a phone's timer, a player's taps
or a link, goes through one event queue in simulated time.

## Where the details are

| What | Header |
|---|---|
| The host and a device: their owners and how they route facts | [`host_composition.hpp`](../orbital_placements/host_composition.hpp), [`phone_composition.hpp`](../orbital_placements/phone_composition.hpp) |
| The host and the phones composed, and the transport their links run over | [`platform_application.hpp`](platform_application.hpp) |
| What travels between host and device | [`placement_link.hpp`](../orbital_placements/placement_link.hpp) |
| What a run plays, the same in both applications | [`run_inputs.hpp`](../orbital_conformance/run_inputs.hpp) |
| The events of a run and the order of simultaneous ones | [`event_queue.hpp`](event_queue.hpp) |
| What every link delivers, and how late the platform may be (Platform Guarantee and Platform Assumption) | [`link_delivery_guarantee.hpp`](../../semantic_artifacts/include/platform/orbital/link_delivery_guarantee.hpp), [`timing_assumption.hpp`](../../semantic_artifacts/include/platform/orbital/timing_assumption.hpp) |
| How the platform is simulated, and the timing contract under which a run is to agree | [`loopback_platform_simulation.hpp`](loopback_platform_simulation.hpp) |
| How the Domain Application is run, the counterpart of the platform simulation | [`domain_execution_simulation.hpp`](../orbital_conformance/domain_execution_simulation.hpp) |
| How a run is played in the Platform Application and in the Domain Application | [`conformance_runs.hpp`](conformance_runs.hpp) |
| What a run reports | [`observations.hpp`](../orbital_conformance/observations.hpp) |
| What is compared, when, and what is set aside: the declared correspondence (platform semantics) | [`comparison.hpp`](../orbital_conformance/comparison.hpp) |
| The reference | [`orbital_game_domain_application.hpp`](../../semantic_artifacts/include/domain/orbital/orbital_game_domain_application.hpp) |

The runner, `orbital_loopback_runner [seed] [on-time|jitter|late|ahead]`, prints one simulated game, its link log and
the comparison ([`src/orbital_loopback_runner.cpp`](../../src/orbital_loopback_runner.cpp)). The tests are in
[`tests/test_orbital_conformance_runs.cpp`](../../tests/test_orbital_conformance_runs.cpp),
[`tests/test_orbital_platform_application.cpp`](../../tests/test_orbital_platform_application.cpp) and
[`tests/test_orbital_loopback_event_queue.cpp`](../../tests/test_orbital_loopback_event_queue.cpp).
