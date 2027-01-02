# Galactic Bloodshed Architecture

## Overview

Galactic Bloodshed uses a clean **n-tier architecture** with clear separation of concerns. Each layer has a single responsibility and communicates only with adjacent layers through well-defined interfaces.

The current implementation is centered on a repository-backed `EntityManager` service rather than a generic `GameDataService`. That is intentional: the codebase needs a pragmatic persistence boundary for game entities, not a large abstraction framework.

## Persistence API Guarantees

These are the architectural guarantees the project is converging toward. Most are enforced in code today; active migration plans live in the conversation artifact directory (see `AGENTS.md`).

1. **SQLite details stay in the DAL.** Raw `sqlite3_*` handles and calls, pragmas, transactions, `initialize_schema()`, and connection lifecycle belong in `dallib` only. Repositories pass parameterized SQL through `JsonStore` or `Database::prepare()` / `Statement`.
2. **Repositories own serialization and table-specific persistence.** A repository may know how a `Race`, `Ship`, or `Planet` maps to storage, but it must not contain game rules.
3. **EntityManager is the game-facing persistence interface.** Commands and core game logic should load, cache, iterate, mutate, and flush entities through `EntityManager` rather than talking to repositories directly.
4. **Writable access is monadic and scoped.** `mutate_*()` executes mutations inside a scoped lambda and automatically persists changes upon lambda completion. Internal `get_*()` handles are private to `EntityManager` to prevent handle lifetime errors.
5. **Read-only access is explicit.** `peek_*()`, `with_*()`, and readonly iterators (`RaceList::readonly`, `StarList::readonly`, etc.) exist so callers can traverse and inspect state without paying writable-handle overhead or implying mutation.
6. **Lookup semantics are consistent.** The target API is that entity lookup failures are treated as service-layer errors, with user-input paths translating those errors into clear command output.
7. **Iteration semantics are consistent.** Read-only loops use explicit readonly patterns (`XxxList::readonly`); mutable loops use handle-based iterators or scoped monadic mutations.
8. **Relational integrity and fail-fast persistence.** Database connections run with `PRAGMA foreign_keys = ON`. `JsonStore` and relational repositories update existing rows in-place (`INSERT INTO ... ON CONFLICT(...) DO UPDATE SET ...`) rather than using `REPLACE INTO` (`DELETE` + `INSERT`), preserving parent rows referenced by child foreign keys. Parent rows (`Star`, `Planet`, `Race`) are always persisted before child rows (`Planet`, `Sector`, `Ship`), and any `SqliteError` (`SQLITE_CONSTRAINT_FOREIGNKEY`, `SQLITE_CONSTRAINT_CHECK`) or `EntityNotFoundError` propagates immediately without defensive `try`/`catch` silencing.
9. **Aggregate storage records stay behind the persistence boundary.** Domain entities wrap default-constructible C++ aggregate storage structs (`ship_struct`, `planet_struct`, `star_struct`, `sector_struct`, `commod_struct`, `power_struct`, `block_struct`, `universe_struct`) so Glaze JSON serialization and future C++26 static reflection operate directly without per-field translation glue. Raw `*_struct` types and persistence hydration bridges (`ShipPersistence`) belong strictly to Tier 1 entity internals, Tier 2 repository `.cc` serialization, and `gb/testing/` builders — never to Tiers 3–7 (`services`, `mechanics`, `presentation`, `turn`, `commands`, `creator`, `server`).

## Layer Responsibilities

### Data Access Layer
- Owns SQLite connections, pragmas, transactions, schema creation, and SQL execution.
- Must not know game rules or command behavior.

### Repository Layer
- Owns entity-specific persistence, serialization, deserialization, and storage keys.
- May expose entity-specific queries, but not game-policy decisions.

### Service Layer
- Owns entity identity, caching, lifecycle management, persistence orchestration, and multi-entity game operations.
- Is the layer that should present a stable, game-friendly API to commands and turn processing.

### Application Layer
- Owns parsing, validation of user input, command-scoped error handling, and user-visible output.
- Must not talk to DAL or repository types directly.

## Architecture Layers

```
┌─────────────────────────────────────────────────────────┐
│                  Application Layer                       │
│              (Commands - User Interface)                 │
│                  gb/commands/*.cc                        │
└────────────────────┬────────────────────────────────────┘
                     │
                     ↓
┌─────────────────────────────────────────────────────────┐
│                   Service Layer                          │
│              (Business Logic & Coordination)             │
│                 gb/services/*.cc                         │
└────────────────────┬────────────────────────────────────┘
                     │
                     ↓
┌─────────────────────────────────────────────────────────┐
│                  Repository Layer                        │
│          (Type-Safe Data Access & Serialization)         │
│                gb/repositories/*.cc                      │
└────────────────────┬────────────────────────────────────┘
                     │
                     ↓
┌─────────────────────────────────────────────────────────┐
│              Data Access Layer (DAL)                     │
│            (Database Operations & Storage)               │
│                   gb/dal/*.cc                            │
└─────────────────────────────────────────────────────────┘
                     │
                     ↓
                 SQLite Database
```

## Subsystem Modules & Cross-Cutting Concerns

Galactic Bloodshed uses **C++26 modules** to enforce architectural boundaries. Subsystems are organized into distinct, modular libraries in `gb/`:

### Core Subsystem Modules (7-Tier Module DAG)

- **Tier 1: `gb.entities`** (Domain Model) - `gb/entities/entities.cppm` (`gb_entities` target)
  - Pure in-memory domain entities (`Race`, `Star`, `Planet`, `Ship`, `Sector`, `SectorMap`, `Universe`, `Commod`, `Power`, `Block`, `NewsItem`, `TelegramItem`, `ServerState`, `ShipExam`) with zero database, Glaze, or service dependencies
  - Polymorphic specialized ship hierarchy (`gb/entities/ship/`) with `protected` constructors and deleted copy/move operations (instantiated via `ShipFactory::create_from_template()` and `Ship::clone()`, hydrated at the repository boundary via `ShipPersistence` over aggregate `ship_struct`, with stack-only `SimulatedShip` for hypothetical simulations and immutable `Ship::type()`), compile-time checked downcasting via `Ship::as<T>()`, and encapsulated typed members (eliminating object slicing and raw variant unpacking):
    - Base: `Ship` (`ship_base.cppm`)
    - Autonomous / Replicating: `AutonomousShip` $\to$ (`VonNeumannShip`, `BerserkerShip`) (`ship_subclasses.cppm`)
    - Directed Energy & Optics: `SpaceMirrorShip` (space mirrors, orbital/ground telescopes, tractor beams)
    - Biological / Spores: `SporePodShip` (thermal germination and orbital decay)
    - Atmospheric Alteration: `CanisterShip` (cooling dust canisters, greenhouse gas canisters)
    - Ballistic Ordnance: `MissileShip` (precision planetary coordinates and scatter impacts)
    - Orbital Hazards: `MineShip` (proximity trigger radii and radiative warheads)
    - Geoengineering: `TerraformerShip` $\to$ `GroundPlowShip` (surface order queues and plowing)
    - Cargo Transfer: `TransporterShip` (target recipient vessels)
    - Ecological Containment: `ToxicWasteShip` (planetary toxin harvesting and storage)
    - Industrial Manufacturing: `FactoryShip` (`FactoryBlueprint` designs isolated from physical factory hull state)
  - Type-safe IDs (`player_t`, `governor_t`, `shipnum_t`, `starnum_t`, `planetnum_t`, `PlanetId` / `PlanetTarget` — non-default-constructible validated `(star, planet)` composite key, `Recipient` — `(player, governor)` identity pair (returned by `Ship::commander()`, `Star::recipient_for()`, and `GameObj::emulated_deity()`), `Actor` — `(player, governor, god)` session identity and privilege value type with `can_see()`, `is_leader()`, and `recipient()` (returned by `ScopeContext::actor()` and `GameObj::actor()`, keeping authorization separate from the `Race::is_deity_race()` slot predicate), `commodnum_t`, `news_id_t`, `telegram_id_t` — all entity and governor primary keys are uniformly 1-based `>= 1`, while sector `(x, y)` coordinates remain 0-based), semantic metric aliases (`armor_t`, `damage_t`, `speed_t`, `radiation_t`, `fuel_t`, `gun_count_t`, `bearing_t`, `hangar_t`, `ship_size_t`, `weapon_power_t`, `resource_t`, `money_t`, `population_t`, `ap_t`), sparse `std::flat_map` / `std::flat_set` per-player and per-governor containers, `Coordinates`
  - First-class domain methods and computed predicates (`Ship::location()` returning the 4-alternative `ShipLocation` (`Spaceborne`, `Moored`, `Landed`, `Berthed`) with payload (`OrbitalFrame` plus 5-alternative `FlightOrder` (`NoDestination`, `StarDestination`, `PlanetDestination`, `ShipTarget`, `NavigateCourse`) on `Spaceborne`, partner/carrier ID, or `PlanetId` + `sector`), with `Ship::destination()` and `Ship::navigation_course()` projecting from `Spaceborne::order`, paired with `Ship::carrier_id()`, `Ship::moored_ship_id()`, and `Ship::docked_host_id()`, `Ship::refuel_from_gas_giant()`, `Ship::process_radiation()`, `Ship::prepare_for_flight()`, `Planet::update_toxicity()`, `Planet::process_toxic_environmental_damage()`, `Planet::select_victim_to_steal_from()`, `SectorMap::process_supernova_devastation()`, `AutonomousShip::mine_sector()`, `AutonomousShip::roam_to_adjacent_sector()`)
  - Configuration constants (`Tweakables`), random utilities (`rand.cppm`), ship templates (`ship_templates.cppm`), and ship filters (`shipfilter.cppm`)

- **Tier 1: `gb.log`** (Structured Logging) - `gb/log/log.cppm` (`gb_log` target)
  - Zero-dependency structured daemon logger writing atomic newline-terminated ISO-8601 UTC records with `[INFO]`/`[WARN]`/`[ERROR]`/`[FATAL]` labels in either `systemd-journald` priority-prefixed (`<6>`/`<4>`/`<3>`/`<2>`) or plain-text (`RecordFormat::Plain`) format to unbuffered `std::cerr` or a `ScopedSink`-redirected stream, escaping embedded ASCII control bytes to prevent log-line forging

