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
The authored needle is drawn at its resting position: live boost pressure and
its mapping to needle angle are not yet available.
