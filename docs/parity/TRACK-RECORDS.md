# Best lap in Quick Race's track list

- **[observed in the executable, retail 1.2]** The profile keeps 320 entries: track, one byte whose meaning is not established, direction,
  time in 1/4000 s (`0x502a50`). A finished race offers its value (`0x515a74` calls `0x502df0`); a shorter time replaces the stored one,
  for drifting a higher score does (`0x502da0`).
- The track list shows the shortest time for track and direction (`0x502aa0`), for drifting the highest score (`0x502c50`). Captions
  (`0x4ce3d3–0x4ce43a`): `0x3b7b9567` drifting, `0xdb0c5efd` sprint and drag, `0x3b4a1ecb` the rest. The number uses the shared time text
  `0x577240`; no record is `0.00`, for drifting `0`.
- With no entry the original can also show a time that comes with the event's own data (`0x502c03–0x502c34`). Not reproduced: the one
  capture we have shows `0.00` there.
- **OpenUG2:** `src/lap_records.h`, based on upstream's file of the same name (4d44d269) with direction, drift scores and one file per
  profile added: `laps.sav` in the profile's folder. Without a profile the records last until the game closes. A circuit's record is its
  best completed lap, any other course's the whole run; [inferred] from the caption, not traced to the stored field. A lap knockout won
  between two lines counts only completed laps.
