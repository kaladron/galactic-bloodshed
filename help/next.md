# NEXT

## Name
   @@next [0] -- advance to the next movement segment or full update (deity only)

## Syntax
   @@next

## Description
   Advances the game simulation by one scheduled step from any scope.  If
movement segments remain before the next full turn update, `@@next` runs the
next movement segment and re-anchors both the segment and update timers to the
current time.  Once all movement segments for the current cycle are complete
(or when the server is configured with `1` segment per update), `@@next` runs
a full turn update and starts the next cycle.

   Requires deity privileges.  Use `@@segment` or `@@update` when you want to
force a specific step regardless of the current cadence.

## See Also
   schedule, segment, shutdown, update
