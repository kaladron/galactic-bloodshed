# Server Administration and Operations

## Overview

This guide covers running, monitoring, and administering a **Galactic Bloodshed** game server (`GB`). It documents startup options, turn cadence, structured logging, opt-in player command auditing, `logrotate` integration via `SIGHUP`, built-in session limits, and in-game deity administration commands.

```mermaid
flowchart TD
    Create["1. Initialize Universe\nRun makeuniv (creates SQLite DB + Deity Player 1)"] --> Enrol["2. Enroll Empires\nRun enrol or racegen (Players 2+)"]
    Enrol --> Start["3. Start Server\nRun GB with port, schedule, and optional logging flags"]
    Start --> Run["4. Serve Sessions & Turns\nProcess commands, movement segments, and updates"]
    Run -->|"SIGHUP (with --log-file)"| Reopen["Reopen Log File\nKeep old file on failure"]
    Reopen --> Run
    Run -->|"SIGINT, SIGTERM, or @@shutdown"| Stop["5. Graceful Shutdown\nDisconnect sessions and log exit"]
```

---

## 1. Startup, Options, and Database Paths

Initialize a universe database with `makeuniv` before launching `GB` (see [Universe Creation and Stellar Cartography](universe_creation.md)). If the database has not been initialized, `GB` logs a fatal error and exits with status `1`.

```bash
GB [options] [port] [update_time] [segments]
```

### Command-Line Options

| Option | Parameter | Default | Description |
| :--- | :--- | :--- | :--- |
| `-p`, `--port` | `<port>` | `2010` | TCP port to listen on. |
| `-d`, `--database`, `--db` | `<path>` | Build default | Path to the SQLite database file. |
| `--log-commands` | `<spec>` | `off` | Log authenticated player commands: `off`, `all`, or comma-separated 1-based player IDs (for example `2,4`). |
| `--log-file` | `<path>` | `stderr` | Append plain-text UTC logs to `<path>` instead of writing to `stderr`. |
| `-v`, `--version` | — | — | Print the server version and exit. |
| `-h`, `--help` | — | — | Print usage information and exit. |

Both `--flag value` and `--flag=value` forms are accepted for options that take an argument.

### Positional Arguments and Schedule

Up to three optional integer positional arguments configure the port and turn schedule:

1. `port` — TCP port (default: `2010`).
2. `update_time` — Minutes between full turn updates (default: `30`).
3. `segments` — Movement segments per update cycle (default: `3`). Values of `1` or less disable intermediate movement segments so only full turn updates run.

Persisted update and segment timestamps are loaded from the database on restart so scheduled cycles survive restarts.

### Database Storage and Resetting

- **Default database path**: `/var/lib/galactic-bloodshed/gb.db` in release builds, or `build/gamedata/gb.db` in debug builds.
- **SQLite mode**: The database runs in write-ahead logging (WAL) mode with foreign-key enforcement enabled.
- **Wiping a universe**: Running `makeuniv --flush` removes only the database file and its SQLite sidecars (`-wal`, `-shm`, `-journal`). It does **not** remove server log files.

---

## 2. Logging and Command Auditing

### Destinations and Record Format

Every log record is emitted as a single newline-terminated ISO-8601 UTC line and flushed immediately:

- **Default (`stderr`)**: Includes a `systemd-journald` priority prefix so `journald` assigns the native log severity automatically (`<6>` for `[INFO]`, `<4>` for `[WARN]`, `<3>` for `[ERROR]`, and `<2>` for `[FATAL]`):

  ```text
  <6>2026-12-20T16:30:00Z [INFO] Port 2010
  ```

- **Log file (`--log-file <path>`)**: Omits the `<N>` priority prefix and writes plain text in append mode:

  ```text
  2026-12-20T16:30:00Z [INFO] Port 2010
  ```

  If `<path>` is empty or cannot be opened at startup, `GB` writes a `[FATAL]` error to `stderr` and exits with status `1` before opening the database or binding the TCP port.

- **Control-character escaping**: Embedded ASCII control bytes (newlines, carriage returns, tabs, ANSI escape sequences, NUL, and DEL) are escaped (`\n`, `\r`, `\t`, `\xNN`) so untrusted client input cannot forge extra log lines or inject terminal escapes. Valid UTF-8 text is preserved.

### Opt-In Player Command Logging

Command logging is **off** by default. Enable it at startup with `--log-commands`:

```bash
GB --log-file /var/log/galactic-bloodshed/gb.log --log-commands all
GB --log-file /var/log/galactic-bloodshed/gb.log --log-commands 2,4
```

Recorded lines include the player/governor IDs, current scope, and raw command text:

```text
2026-12-20T16:31:05Z [INFO] CMD [2,1] scope=STAR(snum=1) who
2026-12-20T16:31:12Z [INFO] CMD [2,1] emulated_by=[1,1] scope=UNIV who
```

Key behaviors:

- **Logged before execution**: Commands are written right before they run so a command that triggers a fatal server error is still captured in the log.
- **What is excluded**: Unauthenticated login handshakes, wire-mode switches (`protocol json` / `protocol ascii`), whitespace-only lines, and the automatic initial `cs` executed upon login are not logged as `CMD` entries.
- **Deity emulation**: When a deity is emulating another empire, commands are logged whenever either the emulated player or the originating deity is selected, and are annotated with `emulated_by=[<player>,<governor>]`.
- **Runtime changes (`log`)**: Deities can inspect or modify the active selection at runtime without restarting using the in-game `log` command (`log`, `log status`, `log all`, `log off`, `log add <player>`, `log remove <player>`). Changes live **strictly in memory** and reset to the `--log-commands` startup value when `GB` restarts. When `all` is active, run `log off` before using `add` or `remove` to track individual players.

