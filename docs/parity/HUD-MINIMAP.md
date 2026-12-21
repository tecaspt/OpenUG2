# PC driving HUD minimap

## Retail executable evidence

[observed] Addresses below are PE virtual addresses from `objdump -d -Mintel`
on `speed2.nocd12.exe` (SHA-256
`f9dd86c054878ce6276beb07c1fd61874f7a1e4bf1f241b084c65b73e24168a7`).

- The HUD component constructed at `0x4f903b` binds `Track2000_map`
  (`0x798b18`), `Minimap_Mask` (`0x798af4`) and the north indicator
  (`0x798a98`). Its per-frame dispatch at `0x4ec680` reaches the
  minimap update at `0x4ca840` via `0x4da650`.
- The update refreshes its TrackInfo row on a track ID change
  (`0x4ca870–0x4ca891`). The lookup at `0x5d3e40` scans 296-byte
  rows of chunk `0x34201` (registered at `0x5d3eb4`). The road
  crop spans `0.3 / scale` on both UV axes (`0x4ca897–0x4ca8cb`),
  where the float at `0x78758c` is `0x3e99999a` (0.3) and scale
  is the float at TrackInfo `+0xc0`. The float override at
  `0x78e098` is 1.0 in this executable. The branch at `0x4ca8e0`
  substitutes that value for the track scale only when it exceeds 1.0.
  The point-projection path repeats the same calculation at
  `0x4cae60–0x4caec0`.
- The player element supplies position and facing via `0x4ca90d`.
  Its lookup at `0x4ac374–0x4ac3dc` reads position at vehicle
  `+0x50/+0x54` and 16-bit heading at `+0x40c`. The float at
  `0x784240` converts that angle to radians (approximately 2π/65536).
  TrackInfo `+0xac/+0xb0` supplies the origin, and `+0xb4` the
  square world extent. The update writes player-centred UV corners
  at `0x4caa6a` and `0x4caa9a`, using the half-width factor 0.5
  at `0x784260`.
- The crop inputs are track metadata and a constant override. The
  update consumes no speed or elapsed time and writes the crop and
  angle directly each frame. The resulting zoom-vs-speed curve is
  flat for a given track, with no speed-based scale limits or smoothing.
  The 0.55 float at `0x78e08c` is a separate marker placement limit
  (`0x4cad4b–0x4cad7a`).
