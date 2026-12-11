# Career cover awards (UB-15)

PC retail 1.2 evidence uses `speed2.nocd12.exe` and `GLOBAL/GLOBALB.BUN`
with the hashes recorded in [Career payouts](CAREER-PAYOUTS.md). Executable
addresses below are virtual addresses from `objdump -d -Mintel`. Data
addresses are file offsets in the first career container.

## Magazine opportunities

The chunk dispatcher loads `0x34A16` at `0x512CDF–0x512CEE` and
`0x34A1B` at `0x512D38–0x512D4C`. The two tables link the cover to a
photo opportunity and its SMS.

| Table | Payload offset | Rows | Relevant fields |
|---|---:|---:|---|
| `0x34A16` | `0x75F988` | 30 × 64 | Hash `+0x20`, type `+0x24`, stage `+0x25`, base cash s16 `+0x26`, setup key `+0x28`, kind `+0x34`, required flag `+0x35`, rating `+0x3C` |
| `0x34A1B` | `0x76172C` | 28 × 24 | Event and locator string offsets `+0x00/+0x02`, stage s16 `+0x04`, trigger selector `+0x06`, win threshold `+0x07`, SMS hash `+0x08`, award hash `+0x0C`, timer `+0x10`, opportunity kind `+0x14` |

On a race win, `0x54147E` marks the event complete and `0x541502–0x54150A`
inserts the event into its stage. `0x513396–0x5133C4` keeps up to 35
distinct non-SUV World Event hashes. Sponsor and URL results use separate
lists. `0x541528` then calls `0x533B40`, which compares the active stage and
its exact World Event count with selector-zero rows at
`0x533B79–0x533B9F`. `0x5338C7–0x53395F` resolves the SMS and award
hashes and queues the invitation. `0x533BB7–0x533BC9` queues the
award's opportunity. `0x527E41–0x527E9F` also walks those opportunities
for the active stage during career event setup.

All 20 magazine rows join a kind-4 opportunity through the award hash.
The SMS follows that opportunity's hash, including Stage 2's SHOW_1
(Turbo, fourth win) and SHOW_2 (Sports Compact Car, eighth win).
The numeric trigger corrects the two swapped Stage 3 and Stage 5
conditions in the English copy.

| Stage | Distinct non-SUV World Event wins in that stage |
|---:|---|
| 2 | 4, 8 |
| 3 | 2, 6, 11, 18 |
| 4 | 3, 7, 11, 16, 20, 27 |
| 5 | 4, 9, 16, 20, 25, 28, 32, 34 |

Accepting a magazine invitation at `0x498FAC` calls `0x541120` and
`0x533BE0`. That handler starts the timed activity and resolves the
row's award hash at `0x533C78–0x533CC9`. The award and opportunity
remain separate records until the photo is completed.

## DVD opportunities

The career transition at `0x60A78C` calls `0x5412D0`, which invokes the
DVD opportunity scan at `0x541309`. The scan fetches the active car's
floating-point visual rating through `0x528410`, filters award types 2
and 4 to the current stage at `0x533210–0x533229`, and compares the
rating against the award's `+0x3C` threshold at `0x533252–0x53325E`.
Equality qualifies. Newly qualifying rows queue an SMS through
`0x5299B0`, which matches trigger 14 and the star number at
`0x5299DB–0x5299E8`. The scan sets the opportunity byte `+0x04` to 2
when eligible and clears it when below threshold. The completion byte
is separate.

There are ten DVD covers. Stage 2 offers 1 star, Stage 3 offers 2–3,
Stage 4 offers 4–6, and Stage 5 offers 7–10. All ten rows have
`+0x35 = 1`. The retail stage-completion check at `0x532C74–0x532C93`
checks the stage final event and calls `0x513490`, which tests every
current-stage row with that flag for completion. At `0x500BB6–0x500BBF`
completion means record byte `+0x06 = 1`.

