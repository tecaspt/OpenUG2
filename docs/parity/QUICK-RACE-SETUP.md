# Quick Race setup in PC 1.2

Addresses are virtual addresses from `objdump -d -Mintel speed2.nocd12.exe`. The data inventory is from the installed PC bundles.

## Direction

The Quick Race options dispatch at `0x4e2c70` selects the mode-specific row constructors. The checks at `0x4ccfcd`, `0x4cd315`, `0x4cd578`, `0x4cd7e8`, `0x4b47f5` and `0x4cdb87` require track-record byte `+0x86 == 1` before adding Direction. The track table loader at `0x5d3eb0` binds GLOBALB chunk `0x34201`. The lookup at `0x5d3e40` uses the 16-bit ID at `+0x8a` with a `0x128` stride. The Direction handler at `0x4b40e0` toggles the event selection at `+4`. Its display at `0x4b4150` selects the Forward and Reverse captions.

Retail also passes the selected track through `0x5156f0` with a track eligibility check at `0x5143c0`. That routine searches GLOBALB career chunk `0x34a11` at `0x4ffcf0`, checks bit 1 of the matching track entry at `0x514364`, and otherwise consults a progression record at `0x514398`. OpenUG2 retains its existing all-events Quick Race catalogue and uses the track flag to gate Direction.

The following race-mode IDs have the flag set, a `Routes<ID>B.bin` package, and eight `BackwardStartingPosition` records in `TrackPosMarkersAll.bin`. Ranges are inclusive.

| Mode | Reverse-capable track IDs |
| --- | --- |
| Circuit | 4001–4006, 4011–4015, 4021–4024, 4041–4045, 4061–4063, 4081–4088 |
| Sprint | 4101–4107, 4121–4127, 4141–4145, 4161–4164 |
| Drag | 4201, 4211–4213, 4221–4223, 4401, 4402, 4404 |
| Drift | None |
| Street X | 4601–4608 |
| URL | 4701–4705, 4711–4716 |

The backward grid alone is insufficient evidence. For example, 4708 has one but its flag is clear. Drag variants 4202, 4203 and 4403 have backward grids and no matching retail track record. OpenUG2 keeps such variants forward-only and still validates the route and grid when launching Reverse.

## Opponents

The single-player Quick Race entry writes context 2 at `0x4df18b` and `0x4fc061`. The mode defaults at `0x4b2c45–0x4b2c69` select three opponents, or five for URL. The increment and decrement handler at `0x4b37f0` wraps across the range, using a minimum of zero for context 2 at `0x4b385b`. The special-case check at `0x4b3840–0x4b3856` caps Drag 4402 at two, and `0x4b37a4–0x4b37d4` applies that cap on opening the row.

| Mode | Selectable opponents | Default |
| --- | --- | --- |
| Circuit, Sprint, Street X, stadium Drift | 0–3 | 3 |
| Drag | 0–3, or 0–2 on 4402 | 3, or 2 on 4402 |
| Downhill Drift | 0 | 0 |
| URL | 0–5 | 5 |

The Drift options branch at `0x4cd8d0` skips the opponent row for the downhill subtype. The launch branch at `0x53f8a0–0x53f8bf` sets the field to zero for that subtype. Circuit Lap Knockout sets three opponents at `0x4b4074–0x4b4081`. The opponent row reads the knockout flag at `0x4b38fb` when updating its enabled state.

## Opponent cars

Retail constructs the CPU field automatically. The single-player dispatch at `0x53fc48` reaches the shared field builder `0x53ee90` through the relevant race setup paths, including `0x53f335`, `0x53f563`, `0x53f818`, `0x53fa1b` for stadium Drift, and `0x53fc0a`. Downhill Drift has no field.

The default picker at `0x4feb93` selects one of two 26-entry regional lists at `0x7f6da4` and `0x7f6dc0`. Mapping their indices through GLOBALB car records `0x34600` gives the common regular-car pool plus Civic and RSX in the US list or Corsa and Peugeot 106 in the other list. The class byte at car-record offset `+0x88a` selects the three-entry pool at `0x7f6ddc` for SUVs. Those entries are Hummer, Navigator and Escalade. Each pick reshuffles its pool at `0x4fec0b`, skips the player's type in the normal path at `0x4fec60`, and applies a performance ceiling at `0x4fec80–0x4feccc`. Its tolerance starts at approximately 0.06 on the retail 0–10 scale and doubles after each unsuccessful pass (`0x4fec2b–0x4fec43`). The picker may return the same model for multiple opponents.

For each position in that pool, the retail shuffle draws an index over the entire pool and swaps the two positions (`0x4fec0b–0x4fec29`). The draw returns the previous global random state modulo the pool size and then updates the state (`0x43c1c0–0x43c1e7`). The player is skipped after this shuffle, not removed from it. The port follows this sequence using its launch seed, rather than the retail global random state shared with other systems; unavailable catalog entries remain in the shuffle but are skipped as candidates.

The global state is also updated by other draw helpers. For example, `0x61bc20` passes its address to `0x43c140` when no separate state is supplied (`0x61bc20–0x61bc65`), and `0x57ecb0` initializes it through `0x43e6b0` from either an input stream or a value derived from `0x43bdf0` (`0x57ecb0–0x57ed04`). A launch seed therefore does not determine the retail sequence without the intervening draws and initialization path.

In the inspected executable, both regular pools start with car-record indices `27,19,15,22,13,11,16,21,2,14,30,28,26,4,29,3,1,0,24,23,20,17,12,25`. The US pool ends with `5,18`; the other pool ends with `7,6`. The SUV pool is `8,9,10`.

OpenUG2 computes the normalized stock performance score for the comparison at `0x5b6990`, starting the tolerance at 0.006 on the 0–1 scale and doubling it after each unsuccessful pass. If any candidate or the reference lacks a score, it falls back to stock top-speed ratings for that pick. The score does not account for installed parts or tune changes. A launch seed carries the generated field across retries and URL heats. The chosen car supplies the race model, chassis and stock powertrain.
