# Terms

Each ESA term is defined once. The rules in `SKILL.md` define the kinds of meaning, the owners, fact, boundary, wiring,
the two applications, realization, guarantee and assumption. The references define the terms of their subject:

- [domain-application.md](domain-application.md): scope or Domain System, end, execution input, phase, admission
- [owners.md](owners.md): public contract, construction, transition, query, intent, nested Authority
- [realization.md](realization.md): replica
- [conformance.md](conformance.md): history, deviation

The rest:

- **Semantic artifact:** every owner, and the boundary, which contributes interactions and vocabulary but owns nothing.
- **Canonical:** reviewed and accepted as the statement of the rule the product is meant to realize. (CORE-03)
- **Counterpart:** a user, another system or a device outside the scope that interacts with it. A database is none.
- **Interaction:** what passes between a counterpart and the scope, inbound or outbound, in domain terms.
- **Execution interface:** the Domain Application's own interface beside the boundary, through which it gets time and
  randomness. (APP-19)
- **Topology:** which owners run where, and how they are connected.
- **Admitted input:** the calls a contract covers. Beyond them the callee promises nothing, so exclude only what no
  intended realization can deliver or what only a violated Platform Guarantee could. (OWN-28, OWN-33)
- **Projection:** a view put together from what owners answer. It decides nothing.
- **Delegation boundary:** the line below which code is checked only against its guarantees and tests, not reviewed for
  meaning.
- **Pinned behavior:** behavior that looks unintended but is kept on purpose, with a test, until someone decides the
  rule.