## Visual points and stars

- `0x528410–0x528477` assembles the current career car and calls
  `0x5234C0`. The latter sums installed parts in slots 0 through 169.
  It skips rear wheel slot 30 and vinyl colour slots 78–92. When
  widebody slot 6 has a nonzero level it also skips front bumper,
  rear bumper and skirt slots 1, 2 and 11 (`0x5234EB–0x523559`).
  The retail slot-name table is at `0x802DEC`, with eight-byte entries.
- `0x5142E0–0x514337` extracts the level from part byte `+0x05 >> 5`.
  Level zero earns zero. `0x501860–0x5018BE` uses that level and
  the category from `0x501D70`. Normal categories come from the slot
  table initialized by `0x501920` at `0x837D30`. Levels 1–3 read
  signed points at offsets `+0x04`, `+0x10`, and `+0x1C` in
  the category's 40-byte row. Chunk `0x34A1C` supplies all 86 rows,
  starting at file offset `0x7619D4` (`0x512D66–0x512D7A`).
  A score of −1 becomes zero. The level-4 jump table at `0x5018C4`
  gives 400 points to categories 11, 12, 13, 34, 74 and 75, 1000 to
  category 22, 100 to category 62, and zero to the other categories.
- `0x501D8E–0x501E88` chooses vinyl categories from the low five
  bits of part byte `+0x05` for vinyl slots 64–67. The category
  mapping for variants 0–27 is 41–54, then 56, 57, 58, 59, 65, 66,
  67, 60, 61, 64, 62, 55, 63, 68. `0x501E89–0x501F15` handles
  carbon overrides and the split hood. Base paint slot 63 uses
  the group attribute at `0x501F1F–0x50201B`; METAL, GLOSS,
  PEARL, MUFFLER, RIM and HOSE map to 38, 40, 37, 78, 77 and 40.
  `0x514309–0x514333` zeroes the car-type stock base paint key
  (`+0x84C`). The points loop reads installed part records, with
  zero contribution from performance packages.
- The star/point pairs at `0x7FA238` are (0, 0) through (10, 5000),
  spaced 500 points apart. `0x523591–0x5235DD` interpolates
  linearly and `0x5235E6–0x5235E9` caps at ten. Thus retail
  qualification is equivalent to at least 500 points per required
  star. Cash uses the fractional result.

## Visual part catalogue gaps

Retail distinguishes the installed slot from the parts database type.
The 170-entry table at `0x802960`, read at `0x60FEE4` and
`0x61B996`, maps the slot to byte `+0x04` of the 14-byte `0x34604`
part record. The part records begin at file offset `0x70C54C`. Their
display-name indices at `+0x08` address the `0x34606` pool at
`0x6E0AE8` in four-byte units. The second mapping, initialized at
`0x501920–0x501D6D`, selects a row in the points table at file offset
`0x7619D4 + 40 × (category − 1)`.

Values below are visual points per installed slot. Divide by 500 for
stars. Level zero earns zero, and a dash represents a retail `−1`
entry converted to zero. Level 4 is shown where relevant.

