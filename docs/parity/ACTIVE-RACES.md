# Active career races

Static trace of the supplied 1.2 executable; no live capture was made.
Offsets below are hexadecimal. Stage definitions occupy 0x50 bytes in the
database; runtime stage state occupies 0x104 bytes.

`0x527d30` rebuilds the 64-pointer array at career +0x7148+0x80.
It copies the previous list, clears the destination, and retains unfinished
current-stage entries; SUV-only entries survive only while an SUV is driven
(`0x527ef0–0x527f3b`). Retention does not reroll races or recheck their unlocks.
The opening suppresses ordinary offers until its car purchase is complete.
The career finale, after its prerequisite win, replaces every other offer
(`0x527dce–0x527e25`); winning the stage's final event stops normal additions.

`0x513600`, jump table `0x513740`, defines eleven overlapping groups.
Groups 0..4 are circuit, drag, drift, sprint and Street X: event type bytes
0, 4, 5, 1 and 2, respectively. They additionally require category 3 and
SUV byte != 1 (`0x4ae8b0`). Group 5 requires SUV byte == 1, independently
of discipline/category. Groups 6..10 use those same discipline bytes but
require category 1 (sponsor). Hidden status is not a membership condition.
`0x513770` counts group membership across all occupied active slots,
including hidden events already retained from the previous refresh.

`0x527aa0` reads signed stage-definition bytes +0x30,+0x31,+0x33,+0x34,
+0x32,+0x37 for groups 0..5; group 5 has limit zero without an SUV.
Contrary to a zero limit, -1 means unlimited (`0x527f60–0x527f74`).
For groups 6..10 its calls to `0x5137c0` pass selector/group pairs
(1,6), (3,7), (2,8), (4,9), (5,10).
`0x5137c0` counts matching selectors in all four contract bytes +4..+7
from runtime stage +0xe8, then subtracts matching completed sponsor events
from the four hashes at stage +0x8c. Without a contract the limit is zero.
Thus a sponsor win consumes a contract slot rather than opening another.

For each group, `0x527bb0` gathers unfinished, inactive, visible, non-URL
events of this stage, applying membership and the SUV restriction. It
excludes the career finale explicitly (`0x527c92`). Each candidate is
swapped with a randomly chosen index across the whole pool, then the first
is returned (`0x527cf0–0x527d1c`); selection repeats until the limit is met.
Hidden events follow in table order, capped by signed stage byte +0x41
(`0x52804b–0x5281ac`), then eligible URL events (`0x5281b2`, `0x513510`).
Map/entry rules remain separate: hidden races have no map icon, and active
membership does not waive entry conditions (`0x532c25–0x532c42`).

The three direct refresh callers have different roles:
- `0x5291e4`: refresh-and-count wrapper `0x5291e0`; invoked during the
  world-event rebuild at `0x533377` and flagged update paths in `0x5417f0`.
- `0x53331b`: world-event rebuild `0x533310`, before replacing city offers.
  Career free-roam initialization reaches it through `0x60a78c` and the
  tail jump `0x541311`; race exit also tail-jumps there (`0x541b30`).
  Outrun results (`0x541411`), photo completion (`0x5419a7`, `0x5419fe`),
  and story/award transitions (`0x533d07`, `0x53421c`) rebuild offers too.
- `0x5417e0`: the flagged helper `0x541680` completes a randomly selected
  active event, may choose a sponsor, then replenishes. Its callers are
  `0x541814` and `0x541835`; this is not the normal result callback.

The career writer `0x514530–0x5146f7` and reader `0x529230–0x52940b`
serialize stage progress and other career fields, but omit +0x7148 entirely.
Retail therefore rebuilds the list on returning to career free roam.
The port maps new/continue, results, stage changes and car changes to a
refresh [inferred: host operations corresponding to those retail flows].
It retains offers across Continue using optional TLV 17 (seed, count, hashes),
an intentional extension; old saves rebuild once career data is available.
The local random stream is repeatable, not retail's shared random stream.
Limits and selectors are decoded from installed data, never copied here.
