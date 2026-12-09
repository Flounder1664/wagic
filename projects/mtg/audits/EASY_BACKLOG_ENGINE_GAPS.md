# Easy backlog: what is left, and the engine gap blocking each card

The worklist's "easy" bucket (66 cards from `wagic-tools/audits/worklist.tsv`) was worked
through on 2026-12-08/09 in six batches. 34 cards were written and shipped with proven
harness tests. The 32 below were each looked at against the engine and existing card forms,
and every one is blocked by a missing engine capability. The list is grouped by gap, so one
engine change can unblock a group.

Fixed during the run (no longer gaps):

- `<diffnames>` target prefix: no two chosen cards share a name (Three Dreams, Begin the Invasion).
- An activated ability targeting a **player** now sends the "targeted" event, as a card target
  always did (Loki, God of Mischief).

## 1. A target chosen while the ability resolves ("when you do", second dependent target)

The prompt for a target that is picked mid-resolution (inside a transforms newability, or an
`ability$` chained after a target) never appears or never accepts clicks.

| Card | Needs |
|---|---|
| Spawnbroker | second target limited by the first target's power, then exchange control |
| Grim Reaper, Lethal Legionnaire | "you may pay {3}{B}. When you do, return target creature card ..." |
| Loamcrafter Faun | "discard one or more lands. When you do, return up to that many target ..." |
| Vengeful Villagers | written, but its attack-trigger target could not be harness-tested |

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

## 4. "Any player may activate / pay / discard"

| Card | Needs |
|---|---|
| Oona's Prowler | opponent activates: discard a card, it gets -2/-0 |
| Land's Edge | any player discards; damage if it was a land |
| Phantasmagorian | on cast, any player may discard three to counter it |
| Rhystic Tutor | unless any player pays {2}; also a nested `ability$` inside `pay[[..]]` parses to NULL and crashes `GenericPaidAbility::resolve` |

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

1. **Group 1** (a target chosen while resolving): three cards plus a harness check, and the same
   fault probably sits under other cards that silently pick nothing.
2. **Group 4** ("any player may"): four cards, and Rhystic-style "unless any player pays" is a
   whole family of cards (Rhystic Study, Mystic Remora, Prosperity-era rhystic cards).
3. **Group 2 and 3** (retarget and copy): seven cards, and both are common in newer sets.
