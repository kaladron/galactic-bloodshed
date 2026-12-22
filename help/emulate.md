# EMULATE

## Name
   emulate [0] -- emulate another player and governor (deity only)

## Syntax
   emulate [<player> <governor>]

## Description
   Switches your current session to act as `<player>` and `<governor>`
(`governor >= 1`, must be an active governor on an offline, non-dissolved,
non-deity race not already being emulated).

   You do not keep deity (`god`) powers while emulating. Active deity privileges
are cleared for the session, all deity-only commands (`bless`, `fix`, `log`,
`purge`, `shout`, `name star`/`planet`, and `@@*`) are blocked, and subsequent
commands (including state changes and `read`) run strictly under the target's
normal mortal visibility, ownership, scope, and action point rules (or guest
read-only restrictions if emulating a guest race).

   The only exception is running `emulate` with no arguments, which ends
emulation and restores your native deity session (including from a read-only
guest race). Emulation also ends automatically if the real player logs in, or
if the emulated empire is dissolved or its governor is revoked.

## See Also
   bless, fix, governors, whois
