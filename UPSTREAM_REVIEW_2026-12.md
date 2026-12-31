# Upstream review, December 2026

What came over from `WagicProject/wagic` (merged PRs #1176-#1198) into trunk `wagic-v146-windows`,
what was left out and why, and what the security read of each taken diff found.

John's brief: "don't merge everything, just things of value, also check for security issues in
anything that will be merged."

Method: every taken commit was cherry-picked with `-x` (so `git log --grep "cherry picked from"`
maps each one back), primitives were merged per `[card]` block keyed on `name=` (the fork's lines
kept where the fork had rewritten a card, upstream's taken where it had not), CRLF kept.

## Taken

| PR | What | Commits | Notes |
|---|---|---|---|
| #1197 | Rules mistakes, with tests (rrmaura/fix-rules) | 205 of 206 | The main body: about 200 rules fixes and some 400 new rule tests. Where the fork already had its own version of a mechanism, the fork's was kept and upstream's mapped onto it (list below). |
| #1198 | Corrections to about 4,440 cards | 4 of 5 | `ab93e51f6` is a merge of upstream master into the PR branch; not needed. |
| #1194 | Crashes and freezes in duels | 16 of 16 | |
| #1191 | Crashes and freezes outside of duels | 8 of 8 | |
| #1195 | Faster loading and duels, less memory | 4 of 4 | |
| #1190 | Spells with X: targets asked twice, X paid twice | 2 of 2 | |
| #1189 | Card names that matched no card | 2 of 2 | |
| #1185 | [[Krosan Verge]]: close the Plains search ability | 1 of 1 | |
| #1184 | Faster card loading at startup | 1 of 2 | `e51804187` (PSP clock to 333MHz) left out: PSP only. |
| #1183 | Startup: avoid unneeded file opens | 1 of 1 | |
| #1182 | Offer a rematch when a game is over | 1 of 1 | Verified in a real duel by John 2026-12-28 (scenarios cannot show it: they skip the end-of-game menu). |
| #1192 | PSP display (cross-platform parts only) | 3 of 8 | `e6653ad79` picture loader polls every 20 ms, `c6e3dbf14` text cards stop showing their debug id, `e389bdd55` desktop waits for the picture thread at exit. The rest is PSP-only or below. |

### Where the fork's own version was kept

- **Damage that can't be prevented** (#1197 `e7ac9d2ea`): the fork already had `noprevention` /
  `nopreventionall` (Malignus, Leyline of Punishment, emblems). Upstream's `surehit`, `surecombat`,
  `unshielded`, `noshields` and `shieldsdown` came too, numbered after the fork's keywords
  (260-263). Both sets are checked in one place, `Damage::canBePrevented()`.
- **Player targeted events** (#1197 `06a2c5573`): the fork's `WEventPlayerTargeted` was kept and
  upstream's `WEventTargetPlayer` left out. Upstream's spell-target cast branch was taken.
- **A spell with no target acting on itself** (#1197 `27ac68463`): the fork's
  `lineUsesSpellTarget` already covers this. Upstream's `needsTheTargetOfTheSpell` was left out.
- **"Up to" with none chosen** (#1197 `a7918ed7a`, `b2382df3e`): the fork's confirm menu
  (`AACastWithNoTargets`) was kept, and upstream's ability path, `canBeNone` and `targetListIsSet`
  parts were added. Hand-played scenario queued for an ability with "up to".
- **Card click** (#1197 `1d339c924`): only the `besidePayment` redirect was taken, not upstream's
  redirect of a card click to the action layer's target prompt, which broke fork flows.
- **Emblems** (#1197 `4074f80d6`): the fork's `onRulesCard` design was kept.
- **Ward**: all `_WARDn_` macros were moved to upstream's `beforecost` form, and so were the fork's
  own `_WARD5_`, `_WARD6_`, `_WARDLIFE_`, `_WARDMANALIFE_`, `_WARDDISCARD_` and
  `_WARDDISCARDRANDOM_`, so all ward works one way.
- **New `else if` branches** in the big parser chains were folded into helpers or existing
  branches (`setHasAttacked` in TargetChooser, `plandsplayed` in WParsedInt) to stay under
  MSVC's C1061 nesting limit.
- **London mulligan tests** (`generic/london_mulligan1/2.txt`, from #1198) are not registered:
  they go with #1181.
- Upstream's second `TargetChooser::differentNames` member merged into the fork's identical one.
- **Test seeds**: the fork's harness already re-seeds `srand` per seeded test (`resetSeed`).
  Upstream's `RandomGenerator::setOwnSeed` call in the harness was left out because it changed
  every seeded fork test's flips and rolls. Upstream's three coin tests got the seed that gives
  them the same flip under `srand`.
- **Cards where the fork's version was kept over #1197/#1198**: [[Tandem Tactics]] (the fork's
  "up to two" form, which works with the no-targets confirm), [[Winter Sky]] (upstream's two
  `@coinflipped` triggers dealt no damage here), [[Charm Peddler]], [[Malicious Advice]].
- **Cards where upstream's version replaced the fork's**: [[Grip of Phyresis]] (upstream's
  `livingweapontoken`; the fork's chain now let the 0/0 Germ die first), [[Grond, the
  Gatebreaker]] (upstream adds "as long as it's your turn", the fork keeps its `crew3` line),
  [[Questing Beast]] (upstream's `surecombat` replaces `noprevention`).
- **Renames that follow upstream**: the fork's `<1upto:` became upstream's `<oneto:` in 15 cards.
  [[Danitha, Spear of Agony]] and [[Danitha, Sword of Hope]] ("whenever you cast a spell that
  targets") now say `from(*|mycastingzone)`, which hears the spell on the stack; a copy is not
  cast, so it no longer counts ([[Fin Fang Foom]]). Upstream's `<totalmana:`/`<totalpower:` parser
  was narrowed so it no longer swallows the fork's `<totalmv:`. The fork's "end the discount" +N blocks in [[Monk Class]],
  [[Highspire Bell-Ringer]], [[Uthros Psionicist]], [[Alisaie Leveilleur]] and [[Raging Battle
  Mouse]] went, because upstream's cost changer now undoes its discount itself.
- **#1198 moves the targets of about 35 spells** from the time they are cast to the time they
  resolve. Only [[Tandem Tactics]] was put back (above); the rest follow upstream.

### Fixes made on the fork side so upstream's changes work here

- **Changing the target of an ability on the stack** ([[Reroute]], [[Mizzium Meddler]]):
  upstream's `StackAbility` now keeps its own target list and puts it back as it resolves, which
  undid the fork's retargeting. `ActionStack::targetsOf` / `keepTargets` keep both in step.
- **Hyphenated names** ([[The Astonishing Ant-Man]]): upstream's `Subtypes::find` now capitalises
  after each `-` (for Assembly-Worker); the fork's `Subtypes::isNamed` was taught the same rule.
- **Harness**: the forced-trigger menu is not opened while a cost is being paid (crafting with
  [[Jadeheart Attendant]] and the like).
- About 15 fork tests were adapted to upstream's flow: the one-question ward (`choice 1`
  declines), X asked before the way to pay ([[Wildfire Awakener]]), Harald's chapter I "may",
  the [[Necrologia]] end-of-turn restriction (with a new negative twin), emblems now in the
  command zone in upstream's tests, and [[Compass Gnome]] waiting one update for the card to go
  on top.

### Upstream tests not run in the fork

Kept in `_tests.txt` but commented out, each with its reason:

- `rules_annihilator_while_paying`: relies on the annihilator question staying open while the
  player acts; the fork's harness answers a forced trigger.
- `engine2_goad_again`, `engine2_convoke_x_targets`, `engine2_surveil_without_source`: their
  clicks follow upstream's menus and turn flow (for example X asked after the way to pay) and fail
  in the fork. The fixes they cover came over, but these tests do not show whether they work here.
  Follow-up: rewrite them for the fork's flow, or check by hand.
- `engine2_whose_library` runs, with its assertion narrowed: in the harness the fork leaves the
  other revealed cards in the reveal zone at that point (trunk did the same before the merge).

## Skipped

| PR | What | Why |
|---|---|---|
| #1181 | London mulligan | The fork has its own CR 103 opening step (mulligans, Leylines, reveals before turn 0); upstream's would be a second implementation. |
| #1196 | Translations | Not used by this fork; large text churn. |
| #1192 (rest) | PSP colours, stray lines, text cards | PSP only. The cross-platform text-card picture commits (`450a331bd`, `23d576817`) conflict with the fork's face-down CardGui work and are cosmetic. |
| #1193 | Saves survive a power cut / full card | Not taken now: recommended as a follow-up (see below). |
| #1186 | Story rewards text | Story mode text; not used. |
| #1187 | Unlock screen banner overlap | Story-mode cosmetics. |
| #1176, #1178, #1179, #1188 | AI deck updates (decks 81-130) | Deck content, not engine value; the fork's decks are managed by its own tooling. |
| #1197 `199014042` | "Its controller" for every kind of `who` | Widens a condition the fork keeps to the [[Torment of Venom]] case, with no test. |
| #1151 | Windows 10 support fix | Build config the fork does not use, and it commits prebuilt binaries (see security). |

## Security review

Every taken diff was read for: process spawning, network, file-system writes outside the user
folder, environment reads, unbounded buffers, format strings, raw pointer arithmetic on input,
and, in card data and tests, URLs, paths, executables and credentials.

- **No suspicious content in any taken PR.** No process, network, or new file-write code, no
  binaries, no URLs or paths in card data or tests, no credentials.
- **#1197 `60cfd10c4` fixes a heap overflow (taken).** A target list with more than ten types or
  zones wrote past fixed arrays (`int types[10]`, `int zones[10]`). Types and zones are now
  vectors, and the parser stops at 30 zones before a word that adds at most 10 (`int zones[40]`).
  Checked against the fork's zone words: the most any one adds is 10, so 39 is the highest index.
  Shipped card data never hit this, but a crafted primitive or deck could have.
- **#1197 `RandomGenerator`**: a seeded LCG for replayable duels. Game randomness only; it is
  not used for anything security-related.
- **#1151 (skipped)** commits prebuilt binaries to the repository. Unreviewable as source, so it
  was not taken whatever its merits.
- **#1193 (skipped)**: atomic saves (write to a temp file, then rename). It touches save-file paths
  but looked sound; worth taking on its own later, after testing on Windows and Android.

## Verification

- WSL harness, full suite: **1 failed out of 5274**: `generic/promo_gifts_given_ai_picks_two`
  ([[Gifts Given]], the AI's pick of two). It fails the same way on trunk before the merge
  (checked at `de3992b2e`), so it is not from this merge; left as a follow-up. Three tests end with
  "NO RESULT" (`exquisite_blood_i953`, `fic2_tataru_their_draw`, `tmc14_raph_self`), as they did
  before.
- `wagic-tools/lint_primitives.py --repo .`: nothing new (2 known, baselined: Bold Plagiarist's
  `FirstStrike`/`DoubleStrike` counter names).
- Hand-played checks queued: the rematch offer (#1182), and an ability with "up to" where none
  is chosen.
- The harness does not check rendering or input. #1191, #1192 and #1195 change loading, pictures
  and memory, so the Windows build was launched before deploy (see `BUILD_LOG.md`).

### Follow-ups

- [[Gifts Given]]'s AI pick (`promo_gifts_given_ai_picks_two`), broken on trunk before this merge.
- The three commented-out upstream tests above: rewrite them for the fork's flow, or check the
  fixes by hand.
- #1193 (atomic saves) on its own, after testing on Windows and Android.
- Unseeded tests share the global `rand()` across the harness's worker threads, so a test that
  shuffles or picks at random can depend on which tests run beside it ([[Compass Gnome]] and
  [[Cytoplast Manipulator]] showed it while the merge was in progress). Upstream's
  `setOwnSeed` gives each game its own generator; using it for every test would need the fork's
  seeded tests re-seeded.

# Second batch: #1199 to #1213 (merged upstream 2026-12-30)

The same contributor sent 15 pull requests as one chain: each contains all the ones before
it. Upstream merged them in order on 2026-12-30. Each one adds a single commit.

## Taken

| PR | Upstream commit | What it does | Fork side |
|---|---|---|---|
| #1200 Automatic mana payment | `7b4b9b374` | When you play a card or activate an ability, the lands it needs are tapped for you, keeping lands that can pay for the rest of your hand. Option "Tap Lands By Hand" turns it off. 13 tests. | The fork's `canAffordCast` (tagged mana, target discounts, harmonize) falls back on `AutoMana::canPay`, but only when automatic payment is on and no tagged mana is in the pool. Lands are tapped for the reduced cost (activation reductions, harmonize). |
| #1201 Stronger computer player | `2ff0d8aa3` | The AI works out attacks and blocks, picks the best target for removal and Auras, chooses which land to play, can hold spells for the opponent's turn and follows `plan(...)` deck hints. Five AI decks swap out cards the fork does not support either. | The fork's FORCEABILITY rule stays ahead of the new play condition, and airbent cards in exile keep their {2} cost. `(std::max)` for MSVC. |

#1199 (pieces lost in upstream's merge) is already on trunk. Its cycling and X fixes and its 28
test lines came with the first batch. Its font and language-file parts repair #1196, which the
fork did not take.

## Not taken yet: John's call

#1202 to #1213 are one chain built on #1202's new look: a new font, dark panels with gold
writing, picture buttons and round card corners. #1204 and #1205 cannot be taken without
most of #1202. Together they are about 38,000 lines in 300 files, and most of it reshapes the
menus and adds game modes:

| PR | What it does | Notes for the fork |
|---|---|---|
| #1202 Clearer font and menus | New font (option: Original / Even / Clear), one look for all menus, typing to search long filter lists, pictures loaded in slices, menu sounds | Changes how every menu looks on Windows. Font under SIL OFL, sounds CC0 (Kenney). |
| #1203 Cross chooses, Circle goes back | Swaps the PSP buttons | PSP only. No value here. |
| #1204 Damage on one screen | Divide combat damage on one screen; damage numbers and flashes; sounds | Useful in play. Sounds CC0. |
| #1205 Responding to spells | The respond-or-pass prompt shows the card and the stack; pass the whole turn; asked before the opponent attacks; the AI waits for your mulligan | Useful, but it touches the response prompt and the opening hand, where the fork has its own work. |
| #1206 Deck editor | Delete decks, import and export plain lists, deck boxes | Import and export would be handy. |
| #1207 Opening booster packs | Animated pack opening, foils | Cosmetic. |
| #1208 Binders, foils and trophies | Collection as binders on a shelf; replaces "Exit" in the main menu and the trophy room | Changes the main menu. |
| #1209 New main menu and Play screen | One Play screen for all duel kinds; removes the version line and the scroller | Changes the main menu. |
| #1210 Challenges and unlocks | Three challenges replace the task board; locked opponents and sets; Urza AI; hidden jokes (`Surprises.h`) | Changes progression. |
| #1211 Draft against the computer | Booster draft with seven AI players | A new mode. |
| #1212 Play, trade and draft with a friend | PSP ad hoc Wi-Fi play | PSP only, and it changes `GameObserver`, `ActionStack` and `AllAbilities` for lockstep play. No value here. |
| #1213 Tutorial and starter decks | Six teaching duels, a first-deck choice, tips | For new players. |

## Security review

The combined diff (`96e2ebb2c..1e2988124`) was read for process launching, network access, file
deletion, unchecked copies and binary content:

- **No process launching, no shell, no URL fetching.** The only network code is #1212's PSP ad
  hoc transport (`AdhocTransport.cpp`, compiled only `#ifdef PSP`). It talks to nearby PSPs and
  to no server.
- **File deletion** is limited to the game's own files: `Draft::remove` deletes a saved draft,
  and the deck code renumbers `deck%i.txt` files in the profile folder.
- **Binary parsing**: `CoverArt::readCopy` checks the size, magic number, dimensions and a
  checksum before it copies anything.
- **`sprintf` with translated format strings** appears in #1206 to #1211 (money, page and binder
  counts). The format strings come from the game's own language files, so this is not an
  outside input. On Windows, a translation longer than its buffer would abort. Worth a look if
  that chain is taken.
- **Binaries**: 83 images and 23 sounds in #1202 to #1213, all stated as CC0 or drawn by script.
  The font is SIL OFL with its licence included. #1208 deliberately leaves out set symbols.
- #1200 and #1201 contain logic only: no file, network or timing code. The AI's per-decision
  limit counts fights, not time, so its results are deterministic.

No security findings in what was taken.

## Verification

- WSL full suite with #1200 and #1201: 2 failures out of 5354, both known before this batch:
  `promo_gifts_given_ai_picks_two` also fails on trunk before the first batch, and
  `lci_compass_gnome_on_top` passes alone (the shared `rand()` follow-up above). The first run
  showed 37 more failures, all tagged-mana tests; the fix is in `411cf7dbd`.
- The 13 automatic-mana tests pass.
- Windows: `Wagic.exe` and `Wagic-testsuite.exe` built from `347724485` with 0 errors. The new
  `Wagic.exe` ran 30 seconds from a side copy on G: with the live data: window up, responding,
  no crash log.
- Not shipped: the five AI deck edits in #1201 (`ai/baka/deck55, 138, 151, 155, 160`), because
  `ship_card_data.py` ships only `sets/` and `rules/`; `deck161` from the first batch waits too.
