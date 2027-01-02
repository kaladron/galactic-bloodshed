<!-- Keep this file comfortably under 24,000 bytes (Jetski's per-file rule truncation limit). Put long walkthroughs, code templates, and examples in .github/skills/. -->

# AI Agent Guide for Galactic Bloodshed

## Project Overview

**Galactic Bloodshed** is a multiplayer space empire game server written in modern C++26 (modernized from the classic early-1990s game).

- **Language & Toolchain**: C++26 with C++ Modules (prefer `import std;` over `import std.compat;`), CMake 4.0+ (Ninja), LLVM/Clang 22+ with libc++ 22+.
- **Architecture**: Command-based server with player actions as free functions; see [`ARCHITECTURE.md`](ARCHITECTURE.md) for the full 7-tier architecture, module layout, and data flow.
- **Database & Paths**: SQLite3 for persistent storage using a two-pattern layout (`gb/dal/schema.cc`; all 13 tables are `STRICT`, and `Database` enables `foreign_keys = ON`, `DEFENSIVE = 1`, `DQS_DML/DQS_DDL = 0`, `TRUSTED_SCHEMA = 0`): flat queryable tables (`tbl_sector`, `tbl_news`, `tbl_telegram`, `tbl_commod`) are plain `STRICT` relational tables via `Statement`; the other 9 tables (nested/polymorphic documents and tiny zero-generated-column tables) are plain `TEXT` JSON `STRICT` tables (object-only JSON `CHECK`) via `JsonStore` + Glaze with `STORED` generated columns strictly for FKs/indexes. Default DB path is resolved via `default_db_path()` (`gb.entities:build_config`, joining `PKG_STATE_DIR / "gb.db"`: `build/gamedata/gb.db` in Debug, `/var/lib/galactic-bloodshed/gb.db` in Release). Runtime/test overrides: `GB_DATADIR`, `GB_HELPDIR`, `GB_STATEDIR`.
- **Dependencies & License**: Minimal — SQLite3, glaze (JSON), scnlib (parsing). Apache-2.0.

## Agent Skills

Read the matching skill in `.github/skills/` for full templates, examples, and step-by-step workflows:

- **add-field-to-serialized-entity**: `.github/skills/add-field-to-serialized-entity/SKILL.md` — Add fields to persisted entities (relational columns or JSON/Glaze metadata).
- **atomic-commit-workflow**: `.github/skills/atomic-commit-workflow/SKILL.md` — Bite-sized (~200 LOC) commits with in-commit tests.
- **clang-format**: `.github/skills/clang-format/SKILL.md` — Format C++ files before committing.
- **clang-query-refactoring**: `.github/skills/clang-query-refactoring/SKILL.md` — AST-matcher queries for codebase-wide refactors.
- **clang-tidy**: `.github/skills/clang-tidy/SKILL.md` — Run `./tools/tidy-changed.sh` before committing.
- **command-implementation**: `.github/skills/command-implementation/SKILL.md` — Author commands with `CommandDescriptor`.
- **command-test-matrix**: `.github/skills/command-test-matrix/SKILL.md` — 4-way command unit tests (happy path, guest, governor, scope).
- **database-test-pattern**: `.github/skills/database-test-pattern/SKILL.md` — In-memory SQLite testing, `TestContext`, fixtures, and persistence verification.
- **domain-documentation**: `.github/skills/domain-documentation/SKILL.md` — Player-facing technical guides in `docs/`.
- **entity-domain-methods**: `.github/skills/entity-domain-methods/SKILL.md` — Computed predicates, domain methods, and structured manifests.
- **entity-list-iteration**: `.github/skills/entity-list-iteration/SKILL.md` — `::readonly(...)` and mutable `XxxList` iteration.
- **entity-manager-access**: `.github/skills/entity-manager-access/SKILL.md` — Scoped `mutate_*`, `with_*`, and `peek_*` access.
- **generate-commit-message**: `.github/skills/generate-commit-message/SKILL.md` — Draft repository-wide commit messages.
- **module-file-template**: `.github/skills/module-file-template/SKILL.md` — Standard C++26 module structure, headers, and import order.
- **n-tier-architecture**: `.github/skills/n-tier-architecture/SKILL.md` — Layer boundaries and allowed dependencies.
- **phased-migration-plan**: `.github/skills/phased-migration-plan/SKILL.md` — Author and update multi-step plan artifacts.
- **repository-pattern**: `.github/skills/repository-pattern/SKILL.md` — DAL and repository implementation patterns.
- **strong-id-types**: `.github/skills/strong-id-types/SKILL.md` — Type-safe IDs, semantic aliases, and sparse `std::flat_map`/`std::flat_set`.

See also [`gb/commands/AGENTS.md`](gb/commands/AGENTS.md) (command conventions) and [`client/AGENTS.md`](client/AGENTS.md) (Python client).

## Workflow & Development Principles

### 1. Bite-Sized Commits (~200 LOC per Commit)
- Aim for **150–250 lines changed per commit**; keep each commit atomic, single-responsibility, and easy to review.
- Every commit must compile cleanly (`ninja -C build`) and pass 100% of tests (`(cd build && ctest)`).
- **In-place review fixes**: When addressing feedback on stacked commits, use `git rebase -i` to amend the relevant commit in-place instead of stacking redundant fixup commits.

### 2. In-Commit Testing (Never Defer Tests)
- **Every commit** adding features, refactors, helpers, or command descriptors **MUST** include its unit tests in the same commit.
- **Test fidelity & completeness**: Preserve all distinct test cases, assertions, and edge scenarios; never drop, truncate, or over-consolidate tests during modernization. Keep realistic entity setup (e.g., `race.mass()`, `race.metabolism()`, distinct IDs such as Player 1 for deity and Player 2 for mortal).
- **Preserve domain formulas & template lookups**: Initialize test entities using `ship_template(type)` and domain calculations rather than arbitrary hardcoded magic numbers.
- **MC/DC coverage**: Aim for 100% Modified Condition/Decision Coverage across new and modified boolean decisions. Keep compound conditionals simple and independently toggle each condition in tests.

### 3. Plain English Architecture Documentation
- Explain designs in `ARCHITECTURE.md` in clear, concise plain English with high-level lifecycle diagrams.
- Do **not** dump large struct definitions or boilerplate code blocks into `ARCHITECTURE.md`; update it incrementally as new systems or patterns land.

### 4. Context Refresh & Plan Anchoring Protocol
- Store multi-commit plans as artifacts in the conversation artifact directory (not in the repository).
- Re-check the active plan artifact before starting each commit to preserve constraints, ordering, and test expectations, and update it after each commit is approved.

### 5. Low Cyclomatic Complexity & Domain Decomposition
- Keep domain functions and turn passes small with low cyclomatic complexity ($\text{CC} \le 10$); decompose monolithic algorithms into composable, single-responsibility helpers.
- Export discrete domain sub-steps in the module interface when doing so enables isolated unit testing without heavyweight integration setup.

### 6. Responding to User Inquiries & Test Integrity
- When the user asks about code structure, encapsulation, or interfaces, answer and explain trade-offs first before modifying code.
- **Never delete, drop, or truncate unit tests** in response to a structural question; if a helper is exported for granular unit testing, state that rationale clearly.

### 7. Code Hygiene & Style Conventions
- **Docstring & comment integrity**: Every C++ source and test file begins with `// SPDX-License-Identifier: Apache-2.0` followed immediately by `/// \file <filename>` and `/// \brief <description>`. **NEVER** strip existing docstrings, file comments, stanza comments, inline explanatory comments, or test setup explanations.
- **TODO & disabled test retention**: Resolve TODOs when doing the work they describe, but **NEVER** silently delete TODO comments, migration markers, or commented-out tests without implementing the underlying fix.
- **Cross-reference manual pages**: Check `help/<command>.md` when setting `CommandDescriptor` metadata (scopes, `min_args`, AP costs, syntax).
- **Comment placement**: Place explanatory comments at the **top of a code stanza**, not trailing at the end of statements.
- **Unused parameters**: Omit intentionally unused parameter names (`bool quit(CommandArgs, GameObj& g)`) instead of using `[[maybe_unused]]`.
- **Initialize to final `const` value**: Avoid dummy zero/default-initializing a local and reassigning it across branches (`T x{}; if (...) x = a; else x = b;`). Declare locals `const` at their final value using a ternary, a direct return from `mutate_*`/`with_*`, a short IILE/closure (`const auto x = [&] { ... }();`, ~3–10 lines), or a named helper for larger logic. Note that `Bounded` members still default-construct `noexcept` to `Min` (omit `= 0` and `{}` to avoid throwing `Bounded(int)` and `readability-redundant-member-init`).
- **No `_impl` suffixes or forwarding wrappers**: Name command handlers directly in `GB::commands` (`bool bless(CommandArgs, GameObj&)`) and assign `.handler = &bless`.
- **Clean numeric literals**: `ID<"brand", T>` converts implicitly where the target brand is unambiguous (`race.set_player_id(1)`). Keep explicit typed IDs (`player_t{2}`, `governor_t{1}`, `starnum_t{1}`, `planetnum_t{1}`, `shipnum_t{3}`) in multi-ID parameter sequences (to guard against swaps) and deduced template assertions (`test::expect_eq(res.victim, player_t{2})`). Avoid unrelated churn on untouched lines.
- **Numeric safety and cast hygiene**:
  - Use one uniform contract across `Bounded`, `Percentage`, `Temperature`, and future `Quantity` wrappers: private `value_`, `try_from()` returning `std::optional`, `clamped()`, fail-fast `T{v}`, `explicit operator T()`, `.value()`, and `.as_double()` (plus `.as_fraction()` on `Percentage`), backed by C++26 `std::add_sat`/`sub_sat`/`mul_sat`/`div_sat`/`saturate_cast` and `std::cmp_*`.
  - Keep floating-point formulas in `double` from start to finish and convert to an integer **once** at the storage or deduction boundary via `saturate_trunc`, `checked_trunc`, `saturate_round`, or `checked_round` (`gb/entities/types.cppm`) — never truncate and widen back, and never duplicate inline `static_cast<double>(std::numeric_limits<T>::max())` clamps.
  - Never put arithmetic inside a widening `static_cast` (e.g., `static_cast<double>(a * b)`); widen each operand first via `.as_double()`, `.as_fraction()`, or a small scaling helper, and omit redundant `static_cast<double>` on lossless `std::int32_t` → `double` promotions.
  - Never pass negative balances as signed deltas; use explicit `deposit`/`withdraw` (or `try_withdraw`) or a dedicated delta type such as `temp_delta_t`.
- **No Hungarian / `k` prefixes**: Use `snake_case` for constants and descriptors (`capital_cmd`, not `kCapitalCmd`).
- **No migration comments**: State preconditions cleanly rather than documenting past refactors.
- **Fail-fast on missing internal entities & SQLite constraint errors (no defensive `try/catch`)**: Every `peek_*()` (except `peek_server_state()` and `peek_ship_exam()`, which return cached defaults) throws `EntityNotFoundError` when missing — none return `nullptr` — and `with_*()` forwards directly to `peek_*()` without swallowing exceptions or returning `std::optional`. `JsonStore`/`Database`/`Statement` throw `SqliteError` on constraint violations. Never wrap validated internal ID lookups (`g.snum()`, `where.snum`, parsed `Place` values) or persistence/deletion calls (`mutate_*`, `destroy_ship`, `kill_ship`, `delete_ship`) in `try/catch`; let exceptions propagate. Wrap in `try/catch` **strictly** for untrusted user-supplied raw IDs (e.g., `#123`).
  - **SQLite threat model**: A corrupted database is unrecoverable — always let the process die. Do not add defensive recovery, rollback-and-continue, extra DAL queries, or speculative cross-column consistency checks solely to detect hand-corrupted SQLite rows, and do not propose them in §8 critiques. Only inspect persisted data to avoid UB (e.g. `std::unreachable()`), avoid silently masking a parse failure as "row missing" (which would overwrite state), or eliminate duplicate storage in the schema/API.
  - **No generic `catch (...)` or swallowing unexpected exceptions**: Aside from central access-control/rejection handling (`gb/commands/dispatch.cc`), untrusted-ID `EntityNotFoundError` lookups, and top-level fatal log-and-exit boundaries (`gb/server/server.cc`, `gb/server/GB_server.cc`), do not add `try/catch` or generic `catch (...)` blocks that swallow exceptions — unexpected exceptions (including `EntityInUseError`, since the server is single-threaded) signal a bug and should kill the server. Use RAII guards (e.g. `Transaction` or a `noexcept(false)` cleanup guard) for rollback/release on unwind instead of `catch (...)`.
- **Code formatting scope**: Run `clang-format -i` strictly on C++ files (`.cc`, `.cppm`, `.h`, `.hpp`) — **NEVER** on CMake (`CMakeLists.txt`, `*.cmake`) or JSON files.

### 8. Pair Programming Discipline & Mandatory Technical Critique
- **No sycophancy**: Critically analyze proposed designs, API signatures, and domain models rather than agreeing by default.
- **Mandatory 3-point critique**: Actively evaluate (treating hand-corrupted SQLite rows as out of scope per §7's SQLite threat model):
  1. *Type Safety*: Does the type system prevent illegal states (mismatched reference frames, negative values, out-of-bound enums)?
  2. *Failure Modes*: How can callers misuse or misunderstand this interface?
  3. *Adversarial Counterargument*: What is the strongest technical reason *against* this design, or what is a cleaner alternative?
- **Zero hidden hesitations**: Surface edge cases, alternative designs, and code smells explicitly in prose.

### 9. Gated Execution & Two-Stage Commit Protocol
- **No unprompted coding**: When asked for planning, analysis, design discussion, or documentation updates, do **not** modify files in `gb/`. Wait for an explicit directive.
- **Two-stage commit gate**:
  1. *Stage 1 (Present & Stop)*: Implement code and unit tests together, verify with `ninja -C build` and `ctest`, and present the full `git diff` and proposed commit message in markdown. **STOP AND WAIT** — never stage or commit autonomously.
  2. *Stage 2 (Human Approval)*: Run `git commit` only after explicit human review and approval.
- **Document bugs & latent bugs**: Describe any bugs, latent bugs, edge cases, or invariant violations fixed in the commit message body. Never lock in latent bugs with unit tests; fix the defect, assert the right invariant, and update `docs/` if player-facing mechanics change.
- **Variable hygiene & encapsulation**: While modernizing, rename cryptic legacy names, reuse shared domain helpers, and strengthen encapsulation rather than bypassing member methods.
- **Continuous domain docs**: Update player-facing guides in `docs/` (plain math, no internal C++ symbols) and register new guides in `docs/CMakeLists.txt` when clarifying mechanics or fixing behavior-changing bugs.
- **Push to origin**: Never push until explicitly approved by the user.

## Building & Testing

**Prerequisites**: LLVM/Clang 22+ with libc++ 22+ (`clang-22`, `libc++-22-dev`, `libc++abi-22-dev`, `lld-22`, `clang-tools-22`, `clang-tidy-22`, `clang-format-22`), CMake 4.0+, SQLite3 dev libraries, Git.

Always run from the **workspace root** using `-C build` (never `make`, and do not `cd` into `build/`):

```bash
cmake -S . -B build                         # Configure (first time only)
ninja -C build                              # Build all (or: ninja -C build GB makeuniv enrol)
cmake --build build --clean-first           # Clean rebuild
(cd build && ctest)                         # Run all tests (or: -R <name> --verbose)
clang-format -i <changed .cc/.cppm/.h/.hpp> # Format C++ only (use clang-format-22 if default differs)
./tools/tidy-changed.sh                     # Run after ninja so module BMIs are fresh
```

Prefer `ctest` over invoking test binaries directly; when running a single binary manually, pass `LLVM_PROFILE_FILE=/dev/null ./build/gb/<test>` to avoid writing `default.profraw` under `ENABLE_COVERAGE=ON`.

## Architecture & Layout

Top-level directories: `gb/` (core C++), `third_party/` (module wrappers: `asio`, `scnlib`, `glaze`, `strong_id`), `client/` (Python client), `docs/`, `help/` (in-game command manuals), `cmake/`, `data/`, `tools/`.

**7-Tier C++26 Module DAG** (see [`ARCHITECTURE.md`](ARCHITECTURE.md) and `.github/skills/n-tier-architecture/SKILL.md`):
- **Tier 1**: `gb.log` (stderr/journald logger), `dallib` (`Database`, `Statement`, `JsonStore`, `Schema`), `gb.entities` (pure in-memory domain models, strong IDs, `Coordinates`, `Tweakables`)
- **Tier 2**: `gb.repositories` (DAL adapters for all entities)
- **Tier 3**: `gb.services` (`EntityManager`, `GameObj`, `Place`, `EntityLists`, `SessionRegistry` / `SocketOutbox`, `DeferredWriteScope`)
- **Tier 4**: `gb.mechanics` (stateless multi-entity rules: `:navigation`, `:combat`, `:construction`, `:visibility`, `:victory`)
- **Tier 5**: `gb.presentation` (dual ASCII/JSON ViewModels: `.core`, `.session`, `.navigation`, `.construction`, `.combat`, `.planet_views`, `.ship_ops`, `.empire_views`), `gb.turn` (turn engine)
- **Tier 6**: `commands` (`GB::commands`), `gb.creator` (`makeuniv`, `enrol`, `racegen`)
- **Tier 7**: `gb.server` (Asio server, session, auth, notification)
- **Support**: `test` (`gb/testing/` framework & invariant checks), `gb/third_party/` (wrapper smoke tests)

## Core Patterns & Hard Rules

- **Modules & I/O**: Never use `#include` for C/C++ headers, raw `new`/`delete`, global state, unapproved external dependencies, hardcoded paths, or magic numbers (reuse `tweakables.cppm`). Never use `printf`, `std::cout`, `std::stringstream`, or third-party `tabulate` in commands, services, or turn passes. Format strings with `std::format`, end output lines with `\n`, check `std::optional` before use, and use early returns.
- **Commands**: `bool cmd(CommandArgs, GameObj&)` paired with `CommandDescriptor` (`export extern const` in `gb/commands/commands.cppm`, `.cc` added to `gb/CMakeLists.txt`, registered via `reg(...)` in `gb/commands/registry.cc`; declare aliases via `.aliases`). Return `true` on success (AP deducted), `false` on domain error (0 AP). `dispatch_command()` handles preconditions, scopes, `DeferredWriteScope`, outbox, and fixed AP.
- **Output & `GameObj`**: Emit structured output via `g.present(view_model)` (`gb.presentation`) and plain text via `g.present(GB::presentation::make_output_message(...))` or `g.out`. `g` is always bound to a positive, existing player ID (constructor and `set_player()` reject `<= 0` with `std::invalid_argument` and missing races with `EntityNotFoundError`) and exposes `player()`, `governor()`, `race()` (re-peeks via `entity_manager`, never stale across cache clears or rollbacks; mutate via `mutate_race(g.player(), ...)`), `level()` (`LEVEL_UNIV`, `LEVEL_STAR`, `LEVEL_PLAN`, `LEVEL_SHIP`), `snum()`, `pnum()`, `shipno()`, `ui_mode()`, `color()`, `entity_manager`, and `session_registry`.
- **Fog-of-war view projections**: Never scatter `if (viewer.god)` in `gb.presentation` projectors; gate all visibility tiers through `viewer.can_see(bool mortal_visible)`. Keep multi-condition mortal helpers `ScopeContext`-free (domain types only) so bypassing `can_see()` is a compile error. Prefer raw string literals (`R"("type":"sectors")"`) in JSON unit tests.
- **Entity access & iteration**: Access all persistent data through `EntityManager` (`peek_*`, `with_*`, `mutate_*` auto-saves on lambda exit; internal `get_*` handles are `private:`). Never null-check `peek_*()`. Use `XxxList::readonly(...)` for read-only scans (no new `const XxxList` loops) and writable `XxxList(...)` for auto-saving mutable loops; keep numeric loops only when explicit indices are genuinely needed.
- **Containers, range views & domain transitions**: Iterate containers providing `begin()`/`end()` directly (no trivial wrapper methods like `smap.sectors()` or `items()`); reserve member views for distinct filters/projections (`SectorMap`: `owned()`, `owned_by()`, `populated()`, `populated_by()`, `coordinates()`, `indexed_sectors()`, `shuffle()`). Keep domain mutations (`Sector::devastate()`, `terraform()`, `colonize()`, `Planet::free_slaves()`) complete and invariant-preserving at point of action — no end-of-loop "mistake sweeps." Pass rich domain references (`Race&`, `Race::gov&`, `Colony`) rather than loose primitive references.
- **Spatial grids, IDs & ship templates**: Track multi-player per-sector state with dynamic `std::vector<std::flat_set<player_t>>` sized to `planet.num_sectors()` (never fixed-size arrays). Prefer `num_sectors()` over `dimensions().x * dimensions().y`, and `smap.get_random()` over manual `uniform_rand`. Use `std::flat_map<player_t, V>` / `std::flat_set<player_t>` for sparse per-player state and `std::optional<ID>` for nullable 1-based foreign keys (never a `0` sentinel). Read baseline hull stats from `ship_template(type)` (`gb/entities/ship/ship_templates.cppm`).
- **Tests**: Run against in-memory SQLite using `TestContext` (`import test;`, `import dallib;`), `with_galaxy()`, `with_races()` (Player 1 disembodied Deity + `newcomer`/`nomad`/`empire`), `with_populated_planet()`, `TestShipBuilder`, `ctx.setup_game_obj(g, player, gov)`, and `ctx.verify_universe_invariants()`.

## Additional Resources

- [`ARCHITECTURE.md`](ARCHITECTURE.md) — N-tier architecture, module layout, and data flow
- [`gb/commands/AGENTS.md`](gb/commands/AGENTS.md) — Command implementation details
- [`client/AGENTS.md`](client/AGENTS.md) — Python client setup, asyncio/curses patterns, and debugging
- [`docs/gb_FAQ.txt`](docs/gb_FAQ.txt) — Historical game documentation and FAQ
