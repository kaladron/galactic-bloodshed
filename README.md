# Galactic Bloodshed

## What is GB?

GB stands for "Galactic Bloodshed", it is a piece of Internet history.

GB is one of the original update-based client-server multi-player 4X
Internet text games. Expand your empire and exterminate your opponents
as you explore the galaxy and exploit its many resources.

GB was first written in 1989; it presented an alternative to the very
complex game 'Empire'. Both are 4X games, however, GB appealed to sci-fi
fans. It never quite gained the popularity of Empire, however, those that
played GB were hugely fanatical about it. The game itself required less
daily time to play than Empire and dealt more with combat and less with
starving civilians. GB is one of the first true examples of Open Source
on the Internet; most admins that ran the game also contributed to the
code.

GB is a game played over the Internet by several users at various sites.
The remote site, where the game and its database reside, is generally
referred to as the "server". To connect to a game, players use a program
called a "client" that is run from their local computer.

(From the Galactic Bloodshed FAQ)

## Licensing

I received permission from the authors of GB on December 9, 2021 to relicense the game to apache2.

## 🚀 Getting Started

### ⚠️ First-time Setup (Required!)

After cloning the repository, run this command to install git hooks and developer aliases:

```bash
./tools/install-hooks.sh
```

This configures:
1. **Pre-commit hook**: Checks code formatting before each commit, preventing CI failures.
2. **`git clang-tidy` alias**: Configures `git clang-tidy` to run static analysis on modified files (`./tools/tidy-changed.sh`).

To configure the `git clang-tidy` alias globally across all repositories on your system:
```bash
git config --global alias.clang-tidy '!./tools/tidy-changed.sh'
```

### Building

```bash
cmake -S . -B build
cmake --build build
```

### Command-Line Utilities

All utilities support `-h` / `--help` to show usage information, `-v` / `--version` to display the binary version, and `-d` / `--database` / `--db` (or `-D` for `makeuniv`) to specify an alternative database location (defaulting to `/var/lib/galactic-bloodshed/gb.db` in release builds or `build/gamedata/gb.db` in debug builds).

#### `GB` (Main Game Server)
Starts the Galactic Bloodshed server.
```bash
./build/gb/GB [options] [port] [update_time] [segments]
```
* `-p, --port <port>`: Port to listen on (default: `2010`).
* `-d, --database, --db <path>`: Path to SQLite database.
* `--log-commands <spec>`: Log authenticated player commands: `off`, `all`, or comma-separated 1-based player IDs such as `2,4` (default: `off`). Deities can also inspect or change this in memory at runtime with `log` (see `help log`); changes reset on restart.
* `--log-file <path>`: Append plain-text UTC logs (omitting `<N>` journald prefixes) to `<path>` instead of `stderr`. Fails fast at startup if the file cannot be opened. Send `SIGHUP` (for example from `logrotate`) to reopen the log file in place. Because failed login attempts currently log submitted passwords, restrict log file permissions (e.g. `0600` or `0640`).
* `-v, --version`: Display version information and exit.
* `-h, --help`: Display help message and exit.

#### `makeuniv` (Universe Generator)
Initializes and populates a new game universe database with procedural stars, planetary systems, sector maps, and the disembodied Deity account (Player 1). Defaults to interactive prompting unless `-d` is passed.
```bash
./build/gb/makeuniv [options]
```
* `-D, --database, --db <path>`: Path to SQLite database.
* `--flush`: Delete any existing database file and SQLite sidecars (`-wal`, `-shm`, `-journal`) before creating a fresh universe.
* `-a`: Autoload star names from `stars.json`.
* `-b`: Autoload planet names from `planets.json`.
* `-d`: Non-interactive mode using all defaults and autoloaded names (requires `--deity-password` and `--deity-gov-password`).
* `--deity-password <pass>`: Password for the Deity race (Player 1).
* `--deity-gov-password <pass>`: Password for the Deity leader (Governor 1).
* `-e <E>`: Percentage of stars that have no planets.
* `-l <MIN>`: Minimum planets per system.
* `-m <MAX>`: Maximum planets per system.
* `-s <N>`: Total number of stars in the universe.
* `-p, --print-planets`: Print generated planet maps and info.
* `-w, --print-stars`: Print generated star info.
* `-v, --version`: Display version information and exit.
* `-h, --help`: Display help message and exit.