- Mode 0 disables the map feature (`0x5ea8e0–0x5ea90d`). The
  update uses the race byte at `0x83aa1b` or explore byte at
  `0x83aa1c` and computes road rotation only for mode 2
  (`0x4caaf3–0x4cab5c`). Mode 1 gives a static north-up map.
  The road image and mask receive the negative of the resulting angle
  (`0x4cab5c–0x4cab79`). The north marker uses the same rotation
  with its asset offset of 270 degrees (`0x78e094`, applied at
  `0x4caba5)). Vehicle indicators use their own heading relative
  to map rotation (`0x4cadb0–0x4cae00`).

## Track data and port

[data] In the matching retail `GLOBAL/GLOBALB.BUN`, the row at file offset
`0x7365f8` (4000, free roam) has extent 5633.16015625 and scale 1.5,
giving a road-quad window of about 1126.63 m. The row at `0x73c718`
(4201) has extent 3881.679931640625 and scale 2.0, giving about 582.25 m.

[implementation] The authored HUD previously used a default 500 m window
and always followed the car's heading. The default window now comes from
the TrackInfo row and feeds road UVs, overlays and click picking through
the same transform. The mask follows road rotation in rendering and picking.
When a race falls back to the city texture, its valid
race metadata still supplies the window in metres. The city row supplies
the default when a race row is unavailable. The authored HUD reads the
existing race and explore map preferences, and a static map displays the
player's heading on its marker. Explicit window and table overrides
remain available for callers.

## Retail video cross-check

The retail capture at `../reports/parity/ref-yt/full.mp4` (640×360,
30 fps) shows the same elongated road loop next to the green player
marker in four airport free-roam frames. The loop shifts down as the car
moves, while its vertical span stays within about two pixels across the
sample. This agrees with the fixed TrackInfo window in the executable.

| Video PTS | Zero-based frame | HUD speed (km/h) | Approx. loop top–bottom in map crop (px) | Span (px) |
| --- | ---: | ---: | ---: | ---: |
| 00:05:18.000 | 9540 | 0 | 29–64 | 35 |
| 00:06:00.000 | 10800 | 31 | 28–64 | 36 |
| 00:06:06.000 | 10980 | 126 | 37–72 | 35 |
| 00:06:08.000 | 11040 | ≈160 | 44–78 | 34 |

The loop measurements are visual estimates along the outer road line
in the native-resolution crops. The speed readings come from the same
frames. FFmpeg `-copyts` and `-vf showinfo` confirmed the timestamps.
Run these commands from the checkout to extract both crops.

```sh
s=build/scratch/minimap-zoom
mkdir -p "$s"
for t in 318 360 366 368; do
    ffmpeg -v error -ss "$t" -i ../reports/parity/ref-yt/full.mp4 \
        -frames:v 1 -vf 'crop=132:126:0:234' -threads 1 "$s/retail-$t-map.png"
    ffmpeg -v error -ss "$t" -i ../reports/parity/ref-yt/full.mp4 \
        -frames:v 1 -vf 'crop=166:126:474:234' -threads 1 "$s/retail-$t-speed.png"
done
```

## Invariance gate reference refresh

The archived `../reports/parity/hud/gate-minimap1/summary.tsv` records 19
passes and two screenshot equality failures, `inv-l4ra` and `inv-l4rb`.
Both game runs exited successfully. The gate uses the Golf at 640×480,
with the rear mirror off and a screenshot after 120 frames.

Each mask marks a pixel white if any RGB channel changed against the
matching `gint-gate-light/invx-ref-STREAML4R?.png`. The minimap rectangle
`(20, 300, 180, 465)` encloses the bezel, road image and map symbols in
both pairs. Coordinates are zero-based, with exclusive right and bottom
edges.

| Gate step | Changed-pixel bounds | Changed pixels | Outside minimap rectangle |
| --- | --- | ---: | ---: |
| `inv-l4ra` | `(32, 309, 161, 447)` | 13,225 | 0 |
| `inv-l4rb` | `(33, 318, 161, 456)` | 10,548 | 0 |

Both cases were rerun on the rebased branch with the shared game lock.
They reproduced the archived captures byte for byte and yielded the same
mask counts above. A second run passed both byte-equality checks using
the two proposed PNGs, now staged in `../reports/parity/minimap-refs-staging/`
as `invx-ref-STREAML4RA.png` and `invx-ref-STREAML4RB.png`. Both live
reference checksums matched their pre-run values. The reruns selected
only these two gate cases.

The rebased desktop build passed with
`CFLAGS='-O2 -std=c99 -Wall -Wextra -Wno-unused-function -Werror'`.
The focused `hud-minimap-test` and `hud-host-map-test` passed with
89 and 23 checks, respectively.

The mask can be regenerated with Pillow. Set `captures` to the archived
gate directory or a fresh gate output directory with the same layout.

```python
from pathlib import Path
from PIL import Image, ImageChops

reports = Path("../reports/parity")
captures = reports / "hud/gate-minimap1"
scratch = Path("build/scratch/minimap-zoom")
scratch.mkdir(parents=True, exist_ok=True)
for case in ("a", "b"):
    track = f"STREAML4R{case.upper()}"
    ref = Image.open(reports / "gint-gate-light" / f"invx-ref-{track}.png").convert("RGB")
    shot = Image.open(captures / f"inv-l4r{case}" / f"inv-{track}.png").convert("RGB")
    assert ref.size == shot.size == (640, 480)
    r, g, b = ImageChops.difference(ref, shot).split()
    mask = ImageChops.lighter(ImageChops.lighter(r, g), b).point([0] + [255] * 255)
    mask.save(scratch / f"mask-{track}.png")
    changed = mask.histogram()[255]
    outside = changed - mask.crop((20, 300, 180, 465)).histogram()[255]
    print(track, mask.getbbox(), changed, outside)
    assert changed and outside == 0
```

## GPS route draw evidence gap

In `SPEED2.1`, driving frames 1700 and 1800 contain the mask as a
four-vertex triangle fan at calls 17663489 and 22707652, respectively.
The following fans, calls 17663544 and 22707707, use texture handle
107014560 generation 2 (512×512, unnamed in the texture inventory) with
changing UVs. The mask handle 110258784 is `MINIMAP_MASK`; handle 110400768
is `MINIMAP_ICON_CAR`. At frame 1800 its player icon is call 22710402.
The map fan's first UV changes from (0.8107, 0.6411) to (0.8157, 0.6200)
between the two frames. These facts identify the moving map and icons, not a
route line. Texture handles must be resolved by generation and frame.

The UP vertex records also contain world-space geometry; screen-coordinate
filtering alone cannot identify every possible minimap draw. A route draw,
its colour, width, alpha, extent and clipping remain unverified. In particular,
a map texture or an icon is not evidence that a GPS route is active. See
`BLOCKED.md` for the evidence needed before implementing the free-roam overlay.
