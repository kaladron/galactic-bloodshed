# LOG

## Name
   log [0] -- view or update in-memory command logging (deity only)

## Syntax
   log [status | all | off | add <player> | remove <player>]

## Description
   Displays or modifies which authenticated players' commands are written to the
server log (`stderr`, or the file configured with `--log-file`). Requires deity
privileges and may be run from any scope.

   Changes apply in memory only and reset to the server's `--log-commands`
startup setting (default `off`) when `GB` restarts.

   * `log` or `log status` -- show the current logging mode and any selected
     players.
   * `log all` -- log commands for all authenticated players.
   * `log off` -- disable player command logging.
   * `log add <player>` -- add an active player (by race name or 1-based ID) to
     the logged set.
   * `log remove <player>` -- remove a player (including dissolved races or a
     selected numeric ID) from the logged set; removing the last player returns
     logging to `off`.

   While logging is set to `all`, run `log off` before using `add` or `remove`
to log individual players. Commands run while a deity is emulating another
empire are logged with `emulated_by=[<player>,<governor>]` whenever either the
emulated player or the originating deity is selected.

## See Also
   emulate, who, whois
