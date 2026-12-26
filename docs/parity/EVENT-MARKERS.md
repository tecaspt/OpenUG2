# Race start markers

Static inspection of `speed2.nocd12.exe`, base `0x400000` (file offset = address minus base). Asset offsets are file offsets. No runtime verification.

## 1. What appears, and who creates it

- Ordinary race spots have **both a camera-facing mode icon and a flat ring**
  as particles; this path does not create shop-style beam meshes.
- Initializer `0x605680` hashes the effect-family names in `0x802300..0x80238f`
  and collects their templates through `0x48b8b0` (definition family at +`0x10`).
- Updater `0x605780` walks career street-event descriptors with `0x500ee0`;
  `0x500de0`/`0x5002e0` classify them. Race +`0x0d` = 1 overrides the mode
  with SUV; category +`0x34` = 2 selects URL; otherwise +`0x0f` selects mode.
- `0x605bd3..0x605c0d` places each selected family through `0x6054b0`.
  It clones templates (`0x48b830`), applies identity orientation and locator translation,
  and enables/registers them (`0x6055af..0x60560e`, `0x48bc50`). Emitter/draw: `0x491e50`/`0x48bdf0`.
- `GLOBAL/GLOBALB.BUN` supplies definitions (`0x35021`) and templates (`0x35020`):

| Family (table entry) | Icon / ring definition offsets | Icon texture |
|---|---|---|
| Circuit (`0x802300`) | `0x7438c0` / `0x743ae0` | `MODE_ICON_CIRCUIT` |
| Drag (`0x80230c`) | `0x743d00` / `0x743f20` | `MODE_ICON_DRAG` |
| Street X (`0x802318`) | `0x745680` / `0x7458a0` | `MODE_ICON_STREET_CROSS` |
| Drift (`0x802324`) | `0x744140` / `0x744360` | `MODE_ICON_DRIFT` |
| Sprint (`0x802330`) | `0x745240` / `0x745460` | `MODE_ICON_SPRINT` |
| URL (`0x80233c`) | `0x745ac0` / `0x745ce0` | `MODE_ICON_U_RACING_LEAGUE` |

- Rings use `XE_RINGWAVEA`; colours vary by family. Ordinary icons/rings emit
  twice a second, live 1/2.5 seconds, and use authored size/alpha curves.
- SUV (`0x802360`): icon/ring/smoke at `0x744580`, `0x7447a0`, `0x7449c0`,
  `MODE_ICON_SUV`, larger curves, three rings/s. Showcase (`0x802348`) also has three parts (`0x744be0..0x745020`).

## 2. Hidden races and discovery

- Eligible hidden races get the **same type-selected effects before discovery**.
  `0x52809e..0x528186` adds current-stage hidden rows to the active race list,
  skipping completed records (+6 = 1), duplicates and entries beyond the stage's
  hidden-slot limit (+`0x41`, checked at `0x528074..0x528098`).
- `0x53351e..0x533577` builds street descriptors from that list and each race's
  locator hash (+`0x28`). Neither the effect classification nor placement checks
  hidden/discovered state. Hidden is a map exclusion, not an effect variant:
  `0x532c25..0x532c59` rejects race +`0x7f` unconditionally.
- There is discovery bookkeeping: an eight-byte per-event record, keyed by race
  +8, in career +`0x7b00`; its +4 byte is set to 1 by `0x512fb4..0x512fe5`.
  Locator entry (`0x5eb16b..0x5eb1ec`) reaches `0x532b10` after availability
  (`0x532a50`), then `0x512f70` records the visit. It neither reveals the hidden
  map icon nor gates street effects. Save/load copy the table at
  `0x5145e6..0x5145f1` / `0x5292e7..0x5292f2`.
- Entry queues the usual mode-specific engage cue (`0x4ca045..0x4ca05c`,
  `0x4abf70`); no separate hidden-race discovery message is established here.
  First-visit callback `0x4eccf0` reaches `0x4ec8c0`, whose map-icon addition
  calls the hidden-rejecting filter (`0x4ec8d9..0x4ec8e6`).

## 3. Distance, position and height

- Selection is **strictly below 200 m in XY**, retaining only the nearest
  descriptor **per family** (`0x5f0c90..0x5f0cf6`, float `0x7a5734` = 200).
  Reference position: first active vehicle +`0x60` (`0x6057c5..0x6057e2`),
  [inferred] the player's car in single-player free roam, not the camera.
- A separate emitter test requires a camera within 300 m in 3D: definition
  +`0x80`, read at `0x491e8f`, distance/test `0x491eab..0x491ee2`.
  All listed parts store 300; the 200 m selector is common to the types.
- Position comes from locator +4/+8/+`0x14` (`0x605bd9..0x605bfb`). Zero height
  triggers a ground query (`0x605537..0x605594`, `0x5e7e70`); failure skips it.
  Nonzero locator height is retained; template preview translations are replaced.
- Definitions +`0x60` put icons about **3.0083 m above that base**, with a small
  random box; rings start about **0.0484 m above it**. Heights match across modes,
  including SUV/showcase. Ordinary rings rise initially at 0.4 m/s (+`0x44`).
- Particle-option test `0x492b83..0x492b95` preserves these icons/rings
  (+`0x21` = 1); SUV/showcase smoke has that byte clear.

## 4. Current implementation

- In career free roam, `cr_available` races, including hidden ones, are selected strictly within 200 m XY of the car, with the nearest race per family retained. SUV takes precedence over URL category, followed by race kind.
- `src/event_markers.h` reads event definitions and templates from the user's GLOBALB at runtime; `src/event_marker_draw.h` uses the shop particle emitter and renderer. Locator positions use a named marker or zone centre, with a ground query when no height is recorded. Missing icon or ring data or textures fall back to the orange sign.
- `make event-markers-test` checks family precedence, nearest selection and the distance boundary; `make shop-markers-test` also checks event definitions and templates when game data is available. The port's `cr_available` has no hidden-slot cap.
- Port event flags (`src/career.h:22`) record won/paid, without the locator-visit byte. Its hidden map exclusion agrees with `0x532c25`; discovery need not reveal hidden map icons.