| Missing selection or score | Installed slot(s) | Part type | Category | L1 / L2 / L3 / L4 points |
|---|---:|---:|---:|---:|
| Side mirrors | 3, 4 | 3, 4 | 19 | 40 / 80 / 120 / 0 |
| Widebody kits | 6 | 6 | 22 | — / — / — / 1000 |
| Dedicated spinner slot | 31 | 29 | 33 | — / 200 / 250 / 0 |
| Spinner rims in the front wheel slot | 29 | 28, group SPINNER | 33 | — / 200 / 250 / 0 |
| Wing mirrors | 32 | 30 | 19 | 40 / 80 / 120 / 0 |
| Carbon wing mirrors | 32 | 30, carbon attribute | 69 | 75 / 150 / 300 / 0 |
| Trunk audio components | 35–46 | 61, 62, 63 | 31 | 40 / 50 / 60 / 0 |
| Spoiler paint | 69 | 48 | 80 | 10 / 10 / 10 / 0 |
| Trunk audio paint | 72 | 48 | 82 | — / — / 10 / 0 |
| Spinner paint | 74 | 48 | 81 | — / 10 / 10 / 0 |
| Roof scoop paint | 75 | 48 | 83 | 10 / 10 / 10 / 0 |
| Mirror paint | 76 | 48 | 84 | 10 / 10 / 10 / 0 |
| Body kit carbon treatment | 93 | 51 | 85 | — / — / 1000 / 0 |
| Trunk carbon treatment | 96 | 51 | 86 | — / — / 300 / 0 |
| Decal graphics | 97–152 | 52 | 76 | 5 / 5 / 5 / 0 |
| Window tint | 153 | 53 | 32 | 20 / 40 / 100 / 0 |
| Underbody neon | 154 | 54 | 25 | 50 / 70 / 100 / 0 |
| Engine neon | 155 | 54 | 26 | 50 / 100 / 200 / 0 |
| Cabin neon and frame | 156, 158 | 54, 55 | 27 | 10 / 20 / 40 / 0 |
| Trunk neon | 157 | 54 | 28 | 50 / 100 / 200 / 0 |
| Headlight bulbs | 159 | 56 | 24 | 20 / 40 / 60 / 0 |
| Door styles | 160 | 57 | 35 | — / — / 300 / 0 |
| Hydraulics | 161 | 58 | 36 | 100 / 200 / 300 / 0 |
| Nitrous purge | 162 | 59 | 29 | 50 / 100 / 200 / 0 |
| Custom gauges and backing, needle and character colours | 163–166 | 64, 65 | 23 | 100 / 100 / 100 / 0 |

- The parts table has no types 3, 4 or 29. Spinner rims do have type-28
  rows. `SPINNER_STYLE01_15_23` at file offset `0x72ED5E` is level 2
  and has GROUP `0xC8D1A75E`. The branch at `0x501EDA–0x501EFA`
  gives those rims category 33. The carbon override for slot 32 comes
  from the byte table at `0x5020A4` and target `0x501EC5`.
- The audio component type varies by position. Slots 35–36 and 41–44
  take type 61 (level 1), slots 37–38 and 45–46 take type 62 (level 2),
  and slots 39–40 take type 63 (level 3). Representative rows are at
  file offsets `0x716F28`, `0x717016` and `0x71714A`.
  Slot 34 already scores the trunk layout at 75 / 150 / 300 points.
- The level-3 CARBON FIBRE row at file offset `0x734F88` supplies both
  carbon treatment slots. Decal mount slots 52–58 also map to category
  76, but their part rows are level zero. Gauge colours in type 65 are
  likewise level zero, so the retail gauge style earns the 100 points.
  Existing hood, spoiler and wheel categories already handle the
  level-4 unique values listed above. The split hood uses category 34,
  with 300 at level 3 and 400 at level 4.

## Photo completion, save state and viewing

- Accepting the magazine invitation starts the timer from opportunity
  `+0x10` at `0x533C78–0x533C80`. While activity state is 1,
  `0x5016A0–0x5016C9` decrements it by the frame delta and dispatches
  to `0x501600` at zero or below. The arrival path compares the
  event payload hash against the opportunity's award hash `+0x0C`
  at `0x514FDA–0x514FE5`.
  The transition sets activity state 2 and issues event `0x11` at
  `0x514FEA–0x515051`. In the front-end handler, event payload
  `0xB8A7C6CE` goes through `0x498FDB–0x499006`, which checks the
  photo context, resets the photo controller through `0x5010E0`, and
  calls the cover handler.
