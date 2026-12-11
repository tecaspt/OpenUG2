# Career outrun gap and finish (UB-12)

PC retail 1.2 `speed2.nocd12.exe`, SHA-256
`f9dd86c054878ce6276beb07c1fd61874f7a1e4bf1f241b084c65b73e24168a7`.
Addresses are virtual addresses from `objdump -d -Mintel`.

## Gap, lead and result

- Career queues the outrun at `0x602E79`. The update consumes the request
  at `0x607735–0x607746` and enters race mode 7 at `0x60719E`.
  `0x6072D7–0x607317` puts AI entries ahead of player entries in the
  local field. `0x60736C–0x60737A` keeps the player and selected rival
  active, so the rival starts in the lead slot.
- The mode-7 distance sampler at `0x6016B0` calls `0x5FC510`.
  It uses a zero reference for the lead slot at `0x5FC5BF` and measures the
  other car with the three-axis Euclidean distance routine at `0x43CE10`.
  At `0x5FC5E9–0x5FC659` the local road correction is gated by car speed
  over 10 m/s and proximity to the road reference point under 30 m. The
  moving-reference path uses directional road projections at
  `0x5FC68F–0x5FC6D7`, with the projection routine at `0x40CBC0`.
  The slower-reference path can reverse the gap sign using the other
  car's facing vector at `0x5FC6E1–0x5FC724`.
- The local race update sorts the two active cars by their sampled distances
  at `0x60791A`, through `0x5EEC80` and the mode-7 comparator at
  `0x5EEC21–0x5EEC37`. A strictly negative challenger gap moves it into
  the lead slot on that update, regardless of lead duration.
- The separate lead-owner coordinator at `0x5F9CD0` checks separation before its
  close-range pass logic (`0x5F9F99–0x5F9FC9`). It admits a pass using
  the 10 m/s and 30 m constants at `0x7A56A8` and `0x7A56B0`, then
  checks road direction and relative position at `0x5FA032–0x5FA23C`.
  At `0x5FA283–0x5FA2F0`, a handoff requires the current deadline to
  have passed, credits elapsed lead time to the old leader, and stores the
  new leader and a deadline 8,000 clock units ahead. The conversion at
  `0x5FA298` uses 0.00025 s per unit, making that a two-second lockout.
- `0x5EEEA0` returns the escape threshold. The float at `0x7A56AC`
  is 300 m. When the metric flag at `0x83AA1A` is clear, the code adds
  4.9 m from `0x7A5F48`. The gap comparison at `0x607DAB–0x607DD5`
  uses a strict greater-than test. The rival crossing it is assigned
  state 7 at `0x607E52`; the remaining lead car gets state 6 at
  `0x60839F` in the two-car case. Career settlement tests
  the player's state for 6 at `0x5F84C9–0x5F84D7`.

## Clocks and time limits

- `0x5F9CD9–0x5F9CF2` subtracts the race start stamp from the simulation
  clock. Lead ownership uses that elapsed clock and per-car accumulated
  lead time at `0x5FA2AB–0x5FA2CB`. The local distance finish evaluates
  the current sample regardless of lead duration.
- The separate Outrun Time Limit menu at `0x4B36A0–0x4B3745` cycles
  a setting at `0x850094`. The event option `ORT` is read at
  `0x58B1CB–0x58B20E`. At `0x5F9E21–0x5F9E68` zero bypasses the time
  check; nonzero indices use 2, 5, 8 or 10 minutes from `0x7A5474`,
  with expiry at or beyond the selected time. At expiry the current
  leader is credited through `0x5F9EC4` and the other contenders are
  marked through `0x5F9EA5`. The career challenge entry at `0x602E09`
  queues an untimed encounter directly.
- `0x5F9CB2–0x5F9CBC` also stores an absolute stamp 60,000 units
  (15 s) after crediting a completed lead. Its downstream purpose was
  not established. The local four-second result hold is the existing
  HUD and traffic-recycling interval.

## Getaway HUD

- `0x4F8823–0x4F896F` resolves the bar, backing, lines, message,
  `Distance_Text` and `Distance_Number`. Both installed single-race
  packages contain these nodes. The bar texture is 256 × 16.
- `0x4C9413` reads the mode-7 gap through `0x5F82D0`, which packs
  the progress difference after multiplying by 4,000 and adding 0.5.
  `0x4C94C5–0x4C94D1` scales it by −0.00025. The two sign branches
  at `0x4DAD35–0x4DAD75` use the magnitude for the goal ratio and the
  sign for the bar colour. `0x4DACC9` sets leading green (48, 207, 48)
  and `0x4DAE52` sets trailing red (149, 0, 0).
- The number is the unsigned magnitude truncated to a whole unit
  (`0x4DAEC5–0x4DAED4`, integer format at `0x78F744`). Metric uses
  metres. Imperial multiplies by 3.28 from `0x790AE4` and labels the
  result Feet (`0x4DAD79–0x4DADA3`, `0x4DAEAA` for Meters).
  `0x4DAEE3–0x4DAEF8` and `0x4C67F9–0x4C6854` remap the gap/goal
  ratio from 1/width through (width − 99)/width to the left-anchored
  fill range. A full retail bar can therefore precede the escape result.

## Local integration

The traffic tick supplies the signed gap and unit-specific threshold to the
HUD and the finish comparison. The close-range calculation uses the rival's
current road segment as the direction and the inter-car distance as the
proximity gate. The retail road-reference lookup and multiplayer lead-time
bookkeeping belong to the separate retail paths above. The display formats
the shared float directly, bypassing retail's intermediate fixed-unit packing.
Career runs until a result condition is met.

`make ai-drive-test hud-race-test career-test` covers the escape boundaries,
consecutive lead handoffs, an untimed career challenge, vertical separation,
and HUD formatting and fill.