- **Tier 1: `dallib`** (Data Access Layer) - `gb/dal/dallib.cppm` (`dallib` target)
  - `Database`, `Statement`, `JsonStore`, and `initialize_schema()`
  - Only layer with direct dependency on SQLite3

- **Tier 2: `gb.repositories`** (Repository Pattern) - `gb/repositories/repositories.cppm` (`gb_repositories` target)
  - Persistence mapping layer between `EntityManager` and `dallib`
  - Specific repositories for races, ships, planets, stars, sectors, commodities, power, blocks, news, telegrams, universe, server state, and ship examination logs (JSON-backed via `JsonStore` + Glaze, or plain relational SQLite via `Statement` for flat tables)
  - `gb.repositories` exports zero Glaze headers; `glz::meta<T>` schemas are isolated inside `gb.repositories.glaze` (`gb/repositories/glaze_schemas.cppm`) and `.cc` implementation units

- **Tier 3: `gb.services`** (Service Layer) - `gb/services/services.cppm` (`gb_services` target)
  - `EntityManager`: Central entity lifecycle, caching, relational foreign-key cleanup (`destroy_ship`), and monadic transaction coordinator (`entity_manager.cppm`), using `struct EntityManager::Storage` PIMPL so `gb.repositories` is never exported in `gb.services`'s public interface
  - `GameObj`: Per-command execution context, `UiMode` (`ASCII` or `JSON`), zero-locale `OutputBuffer` (`g.out`, `g.present()`), session/emulation and full-hierarchy scope reconciliation (`reconcile_session`, `reconcile_scope`, `reconcile_ship_scope`, `emulate`), `check_commandable(const Ship&)`, and AP deduction helpers (`gameobj.cppm`)
  - `Place`: Hierarchical scope path parser and formatter (`place.cppm`)
  - `RaceList`, `StarList`, `PlanetList`, `ShipList`, `CommodList`, `BlockList`: RAII and readonly collection views (`entitylists.cppm`)
  - `SessionRegistry` (with transactional `SocketOutbox` staging live cross-player messages and governor/empire disconnects until `EntityManager::Transaction::commit()`, plus the in-memory `CommandLogPolicy` controlling per-player command logging) & Notification routing (`session_registry.cppm`, `notification.cppm`, `tele.cppm`)

- **Tier 4: `gb.mechanics`** (Shared Game Rules) - `gb/mechanics/mechanics.cppm` (`gb_mechanics` target)
  - Multi-entity stateless rules returning structured domain results without touching player output *(target invariant: no `std::format` in `gb.mechanics`; legacy `std::format` calls remain across `gb/mechanics/` and are tracked for removal in Phase 6)*:
    - `:navigation`: `moveship`, `followable`, `msg_OOF`, `do_trip`, `compute_trip_estimate`, `compute_hyperjump_fuel`, `query_ship_order`, `compute_ship_transfer_limits`, `land_single_ship`, `launch_single_ship`, fuel/order/cargo transfer helpers
    - `:combat`: `shoot_ship_to_ship`, `shoot_planet_to_ship`, `shoot_ship_to_planet`, `fire_single_ship`, `cew_single_ship`, `bombard_planet`, `kill_ship` (morale, Von Neumann vengeance tracking, and toxic fallout delegating retirement to `EntityManager::destroy_ship`), `dock_single_ship`, `assault_single_ship`, `capture_landed_ship`, `execute_landed_ship_boarding`, `execute_sector_ground_assault`, `execute_planet_sector_movement`, `execute_afv_walk`, `domine`, `check_mine_proximity_trigger`
    - `:construction`: `can_build_at_planet`, `can_build_on_ship`, `can_build_this`, `getship`, `getfactship`, `create_ship_by_planet`, `create_ship_by_ship`, `configure_factory_blueprint`, `modify_factory_attribute`, `upgrade_single_ship`
    - `:visibility`: `desshow`, `build_planet_map`, `has_system_sight`, `has_planet_sight`, `is_ship_visible_to`
    - `:victory`: `create_victory_list`, `compute_power_blocks`

- **Tier 5: `gb.presentation`** (Dual-Mode Presentation) - `gb/presentation/presentation.cppm` (`gb_presentation` target)
  - Dual-mode (`UiMode::ASCII` via `std::format`/`tabulate` and `UiMode::JSON` via `glaze`) view models, result renderers, and telegram/news bulletin formatters, re-exporting 8 submodules:
    - `gb.presentation.core`: `UiMode`, `MessageView`, `ErrorView`, `make_output_message`, `present_to`, and ANSI color/inverse terminal helpers (Glaze JSON envelope helpers `render_json_envelope` and `render_json_combat_event` live in the internal `gb.presentation.json` module — `gb_presentation_json`, linked `PRIVATE` — so `gb.presentation` exports zero Glaze imports)
    - `gb.presentation.session`: `SessionView`, `PromptViewModel`, and `do_prompt` (canonical single emitter of `"session"` stanzas and ASCII prompts)
    - `gb.presentation.planet_views`: Planetary maps (`map`), orbital maps (`orbit`), surveys, sector analysis, production, routes, and planetary turn bulletins
    - `gb.presentation.navigation`: Navigation reports, course/order results, docking/landing/launching, cargo transfer summaries, and scope changes
    - `gb.presentation.construction`: Ship construction, factory blueprints (`make`/`modify`), and in-service retrofits (`upgrade`)
    - `gb.presentation.ship_ops`: Ship rosters (`report`, `ship`, `stats`, `stock`, `weapons`, `factories`), crystal mounting, jettison, and scrapping
    - `gb.presentation.combat`: Tactical sweeps, ship/planet gunnery, boarding/ground combat reports, mine detonations, and combat/autonomous turn bulletins
    - `gb.presentation.empire_views`: Power/block standings, colonies, governors, market (`bid`/`sell`), diplomacy, communications (`read`/`send`/`post`), and victory announcements

- **Tier 5: `gb.turn`** (Turn Simulation Engine) - `gb/turn/turn.cppm` (`gb_turn` target)
  - Multi-pass simulation pipeline (`:turnstats`, `:bombard`, `:doplanet`, `:dosector`, `:doship`, `:vn`, `:doturncmd`), delegating bulletin formatting to `gb.presentation` (zero `std::stringstream` or `tabulate` imports in production code; avoiding direct `push_telegram()` calls is the target invariant, with legacy calls tracked for removal in Phase 6)

- **Tier 6: `commands` & `gb.creator`** (Application & Onboarding Layers)
  - **`commands`** (`gb/commands/commands.cppm`): Individual player command implementations authored with declarative `CommandDescriptor`s (`command_spec.cppm`), delegating domain rules to `gb.mechanics` and rendering all output through `g.present(...)` (`gb.presentation`)
  - **`gb.creator`** (`gb/creator/creator.cppm`): Procedural galaxy generation (`UniverseGenerator`), player registration (`EnrollmentService`), and 1400-point species design (`RacegenEngine`, `RaceArchetype`). `UniverseGenerator` seeds Player 1 as a disembodied Deity at universe scope, while `EnrollmentService` enrolls mortal and guest empires starting at Player 2. Its public module interface imports no Glaze modules (`glz::meta<RaceEnrollmentSpec>` stays private to `racegen_session.cc`).

- **Tier 7: `gb.server`** (Server & Networking) - `gb/server/server_module.cppm` (`gb_server` target)
  - Asio-backed TCP server (`Server`), client sessions (`Session` with Telnet `IAC`/`TTYPE` terminal negotiation), authentication (`auth`), notifications (`notification`), and startup configuration (`server_config`), including opt-in command logging (`--log-commands`, toggled in memory via the deity `log` command) and plain-text file output (`--log-file`, reopened on `SIGHUP`)
  - Strict fail-fast crash logging boundaries across `Server::process_command()`, `Server::do_command()`, `Server::do_accept()`, `Server::check_turn_events()`, and `GB_server.cc` `main()`: unhandled `SqliteError` or `EntityNotFoundError` unwinds active `DeferredWriteScope` transactions first, logs `[FATAL]` with full session/scope/command/turn context via `gb.log`, shuts down the server immediately, and propagates fail-fast without swallowing corruption errors

### Strict 3-Tier Domain Logic Placement Rule

Every game function must reside in the lowest tier capable of expressing its inputs:
1. **`gb.entities` (`gb/entities/`)**: Pure in-memory operations on a single entity or small value set (`Planet`, `SectorMap`, `Sector`, `Ship`, `Race`) that do **not** touch `EntityManager`, `TurnStats`, or `push_telegram`. Single-entity logic is exposed as member methods (e.g., `Planet::update_toxicity()`, `Ship::refuel_from_gas_giant()`, `AutonomousShip::mine_sector()`) without redundant C-style free function wrappers.
2. **`gb.mechanics` (`gb/mechanics/`)**: Multi-entity domain operations requiring `EntityManager` or `SessionRegistry` that are invoked by both interactive player commands and turn processing (e.g., `moveship`, `shoot_ship_to_ship`, `compute_power_blocks`), returning structured domain result records.
3. **`gb.turn` (`gb/turn/`)**: Turn-only batch passes that orchestrate `EntityManager` iterations, accumulate `TurnStats`, and dispatch turn-end telegram bulletins via `gb.presentation` (`doplanet`, `dosector`, `doship`, `do_VN`, `doturncmd`).

### Module Dependencies (Strict Acyclic DAG)