- For a DVD destination, `0x501150–0x501191` requires award status 2
  and an incomplete record. The destination branch at
  `0x532BB8–0x532BD3` passes the award to `0x5011C0`, which loads
  its time limit from `+0x30`. All DVD rows have zero there, so
  `0x5011D0–0x5011EF` leaves the timer disabled. Types 2 and 4
  reach the award handler through the separate presentation paths.
- Photo confirmation calls the award at `0x498EAA` or `0x4CE9F4`.
  `0x541930` dispatches it to `0x541210`. The payout is
  `base + trunc(stars * stage_multiplier + 0.005f)`, where stars
  are those of the active car at confirmation. `0x541221` reads
  signed base cash from award `+0x26` and `0x541254` reads the
  signed multiplier from active stage `+0x04`. The epsilon at
  `0x79BFC0` is added before the conversion at `0x75BED4`.
  Every magazine and DVD row pays $500 before the bonus. Stages
  2–5 each use a multiplier of 100, so the retail dataset pays
  $500 through $1500 per cover. `0x5410A0–0x5410C1`
  records its hash in one of six slots at stage state `+0xC4`.
  `0x533724–0x533728` marks the award's status and completion bytes.
- The career object holds the record count at `+0x7AFC` and the
  eight-byte hash-keyed records at `+0x7B00` (`0x512F10–0x512F5F`).
  The save writer copies the count and 0xC00-byte record block at
  `0x5145AB–0x5145F1`. The reader restores them at
  `0x5292AC–0x5292F2`. Stage records start at career `+0x72D8`,
  stride 0x104. Their six award slots serialize at `0x500FF1–0x500FFE`
  and reload at `0x514451–0x514461`.
