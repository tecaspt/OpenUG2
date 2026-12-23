# Flight recorder

`src/flight_rec.c` writes a small tab separated log for device bug reports. iOS: always on, in the app's
Documents folder (Files app) as `OpenUG2-session.log`; the previous session is `OpenUG2-session.log.prev`.
Desktop: `--flight-rec PATH`. At most 8 MB per session, flushed every 2 s and on pause. No personal data, no paths.

First column: seconds since launch. Second: line type.
- `P` once a second while driving: x, y, z, heading, speed (m/s), throttle, race state.
- `G` each GPS solve (nodes, length, solver, start, goal), each bearing change above 45 degrees, and leaving or
  rejoining the route (30 m).
- `L` fog colour, start, floor, density, day/night factor, sky profile, gain and rain: once a second and at once on
  a jump above 12%.
- `Q` any change of render scale, quality settings, headlight and glow modes, resident batch and light counts.
- `E` screen, race, pause, track, car and song changes.