```
gb.server       --> commands, gb.turn, gb.presentation, gb.services, gb.entities, asio
commands        --> gb.presentation, gb.turn, gb.mechanics, gb.services, gb.entities, scnlib
gb.creator      --> PUBLIC: gb.entities, gb.services, gb.repositories.glaze, dallib, glaze | PRIVATE: tabulate
gb.turn         --> gb.presentation, gb.mechanics, gb.services, gb.entities, strong_id, types_module
gb.presentation --> PUBLIC: gb.mechanics, gb.services, gb.entities, gb.repositories.glaze, glaze, strong_id | PRIVATE: tabulate
gb.mechanics    --> gb.services, gb.entities
gb.services     --> PUBLIC: gb.entities, dallib | PRIVATE: gb.repositories
gb.repositories --> PUBLIC: gb.entities, dallib, strong_id | PRIVATE: gb.repositories.glaze
gb.entities     --> gb.log, strong_id, types_module (zero DB, zero Glaze, zero services)
dallib          --> PUBLIC: types_module, gb.log | PRIVATE: SQLite3
gb.log          --> std (zero external dependencies)
```

---

## Layer Details

### Layer 1: Data Access Layer (DAL)
**Location**: `gb/dal/`  
**Module**: `dallib` (standalone module)

The DAL is the **only** layer that knows about SQLite or any database implementation details.

#### Responsibilities
- Manage database connections
- Execute raw SQL queries
- Handle transactions
- Provide generic JSON storage interface
- Manage database schema

#### Key Components

**`Database` Class**
```cpp
export class Database {
public:
  Database(const std::string& path = ":memory:");
  ~Database();
  
  void begin_transaction();
  void commit();
  void rollback();
};
```
- Encapsulates SQLite connection
- Configures `sqlite3_db_config` guards on open (`DQS_DML = 0`, `DQS_DDL = 0`, `DEFENSIVE = 1`, `TRUSTED_SCHEMA = 0`) plus `PRAGMA foreign_keys = ON`, `journal_mode = WAL`, and `synchronous = NORMAL`
- Handles connection lifecycle
- Provides transaction support
- No business logic

**`Statement` Class**
- Move-only RAII wrapper returned by `Database::prepare(std::string_view)` for relational repositories and one-off queries, keeping `sqlite3_stmt*` private to `dallib`
- Enforces single-statement SQL, checks `Database::ReadOnlyScope` on `step()` via `sqlite3_stmt_readonly`, provides typed 1-based bindings and bounds-/NULL-checked 0-based column accessors, and supports `reset()` reuse across batch writes (such as `SectorRepository::save_map()`)

**`JsonStore` Class**
```cpp
export class JsonStore {
public:
  JsonStore(Database& database);
  
  bool store(const std::string& table, int id, const std::string& json);
  std::optional<std::string> retrieve(const std::string& table, int id);
  bool remove(const std::string& table, int id);
  std::vector<int> list_ids(const std::string& table);
  int find_next_available_id(const std::string& table);
  std::vector<int> query_ids(const std::string& table,
                             const std::string& where_clause,
                             const std::vector<KeyValue>& params = {});
};
```
- Generic CRUD operations for JSON data using in-place `ON CONFLICT(...) DO UPDATE SET data = excluded.data` upserts (preventing false `ON DELETE` foreign-key violations when updating parent entities)
- Table-agnostic storage interface
- Parameterized WHERE queries returning matched IDs without exposing SQLite statements
- Monotonic high-water-mark ID allocation (`MAX(id)` and `sqlite_sequence` for `AUTOINCREMENT` tables)
- Error handling

**Schema Management**
```cpp
export void initialize_schema(Database& db);
```
- Uses a **two-pattern storage layout** with `STRICT` enabled on all 13 tables (see `gb/dal/schema.cc` for exact columns and constraints):
  - **Plain relational `STRICT` tables** for flat, queryable rows accessed via `Statement` with no JSON column: `tbl_sector` (14 integer columns, `WITHOUT ROWID, STRICT`, keyed by `(star_id, planet_order, xpos, ypos)` — `(xpos, ypos)` is the single source of truth for sector coordinates, with `CHECK` constraints on percentages, non-negative counts, and `SectorType` `0..8`), `tbl_commod` (13 columns with coupled 5-column nullable bid `CHECK` and `CommodType` `0..3`), `tbl_news` (4 columns, `NewsType` `0..3`, `AUTOINCREMENT`), and `tbl_telegram` (5 columns, `AUTOINCREMENT`).
  - **Plain `TEXT` JSON `STRICT` tables** (`CHECK (json_valid(data) AND json_type(data) = 'object')`) accessed via `JsonStore` + Glaze for nested/polymorphic documents (and small tables with no generated columns), with 1-based primary keys (`CHECK (id >= 1)`, `CHECK (star_id >= 1)`, `CHECK (planet_order >= 1)`, singleton `CHECK (id = 1)` on `tbl_universe` and `tbl_server_state`, and `ShipType` `0..45` on `tbl_ship_exam.id`).
