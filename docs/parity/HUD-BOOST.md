# Boost widget visibility

Retail's HUD constructor at `0x4f6ff2` obtains the player's car and calls
`0x5b5350` at `0x4f7022`. It passes the resulting record plus `0x1f0` to
`0x457b00` at `0x4f702d`. That routine takes the maximum of the secondary
(turbo) torque samples, starting from zero. At `0x4f7032`–`0x4f703f` retail
compares the maximum to zero: a positive value selects the `Turbo` script at
`0x4f7041`–`0x4f7057`; otherwise it selects `NoTurbo` at `0x4f7087`–`0x4f709d`.
The turbo dial, fill and lines are resolved at `0x4f51c3` and in the surrounding
constructor; `0x53c638`–`0x53c67b` also pairs them with their tach counterparts
for customization. The `HUD_SingleRace.fng` group contains those images and
the two red markers.

The host tests the secondary curve on the actual active drivetrain after its
career upgrades, including the loan car, have been applied. This also accounts
for stock forced induction and unique parts; no separate career flag can become
stale during a failed car switch. `--hud-fitted` remains a display-only override.
The turbo dial needle is live: the host passes the drivetrain's signed boost
(see TURBO-BOOST.md) and `ha_retail_boost_angle` maps it to the dial angle,
normal HUD `104+118*v` (0x78e058/0x78e05c), drag HUD `127-31*v`
(0x78e060/0x78e064), minus 360 when above 360. The needle is rotated like the
tach needle, with no smoothing.
