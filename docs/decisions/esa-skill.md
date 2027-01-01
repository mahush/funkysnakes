# The esa skill shapes code, from rules condensed into the repository

For whoever wants to change the `esa` skill: why it is built this way. Agents that use the skill need none of it.

The skill makes agents shape the code base in the spirit of Executable Semantic Architecture. Visible product
decisions are a consequence of that, not the purpose. The skill condenses the ESA Rules in Basic Memory and adds working
practice; it does not replace them.

- **Source:** the ESA Rules, audited against ESA v7.1B. The ESA Rule Set for Agents, which the skill loaded before,
  rests on older sources, mainly v6.2B. Each condensed rule cites the full rules by ID, and those win. When ESA changes,
  the full rules change first, then the lines that cite them; nothing checks this automatically.
- **Form:** the core rules and a short guide for applying them in `SKILL.md`, the rest in files read when a task reaches
  them. The rules are versioned with the code, and Basic Memory is needed only for cases the files don't settle.
- **Guide, not steps:** it says what to mind before, while and after coding. Fixed steps would have all meaning listed
  before any code, but many decisions only show up while writing.
- **Working practice** (how to apply the rules, such as reading the contracts first) stays in the skill, marked as such,
  until real tasks show that it helps. Then it may move to Basic Memory.
- **Scope:** it loads for any code, not only for ESA directories, so that agents apply ESA from the first change on.
- **General rules:** the rules name nothing of this product, so that they also work for another project. What is
  specific to this repo is in `conventions.md`.
- **Terms:** the ESA terms are defined in the skill, as `GLOSSARY.md` holds only the project's own words. Each stands
  beside the rules that use it, and `terms.md` says where.
- **Reflection:** a run leaves a `REFLECT esa` line only if it struggled, as a line per run would be noise. The
  developer decides which ideas are adopted.

Revisit if the `REFLECT esa` lines show that agents miss something or misread a rule.