- Configures 21 `STORED` generated columns extracting relational foreign keys and spatial fields from JSON documents (`tbl_race.gov_ship`, `tbl_planet.slaved_to`, and 19 columns on `tbl_ship` covering owner, type, orbital, destination, protection, aiming, autonomous mind, and transporter target references)
- Enforces `FOREIGN KEY (...) REFERENCES ...` across all entity tables (`PRAGMA foreign_keys = ON`), plus `NOT NULL` and `CHECK (type BETWEEN 0 AND 45)` on `tbl_ship.type`, `CHECK (aimed_pnum IS NULL OR aimed_snum IS NOT NULL)` (closing SQLite's `MATCH SIMPLE` gap), and tag-conditional `CHECK` constraints on `tbl_ship` (`location_kind` / `frame_kind` and `order_kind` vs. `orbit_star`, `orbit_planet`, `carrier_id`, `moored_partner_id`, `dest_star`, `dest_planet`, and `dest_ship`). `ShipRepository::save()` rejects dead ships (`!ship.alive()`) with `std::logic_error` rather than storing a generated `alive` column or index. `Berthed` ships store no cached orbit (`orbit_star` and `orbit_planet` are `NULL`); `ShipRepository::find_in_star_system()` walks `carrier_id` via `JsonStore::query_ids_recursive()` (`WITH RECURSIVE`), and `EntityManager::effective_ship_orbit()` resolves a berthed ship's enclosing frame from its root carrier.
- Sets up B-Tree indexes on generated columns for high-speed spatial queries (including `idx_ship_orbit`, which satisfies `find_in_star` and `find_on_planet` on `(orbit_star, orbit_planet)` without reading `tbl_ship` rows; SQLite omits the `COVERING` label on indexes over `STORED` generated columns and emits an unmaterialized `DeferredSeek`)
- Configures SQLite pragmas

#### Design Principles
- **No business logic**: Pure data storage operations
- **Generic operations**: Works with any JSON data
- **Single responsibility**: Only database access
- **No type knowledge**: Doesn't know about Race, Ship, etc.

---

### Layer 2: Repository Layer
**Location**: `gb/repositories/`  
**Module**: `gb.repositories` (`gb/repositories/repositories.cppm`)

Repositories provide type-safe access to game entities and handle JSON serialization.

#### Responsibilities
- Serialize/deserialize game entities to/from JSON
- Provide type-safe CRUD operations
- Manage entity-specific queries
- Handle data validation
- Abstract storage details from business logic

#### Key Components

**Base Repository Template**
```cpp
template<typename T>
class Repository {
protected:
  JsonStore& store;
  std::string table_name;
  
  virtual std::optional<std::string> serialize(const T& entity) = 0;
  virtual std::optional<T> deserialize(const std::string& json) = 0;
  
public:
  Repository(JsonStore& js, const std::string& table);
  
  bool save(int id, const T& entity);
  std::optional<T> find(int id);
  bool remove(int id);
  int next_available_id();
};
```

**Specific Repositories**

JSON-backed monomorphic game entities use a value-returning `Repository<T>` adapter backed by `JsonStore` + Glaze, flat relational tables use standalone `Database&` repositories backed by `Statement` (`SectorRepository`, `CommodRepository`, `NewsRepository`, `TelegramRepository`), and polymorphic `Ship` entities use a dedicated `ShipRepository` returning `std::unique_ptr<Ship>`:

- **`RaceRepository`**: Player races (`tbl_race`)
- **`ShipRepository`**: Polymorphic spacecraft (`tbl_ship`, standalone `std::unique_ptr<Ship>` interface)
- **`PlanetRepository`**: Planets (`tbl_planet`)
- **`StarRepository`**: Star systems (`tbl_star`)
- **`SectorRepository`**: Planet surface sector maps (`tbl_sector`, standalone relational repository on `Database&` + `Statement`)
- **`CommodRepository`**: Commodity market lots (`tbl_commod`, standalone relational repository on `Database&` + `Statement`)
- **`BlockRepository`**: Alliance power blocks (`tbl_block`)
- **`PowerRepository`**: Imperial power reports (`tbl_power`)
- **`NewsRepository`**: Galactic news dispatches (`tbl_news`, standalone relational repository allocating IDs via `INSERT ... RETURNING id`)
- **`TelegramRepository`**: Governor telegrams (`tbl_telegram`, standalone relational repository allocating IDs via `INSERT ... RETURNING id`)
- **`UniverseRepository`**: Galaxy-wide state (`tbl_universe`)
- **`ServerStateRepository`**: Turn/segment schedule state (`tbl_server_state`)
- **`ShipExamRepository`**: Ship class examination blueprints (`tbl_ship_exam`)

**Monomorphic `Repository<T>`, Relational Repositories, and Polymorphic `ShipRepository`**

JSON-backed monomorphic entities (`Race`, `Planet`, `Star`, `Block`, `Power`, `Universe`, `ServerState`, `ShipExam`) have no subclasses, so inheriting `Repository<T>` and returning `std::optional<T>` by value is fast and slice-free. `SectorRepository`, `CommodRepository`, `NewsRepository`, and `TelegramRepository` omit `Repository<T>` and Glaze because their tables are stored directly as plain `STRICT` relational columns (`SectorRepository::save_map()` reuses one prepared `Statement` across dirty sectors; `NewsRepository::add()` and `TelegramRepository::add()` return `AUTOINCREMENT` IDs via `INSERT ... RETURNING id`). By contrast, `Ship` is the root of a polymorphic hierarchy (`FactoryShip`, `VonNeumannShip`, `BerserkerShip`, `SpaceMirrorShip`, etc.) with `protected` constructors and deleted copy/move operations. `ShipRepository` therefore omits `Repository<Ship>` and returns `std::unique_ptr<Ship>` from `find_ship(shipnum_t)`, preventing object slicing at compile time while also exposing SQLite-indexed spatial lookups (`find_in_star`, `find_on_planet`, `find_in_hangar`, `find_by_owner`, `find_alive`).

#### Design Principles
- **Type safety**: Strong typing for all operations, preserving polymorphic vtables for `Ship`
- **Encapsulation**: Hides JSON/database details and raw `*_struct` storage records
- **Single entity focus**: Each repository handles one entity type
- **No business logic**: Pure data access
- **Dependency injection**: Receives `JsonStore&` (JSON-backed repositories) or `Database&` (relational repositories)

#### Aggregate Storage Records & JSON Serialization
Each rich domain entity wraps a pure default-constructible C++ aggregate (`ship_struct`, `planet_struct`, `star_struct`, `sector_struct`, etc.). Repositories define `glz::meta<*_struct>` schemas inside `gb/repositories/` `.cc` implementation units (and `gb.repositories.glaze`) and convert between the storage aggregate and the domain wrapper at the persistence boundary (e.g., `ShipPersistence::from_struct()` and `ShipPersistence::to_struct()` in `ship_repository.cc`). This keeps Glaze headers out of `gb.entities` and `gb.repositories`'s public module interfaces while avoiding manual field-by-field serialization glue.

`Planet` exemplifies this nested aggregate boundary: pure storage aggregates (`planet_struct`, `colony_struct`, `route_struct`, `planet_target_struct`) hold serialized data with zero private members, while the runtime domain wrappers (`Planet`, `Colony`, `ShippingRoute`, `PlanetTarget`) enforce all invariants and expose zero public data members on `Colony`, `ShippingRoute`, and `PlanetTarget`. Read queries on `Planet` never auto-insert colony records: `colony(player)` returns a non-inserting `const Colony&` (falling back to a static default empty `Colony`), while presence-sensitive lookups return C++26 `std::optional<const Colony&>` / `std::optional<Colony&>` borrowing views (`find_colony`, `find_colony_mut`, and `Colony::find_route`). Explicit colony creation goes through `ensure_colony(player)`, and all sector-coupled demographic and route mutations flow exclusively through `Planet` methods. By convention, `std::optional<T&>` is used for value aggregates nested inside an entity, while `EntityManager::peek_*()` continues returning `const T*` across the service layer.

---

### Layer 3: Service Layer
**Location**: `gb/services/`  
**Module**: `gb.services` - Core game services (`EntityManager`, `GameObj`, `Place`, `EntityLists`, `SessionRegistry`, `notification`, `tele`)

Services coordinate persistence, transactions, caching, and cross-session notification routing across multiple repositories.

#### Responsibilities
- Manage entity identity, caching, and RAII persistence
- Coordinate multi-entity operations and SQLite transactions (`EntityManager::Transaction`)
- Stage and flush cross-player socket notifications (`SessionRegistry` transactional `SocketOutbox`)
- Provide offline notification fallback (`warn_player`, `warn_race`, `notify_star`) to `tbl_telegram`

#### Key Component: EntityManager

```cpp
export class EntityManager {
public:
  explicit EntityManager(Database& database);

  // Monadic mutating access (scoped lambda execution with automatic persistence)
  template <typename Fn>
  decltype(auto) mutate_race(player_t player, Fn&& fn);
  template <typename Fn>
  decltype(auto) mutate_ship(shipnum_t num, Fn&& fn);
  template <typename Fn>
  decltype(auto) mutate_planet(starnum_t star, planetnum_t pnum, Fn&& fn);
  template <typename Fn>
  decltype(auto) mutate_star(starnum_t num, Fn&& fn);
  template <typename Fn>
  decltype(auto) mutate_sectormap(starnum_t star, planetnum_t pnum, Fn&& fn);
  template <typename Fn>
  decltype(auto) mutate_universe(Fn&& fn);
  template <typename Fn>
  decltype(auto) mutate_block(player_t player, Fn&& fn);
  template <typename Fn>
  decltype(auto) mutate_power(player_t player, Fn&& fn);
  template <typename Fn>
  decltype(auto) mutate_commod(commodnum_t num, Fn&& fn);
  template <typename Fn>
  decltype(auto) mutate_server_state(Fn&& fn);
  template <typename Fn>
  decltype(auto) mutate_ship_exam(ShipType ship_type, Fn&& fn);
  // Multi-entity scoped mutation (2+ EntityKey<E> followed by trailing Fn)
  template <typename... Args>
  decltype(auto) mutate_all(Args&&... args);

  // Non-throwing read-only lookups for untrusted IDs or sparse scans
  // (returns std::nullopt when absent or queued for deletion)
  [[nodiscard]] std::optional<const Race&>
  find_race(player_t player) [[clang::lifetimebound]];
  [[nodiscard]] std::optional<const Ship&>
  find_ship(shipnum_t num) [[clang::lifetimebound]];
  [[nodiscard]] std::optional<const Star&>
  find_star(starnum_t num) [[clang::lifetimebound]];
  [[nodiscard]] std::optional<const Commod&>
  find_commod(commodnum_t id) [[clang::lifetimebound]];
  [[nodiscard]] std::optional<const Block&>
  find_block(player_t id) [[clang::lifetimebound]];
  [[nodiscard]] std::optional<const Power&>
  find_power(player_t id) [[clang::lifetimebound]];

  // Direct read-only access (none return nullptr; throws EntityNotFoundError
  // when missing, except peek_server_state() and peek_ship_exam() which return
  // cached defaults)
  const Race* peek_race(player_t player);
  const Ship* peek_ship(shipnum_t num);
  const Planet* peek_planet(starnum_t star, planetnum_t pnum);
  const Star* peek_star(starnum_t num);
  const SectorMap* peek_sectormap(starnum_t star, planetnum_t pnum);
  // ... plus peek_commod, peek_block, peek_power, peek_universe,
  //     peek_server_state, peek_ship_exam

  // Monadic scoped peeks (forwards directly to peek_* and invokes fn(*ptr);
  // does not return std::optional or swallow EntityNotFoundError)
  template <typename Fn>
  decltype(auto) with_race(player_t player, Fn&& fn);
  template <typename Fn>
  decltype(auto) with_ship(shipnum_t num, Fn&& fn);
  template <typename Fn>
  decltype(auto) with_planet(starnum_t star, planetnum_t pnum, Fn&& fn);
  template <typename Fn>
  decltype(auto) with_planet_and_sectors(starnum_t star, planetnum_t pnum, Fn&& fn);
  template <typename Fn>
  decltype(auto) with_star(starnum_t num, Fn&& fn);

  // Batch persistence / cache lifecycle
  void flush_all();
  void clear_cache();
  player_t num_races();
  shipnum_t num_ships();

private:
  // Internal handles encapsulated to prevent handle lifetime / premature save errors
  EntityHandle<Race> get_race(player_t player);
  EntityHandle<Ship> get_ship(shipnum_t num);
  EntityHandle<Planet> get_planet(starnum_t star, planetnum_t pnum);
  EntityHandle<Star> get_star(starnum_t num);
  // ... (all get_* methods private)
};
```

`EntityManager` is the practical service boundary for the game. It coordinates repositories, caches loaded entities, provides monadic mutating access with automatic persistence, and exposes read-only and monadic scoped access for inspection and iteration.

#### Monadic Mutating Entity Access

```cpp
g.entity_manager.mutate_ship(shipno, [](Ship& ship) {
  ship.add_fuel(10.0);
});
// Auto-save happens automatically when the mutation lambda completes
```

**Multi-Entity Mutations (`mutate_all`)**: When updating two or more entities together, prefer `mutate_all` (with `EntityKey<E>` arguments and a trailing callback) — or `mutate_planet_and_sectors` for a single planet and its sector map, or named helper functions for complex bodies — over deeply nested `mutate_*` lambdas:

```cpp
g.entity_manager.mutate_all(
    EntityKey<Race>{attacker}, EntityKey<Race>{defender},
    EntityKey<Star>{star_id},
    [](Race& race, Race& alien, Star& star) { /* ... */ });
```

`mutate_all` requires the callback's return type to satisfy `SafeEntityReturn`, rejects duplicate singleton keys (`Universe`, `ServerState`) at compile time, and checks `ReadOnlyScope` (`ReadOnlyError`), pairwise duplicate keys of the same entity type (`std::invalid_argument`), and already-active outer mutable handles (`EntityInUseError`) before acquiring any handle or opening a transaction. Callers handling user input (such as paying or docking to self) must still reject self-targeting as a domain error before calling `mutate_all`. When called outside an active `Transaction` or `DeferredWriteScope`, `mutate_all` wraps all handle saves in a single `Transaction` so an exception rolls back both SQLite and the evicted cache entries; inside an enclosing `Transaction` or `DeferredWriteScope`, it reuses that scope (so callers must let exceptions unwind the enclosing scope rather than swallowing them after mutating cached entities in place).

#### Read-Only & Monadic Scoped Access

Read-only inspection separates **validated** lookups (which throw `EntityNotFoundError` when missing, except `peek_server_state()` and `peek_ship_exam()` which return cached defaults) from **untrusted** or sparse lookups (which return `std::optional<const T&>`):

1. **Non-Throwing Optional Lookups (`find_*`)**: Use `find_race()`, `find_ship()`, `find_star()`, `find_commod()`, `find_block()`, and `find_power()` for untrusted user-supplied IDs and sparse ID scans instead of wrapping `peek_*()` in `try/catch (const EntityNotFoundError&)`. They return `std::optional<const T&>` (matching `Planet::find_colony`), returning `std::nullopt` when absent — and for `find_ship()` / `find_commod()`, when queued for deletion — while still propagating SQLite and JSON parse errors. `find_ship()` does not apply a separate `alive()` filter (`ShipRepository::save()` rejects dead ships, and `destroy_ship()` queues the ship for deletion immediately).
```cpp
const auto ship = g.entity_manager.find_ship(ship_no);
if (!ship || !ship->alive()) {
  g.out << "Ship not found.\n";
  return false;
}
```

2. **Monadic Scoped Peeks (`with_*`)**: Forwards directly to `peek_*()` and invokes `fn(*ptr)` inside a scoped lambda without pointer ceremony (returning `fn`'s result via `decltype(auto)`). It does **not** return `std::optional` or catch `EntityNotFoundError`:
```cpp
// Inspect ship; throws EntityNotFoundError if the ship does not exist
auto name = g.entity_manager.with_ship(ship_no, [](const Ship& ship) {
  return ship.name();
});
```

3. **Direct Peeks (`peek_*`)**: Used when accessing validated internal IDs (e.g. `g.player()`, `g.snum()`). Lookups throw `EntityNotFoundError` on missing IDs to fail fast against database corruption; unlike `find_ship()` / `find_commod()`, `peek_ship()` / `peek_commod()` continue returning already-cached entries inside a `DeletionBarrier` until the barrier drains:
```cpp
const auto& star = *g.entity_manager.peek_star(g.snum());
```

**Pointer Lifetime & Ship Eviction**: All keyed caches store `std::unique_ptr<T>` in `std::unordered_map`, so rehashing never invalidates `peek_*()` pointers, and `clear_cache()` runs only at top-level rollback or end-of-turn. Nine of the eleven entity types cannot be deleted; `delete_ship()` and `delete_commod()` require an active `DeletionBarrier`. When a `Ship` is evicted during an active `Transaction` or `DeferredWriteScope`, `EntityManager` moves its `std::unique_ptr<Ship>` into a private retirement list and frees it only once all enclosing scopes finish — so `peek_ship()` and SQLite immediately treat the ship as deleted while in-flight `const Ship*` pointers cannot use-after-free within that command or turn. Callers should still pass `shipnum_t` and snapshot needed fields across `destroy_ship()` (and across mutations that can invalidate sub-objects such as `Planet::colony()` or strings) rather than relying on reading a retired `alive() == false` instance. `create_ship()` rejects explicit ship numbers that collide with an already-cached entry via `std::logic_error`.

#### Transactional `SocketOutbox` & Offline Notification Fallback
- **`SessionRegistry` Outbox**: Live cross-player notifications (`notify_race`, `notify_star`, `warn_player`, `warn_race`) are staged in `SessionRegistry`'s transactional `SocketOutbox` (`begin_outbox()`, `commit_outbox()`, `rollback_outbox()`). If a command transaction rolls back, staged socket notifications are discarded without ever reaching connected clients; on commit, staged notifications are flushed after the SQLite transaction commits.
- **Offline Telegram Fallback**: `warn_player(reg, em, player, governor, msg)` checks whether `(player, governor)` currently has an active connected session. If online, it delivers a live socket notification; if offline, it persists a `TelegramItem` in `tbl_telegram` so tactical alerts, boarding reports, and market outbid notices are never dropped.

---

### Layer 4: Presentation Layer (`gb.presentation`) & Dual-Mode Rendering
**Location**: `gb/presentation/`  
**Module**: `gb.presentation` (`gb.presentation.core`, `gb.presentation.session`, `gb.presentation.planet_views`, `gb.presentation.navigation`, `gb.presentation.construction`, `gb.presentation.ship_ops`, `gb.presentation.combat`, `gb.presentation.empire_views`)

All player-facing output formatting—including 2D ASCII maps (`map`, `orbit`), `tabulate` tables, ANSI color/reverse-video sequences, canonical JSON stanzas, and telegram/news bulletins—is isolated in `gb.presentation`:
- **Zero Stream Coupling**: `GameObj::out` is a zero-locale `std::string`-backed `OutputBuffer` (`gb.services`, `gameobj.cppm`). None of `gb.mechanics`, `gb.turn`, or `commands` import `tabulate` or format `std::stringstream` output in production code *(legacy `std::format` calls in `gb.mechanics` remain tracked for removal in Phase 6)*.
- **Dual-Mode Dispatch (`UiMode::ASCII` & `UiMode::JSON`)**: Command handlers construct strongly typed ViewModel or Result structs and pass them to `g.present(view_model)`. `present_to(out, g.ui_mode(), view_model)` dispatches via ADL to `render_for_mode(mode, view_model)`, emitting human-readable ASCII/ANSI text in `UiMode::ASCII` or canonical JSON wire stanzas in `UiMode::JSON`.
- **Canonical Multi-Stanza JSON Wire Protocol**: Rather than bespoke, fragmented per-command envelopes, `UiMode::JSON` streams top-level typed JSON objects (`{"type":"<stanza_type>","data":{...}}\n`). Canonical stanzas include:
  - `"session"`: Current player session state, prompt scope, viewport, server clock, action points, and active toggles (`SessionView`), emitted once per command by `do_prompt()`.
  - `"star"`: Star system state, spectral class, stability, and child planets (`StarView`).
  - `"planet"`: Planetary conditions, colony attributes, exploration status, and resources (`PlanetView`).
  - `"sectors"`: Grid of sector states, population, fertility, and terrain (`SectorGridView`).
  - `"ship"`: Ship specifications, damage, fuel, cargo, weapons, orders, and location (`ShipView`).
  - `"race"`: Species characteristics, technological status, and demographics (`RaceView`).
  - `"block"`: Alliance treaties and power bloc definitions (`BlockView`).
  - `"market_lot"`: Active commodity market listings and bids (`MarketLotView`).
  - `"combat_event"`: Tactical combat encounters, gunnery, boarding, and detonations (`CombatEventView`).
  - `"message"`: Broadcasts, telegrams, announcements, and narrative responses (`MessageView`).
  - `"error"`: Validation and permission failures (`ErrorView`).
- **Fog-of-War View Projection Pattern (`ScopeContext::can_see`)**: Canonical view projectors (`project_star_view`, `project_planet_view`, `project_ship_view`, `project_race_view`, etc.) enforce fog-of-war rules based on the viewing player's perspective (`ScopeContext`). Visibility checks are centralized through `viewer.can_see(bool mortal_visible)` (delegating to `Actor::can_see`)—deities automatically see all tiers without per-field god branching, while mortal players only receive attributes they have explored or have sensor range/technology to detect. Authorization and visibility checks read session privilege (`Actor::god`, `ScopeContext::god`, or `GameObj::god()`), reserving `Race::is_deity_race()` strictly for domain-data slot checks (login/emulation restoration, target-race restrictions, persistence, and Deity announcement routing).

---

### Layer 5: Application Layer (Commands)
**Location**: `gb/commands/`  
**Module**: `commands` (standalone module with `:spec` and `:arg_parser` partitions)

The application layer handles player interaction, input parsing, command dispatch, and delegating output to `gb.presentation`.

#### Core Concepts

1. **Declarative Command Metadata (`CommandDescriptor`)**:
   Instead of writing manual permission and scope checks inside each command handler, commands declare their requirements up front:
   - **Role & Privilege Rules**: Restricts execution based on player roles (e.g. deity-only, prohibiting guest races, leader-only Governor 1, or star system control).
   - **Allowed Scopes**: Restricts execution to valid game scopes (Universe, Star, Planet, Ship, or combinations).
   - **Action Point (AP) Costs**: Specifies whether a command is free, costs fixed AP (deducted from Star or Universe), or computes dynamic costs per action.
   - **Syntax & Argument Requirements**: Defines minimum/maximum argument counts and usage syntax strings.

2. **Centralized Dispatch, Atomic Transactions, & `SocketOutbox`**:
   The dispatch pipeline (`dispatch_command()`) centralizes all preconditions and transaction boundaries around the command handler:
   - Verifies permissions, valid scope, and argument count bounds (zero-allocation token count over the raw wire line).
   - Pre-checks that the player has sufficient AP to pay the command's fixed cost.
   - Opens an `EntityManager::Transaction` (`BEGIN IMMEDIATE`) and `SessionRegistry::begin_outbox()`.
   - For non-deity `Guest` sessions (`g.race().guest() && !g.god()`), activates `EntityManager::ReadOnlyScope` (backed by the connection-wide `Database::ReadOnlyScope` counter) so any mutable handle acquisition, entity creation/deletion, or SQLite write throws `ReadOnlyError` fail-closed, rolling back the transaction and `SocketOutbox` and reporting `"Guest races cannot modify game state."` (while non-Guest `ReadOnlyError` violations rethrow fail-fast).
   - Starts mutation tracking on `EntityManager` when operating in `UiMode::JSON`.
   - Invokes the command handler (`bool (*)(CommandArgs args, GameObj& g)`).
   - Deducts fixed AP **only** when the handler returns `true`, commits the SQLite transaction, and flushes `SessionRegistry::commit_outbox()`. If the handler returns `false` or throws an exception, the transaction and `SocketOutbox` are rolled back with 0 AP deducted.
   - **Automatic Dirty Entity Stanza Emission**: On successful execution in `UiMode::JSON`, `dispatch_command()` queries `EntityManager::take_dirty_entities()` (`DirtyEntitySet`) to identify all stars, planets, and ships modified during the command. It passes these through `render_dirty_entities_json()`, automatically projecting and emitting updated canonical `"star"`, `"planet"`, and `"ship"` JSON stanzas filtered through the player's fog-of-war perspective. This guarantees client state synchronization without individual commands needing to manually format or push modified entity data.

3. **Command Lifecycle**:

```mermaid
flowchart TD
    Cmd["Player Inputs Command String"] --> Parse["ArgCursor Tokenizes Wire Line"]
    Parse --> Lookup["Registry Resolves CommandDescriptor"]
    Lookup --> Roles{"Role Check"}
    Roles -- Fail --> ErrRole["Present Permission Error"]
    Roles -- Pass --> Scope{"Scope Check"}
    Scope -- Fail --> ErrScope["Present Scope Error"]
    Scope -- Pass --> APPre{"Fixed AP Pre-check"}
    APPre -- Insufficient --> ErrAP["Present Insufficient AP"]
    APPre -- Pass --> Txn["Begin SQLite Transaction & SocketOutbox"]
    Txn --> Exec["Execute Handler & g.present(...)"]
    
    Exec --> Result{"Return true?"}
    Result -- false --> Rollback["Commit/Rollback & 0 AP Deducted"]
    Result -- true --> CheckModel{"AP Model"}
    
    CheckModel -- "Fixed Star / Univ" --> DeductFixed["Deduct Fixed AP, Commit DB & Flush Outbox"]
    CheckModel -- Dynamic --> DoneDyn["Commit DB & Flush Outbox (AP deducted per action)"]
    CheckModel -- Free --> DoneFree["Commit DB & Flush Outbox (0 AP)"]
    
    DeductFixed --> DirtyCheck{"UiMode == JSON?"}
    DoneDyn --> DirtyCheck
    DoneFree --> DirtyCheck
    DirtyCheck -- Yes --> EmitDirty["Emit Dirty Entity JSON Stanzas"]
    DirtyCheck -- No --> Finish["Command Complete"]
    EmitDirty --> Finish
```

#### Command Pattern Example

Command handlers validate arguments, invoke `gb.mechanics` or `EntityManager`, and render structured results via `g.present(...)`:

```cpp
namespace GB::commands {

bool tax(CommandArgs args, GameObj& g) {
  const std::optional<Percentage> new_tax =
      args.exhausted() ? std::nullopt
                       : std::optional<Percentage>{args.percentage("rate")};

  if (!g.race().has_government_center()) {
    g.out << "You have no government center active.\n";
    return false;
  }

  if (!new_tax) {
    g.present(GB::presentation::TaxStatusViewModel{
        .planet = GB::presentation::project_planet_view(
            g.entity_manager, g.scope_context(), g.snum(), g.pnum())});
    return true;
  }

  const player_t Playernum = g.player();
  g.entity_manager.mutate_planet(g.snum(), g.pnum(), [&](Planet& planet) {
    planet.ensure_colony(Playernum).set_newtax(*new_tax);
  });
  g.present(GB::presentation::make_output_message("Set.\n"));
  return true;
}

// Declared `export extern const CommandDescriptor tax_cmd;` in commands.cppm
// and registered via `reg(tax_cmd)` in `gb/commands/registry.cc`.
const CommandDescriptor tax_cmd{
    .name = "tax",
    .roles = {.no_guests = true, .star_control = true},
    .scopes = AllowedScopes::planet_only(),
    .ap = APCost::free(),
    .min_args = 1,
    .max_args = 2,
    .syntax = "tax [<rate>]",
    .description = "Query or set planetary tax rate",
    .handler = &tax,
};

} // namespace GB::commands
```

#### Design Principles
- **Declarative constraints**: Validation rules are declared in metadata rather than written procedurally in handlers.
- **Uniform signature**: Every command handler conforms to `bool (*)(CommandArgs args, GameObj& g)`.
- **Fail-safe AP transactions**: AP is never lost on failed commands or invalid arguments.
- **Thin handlers**: Handlers focus purely on argument validation, mechanics delegation, and `g.present(...)`.
- **No direct data access**: All state mutation goes through `EntityManager` monadic `mutate_*` methods.

---

## Planetary Turn Pipeline Architecture

Planetary simulation during turn execution (`TurnStepKind::Update`) is modeled as an **n-tier sequential pipeline** orchestrated by `doplanet()`, passing a borrowed `PlanetTurn` context (`em`, `const Star&`, `planet`, `smap`, `stats`) across its sector-map passes (after `reset_planet_turn_state()`). Each pass is a single-responsibility domain function with low cyclomatic complexity ($\text{CC} \le 10$), operating over rich domain entities (`Planet`, `SectorMap`, `Sector`, `Colony`) and returning structured result records before decoupled presentation helpers dispatch telegram notifications.

```mermaid
flowchart TD
    Orchestrator([doplanet Orchestrator]) --> P1[1. Reset & State Preparation]
    P1 --> P2[2. Planetary & Ground Ships]
    P2 --> P3[3. Climate Dynamics]
    P3 --> P4[4. Production & Spread]
    P4 --> P5[5. Island Exploration]
    P5 --> P6[6. Environmental Fallout]
    P6 --> P7[7. Plunder Recovery]
    P7 --> P8[8. Census Recalculation]
    P8 --> P9[9. Enslavement & Revolts]
    P9 --> P10[10. Planetary Economy]
    P10 --> Done([Pipeline Complete])

    style Orchestrator fill:#2d3748,stroke:#4a5568,color:#fff
    style Done fill:#2d3748,stroke:#4a5568,color:#fff
```

### Core Design Patterns in Turn Simulation

1. **Decoupled Simulation and Presentation**:
   Target invariant: simulation passes avoid calling `push_telegram()` directly and instead return structured event records (`RecoveryReport`, `EnslavementResult`, `IslandDiscovery`, `std::optional<Coordinates>`), which presentation helpers format into ASCII bulletins *(legacy `push_telegram()` calls still remain across `gb/turn/` and are tracked for removal in Phase 6)*.
2. **Point-of-Action State Consistency**:
   Domain mutating methods (`Sector::devastate()`, `Sector::terraform()`, `Planet::free_slaves()`, `Colony::collect_tax()`) leave entities in an invariant-satisfying state atomically at the point of action, eliminating end-of-loop cleanup sweeps.
3. **Sparse Per-Player Containers (`std::flat_map<player_t, V>`)**:
   Multi-player metrics are stored in `std::flat_map<player_t, V>` and `std::flat_set<player_t>`, offering strong `player_t` indexing without a fixed upper player cap and direct JSON serialization via Glaze.
4. **Dimensions & `num_sectors()` Encapsulation**:
   Planetary grids are sized by `Coordinates dimensions` (`data_.dimensions.x`, `data_.dimensions.y`) and `num_sectors()` (`dimensions.x * dimensions.y`), providing uniform toroidal wrapping and geometric validation without raw dimensions arithmetic.

---

## Universe Creation & Imperial Onboarding Architecture

Galaxy generation and player onboarding are encapsulated in the **`gb.creator`** module. The subsystem isolates procedural generation algorithms and the genetic design sandbox from runtime server operations, communicating strictly through `EntityManager` and `dallib`.

```mermaid
flowchart TD
    subgraph UniverseCreation ["Universe Creation (makeuniv)"]
        UG["UniverseGenerator Engine"] -->|"Procedural placement"| Stars["Star Systems & Coordinates"]
        UG -->|"Orbital physics"| Planets["Planetary Orbits & Thermal Gradients"]
        UG -->|"Surface generation"| Sectors["Sector Gradients & Topography"]
        UG -->|"Monadic persistence"| EM_U["EntityManager / Database"]
    end

    subgraph PlayerOnboarding ["Imperial Onboarding (enrol / racegen)"]
        UI["CLI Interfaces: enrol / racegen"] --> RE["RacegenEngine: Point Budgeting & Invariant Validation"]
        RE --> ES["EnrollmentService: Orchestrates Empire Initialization"]
        ES -->|"Cartography check"| Search["Discover Uninhabited System & Home World"]
        ES -->|"Colonization"| Cap["Found Capital Sector & Seed Population"]
        ES -->|"Naval commissioning"| Flag["Commission Government Flagship"]
        ES -->|"Atomic flush"| EM_E["EntityManager / Database"]
    end
```

### Core Design Principles

1. **Separation of Physics and CLI**:
   `UniverseGenerator` encapsulates procedural star placement, orbital spacing, and planetary geography in a pure engine without terminal prompts or global state. The `makeuniv` CLI is a thin argument-parsing wrapper over `UniverseGenerator`.
2. **Unified Onboarding Pipeline**:
   All race enrollment paths—whether quick-start pre-calibrated archetypes (`enrol`) or custom 1400-point genetic species (`racegen`)—converge on `EnrollmentService::enroll_player()`. This ensures that homeworld discovery invariants, initial Action Points, fog-of-war clearing, and flagship commissioning are identical across all entry points.
3. **Pure Point-Budget Validation**:
   `RacegenEngine` calculates non-linear attribute costs, physical covariances, and multi-biome compatibility surcharges as pure, side-effect-free functions operating on `RaceEnrollmentSpec`.

---

## Data Flow Examples

### Simple Read Operation: Get Ship

```
Command (examine.cc)
  ↓ g.entity_manager.peek_ship(shipnum)
Service (EntityManager)
  ↓ ships.find_ship(shipnum)
Repository (ShipRepository)
  ↓ store.retrieve("tbl_ship", shipnum)
  ↓ glz::read_json<ship_struct> + ShipPersistence::from_struct(...)
DAL (JsonStore)
  ↓ SELECT data FROM tbl_ship WHERE id = ?
Database (SQLite)
```

### Simple Write Operation: Save Planet

```
Command (build.cc)
  ↓ g.entity_manager.mutate_planet(star, pnum, [](Planet& planet) { ... })
Service (EntityManager)
  ↓ planets.find_by_location(star, pnum)
  ↓ [executes lambda mutating planet]
  ↓ [lambda completion triggers auto-save]
Repository (PlanetRepository)
  ↓ serialize(planet)
  ↓ store.store_multi("tbl_planet", keys, json)
DAL (JsonStore)
  ↓ INSERT INTO tbl_planet ... ON CONFLICT(star_id, planet_order) DO UPDATE SET data = excluded.data
Database (SQLite)
```

### Complex Operation: Build Ship

```
Command (build.cc)
  ↓ getship(...) / getfactship(...) -> ShipFactory::create_from_template(type, owner)
  ↓ g.entity_manager.create_ship(std::move(proto))
Service (EntityManager)
  ↓ ships.next_ship_number()
  ↓ ships.save(*new_ship) -> ShipPersistence::to_struct(*new_ship)
  ↓ mutate_planet(...) [Deduct resources from planet]
Repository Layer
  ↓ [Multiple repository operations]
DAL (JsonStore)
  ↓ [Multiple SQL statements inside active Transaction]
Database (SQLite)
```

---

## Module Organization

### Module Architecture & Dependencies

```mermaid
graph TD
    subgraph ServerLayer ["Tier 7: Server & Networking (gb.server)"]
        Server["server / auth / session / notification"]
        AsioWrapper["asio (Boost.Asio Wrapper)"]
        Server --> AsioWrapper
    end

    subgraph AppLayer ["Tier 6: Application & Onboarding"]
        Commands["commands (Player Commands)"]
        Spec["commands:spec & commands:arg_parser"]
        Creator["gb.creator (UniverseGenerator, Enrollment, Racegen)"]
        Commands --> Spec
    end

    subgraph PresentationLayer ["Tier 5: Presentation Layer (gb.presentation)"]
        Presentation["gb.presentation (core, session, navigation, construction, combat, planet_views, ship_ops, empire_views)"]
    end

    subgraph TurnLayer ["Tier 5: Turn Simulation Engine (gb.turn)"]
        Turn["gb.turn (:turnstats, :bombard, :doplanet, :dosector, :doship, :vn, :doturncmd)"]
    end

    subgraph MechanicsLayer ["Tier 4: Shared Stateless Game Rules (gb.mechanics)"]
        Mechanics["gb.mechanics (:navigation, :combat, :construction, :visibility, :victory)"]
    end

    subgraph ServicesLayer ["Tier 3: Service Layer (gb.services)"]
        EntityMgr["EntityManager (PIMPL Storage)"]
        GameObjPart["GameObj (OutputBuffer, UiMode) & Place & EntityLists"]
        SessionRegPart["SessionRegistry (Transactional Outbox) & Notification Routing"]
    end

    subgraph ReposLayer ["Tier 2: Repository Layer (gb.repositories)"]
        Repos["gb.repositories (RaceRepository, ShipRepository, NewsRepository, TelegramRepository, ...)"]
        GlazeSchemas["gb.repositories.glaze (Internal Glaze Schemas)"]
        Repos -.-> GlazeSchemas
    end

    subgraph FoundationLayer ["Tier 1: Domain Entities & DAL"]
        Entities["gb.entities: Domain Wrappers (Race, Star, Planet, Ship, Sector, Power, Block, ...)"]
        Records["gb.entities: Aggregate Storage Records (*_struct) & ShipPersistence"]
        DAL["dallib (Database, Statement, JsonStore, Schema)"]
        SQLite[("SQLite3 Storage")]
        Entities --> Records
        DAL --> SQLite
    end

    Server --> Commands
    Server --> Presentation
    Server --> Turn
    Server --> ServicesLayer

    Commands --> Presentation
    Commands --> Turn
    Commands --> Mechanics
    Commands --> ServicesLayer

    Presentation --> Mechanics
    Presentation --> ServicesLayer
    Presentation --> Entities

    Creator --> ServicesLayer
    Creator --> GlazeSchemas

    Turn --> Mechanics
    Turn --> ServicesLayer

    Mechanics --> ServicesLayer
    Mechanics --> Entities

    ServicesLayer --> Entities
    ServicesLayer --> DAL
    EntityMgr -. "PRIVATE (.cc only)" .-> Repos

    Repos --> Entities
    Repos -. "Hydration & Glaze Reflection" .-> Records
    Repos --> DAL
```

### Export Philosophy

**What to Export:**
- Public interfaces users of the layer need
- Types required by public interfaces
- Factory functions for creating objects

**What NOT to Export:**
- Internal implementation details
- Helper functions
- Database connection objects
- JSON serialization internals (`glz::meta<T>`)

**Example Module Interface:**

```cpp
// gb/repositories/repositories.cppm
export module gb.repositories;

import dallib;
import gb.entities;

// Export the repository classes (zero Glaze imports in interface!)
export class RaceRepository { /* ... */ };
export class ShipRepository { /* ... */ };
// ... other repositories
```

---

## Dependency Injection

### Initialization Pattern

```cpp
// In main() or initialization code
Database db(default_db_path().string());
initialize_schema(db);

// Create service boundary
EntityManager entity_manager(db);

// Commands receive EntityManager and SessionRegistry via GameObj
GameObj game_context(entity_manager, session_registry, current_player,
                     current_governor);
game_context.set_ui_mode(UiMode::ASCII);  // or UiMode::JSON

// Execute command via descriptor dispatch
GB::commands::dispatch_command(game_context, GB::commands::examine_cmd, command_args);
```

### Benefits
- **No global state**: All dependencies explicit
- **Testability**: Easy to mock any layer
- **Flexibility**: Can swap implementations
- **Thread safety**: Each connection independent

---

## Testing Strategy

### Test Pyramid

```
         /\
        /  \       Command Tests (few)
       /    \      - Integration tests
      /      \     - Use real service
     /--------\    
    /          \   Service Tests (some)
   /            \  - Mock repositories
  /              \ - Business logic focus
 /________________\
Repository/DAL Tests  (many)
- Unit tests
- In-memory database
- Fast and isolated
```

### Layer-Specific Testing

**DAL Tests**
```cpp
// Tests use in-memory database
Database db(":memory:");
initialize_schema(db);
JsonStore store(db);

// Test basic operations
store.store("test_table", 1, R"({"field": "value"})");
auto result = store.retrieve("test_table", 1);
assert(result.has_value());
```

**Repository Tests**
```cpp
// Tests use in-memory database (seed foreign-key parent Race 1 first)
Database db(":memory:");
initialize_schema(db);
JsonStore store(db);
ShipRepository repo(store);

auto ship = ShipFactory::create_from_template(ShipType::STYPE_CRUISER, 1);
ship->set_number(1);
repo.save(*ship);

auto retrieved = repo.find_ship(1);
assert(retrieved != nullptr);
assert(retrieved->owner() == player_t{1});
```

**Service Tests**
```cpp
Database db(":memory:");
initialize_schema(db);
EntityManager em(db);

// peek_* throws EntityNotFoundError when missing (none return nullptr)
test::expect_throws<EntityNotFoundError>([&] { (void)em.peek_ship(123); });
```

**Command Tests: The 4-Way Test Matrix**

Command unit tests use `TestContext` to verify player commands across four standard execution paths:

1. **Happy Path**: Valid arguments, authorized role, correct scope, and sufficient Action Points (AP). The command executes, returns `true`, and deducts the exact declared AP cost.
2. **Insufficient AP**: Player has fewer AP than required. The dispatch pipeline rejects execution prior to calling the domain handler and deducts 0 AP.
3. **Scope & Role Rejection**: Unauthorized roles (such as guests on restricted commands or non-leaders on governor commands) or invalid scope levels (e.g. planetary commands executed at universe scope) are rejected with 0 AP deducted.
4. **Domain Error**: Invalid game conditions (e.g. targeting a non-existent ship) cause the command handler to return `false`, aborting the action with 0 AP deducted.

```cpp
TestContext ctx;
const TestRaces races = ctx.with_races();  // Seeds Sol, Vega, Antares + Deity (1) and 3 mortal archetypes (2..4)
auto& registry = get_test_session_registry();
GameObj g(ctx.em, registry, races.empire, governor_t{1});
ctx.setup_game_obj(g, races.empire, 1);
g.set_scope_planet(1, 1);

// Happy Path: Executes and verifies AP deduction
ctx.assert_dispatch_success(g, tax_cmd, "tax 15", /*expected_star_ap_deducted=*/0);

// Insufficient AP / Role Rejection: Rejected with 0 AP deducted
ctx.assert_dispatch_rejected(g, tax_cmd, "tax 15");
```

---

## Design Principles

### Single Responsibility Principle
Each layer and class has one clear purpose:
- **DAL**: Database operations only
- **Repositories**: Entity persistence only
- **Services**: Business logic only
- **Presentation**: View-model rendering (`ASCII` and `JSON`) only
- **Commands**: User input validation and command orchestration only

### Dependency Inversion
High-level modules don't depend on low-level modules:
- Commands depend on services and presentation view models (abstractions)
- Services depend on repositories (abstractions)
- Repositories depend on DAL (abstractions)
- No layer knows implementation details of layers below

### Open/Closed Principle
Easy to extend without modifying:
- New repositories added without changing DAL
- New services added without changing repositories
- New commands and view models added without changing services

### Interface Segregation
Clients only depend on what they use:
- Commands only see service and presentation interfaces
- Services only see repository interface
- Repositories only see DAL interface

---

## Benefits of This Architecture

### Maintainability
- **Clear structure**: Easy to find code
- **Isolated changes**: Modifications don't ripple
- **Consistent patterns**: Same approach everywhere

### Testability
- **Layer isolation**: Test each layer independently
- **Mock support**: Easy to create test doubles
- **Fast tests**: In-memory database for speed

### Flexibility
- **Pluggable storage**: Can swap SQLite for PostgreSQL
- **Format changes**: JSON serialization isolated
- **Feature addition**: Clear where new code goes

### Understandability
- **Clear boundaries**: Each layer has defined role
- **Predictable flow**: Data flows through layers
- **Domain-driven**: Code reflects game concepts

### Type Safety
- **Compile-time checks**: Wrong types caught early
- **Strong interfaces**: Clear contracts between layers
- **No stringly-typed code**: IDs are proper types

---

## Anti-Patterns to Avoid

### ❌ Don't Skip Layers
```cpp
// BAD: Command directly accessing database
void command(CommandArgs args, GameObj& g) {
  sqlite3_stmt* stmt;
  sqlite3_prepare_v2(dbconn, "SELECT ...", ...);  // NO!
}

// GOOD: Command uses service
bool command(CommandArgs args, GameObj& g) {
  const auto* ship = g.entity_manager.peek_ship(shipnum);  // YES!
  // ...
  return true;
}
```

### ❌ Don't Put Business Logic in Repositories
```cpp
// BAD: Repository contains game rules
class ShipRepository {
  bool can_build_ship(const Race& race) {  // NO!
    return race.tech() >= 10;
  }
};

// GOOD: Service/mechanics contains game rules
class EntityPolicyService {
  bool can_build_ship(const Race& race) {  // YES!
    return race.tech() >= 10;
  }
};

// In current code, this kind of logic may live in free functions or service
// helpers that operate on EntityManager-backed entities. The rule is the same:
// keep policy out of repositories.
```

### ❌ Don't Use Global State
```cpp
// BAD: Global database connection
extern sqlite3* dbconn;  // NO!

// GOOD: Dependency injection
class Repository {
  JsonStore& store;  // YES!
};
```

### ❌ Don't Mix Concerns
```cpp
// BAD: Command contains database code and inline string formatting
void command(CommandArgs args, GameObj& g) {
  Ship ship;
  // ... database access
  // ... business logic
  // ... inline string formatting
  // All mixed together - NO!
}

// GOOD: Separated concerns
bool command(CommandArgs args, GameObj& g) {
  const auto& ship = *g.entity_manager.peek_ship(num);     // Data access
  bool can_do = check_rules(ship);                         // Business logic
  g.present(GB::presentation::make_output_message(...));   // Presentation
  return can_do;
}
```

## Iterator Cleanup Direction

The persistence API uses two distinct iteration modes:

1. **Readonly iteration** for reporting, scans, and validation.
2. **Writable iteration** for mutation with RAII persistence.

### Target Patterns

```cpp
for (const Race& race : RaceList::readonly(entity_manager)) {
  // Read-only traversal
  g.out << std::format("Race: {}\n", race.name());
}

for (auto race_handle : RaceList{entity_manager}) {
  race_handle->adjust_tech(1.0);
}
```

### Why This Matters
- It makes mutation visible at the call site.
- It avoids accidental writable-handle use in read-only loops.
- It gives the service layer a more coherent, ORM-like interface without hiding too much behavior.

## What This Is Not

This architecture is not trying to become a generic ORM.

- There is no goal of a database-agnostic query DSL.
- There is no goal of runtime mapping metadata or automatic relationship loading.
- The goal is a strong game-specific persistence API built around repositories, entity identity, caching, and RAII saves.

---

## File Structure

```
gb/
├── log/                         # Tier-1 Structured Logger (gb.log)
│   └── log.cppm                # Priority-prefixed / plain UTC stderr logger
│
├── dal/                         # Data Access Layer (dallib)
│   ├── dallib.cppm             # DAL module interface
│   ├── database.cc             # SQLite3 connection & transaction management
│   ├── json_store.cc           # Type-erased JSON storage
│   ├── schema.cc               # Schema migrations & table setup
│   └── *_test.cc               # In-memory DAL test suites
│
├── entities/                    # Tier-1 Domain Entities & Types (gb.entities)
│   ├── entities.cppm           # Domain entities module interface
│   ├── types.cppm              # Strong ID types & semantic metric aliases
│   ├── domain_types.cppm       # Coordinates, Stockpile, ServerState, NewsItem, TelegramItem
│   ├── race.cppm / .cc         # Race, Power & Block domain models
│   ├── star.cppm / .cc         # Star system domain model
│   ├── planet.cppm / .cc       # Planet domain model & toxicity/plunder math
│   ├── sector.cppm / .cc       # Sector & SectorMap domain models
│   ├── ship/                   # Polymorphic Ship hierarchy
│   │   ├── ship.cppm           # Ship module interface aggregator
│   │   ├── ship_types.cppm     # ShipType enum & payload structs
│   │   ├── ship_templates.cppm # Static ship hull specifications
│   │   ├── ship_base.cppm / .cc        # Base Ship class
│   │   └── ship_subclasses.cppm / .cc  # Specialized Ship subclasses, ShipFactory & ShipPersistence
│   ├── universe.cppm           # Universe & VnTargetRecord structures
│   └── *_test.cc               # Entity unit tests
│
├── repositories/                # Tier-2 Repository DAL Adapters (gb.repositories)
│   ├── repositories.cppm       # Repositories module interface (zero Glaze imports)
│   ├── glaze_schemas.cppm      # Internal Glaze serialization traits (gb.repositories.glaze)
│   ├── *_repository.cc         # Out-of-line entity persistence & JSON mapping (incl. News & Telegram)
│   └── *_test.cc               # Repository unit tests
│
├── services/                    # Tier-3 Domain Services & Orchestration (gb.services)
│   ├── services.cppm           # Services module interface
│   ├── entity_manager.cppm/.cc # Central lifecycle & PIMPL repository storage
│   ├── gameobj.cppm / .cc      # Per-command execution context (OutputBuffer, UiMode)
│   ├── entitylists.cppm / .cc  # RAII & readonly collection iteration views
│   ├── place.cppm / .cc        # Hierarchical scope path parser & formatter
│   ├── session_registry.cppm   # Cross-cutting notification & transactional SocketOutbox interface
│   ├── notification.cppm / .cc # Broadcast & player notification routing (with offline telegram fallback)
│   ├── tele.cppm / .cc         # Telegram and news helpers
│   └── *_test.cc               # Service unit tests
│
├── mechanics/                   # Tier-4 Shared Stateless Game Rules (gb.mechanics)
│   ├── mechanics.cppm          # Mechanics module interface
│   ├── navigation.cppm / .cc   # Ship movement, docking, landing, launching, fuel
│   ├── combat.cppm / .cc       # Ship-to-ship, bombardment, ground combat, mines
│   ├── construction.cppm / .cc # Ship construction & tech formulas
│   ├── visibility.cppm / .cc   # Optical range, sighting, target resolution
│   └── victory.cppm / .cc      # Victory rankings & alliance power block calculation
│
├── presentation/                # Tier-5 Presentation & View-Model Layer (gb.presentation)
│   ├── presentation.cppm       # Presentation module aggregator (re-exports 8 submodules)
│   ├── core.cppm / .cc         # MessageChannel, MessageView, ErrorView, present_to, JSON envelope
│   ├── session.cppm / .cc      # SessionView, PromptViewModel, & canonical do_prompt
│   ├── navigation.cppm / .cc   # Scope, course/order, walk, launch, land, dock, cargo views
│   ├── construction.cppm / .cc # Ship specs, build, factory make/modify, upgrade views
│   ├── combat.cppm / .cc       # Tactical, gunnery, boarding, ground combat, mine & VN bulletins
│   ├── planet_views.cppm / .cc # Planet map, orbit, survey, analysis, production, route views
│   ├── ship_ops.cppm / .cc     # Ship status/rosters, crystal mount/dismount, jettison, scrap views
│   ├── empire_views.cppm / .cc # Power, block, colonies, profile, governors, market, diplomacy views
│   └── *_test.cc               # Presentation view-model & dual-mode unit tests
│
├── turn/                        # Tier-5 Turn Simulation Engine (gb.turn)
│   ├── turn.cppm               # Turn engine module interface
│   ├── turnstats.cppm          # TurnStats sparse per-turn accumulator (StarPlayerStats, Stockpile)
│   ├── bombard.cppm / .cc      # Autonomous orbital bombardment pass
│   ├── doplanet.cppm / .cc     # Planetary lifecycle & ground vehicle pass
│   ├── dosector.cppm / .cc     # Sector production, migration & spread pass
│   ├── doship.cppm / .cc       # Ship turn simulation pass
│   ├── vn.cppm / .cc           # Autonomous Von Neumann & Berserker replication pass
│   ├── doturncmd.cppm / .cc    # Turn update & movement segment orchestration
│   └── *_test.cc               # Turn engine unit tests
│
├── server/                      # Tier-7 Server & Networking Layer (gb.server)
│   ├── server_module.cppm      # Server subsystem module interface
│   ├── server.cc               # Asio TCP server implementation
│   ├── session.cc              # Connected player session management
│   ├── auth.cc                 # Authentication & login handshake
│   ├── notification.cc         # Cross-player broadcast & routing
│   ├── server_config.cc        # Configuration & CLI parsing
│   ├── GB_server.cc            # Main server entrypoint
│   └── *_test.cc               # Server unit tests
│
├── commands/                    # Tier-6 Player Commands (commands)
│   ├── commands.cppm           # Commands module interface (`export extern const` descriptors)
│   ├── command_spec.cppm       # CommandDescriptor specification (`:spec` partition)
│   ├── arg_parser.cppm         # Zero-allocation CommandArgs / ArgCursor (`:arg_parser` partition)
│   ├── dispatch.cc             # Centralized transactional dispatch pipeline
│   ├── registry.cc             # Command registry (`build_registry()` / `reg(...)`)
│   ├── *.cc                    # Individual player command translation units
│   └── *_test.cc               # 4-way command unit test matrix
│
├── creator/                     # Tier-6 Universe Generation & Onboarding (gb.creator)
│   ├── creator.cppm            # Creator subsystem module interface
│   ├── universe_generator.cc   # Procedural universe generation engine
│   ├── enrollment_service.cc   # Canonical player onboarding service
│   ├── racegen_engine.cc       # Point-budget calculation and validation engine
│   ├── racegen_session.cc      # Interactive race configuration session
│   ├── archetypes.cc           # Pre-calibrated racial archetypes & tabulation
│   ├── makeplanet.cc           # Planetary surface and geography generation
│   ├── makeuniv.cc             # Universe generator CLI entrypoint
│   ├── enrol.cc                # Guided player enrollment wizard CLI
│   ├── racegen.cc              # Interactive genetic design sandbox CLI
│   └── *_test.cc               # Creator unit & invariant tests
│
├── testing/                     # Test Framework & Invariant Checking (test)
│   ├── test.cppm               # Test module interface
│   ├── test_context.cc         # TestContext fixture
│   ├── test_matrix.cc          # 4-way role/scope test runner
│   ├── test_builders.cc        # Entity test builders
│   └── universe_invariants.cc  # Domain invariant assertions
│
└── third_party/                 # Third-party wrapper smoke tests (asio_test.cc, scnlib_test.cc)
                                 # Module wrappers live in repo-root third_party/
                                 # (asio.cppm, scnlib.cppm, glaze_json.cppm, glaze_toml.cppm, strong_id.cppm)
```

---

## Summary

This n-tier architecture provides:

1. **Clear Separation**: Each layer has a single, well-defined responsibility
2. **Maintainability**: Easy to understand, modify, and extend
3. **Testability**: Each layer can be tested independently
4. **Flexibility**: Easy to swap implementations or add features
5. **Type Safety**: Strong typing throughout the stack
6. **No Global State**: All dependencies explicitly managed

The architecture follows SOLID principles and provides a clean, professional structure that scales well as the codebase grows.
