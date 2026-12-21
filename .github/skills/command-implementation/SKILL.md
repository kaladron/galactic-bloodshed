---
name: command-implementation
description: 'Implement a new player-facing game command in gb/commands/. Use when adding a command, registering a command alias, validating scope/permissions, parsing CommandArgs, or producing player output. Covers CommandDescriptor metadata, handler implementation, registration, CMakeLists wiring, and the standard validate/act/respond structure.'
user-invocable: false
---

# Command Implementation

Player-facing actions are declarative `CommandDescriptor` instances paired with free-function domain handlers in `gb/commands/`.

## Architecture Overview

1. **Declarative Metadata (`CommandDescriptor`)**:
   - Declares role requirements (`god_only`, `no_guests`, `leader_only`, `star_control`).
   - Declares allowed scopes (`AllowedScopes::planet_only()`, `AllowedScopes::ship_only()`, etc.).
   - Declares AP model (`APCost::free()`, `APCost::fixed_star(cost)`, `APCost::fixed_univ(cost)`, `APCost::dynamic()`).
   - Declares argument syntax and minimum argument count.
2. **Centralized Dispatch (`dispatch_command`)**:
   - Pre-validates permissions, scope, and arguments.
   - Pre-checks sufficient AP.
   - Runs the handler (`bool (*)(CommandArgs args, GameObj& g)`).
   - Deducts AP **only** when the handler returns `true`. If the handler returns `false`, 0 AP is deducted.

## Signature

```cpp
bool commandname(CommandArgs args, GameObj& g);
```

- `args` is the zero-allocation `CommandArgs` cursor over user arguments on the raw `std::string_view` wire line (past the command name, yielding guaranteed non-empty tokens; omit the `args` name if the command takes no arguments).
- `g` is the `GameObj` execution context (player, governor, scope, output stream, EntityManager).
- Returns `true` on success (commits state and AP deduction).
- Returns `false` on domain error (aborts action, 0 AP deducted).

## File Template

```cpp
// SPDX-License-Identifier: Apache-2.0

/// \file commandname.cc
/// \brief One-line description.

module;

import gb.entities;
import gb.presentation;
import gb.services;
import std;

module commands;

namespace GB::commands {

bool commandname(CommandArgs args, GameObj& g) {
  // 1. Argument parsing & domain validation (early return false on failure)
  // 2. Entity access via g.entity_manager (peek_* or with_*)
  // 3. Game logic / state mutation via monadic mutate_* pattern
  // 4. Player output via g.present(ViewModel) (or make_output_message) / g.out
  return true;
}

// Declared `export extern const CommandDescriptor commandname_cmd;` in commands.cppm.
const CommandDescriptor commandname_cmd{
    .name = "commandname",
    .roles = {.no_guests = true},
    .scopes = AllowedScopes::planet_only(),
    .ap = APCost::fixed_star(1),
    .min_args = 1,
    .syntax = "commandname <args>",
    .description = "One-line description",
    .handler = &commandname,
};

}  // namespace GB::commands
```

## Output Rules

- **All** structured player output goes through `g.present(view_model)` using a ViewModel in `gb.presentation`; plain-text messages use `g.present(GB::presentation::make_output_message(...))` (JSON-safe) or `g.out << ...`. Never use `printf`, `std::cout`, `std::print`, or `std::stringstream`.
- Use `std::format` for interpolation; never concatenate with `+`.
- End every line with `\n`.
- For tabular reports, define a ViewModel in `gb.presentation` and format ASCII tables using `tabulate` (kept `PRIVATE` to `gb.presentation`).

## Registering a New Command

1. **Export descriptor** in `gb/commands/commands.cppm`:
   ```cpp
   export extern const CommandDescriptor commandname_cmd;
   ```

2. **Add source** in `gb/CMakeLists.txt` under the `commands` target:
   ```cmake
   PRIVATE commands/commandname.cc
   ```

3. **Register descriptor** in `gb/commands/registry.cc` (`build_registry()`) (declare aliases via `.aliases` on `CommandDescriptor`):
   ```cpp
   reg(commandname_cmd);
   ```

4. **Add 4-way unit tests** in `gb/commands/commandname_test.cc` (see `command-test-matrix` skill).

## Anti-Patterns

- ❌ Suffixing handlers with `_impl` or writing redundant forwarding stubs — use direct `bool commandname(...)`.
- ❌ Using `[[maybe_unused]]` for unused parameters — omit the parameter name instead (`CommandArgs`).
- ❌ Writing procedural permission or scope checks inside the handler — declare them in `CommandDescriptor`.
- ❌ Direct console I/O (`printf`, `std::cout`, `std::print`) or inline `std::stringstream` / `tabulate` in commands.
- ❌ Calling repositories directly — go through `g.entity_manager`.
- ❌ Direct `get_xxx(...)` handles — use `mutate_xxx(id, lambda)` for scoped persistence.
- ❌ Null-checking `peek_*()` results — none return `nullptr` (missing lookups throw `EntityNotFoundError`, except `peek_server_state()` and `peek_ship_exam()` which return cached defaults).
- ❌ Hardcoded paths or magic numbers — use `default_db_path()` (`gb.entities:build_config`), `GB_DATADIR`/`GB_HELPDIR`/`GB_STATEDIR`, and `gb.entities` tweakables.
- ❌ Hungarian `k` constant prefixes (e.g. `kCommandCmd`) — use `commandname_cmd`.

## Checklist

- [ ] File starts with `// SPDX-License-Identifier: Apache-2.0`
- [ ] `module;` / `import gb.entities;` / `import gb.presentation;` / `import gb.services;` / `import std;` / `module commands;` header
- [ ] Wrapped in `namespace GB::commands { ... }`
- [ ] Domain argument parsing with usage/error output and early `return false`
- [ ] Entity mutations use the monadic `mutate_*` pattern
- [ ] All output through `g.present(...)` or `g.out`
- [ ] `CommandDescriptor` declared `export extern const` in `commands.cppm`, listed in `gb/CMakeLists.txt`, and registered via `reg(...)` in `gb/commands/registry.cc`
- [ ] 4-Way test suite added in `gb/commands/<name>_test.cc`
- [ ] Builds clean with `ninja -C build` and passes `(cd build && ctest)`
