# Easy backlog: what is left, and the engine gap blocking each card

The worklist's "easy" bucket (66 cards from `wagic-tools/audits/worklist.tsv`) was worked
through on 2026-12-08/09 in six batches. 34 cards were written and shipped with proven
harness tests, then 3 more once group 1 was fixed and 4 more once group 4 was. The 25 left below were each looked at against the engine and existing card forms,
and every one is blocked by a missing engine capability. The list is grouped by gap, so one
engine change can unblock a group.

Fixed during the run (no longer gaps):

- `<diffnames>` target prefix: no two chosen cards share a name (Three Dreams, Begin the Invasion).
- An activated ability targeting a **player** now sends the "targeted" event, as a card target
  always did (Loki, God of Mischief).

## 1. A target chosen while the ability resolves - FIXED 2026-12-09

Spawnbroker, Grim Reaper, Lethal Legionnaire and Loamcrafter Faun are written, and Vengeful
Villagers now has harness tests. The causes were:

- `target(...) A && B` in a trigger: `&&` splits the line, the targeted half became a
  must-MayAbility, and MultiAbility called its `resolve()`, a no-op. The target was never asked
  for (also Mogg Bombers, Molecular Modifier, Kalastria Highborn, Sludge Strider). MultiAbility
  now adds such a part to the game, resolving at once and in line order.
- A target prompt opened while an effect resolves was refused when the effect's controller was
  not the player acting (an attack trigger resolving in the declare-blockers step).
- Not an engine fault, but it cost two batches: a bare `target(...)` in a transforms newability
  or an attack trigger opens a one-option menu first. Tests must answer it (`choice 0`, or the
  harness's forced-menu helper) before clicking the target.

## 2. Changing or reselecting targets

| Card | Needs |
|---|---|
| Reroute | change the target of target activated ability |
| Mizzium Meddler | change a target of target spell or ability to this creature |
| Speedball, New Warrior | when targeted by a spell, may choose new targets for it |
| Portal Mage | reselect which player/permanent an attacking creature attacks |

## 3. Copying a spell with new targets

| Card | Needs |
|---|---|
| Photon Blast Barrage | on cast, copy it X times, new targets each |
| Chain of Plasma | the damaged player may discard to copy it with a new target |
| Ancestral Communion | copy on cast if you control your commander |

## 4. "Any player may activate / pay / discard" - FIXED 2026-12-09

Rhystic Tutor, Phantasmagorian, Oona's Prowler and Land's Edge are written. The causes were:

- No way to let a non-controller activate an ability. `{cost}:effect anyplayer` now does, and the
  cost's `my...` zones are read from the activator's side, so `{D(*|myhand)}` is their discard.
- `ability$!...!$` did not nest: the first `!$` closed the outer body, and an `ability$!` inside a
  `pay[[..]]` branch was lifted out of the line, leaving the branch empty. The paid ability then
  parsed a branch to NULL and crashed. Bodies now close by depth, a pay branch keeps its own
  `ability$!`, and a branch that fails to parse no longer crashes.
- Not an engine fault: a "when you cast" trigger is `autostack=if casted(this) then ...`, and a
  harness test gives the opponent priority with `no` (the caster passes) then `yes`.

## 5. Costs the engine cannot express

| Card | Needs |
|---|---|
| Retribution of the Ancients | remove X +1/+1 counters from among several creatures |
| Jötun Grunt | cumulative upkeep paid by putting two cards from a single graveyard on the bottom |
| Fervent Champion | equip abilities that target this cost {3} less (the attack trigger is easy) |
| Silver Scrutiny | flash only if X is 3 or less (X is not known when the flash choice is made) |

## 6. Missing filters or values

| Card | Needs |
|---|---|
| Wild Pair | a creature whose total power + toughness equals the entering one's |
| Vulpine Harvester | total power of the attacking Phyrexians |
| Tsabo's Web | lands that have a non-mana activated ability |
| Bronze Bombshell | controller is not the owner |
| Aven Courier | "a counter of that kind": the counter type chosen from another permanent |
| Bazaar of Wonders | the spell just cast has the same name as a card in a graveyard or a permanent |

## 7. Missing triggers or combat rules

| Card | Needs |
|---|---|
| Agent Maria Hill | "becomes tapped to pay a teamwork cost" |
| Spitting Slug | pay once, otherwise every creature blocking or blocked by it gains first strike |

## 8. Zones and attachments

| Card | Needs |
|---|---|
| North Wind Avatar | a card from outside the game (sideboard-as-wish is the usual stand-in) |
| Glamer Spinners | move all Auras from one permanent to another with the same controller |
| Unfinished Business | return Auras/Equipment from the graveyard attached to a chosen creature |

## 9. Grants and rule changes

| Card | Needs |
|---|---|
| Songcrafter Mage | give a graveyard card harmonize until end of turn |
| The Blue Spirit | the first creature spell you cast each turn has flash (the draw half is easy) |
| Trade Secrets | an opponent-chosen repeat loop of draw two / draw up to four |

## Suggested order

1. **Group 2 and 3** (retarget and copy): seven cards, and both are common in newer sets.
