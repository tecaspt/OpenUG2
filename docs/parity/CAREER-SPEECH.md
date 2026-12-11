# Retail career speech and scene audio

Executable virtual addresses refer to `speed2.nocd12.exe`, SHA-256
`f9dd86c054878ce6276beb07c1fd61874f7a1e4bf1f241b084c65b73e24168a7`.
Bank offsets are relative to the named entry in `SDATA/sdat.viv`. Stream
ordinals count `SCHl` headers from zero.

## Career and shop scenes

| Trigger | Retail selection | Indexed stream |
| --- | --- | --- |
| `CareerNis1` scene audio | The scene loader calls the NIS selector at `0x435ce8`. The `CareerNis1` case at `0x484af4–0x484b17` submits masks `0x400, 0x4000, 0x1` to `NIS_Select_End`. | `nisaudio.idx+0xc0` → `nisaudio.big+0x40ad00`, stream 4. |
| `CareerNis1` voice | The same case calls `0x5258b0` at `0x484b45`. The request at `0x5258ea` reaches the `Career` wrapper at `0x510ed0` with masks `0x1, 0x8000, 0x20`. | `UG2_Speech.idx+0x171` → `UG2_Speech.big+0x100700`, stream 9. |
| `ShopEnter1` | `0x45b13f` registers the name as slot 12 in the ending-scene table populated at `0x46ccea–0x46ccf9`. Its mask at `0x7ed060` is `0x200`. The scene check at `0x484a3f–0x484a4e` selects `0x4000`, and `0x484abe–0x484ac5` supplies `0x1` and dispatches `NIS_Select_End`. | `nisaudio.idx+0xf2` → `nisaudio.big+0xfa4d00`, stream 14. |
| `ShopExit1` | `0x45b10f` registers slot 10. The case at `0x48499a–0x4849a6` uses mask `0x200`. The scene check at `0x484a2f–0x484a35` selects `0x8000`, with the same final parameter and dispatcher. | `nisaudio.idx+0xf7` → `nisaudio.big+0xfebd00`, stream 15. |

OpenUG2 starts both airport streams together. The shop camera starts
its corresponding NIS stream alongside the existing authored engine
pattern. Scene playback uses the speech/movie gain and ends with the scene.

## Selector and packet evidence

The NIS loader reads `nisaudio.evt` and `.idx` at `0x482aa0–0x482b44`.
The descriptors at `0x7ed01c–0x7ed038` match the names and IDs in
`nisaudio.csi`. The `.evt` directory starts at the offset stored at +4,
with 32-byte entries and the CSI ID at entry +4. The ordered u16 table
at +0x18 stores each script offset in four-byte units. In these scripts,
the u32 at script +0x1c gives the indexed event ID.

| Bank and selector | CSI / EVT ID | EVT script offset | IDX event |
| --- | --- | --- | --- |
| `UG2_Speech` / `Career` | `0x6f8b721e` | `0x2c` | `0x0027` |
| `UG2_Speech` / `Outrun` | `0x10fb721e` | `0xf0` | `0x0028` |
| `nisaudio` / `NIS_Select_Start` | `0x67d11a4b` | `0x20` | `0x4023` |
| `nisaudio` / `NIS_Select_End` | `0x48881a4b` | `0x5c` | `0x4024` |
| `nisaudio` / `NIS_Select_Crowd` | `0x49a01a4b` | `0x98` | `0x4025` |
| `nisaudio` / `SoundFX_Select` | `0x20521a4b` | `0xc4` | `0x400e` |

The index walk at `0x45aa43–0x45aaf7` looks up the current directory
row and uses the next row's first word to locate the event record. The
group's `.big` base is in that next row's second word. The indexed-event
header starts with a little-endian event ID and variant. The loader
compares both at `0x735ad1–0x735aff`. In the `0xffff` variant of events
`0x0027` and `0x4024`, the entry count is at +5 and five-byte rows
start at +12. Each row has a big-endian u16 relative offset followed
by three selector bit numbers. The offsets land on `SCHl` at 256-byte
units for `0x0027` and 512-byte units for `0x4024`. For example, the
shop entry row contains offset `0x5cd0` and bit numbers `9, 14, 0`.
The corresponding byte offset is `0x40ad00 + 0x5cd0 × 512`.

The selected NIS clips use two EA-XA channels at 32 kHz. In these streams,
`SCDl+8` is the frame count and `SCDl+12/+16` give two byte offsets
from `SCDl+20`. The channels contain 28-frame groups with a 15-byte
compressed form and a 61-byte `0xee` raw form.
At `nisaudio.big+0x40ad2c`, the first packet carries 2,156 frames and the
right channel starts 1,294 bytes into the channel payload. The next
packet has 2,128 frames and a 1,140-byte channel split, exactly
`76 × 15`. The airport, shop entry and shop exit packet sums match
their PT counts of 423,644, 268,611 and 253,060. OpenUG2 decodes the
channels with its EA-XA decoder and averages them for the mono mixer.

## SMS, races and police

- The executable FE sound table gives `FE_SOUND_ENGAGE_SMS` ID 15
  at `0x7f9578` and `FE_SOUND_SMS_POPUP` ID 16 at `0x7f9580`.
  The sample binding for those FE events is unverified. In career
  startup, `0x534317` calls the `Career` voice wrapper with masks
  `0x1, 0x800, 0x20`, followed by the `SMS_INSTRUCTION` key at
  `0x534322`. That tuple selects `UG2_Speech.big+0x3bfe00`,
  stream 38. OpenUG2 uses that instruction when the first startup
  message auto-opens. A general per-message voice mapping remains
  unverified.
- Race intro scenes use names `IntroNis01` onward
  (`0x45b1a5–0x45b1d6`). The match at `0x484858–0x4848d5`
  feeds its scene mask to `NIS_Select_Start` at `0x484a60`.
  Race ending scene names `EndingNis0%d` come from
  `0x45b0cc–0x45b0e9` and dispatch via `NIS_Select_End` at
  `0x484ac5`. Those selectors are camera-dependent. OpenUG2 currently
  has no matching intro/ending race scene playback. An ordinary
  countdown or results screen cue was not established.
- Outrun has its own `Outrun` speech event. Entry requests at
  `0x511062/0x5110ab` and result requests reached via
  `0x54140a → 0x5110c0` pass through `0x510ef0 → 0x46d2d0`.
  The latter selects an indexed variant from the second mask. For
  results the masks include `0x8/0x10` and `0x2/0x4` on the
  repeat branch, or `0x40/0x80` on the first-result branch. The
  mapping from these requests to an individual spoken take remains
  unverified.
- `SOUND/EVT_SYS/MW_SIREN_AEMS.csi` has the `SIREN` event
  `0x06ce` at +0x30. There is no verified career dispatch address
  for it or for police chatter in either SDATA selector table.