### Permissions and Privacy

> [!WARNING]
> Failed login attempts currently log the submitted passwords in plain text (`[WARN] FAILED CONNECT ...`) for troubleshooting.

Newly created log files inherit the server process's `umask`. Run `GB` with a restrictive `umask` (such as `0027` or `0077`) or pre-create the log file and configure `logrotate` with mode `0600` or `0640` so only the server user (and intended administrators) can read it.

---

## 3. Signals and Log Rotation

| Signal | Behavior |
| :--- | :--- |
| `SIGINT`, `SIGTERM` | Logs the signal, disconnects active sessions, and performs a graceful shutdown. |
| `SIGHUP` | When `--log-file` is set, reopens the configured log file in append mode and logs `Reopened log file '...'`. Re-arms for subsequent rotations. When `--log-file` is **not** set, `SIGHUP` keeps its default operating-system disposition. |

If reopening fails on `SIGHUP` (for example because the parent directory was removed or permissions changed), `GB` keeps writing to the previously open file descriptor and writes an `[ERROR]` line there rather than dropping subsequent logs.

### Rotating with `logrotate`

`GB` intentionally does not rotate, compress, or delete log files itself. When running with `--log-file`, pair it with `logrotate` (adjust paths, user/group, and PID lookup for your host):

```text
/var/log/galactic-bloodshed/gb.log {
    daily
    rotate 14
    compress
    delaycompress
    missingok
    notifempty
    create 0640 gb gb
    postrotate
        systemctl kill -s HUP --kill-who=main galactic-bloodshed.service 2>/dev/null || true
    endscript
}
```

If you run `GB` under `systemd` and prefer centralized logging in `journald`, omit `--log-file` so records go to `stderr` with native `<N>` priority prefixes and let `journald` manage rotation and retention.

---

## 4. Networking, Session Limits, and Failure Handling

- **Listening socket**: `GB` binds an IPv6 TCP socket with address reuse and TCP keep-alive enabled. Transient accept errors (such as descriptor exhaustion) are logged and retried after `100 ms`.
- **Connection and per-session limits**:
  - Maximum concurrent sessions (authenticated and pre-auth combined): `256` (additional connections receive a busy message and are closed).
  - Login timeout: unauthenticated sessions that do not complete login within `60` seconds are disconnected.
  - Maximum single command length: `512` bytes (clients exceeding this are disconnected).
  - Maximum queued inbound commands: `1000` (flooding clients are disconnected).
  - Maximum queued outbound write buffer: `1 MiB` (slow clients are disconnected).
  - Command rate quota: burst of `250` commands, refilling at `1` command per `250 ms`.
  - Idle timeout: connected sessions inactive for `1` hour are disconnected.
- **Fail-fast persistence safety**: Unhandled database or integrity errors during connection acceptance, login, command dispatch, or turn processing roll back any active in-progress database transaction, emit a `[FATAL]` log record containing the available session, scope, command, or turn-phase context, shut the server down, and exit with status `1` rather than continuing with corrupted state.

---

## 5. Deity Administration Commands

All administrative commands below require active deity privileges (0 AP). A deity currently emulating another empire has no deity powers while acting as that user: every command below (as well as `name star`/`planet`) is blocked, and all commands run under the target's normal mortal or guest read-only restrictions. The sole exception is running `emulate` with no arguments to exit emulation and restore your deity session. Run `help <command>` in-game for full details.

| Command | Syntax | Scope | Purpose |
| :--- | :--- | :--- | :--- |
| `@@next` | `@@next` | Any | Advance by one scheduled movement segment or full turn update and re-anchor timers. |
| `@@segment` | `@@segment [seg_num]` | Any | Trigger a movement segment immediately (`seg_num` is `0` or `1..segments`). |
| `@@update` | `@@update` | Any | Trigger a full game update immediately. |
| `@@shutdown` | `@@shutdown` | Any | Request an immediate graceful server shutdown. |
| `bless` | `bless <player> <property> <amount>` | Planet | Modify racial flags/attributes, exploration metadata, or system commodities. |
| `emulate` | `emulate [<player> <governor>]` | Any | Act as another offline non-deity player and governor with no deity powers (under mortal or guest rules), or exit emulation when given no arguments. |
| `fix` | `fix planet\|ship <option> [<value>]` | Planet / Ship | Inspect or override planet or ship fields (or destroy a ship with `fix ship dead`). |
| `log` | `log [status \| all \| off \| add <player> \| remove <player>]` | Any | Inspect or adjust in-memory player command logging. |
| `purge` | `purge` | Any | Delete all Galactic News articles across all categories. |
| `shout` / `!` | `shout <message>` | Any | Broadcast an administrative message to all connected sessions, bypassing `gag`. |

---

## See Also

- [Universe Creation and Stellar Cartography](universe_creation.md) — Generating a galaxy database with `makeuniv`, including `--flush` and seeding the Player 1 Deity account.
- [Turn Cycles, Scheduling & Galactic Updates](turn_cycle.md) — Detailed breakdown of movement segments, full updates, and scheduling cadence.
- [Governance, Capitals, and Imperial Administration](governance.md) — Player-side governors, passwords, and empire administration.
- [Race Generation and Imperial Onboarding Guide](race_generation.md) — Enrolling empires with `enrol` and designing species with `racegen`.
