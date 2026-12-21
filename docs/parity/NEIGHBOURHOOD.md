# Neighbourhood name popup ("Airport" at the hand-over, retail video 05:12) - lead trace 2026-12-13

- Lookup: every 8 frames (`[0x7fb724] & 7`) the player object queries zone type 0x11 at the car position
  (`0x5eb064-0x5eb095`, zone manager `0x88f298`, `0x5d9bf0`). Zones of one type are contiguous; each record has the
  bbox at +0x20/+0x28, the name hash at +0x30, u16 point count +0x40, u16 record size +0x42, points from +0x44
  (`0x5d9c27-0x5d9c55`, point-in-polygon `0x43d890`).
- When the zone changes, the name hash is resolved through the static table at `0x800c38` (13 pairs of string and bin
  hash: JACKSON_HEIGHTS ... COAL_HARBOUR_WEST, `0x5d3de0`) and the label key is the hash of `NEIGHBOURHOOD_%s`
  (`0x79b864`, `0x5eb0bf-0x5eb0d1`), stored at player+0x9b8.
- HUD widget update `0x4a9e70` (called from `0x4ec6b4`): when the label differs from the last shown one, it formats the
  localised string into its FNG object (+0x20) with "%s" (`0x537be0`), shows the object (`0x50ca50`) and plays its
  `ZoomIn` script (`0x790968`, `0x51cf70`); when the feature mask (+0x10..+0x1c) is clear it hides the object (`0x50ca00`).
- `0x525650-0x525740` is a second consumer of the same label (switch on label hashes, not the popup).
- Data: PathsFreeRoam.bin 0x3414A carries one polygon per district (L4RA: 12 of the 13 names; EL_NORTE absent), the
  same record layout the locator-zone parser reads (n = 5..12 points, size 0x44 + 8n). OpenUG2: cd_parse_zones now
  also fills cd->hood[] and cd_hood_at() (tools/career_data_test.c test_hoods).
- The widget binds the authored `Region_Message` node, hash `0x8eb730a7`.

## Further trace

- `0x4a9e73-0x4a9e84` tests `([widget+0x10] & [widget+0x18]) |
  ([widget+0x14] & [widget+0x1c])`. `0x4ca618-0x4ca630` updates this widget's
  mask when bit 0 of the low feature word changes; `0x4c6690-0x4c66a7` stores
  the two current feature words at +0x18/+0x1c. The update has no elapsed-time
  check: the only explicit hide there is the mask-clear path at `0x4a9ed2`.
- HUD construction calls `0x4f4e70` at `0x4f90ea` and stores its result at
  `[hud+0x74]` at `0x4f90fd`. The widget constructor sets the low feature mask
  to 1 at `0x4f4e9d`, hashes `Region_Message` at `0x4f4ead-0x4f4eb9`, and
  binds the resulting object at +0x20 at `0x4f4ef2`. This is node `0x8eb730a7`
  in the FreeRoam bundle's HUD_SingleRace; its sample is `You've entered " The
  Hills "`. Its `ZoomIn` script (hash `0x8ab83edb`) lasts 1800 ms; its color
  track fades the alpha back to zero at the end, while its size track animates
  over the first 300 ms. It has no chained script or timed events.
