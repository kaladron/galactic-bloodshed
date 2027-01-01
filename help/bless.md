# BLESS

## Name
   bless [0] -- bestow divine blessings upon a player (deity only)

## Syntax
   bless <player> <property> <amount>

## Description
   Modifies racial attributes, planet exploration flags, or system commodities
for `<player>`. Requires deity privileges and planet scope, and notifies the
target race leader. A deity race may only have its `password` modified.

   Racial flags (3rd argument still required on the command line):
     pods, nopods, collectiveiq, nocollectiveiq, guest, mortal

   Racial attributes and sector preferences:
     password <str>, money <+amt>, morale <+amt>, technology <+amt>,
     fertility <0..100>, IQ <0..220>, maxiq <0..220>, fight <0..20>,
     mass <val>, metabolism <val>, adventurism <val>, birthrate <val>,
     water/land/mountain/gas/ice/forest/desert/plated <pct>
     (`fertility`, `IQ`, `maxiq`, and `fight` are clamped to those ranges.)

   Planet exploration flags (at current planet; `noexplorebit` requires the
   player to own no sectors on that planet):
     explorebit, noexplorebit

   Planetary stockpiles and star AP (`+amount` or `-amount`):
     r/resource/resources, d/destruct, f/fuel, x/crystal/crystals,
     a/ap/action (capped at 255 AP, floored at 0)

## See Also
   fix, emulate, profile
