# Commands Module - AI Agent Guide

## Overview

The **commands** module (`gb/commands/`) implements all player-facing commands in Galactic Bloodshed. Each command is a free function that takes user input, validates it, performs game logic, and produces output for the player.

### Module Structure

- **Module Interface**: `commands.cppm` - Exports `CommandDescriptor` instances and `dispatch_command()` (raw command handlers are module-internal)
- **Command Specification & Dispatch**: `command_spec.cppm` - Defines `CommandDescriptor`, role/scope/AP policies, and transactional `dispatch_command()`
- **Command Implementation**: `*.cc` - One file per command (e.g., `autoreport.cc`, `bless.cc`, `pledge.cc`, `unpledge.cc`)
- **Unit Tests**: `*_test.cc` - One test file per command or logical group

## Command Function Signature

All commands follow this pattern:

```cpp
bool commandname(CommandArgs args, GameObj& g);
```

**Parameters:**
- `args` - Zero-allocation `CommandArgs` cursor tokenizing the raw `std::string_view` wire line (past the command name, yielding guaranteed non-empty tokens; omit parameter name if unused)
- `g` - Game object (`g.entity_manager`, `g.present(...)`, `g.print(...)`, `g.out`)

---

## Unit Testing Strategy

### Testing Philosophy

**Each command should have its own test file** that verifies:
1. **Database Persistence**: Changes persist after EntityManager cache clear
2. **Command Logic**: Business rules are correctly implemented
3. **Edge Cases**: Boundary conditions, error handling
4. **Invariants**: Game state remains consistent

### Test File Naming Convention

```
<command_name>_test.cc
```

Examples:
- `autoreport_test.cc` - Tests for `autoreport.cc`
- `bless_test.cc` - Tests for `bless.cc`
- `toggle_test.cc` - Tests for `toggle.cc`

### Test File Template

Every command test file should follow this pattern using `TestContext` and `with_races()` (or `with_galaxy()`):

```cpp
// SPDX-License-Identifier: Apache-2.0

/// \file commandname_test.cc
/// \brief Unit tests for commandname command

import commands;
import dallib;
import gb.entities;
import gb.services;
import test;
import std;

namespace {

void test_commandname_matrix() {
  TestContext ctx;
  const TestRaces races = ctx.with_races();  // Sol (1), Vega (2), Antares (3), Deity (1), Newcomers (2), Nomads (3), Imperium (4)

  // 1. Setup test entities via fluent builders
  shipnum_t ship_id = TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
                          .owned_by(races.empire, 1)
                          .in_star_orbit(1)
                          .with_fuel(100.0)
                          .build();

  // 2. Setup GameObj via TestContext helper (auto-populates g.race and syncs g.god())
  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_scope_star(1);

  // 3. 4-Way Command Matrix runner
  TestCommandMatrix(ctx, "commandname")
      .with_valid_command(std::format("commandname #{}", ship_id.value))
      .with_invalid_command("commandname #999")
      .with_expected_star_ap(1)
      .run_matrix(g);

  // 4. Verify domain invariants across all entities
  ctx.verify_universe_invariants();
}

void test_commandname_persistence() {
  TestContext ctx;
  ctx.with_races();

  // Mutate via production path (auto-saves on lambda exit)
  ctx.em.mutate_planet(1, 1, [](Planet& planet) {
    planet.set_toxic(25);
  });

  // Verify persistence via cache clear
  ctx.em.clear_cache();
  const auto* planet = ctx.em.peek_planet(1, 1);
  test::expect_eq(planet->toxic(), 25);
}

}  // namespace

int main() {
  test_commandname_matrix();
  test_commandname_persistence();

  std::println(std::cout, "\n✅ All commandname tests passed!");
  return 0;
}
```

### Critical Database Test Pattern

**⚠️ ALWAYS follow this pattern for command tests:**

1. **Use `TestContext` & `with_races()` / `with_galaxy()`**: Automatically handles in-memory database creation (`db(":memory:")`), table schema initialization (`initialize_schema(db)`), Player 1 `Deity` separation from mortal races (`2..4`), and provision of canonical solar systems with verified fog-of-war and referential invariants.
2. **Use `TestShipBuilder`**: Populates test ships with canonical template parameters (`ShipTemplate`) rather than raw magic numbers.
3. **Use `ctx.setup_game_obj(g, player, gov)`**: Guarantees that `g.race` is pre-populated, preventing null pointer crashes.
4. **Mutate via `ctx.em.mutate_*()`**: Scoped monadic mutations ensure automatic persistence upon lambda exit.
5. **Clear cache before verifying disk persistence**: `ctx.em.clear_cache()` forces reload from SQLite to prove actual persistence.

---

## CMakeLists.txt Integration

Each test file needs a target in `gb/CMakeLists.txt`:

```cmake
add_executable(commandname_test commands/commandname_test.cc)
target_link_libraries(commandname_test PRIVATE dallib gb_entities gb_services gb_presentation commands test SQLite::SQLite3 glaze::glaze)
add_test(NAME commandname_test COMMAND commandname_test)
```

---

## Best Practices

### DO:
✅ **One test file per command** - Keeps tests focused and maintainable
✅ **Test database persistence** - Critical for EntityManager migration
✅ **Use descriptive test names** - `test_toggle_inverse_flag()` not `test1()`
✅ **Clear cache between tests** - `em.clear_cache()` ensures isolation
✅ **Use `TestContext` & test builders** - `TestWorldBuilder`, `TestStarBuilder`, `TestPlanetBuilder`, `EntityManager`
✅ **Follow the template** - Consistency makes codebase easier to navigate
✅ **Print success messages** - `std::println("✓ test passed")`
✅ **Assert liberally** - Catch problems early with detailed assertions

### DON'T:
❌ **Don't skip database tests** - These verify EntityManager RAII works
❌ **Don't bypass `EntityManager` with raw `*Repository` or `JsonStore`** - Use `TestContext` / test builders / `EntityManager` (only dedicated DAL/persistence tests touch repositories directly)
❌ **Don't forget `initialize_schema(db)`** - Tests will segfault without DB tables
❌ **Don't test multiple commands in one file** - Violates single responsibility
❌ **Don't use real database files** - Always use `:memory:` for unit tests
❌ **Don't skip `clear_cache()`** - You'll test cache, not persistence
❌ **Don't mix test concerns** - Separate persistence, logic, and edge case tests

---

## Testing Checklist

Before committing command migration:

- [ ] Command file migrated to EntityManager pattern
- [ ] Test file created: `<command>_test.cc`
- [ ] Database persistence test implemented
- [ ] Test added to `CMakeLists.txt`
- [ ] All tests pass: `ctest` or `ctest -R <command>_test`
- [ ] Test follows the template pattern
- [ ] Test uses `TestContext` (backed by `:memory:` SQLite)
- [ ] Test creates entities via `TestContext` / test builders / `EntityManager`
- [ ] Test uses `clear_cache()` properly
- [ ] Test prints success messages

---

## Example: Complete Test File

See existing tests for reference:
- `autoreport_test.cc` - Simple toggle test
- `capital_test.cc` - Multi-entity read test
- `highlight_test.cc` - Race flag toggle test
- `motto_test.cc` - Block string modification test

---

## Questions?

Refer to:
- **Main Project Guide**: `/workspaces/galactic-bloodshed/AGENTS.md`
- **Architecture Doc**: `/workspaces/galactic-bloodshed/ARCHITECTURE.md`
- **Database Plan**: `/workspaces/galactic-bloodshed/plan-database.md`
- **Existing Tests**: Look at `*_test.cc` files in this directory
