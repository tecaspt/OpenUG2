# Live turbo boost

Per-engine state: `M` = max(0, all nine secondary-torque samples), set once at init
(0x5aa6c4 / 0x457b00); `boost`, `lift`, `timer`, `peak` (floats, zero at init) and an
integer state (0). Implemented in `src/turbo_boost.h`, owned by `Drivetrain.turbo`.

Tick (retail 0x5a0f30): once per physics substep with dt = substep, after the
rev-limiter update, using the clamped omega. No-op when `M` is not positive or dt is 0.
rpm = omega * 9.549304 (0x7a1d28); `hi` = M/0.19 (0x7a18e4); `vac` = -0.25*hi (0x7a18e8);
span = max rpm - idle rpm; u = limiter ? 0 : throttle_mult*throttle.

- State 0 (vacuum): u >= 0.3 (0x7a18ec) goes to state 1. Otherwise boost = vac * min(1, 2*(rpm-idle)/span) (0x7a18f0).
- State 1 (spool): u < 0.3 with the limiter set holds; without it goes to state 2 with timer = dt, lift = boost.
  Otherwise boost = min(hi, boost + (rpm-idle)/span * min(1,u) * 2 * dt).
- State 2 (blow-off): s = sin16(6.5*(timer+1.1)^4 + pi/2) (0x7a1900, 0x787598), using the retail
  16-bit sine (`src/retail_sin16.h`, 0x43c350/0x43c2b0); r = clamp(vac + lift/hi/timer*0.015*s, 2*vac, lift)
  (0x7a18fc). First pass sets peak = r. A later r between boost and peak ends the cycle when
  |boost-peak| < 0.15 (0x7a18f4), else peak = boost. timer += dt; boost = r; the state returns to 0
  (peak cleared) when done or timer > 0.5 (0x7a18f8).

Not changed: audio turbo whine and engine torque.
Fixtures: `tools/turbo_boost_test.c` (`make turbo-boost-test`, part of `make tests`).
