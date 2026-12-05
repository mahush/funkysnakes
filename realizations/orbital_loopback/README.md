# Orbital loopback realization

Orbital Orders played by a host and one device per player in one process, connected by in-process links. The
Platform Application composes the host and the phones for this topology, free of clocks and transport; the loopback
platform simulation supplies it time and carries its link messages under varied timing. Conformance runs play the same
inputs in it and in the Domain Application, and a comparison reports where their observations differ.

This page is an overview only. The rules and their reasons are stated in the header comments it points to.

```
                  inputs: round, random seed, taps at given times, duration
                                        |
              +-------------------------+-----------------------------+
              | playInPlatformApplication                             | playInDomainApplication
              v                                                       v
  +- loopback platform simulation -----------------------------+    Domain Application
  | host time, step loop, phone timers, taps,                  |    (one process, no links,
  | link delays, tie-breaks: one event queue                   |     one logical clock)
  |                                                            |      |
  | +- Platform Application ---------------------------------+ |      |
  | | phone A <--- link ---> host <--- link ---> phone B     | |      |
  | | no clock, no transport                                 | |      |
  | +--------------------------------------------------------+ |      |
  |                                                            |      |
  +------------------------------------------------------------+      |
              | reports at the players' end                           | reports at the players' end
              v                                                       v
         observations                                            observations
              |                                                       |
              +---------------------> comparison <--------------------+
                                          |
                                          v
                            divergences, facts set aside
```

Every event of the simulated run, from the host's step loop, a phone's timer, a player's taps or a link, goes through
one event queue in simulated time.

## Where the details are

| What | Header |
|---|---|
| The host and a device: their owners and how they route facts | [`host_composition.hpp`](host_composition.hpp), [`phone_composition.hpp`](phone_composition.hpp) |
| The host and the phones composed, and the transport their links run over | [`platform_application.hpp`](platform_application.hpp) |
| What travels between host and device | [`placement_link.hpp`](placement_link.hpp) |
| What a run plays, the same in both applications | [`run_inputs.hpp`](run_inputs.hpp) |
| The events of a run and the order of simultaneous ones | [`event_queue.hpp`](event_queue.hpp) |
| How the platform is simulated, and the timing contract (platform semantics) | [`loopback_platform_simulation.hpp`](loopback_platform_simulation.hpp) |
| How a run is played in the Platform Application and in the Domain Application | [`conformance_runs.hpp`](conformance_runs.hpp) |
| What a run reports | [`observations.hpp`](observations.hpp) |
| What is compared, when, and what is set aside: the declared correspondence (platform semantics) | [`comparison.hpp`](comparison.hpp) |
| The reference | [`orbital_game_domain_application.hpp`](../../semantic_artifacts/include/domain/orbital/orbital_game_domain_application.hpp) |

The runner, `orbital_loopback_runner [seed] [on-time|jitter|late|ahead]`, prints one simulated game, its link log and
the comparison ([`src/orbital_loopback_runner.cpp`](../../src/orbital_loopback_runner.cpp)). The tests are in
[`tests/test_orbital_conformance_runs.cpp`](../../tests/test_orbital_conformance_runs.cpp),
[`tests/test_orbital_platform_application.cpp`](../../tests/test_orbital_platform_application.cpp) and
[`tests/test_orbital_loopback_event_queue.cpp`](../../tests/test_orbital_loopback_event_queue.cpp).