- `0x498ECF` opens `UI_MagazineReward.fng` after photo confirmation.
  `0x4AFB0F` and `0x4AFB2F` open the magazine selector through
  `0x53DDB0` and `0x53DDF0`. The selected award row supplies the
  setup key at `0x53DE8E–0x53DE93`; the reader uses the
  `UI_MagazineView.fng` and `UI_MagazineBack.fng` packages.
  `0x6068DE` opens `UI_Status_Master.fng` from the in-world
  interaction dispatcher. The status family includes the DVD list.
  See [Career status screens](CAREER-STATUS.md#5-screens-where-they-live-and-what-they-show-data)
  for package and node details.

## Free-roam triggers and presentation dispatch

The string pool is at `GLOBALB.BUN:0x751490`. Opportunity fields
`+0x00` and `+0x02` resolve to the event name and the start trigger.
`0x533BFA–0x533C0E` hashes the second string and resolves it through
`0x4FFC50`. `0x533C5A–0x533C75` hashes the first string for the
activity record. The load at `0x533C7B` is an integer-to-float
conversion, so the timer on disk is an integer number of seconds.
Magazine destination lookup reaches `0x5150A5–0x5150BE`, which
resolves the award hash at `0x4FFF80` and passes award `+0x2C` to
the trigger lookup. `0x4FFFC0–0x4FFFE2` performs the reverse match.
DVDs use the same award destination field.

All 20 magazine starts and all 30 cover destinations resolve to
quadrilaterals in `TRACKS/ROUTESL4RA/PathsFreeRoam.bin`, chunk
`0x3414A`. These offsets point to the hash field inside each zone.

| Retail record | Start hash and offset | Destination hash and offset |
|---|---|---|
| Stage 2 SHOW_1, award `0xB0DEDBEF` at `GLOBALB.BUN:0x75F9C8` | `0x5D90B094` at `0x8E6C`, centre (226, 53) | `0x0E9EB8A9` at `0x98F8`, centre (−606, −766) |
| Stage 2 DVD_1, award `0x89540371` at `GLOBALB.BUN:0x75F988` | DVD destination is available after rating qualification | `0x0E9EB8AA` at `0x99C0`, centre (−301, −554) |

`0x498E28–0x498E63` selects magazine mode for types 1 and 3 and
DVD mode for types 2 and 4. `0x5011A0–0x5011B6` distinguishes
types 3 and 4. On the confirmation dispatch at `0x498E8A–0x498EFB`,
those types call the payout and open `UI_MagazineReward.fng`.
Types 1 and 2 go through `UI_ShowCase_Preview.fng` and reach the
other payout call at `0x4CE9F4`. The preview package lives in
`GLOBAL/InGameCommon.lzc:0x145780`. Its nodes `0x95AD0949–0x95AD094C`
are Control Car, Show Off, Cycle Cameras and Take Picture.

Event `0x11` constructs the controller at `0x5F21DB–0x5F2202`.
Its update at `0x44ED90–0x44EDD1` copies the active camera's field
at `+0x168` into the controller camera at `+0xC4` when
`0x828640` is zero, then passes the active camera state at `+0x190`
to `0x447280`. This trace identifies the camera handoff. The
interactive pose controls still need decoding. The preview transition
at `0x4CE9B9–0x4CE9C0` calls `0x501290` with flag 1, which starts
camera event `0x14` at `0x50129E–0x5012A2`. That event constructs
the mover at `0x5F229F–0x5F22CA`. Its initial three-float blocks are
(40.7, −1.42, 4.84) at `0x78722C` and (0.71, 0.15, 1.26) at
`0x7EC7A0`, read at `0x452585–0x4525C2`.
`0x44650E–0x4465C0` uses the first two values as angles and the third
as a scale. The FOV starts at 45 degrees from `0x787238`, converted
to angle units at `0x44EF71–0x44EF97`.

## OpenUG2 behavior and verification

Eligibility queues the invitation and leaves the earned masks and bank
unchanged. Enter Race at a magazine start zone begins the timed drive
and routes to its destination. A qualified DVD uses its destination zone
with the timer disabled. Expiry clears the drive. The arrival
confirmation uses the event-dialog package referenced at
`0x498D75–0x498D7A`. Types 1 and 2 proceed to the showcase and settle
on Take Picture. Types 3 and 4 settle on confirmation and show
`UI_MagazineReward.fng`. The two commit sites are `0x4CE9F4` and
`0x498EAA`.

The port uses a fixed showcase view based on the event `0x14`
initial yaw, pitch, scale and FOV at `0x78722C–0x787238`. The
capture uses the rendered scene before HUD and front-end overlays.
The photograph is held in memory for the reward screen. The retail
camera handoff and subsequent interactive controls are tracked above.
Bank and earned masks commit together after capture. Repeated
confirmation leaves the bank unchanged. Schema 8 and 9 earned masks
carry forward. Earlier saves recover collectibles without back pay.

The rating resolves saved geometry options by the part hashes in
`0x34604` and vinyl artwork through its TEXTURE attribute. Stock paint
comes from `0x34600`. Rim styles use the common `15_23` or `20_32`
size row, which share the same level with the other sizes of each
style in the retail data. The port displays whole stars and preserves
fractional stars when calculating payouts.

Career saves store additional catalogue selections by owned car and
retail slot in schema 9, TLV 12. The rating resolves each stored key
against the parts database. Widebody replaces the score of the two
bumpers and skirts. The catalogue API installs or clears compatible part keys for rating
and cover eligibility. The body, specialties and graphics shops use
these keys for purchased selections. See [visual shop evidence and
limits](CAREER-SHOPS.md#additional-visual-part-selection).

Passed DVD stages recover their stage pool when older saves migrate.
Current-stage gates use earned DVDs from that stage. The existing
viewers are available from the career free-roam pause menu when the
packages are installed.

`make career-test` with `OPENUG2_DATA` checks the installed joins,
all twenty magazine awards after race qualification, timed world
arrival, preview and direct capture branches, exact DVD thresholds,
fractional bonuses, repeated settlement, stage-local eligibility,
schema 5/7/8 load paths and schema 10 round trips. The
additional-parts fixture reaches 5000 points and earns all four Stage
5 DVD covers. No game runs were used.