For detailed documentation on procedural star placement, galaxy geometry, orbital physics, planetary temperature gradients, and disembodied Deity seeding, see the [Universe Creation Guide](docs/universe_creation.md).

#### `enrol` (Race Enrollment CLI)
Interactive CLI tool to enroll new mortal and guest player races (starting at Player 2) into an existing game database. Features a guided setup wizard with 11 calibrated evolutionary archetypes, preferred homeworld selection, and automatic capital colony founding.
```bash
./build/gb/enrol [options]
```
* `-d, --database, --db <path>`: Path to SQLite database.
* `-v, --version`: Display version information and exit.
* `-h, --help`: Display help message and exit.

For details on the racial archetypes, biological attributes, and homeworld discovery invariants, see the [Race Generation and Imperial Onboarding Guide](docs/race_generation.md).

#### `racegen` (Race Generator)
Interactive species engineering and point-budget design sandbox. Allows customizing the 11 core biological traits, testing multi-biome compatibility and covariance costs against the 1400-point genetic budget, and registering custom empires.
```bash
./build/gb/racegen [options]
```
* `-d, --database, --db <path>`: Path to SQLite database.
* `-v, --version`: Display version information and exit.
* `-h, --help`: Display help message and exit.

For in-depth mathematical cost curves, biological covariances, and sector habitability formulas, see the [Race Generation and Imperial Onboarding Guide](docs/race_generation.md).

### Documentation

Comprehensive game guides and technical references are located in [`docs/`](docs/):

* **[Universe Creation Guide](docs/universe_creation.md)** — Procedural galaxy generation, star placement, orbital physics, and temperature gradients.
* **[Race Generation and Imperial Onboarding Guide](docs/race_generation.md)** — Biological traits, evolutionary archetypes, the 1400-point genetic design sandbox, and capital founding.
* **[Planets and Biomes Guide](docs/planets.md)** — Planetary environments, sector types, and habitability formulas.
* **[Ships and Naval Architecture](docs/ships.md)** — Ship types, combat characteristics, hyperdrives, and specialized vessels.
* **[Turn Simulation Cycle](docs/turn_cycle.md)** — Turn simulation engine, update sequences, and multi-pass pipeline.
* **[System Architecture](ARCHITECTURE.md)** — High-level n-tier architecture, module layout, and persistence boundaries.


### Code Formatting & Static Analysis

#### Formatting with clang-format
The project uses `clang-format` for consistent code style.

* **Format changed files or diffs with Git:**
  ```bash
  git clang-format        # Formats staged changes
  git clang-format -f     # Formats unstaged working tree changes
  ```
* **Format all files via Ninja:**
  ```bash
  ninja -C build format       # Check formatting compliance
  ninja -C build format-fix   # Reformat all source files
  ```

#### Static Analysis with clang-tidy
* **Run static analysis on changed files:**
  ```bash
  git clang-tidy              # Checks changed files vs HEAD
  git clang-tidy -fix         # Automatically applies suggested fixes
  ninja -C build tidy-changed # Same check via build system
  ```
* **Exhaustive or full-repo checks:**
  ```bash
  git clang-tidy --full       # Checks changed files against .clang-tidy-full
  ninja -C build tidy         # Checks all files in repository
  ```

The pre-commit hook will automatically check formatting before commits. To bypass (not recommended):
```bash
git commit --no-verify
```

### Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md) for detailed contribution guidelines.