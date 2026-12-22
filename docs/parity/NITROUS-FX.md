# Nitrous visual capture investigation

Status: **UNVERIFIED**. Activation frames and visual parity have not been
established. Do not treat the estimates below as a retail effect specification.

The capture index is `re-tools/trace/idx-showroom` in the parent directory.
It contains per-draw shader, texture handle, render state and changed shader
constants; the index does not contain vertex buffers or texture pixels. The
first 3300 frames include driving draws. A reliable identification of the HUD
mask and its changing geometry is still needed before the owner's nitrous
activation can be aligned with individual draws. The existing gauge analysis
in [HUD-GAUGES.md](HUD-GAUGES.md#nitrous-and-gamebreaker) identifies the
executable's level calculation and mask sweep, but does not identify a frame
interval in this capture. At `0x4c7b45` the HUD calls `0x5925b0` for the
level, then branches on it at `0x4c7b4e–0x4c7b83`.

For orientation, the first `6f08f45c` draw with all four matrix registers in
frame 1400 (call 8456580) has row 0 `[-0.01826, 1.22042, 0, -303.28018]`
and row 1 `[0.00325, 0.00005, -1.48702, 13.5729]`. At frame 2600
(call 58488545), the corresponding rows are `[-0.27247, 1.18921, 0.03917,
955.82501]` and `[-0.07802, 0.03102, -1.48465, 41.69754]`. Their spatial
row lengths are approximately 1.221 and 1.487 in both samples. These are
combined transforms, not isolated projection matrices, and neither frame is
proven to be a nitrous activation. They cannot establish a nitrous FOV change.

* Screen blur, radial effect and FOV change: **UNVERIFIED**. The host draws
  an eased blue corner overlay in `src/main.c`; its shape and timing are not
  established by this capture analysis. The existing [camera specification](../cleanroom-camera/SPEC.md#611-fov) reports a fixed per-view FOV in the driving camera; it does not rule out a separate screen effect.
* Exhaust flames: **UNVERIFIED**. Texture identity, draw geometry and socket
  offsets have not been recovered from an activation interval. A separate
  [static flame trace](NITROUS-FLAME.md) identifies an emitter, texture,
  attachment list and particle curves for the gear-change effect.
* Camera shake: **UNVERIFIED** against this capture. The existing host
  `cam_shake_params` adds 0.2 to amplitude and multiplies frequency by 1.4
  when nitrous is active and the car is moving.
* HUD: the existing bottle level and mask implementation are described in
  [HUD-GAUGES.md](HUD-GAUGES.md#nitrous-and-gamebreaker). Its pixel parity and
  the activation interval remain unverified.

The static trace below narrows the next step to classifying the reader's
callers and tracing their downstream outputs.

## Static executable trace

The HUD level reader is not itself an on/off flag. `0x5925b0` calls
`0x592480` and reads the capacity at state `+0x414`. The latter computes
remaining time from `+0x41c` and the timestamp at `+0x420`, in units of
0.00025 seconds (`0x784268`). `0x591cd0` initializes the counters from
configuration `+0x2a0` and `+0x2a4`. `0x59faf0–0x59fb1c` starts a burn by
storing the current clock in `+0x420`; `0x592500–0x59259a` accounts for the
elapsed burn and clears it. Zero and `0x7fffffff` are inactive sentinels.
`0x59fa30–0x59fa94` tests those sentinels, returns a level 1–3 selected
against the table at `0x7a1790` (0, 1.4, 1.7), and may stop a depleted
burn. Thus its callers are more useful than a raw search for the field.

The direct calls and tail calls to `0x59fa30` in the executable occur at
`0x40d89f`, `0x40e3b1`, `0x4170ef`, `0x4170f7`, `0x417161`, `0x420862`,
`0x421f4e`, `0x42ad2d`, `0x42b0f2`, `0x441b03`, `0x452fd8`, `0x484f60`,
`0x48501d`, `0x5a50f6`, `0x5abd65`, `0x5dbefd`, `0x5eb541`, `0x5ecde9`,
`0x5ecdf3`, `0x5f5efb`, `0x5f5fdc`, `0x5f607f`, `0x5f895c`, `0x5f8ea0`,
`0x5fcf81`, `0x5fd9c9`, `0x5fdab5`, `0x5fdc81`, `0x602a0f` and `0x61aff5`.
This inventory also includes simulation and input callers; indirect callers
of wrappers have not been exhaustively classified.

The camera shake function at `0x452ed0` tests the active level at
`0x452fd8`, then calls the additional predicate at `0x5ecdb0`. When that
predicate returns zero, `0x452fec–0x453004` adds 0.2 (float `0x7870b0`)
to amplitude and multiplies frequency by 1.4 (float `0x7870b4`). The port
already applies these factors in `cam_shake_params`. The predicate also
checks state fields `+0x430` and `+0x30`/`+0x20c`; equating it exactly to
host stopped state remains unverified.

The reader at `0x441af0–0x441b34` returns zero when inactive and otherwise
`(bottle_level * 0.25 + 0.5) * 1.0`, using constants at `0x784d28`,
`0x784260`, and `0x786f98`. Its output consumer is not yet identified, so
it cannot safely be assigned to blur, flame, camera FOV, or audio. The
screen-effect constants remain unresolved.
The separate [flame trace](NITROUS-FLAME.md) documents the resource's texture,
size and colour curves without identifying them as this reader's output.
