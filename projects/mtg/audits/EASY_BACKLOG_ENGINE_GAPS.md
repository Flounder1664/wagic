# Easy backlog: what is left, and the engine gap blocking each card

The worklist's "easy" bucket (66 cards from `wagic-tools/audits/worklist.tsv`) was worked
through on 2026-12-08/09 in six batches. 34 cards were written and shipped with proven
harness tests, then 3 more once group 1 was fixed 4 more once group 4 was, and 7 more once groups 2 and 3 were, and 6 more once group 6 was, and 3 more once group 8 was, and 2 more once group 9 was, and 2 more once group 7 was, and 4 more once group 5 was. The 1 left below were each looked at against the engine and existing card forms,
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

## 2. Changing or reselecting targets - FIXED 2026-12-09

Reroute, Mizzium Meddler, Speedball and Portal Mage are written.

- `redirectstack(activated)` changes the target of the nearest activated ability with a single
  target; the player picks the new one from what that ability may target (Reroute).
- `redirectstack(any:tothis)` / `redirectstack(ability:tothis)` change a target of a spell or
  ability to this card. With `target(*|stack)` in the line, the targeted spell is the one changed
  (Mizzium Meddler). Like Stifle, abilities are found as the nearest one on the stack, since an
  ability cannot be clicked as a target.
- `reselectattack` on a targeted attacking creature: the player picks the defending player or one
  of their planeswalkers (Portal Mage, with `if attackersonly then`).
- Speedball needed no engine change: "choose new targets" for a spell is the existing
  counter-and-recast form (Redirect, Swerve), aimed at the spell with `target(*|stack)`.

## 3. Copying a spell with new targets - FIXED 2026-12-09

Photon Blast Barrage, Chain of Plasma and Ancestral Communion are written, using the existing
`castcard(copied noevent named!:...:!)` copy, which asks for its own target.

- X is now set on a spell before it moves to the stack, so a "when you cast" ability sees it
  (Photon Blast Barrage's "copy it X times" made no copies).
- The harness takes `commander:<card>` in [INIT] to mark a battlefield card as a commander.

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

## 5. Costs the engine cannot express - FIXED 2026-12-10

- Fervent Champion: `abilitycostless(N,eqptarget)` - equip abilities its controller activates
  that target this card cost N less, with no one-mana floor. Before a target is picked, the best
  discount among legal targets lets the ability start; the chosen target's discount is paid.
  (Not `equiptarget`: any ability text containing "equip" is taken by the equip parser branch.)
- Retribution of the Ancients: `{camong(1/1,-N),filter}` - remove N counters from among the
  matching cards, one click per counter, a card clickable again while it has counters left. X is
  offered as ten abilities, X=1 to X=10; those you can't pay are not shown.
- Jötun Grunt: `{gypair(*|graveyard)}` - two cards from a single graveyard to the bottom of their
  owner's library; cumulative upkeep repeats it per age counter.
- Silver Scrutiny: `asflashmaxx=N` primitive key - castable as though it had flash if X is N or
  less; at instant speed the X menu stops at N.

## 6. Missing filters or values - FIXED 2026-12-09

All six written. New filters: `[casthand]` (cast from a hand), `[totalpt=N]` (power plus
toughness, also as the value `totalpt`), `[nonmanaability]`, `[notowned]`, `[nameingraveyard]`,
`[nameonbattlefield]`. `power:total:phyrexian{attacking}` takes braces for an inner filter, so it
can sit inside another filter's brackets. `addcounterkind` puts a counter of a kind found on
your permanents onto the target. A "counter that spell" trigger on a card moving to the stack
now works: it resolves before the Spell exists, so the card is marked and countered as it is
added (Bazaar of Wonders).

## 7. Missing triggers or combat rules - FIXED 2026-12-10

Agent Maria Hill: a `teamworkbonus=` line runs on a creature tapped to pay a teamwork cost (the
`crewN` part of a spell's `other=` cost). Teamwork is no longer treated as crewing: no "crewed"
mark and no `crewbonus=`. Spitting Slug: a `[combatsource]` filter (blocking, or blocked by, the
source) for the "otherwise" branch of its pay prompt.

## 8. Zones and attachments - FIXED 2026-12-09

All three written. `shiftauras` moves every Aura enchanting the target to another permanent with
the same controller (an Aura that can't enchant it stays), and rebuilds the Aura's effects that
were bound to the old permanent. Unfinished Business needed no engine change (`newtarget` from a
one-shot ability on the returned creature). North Wind Avatar wishes from the sideboard, and the
harness can now seed one (`sideboard:` in [INIT]/[ASSERT]).

## 9. Grants and rule changes - 2 of 3 FIXED 2026-12-10

Songcrafter Mage: `grantharmonize` gives the target card harmonize until end of turn at its mana
cost (MTGTempHarmonizeRule, with its own payment type GRANTEDHARMONIZE_COST). The Blue Spirit
needed no engine change: `this(variable{countmycrespell}<1) lord(...) asflash`, and a
`restriction{during battle}` on the draw trigger.

| Card | Needs |
|---|---|
| Trade Secrets | an opponent-chosen repeat loop of draw two / draw up to four |

## Suggested order

Groups 1 to 8 are fixed, and group 9 apart from Trade Secrets. Only Trade Secrets' opponent-
controlled repeat loop is left.
