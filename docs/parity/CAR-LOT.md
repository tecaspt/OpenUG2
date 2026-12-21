# Car lot parity

The existing lot implementation uses the traces below. Detailed package, camera,
and input evidence is in [CAREER-LOT-CAMERA.md](CAREER-LOT-CAMERA.md);
installed-parts rating details are in [RATING-UPGRADES.md](RATING-UPGRADES.md).
Addresses refer to the PC `speed2.nocd12.exe` image.

## PC footer and cash

The PC footer uses `UI_PC_Help_Bar.fng`: Back, Continue and Quit Game
use the authored button pairs and positions listed in [FE-SHOWROOM.md](FE-SHOWROOM.md),
with language keys `0x1c0787e6`, `0x9f1b2c7a` and `0x1c101778`.
The lot package also contains PLAYER_CASH (GUID `0xe1c11`, name hash
`0xeb3a688a`). The shared update resolves this hash at `0x537e79` and
formats global bank `0x861e74` with `%$d` at `0x537f28–0x537f38`.
This object represents bank cash rather than the selected car's price.
The host displays a grouped number without the previously inferred Bank label.

## Performance bars

The lot refresh at `0x4a2370–0x4a23e2` calls `0x5b53a0`, `0x5b6a20`,
and `0x5b5490` for acceleration, top speed, and handling respectively,
then passes each result to `0x4ff550`. Selection refresh `0x496160` obtains
the selected car's physics block through `0x511e00` and uses the same calls.
The physics builder is `0x5b4dc0`; range pairs come from GLOBALB chunk
`0x34a32` through `0x599440`. Each normalized input is `(value-min)/(max-min)`;
the rating routines clamp their outputs to 0.03–1.

Acceleration combines normalized integrated excess acceleration (weight
0.82), normalized nitrous capacity times torque multiplier (0.10), and rounded
transmission level divided by three (0.08). The integration at `0x59a350`
samples at 1.3410819 m/s up to 44.7027 m/s, stopping when drag exceeds
acceleration. Top speed combines normalized speed (0.915) and the same nitrous
term (0.085); `0x5b5930` searches for the drag crossover and applies a positive
speed governor. Handling weights normalized grip/mass, brake/mass, suspension
stiffness/mass, inverse mass, rear drive share, inverse centre height, inverse
yaw scale and two aero inputs by 0.14, 0.10, 0.15, 0.15, 0.10, 0.15,
0.15, 0.08 and 0.08 respectively; weights are at `0x7a1a94`.

In decoded `FrontB.lzc` lot package at `0x4b6980`, backing nodes 4, 3, 2
correspond to acceleration, speed, handling; handle nodes are 15, 16, 14 and
fill nodes 10, 12, 9. Backings are 256 units wide. Initialization at
`0x4a2300–0x4a2364` supplies margin 46, leaving a 164-unit track; draw
`0x540d67–0x540d99` normalizes the current value and positions the handle;
`0x540e30–0x540e5d` scales the solid fill by that same fraction and positions
it at the track start. Thus an ordinary fill has width `164 * rating`, with
its left edge fixed at the backing's left edge plus 46. The shared implementation
is `src/car_rating.c` and `src/fe_rating_bars.h`. Retail stock vectors include
MIATA (0.093, 0.030, 0.405) and SKYLINE (0.249, 0.275, 0.509).

## Manufacturer logo

The authored image is node 60, GUID `0xdcac4`, name hash `0x3e01ad1d`,
128×64. At `0x4afe0c–0x4afe52`, the selected car type leads to `0x511e60`,
which indexes 0x890-byte GLOBALB car records and hashes
`CARSELECT_MANUFACTURER_%s` using the make at record +0xc0. The fallback is
`GENERICPLACEHOLDER`. Overrides at `0x511ea7–0x511f2c` map Japanese G35 to
NISSAN and IS300 to TOYOTA, and non-US CORSA to OPEL, except English Europe
where it maps to VAUXHALL. `src/fe_lot.c` binds this texture to the authored
image. The refresh passes that object to `0x50c990`, which writes its texture
key at object +0x24 and marks it dirty (`0x50c998–0x50c9a4`); placement is
authored in the package rather than assigned by this refresh. `0x570a30` reads
the build region at `0x864f24`; it is not derived
from the language files. Set `OPENUG2_RETAIL_REGION` to `us`, `eu`, `jp`,
or `other` to select the corresponding retail branch. With no setting the
branch defaults to US; the original build region cannot be recovered from
a mixed or stripped data directory alone. **UNVERIFIED:** the default US
branch matches the region of any particular installation.

In this executable, `0x864f24` lies in the zero-filled virtual tail of the
PE `.data` section, so its initial image value is zero. Its literal address
occurs in the seven reads at `0x570a30`, `0x570a40`, `0x5712a0`, `0x571380`,
`0x575f92`, `0x57dbd0` and `0x57fc4e`; this does not exclude indirect writes.
A bytewise scan of the executable for the little-endian address finds only
those seven instruction operands, with no additional literal pointer in its
file-backed data. Computed addresses and pointers formed at runtime remain
possible.
The nearby address `0x864efc` is passed to the synchronization wrapper at
`0x579b26`, which adds four and calls `EnterCriticalSection` at `0x6f55dd`;
its proximity alone does not identify a region initializer. No inference about
another executable or an installation's region follows from the initial value.
All ten literal uses of `0x864efc` pass it to the four wrappers
`0x6f55c7`, `0x6f55d2`, `0x6f55dd` or `0x6f55e8`; each adds four and calls
an imported synchronization function. None of those instruction sequences
uses the base plus `0x28`, the region word's offset. The imported routines
and unrelated computed aliases are outside that direct-use observation.
Two other consumers use that word as a table index: `0x5712a0` selects a
language code and `0x571380` selects a country code. Their zero entries at
`0x571320` and `0x5713fc` return `EN` and `US`, respectively
(`0x5712b1`, `0x571391`). Some nonzero entries instead consult the language
getter `0x4ff970`. These are consumers of the word, not evidence that the
language getter writes it.
The immediately preceding word at `0x864f20` has one literal writer,
`fstp dword ptr [0x864f20]` at `0x5778b3`; its four-byte store ends before
the region word. The literal references to the preceding words `0x864f18`
and `0x864f1c` likewise use four-byte accesses. This bounds those direct
writes only and does not exclude aliases or wider stores through another base.
The indexed reference at `0x57a52b` reads a float from `0x864de8 + 4*i`.
Its enclosing loop initializes `i` to zero and stops at four
(`0x57a515–0x57a574`), so this particular indexed access ends at
`0x864df7`, before the queue-name destination and the region word. It is a
read, not an observed region writer.
Another nearby address is the destination `0x864df8` of a queue-name copy at
`0x57ea7b`–`0x57ea84`; the source is a queue entry at `+0xc`, constructed by
`0x57b410`–`0x57b445`. After that unbounded construction copy, the constructor
zeros node `+0x64` (`0x57b458`); the ordinary queue wrapper leaves it zero.
The other wrapper overwrites `+0x64` but sets the little-endian dword at
`+0x68` to 1 (`0x57b58d`–`0x57b594`), leaving byte `+0x69` zero. Thus,
provided these fields remain intact, the later copy from node `+0xc` stops
within 93 bytes, well before the region word 300 bytes after its destination.
The queue lookup `0x5797b0` has three direct callers; their visible writes
are to other fields. This does not prove safety for an overlong input to the
earlier unbounded constructor copy or rule out an unidentified indirect writer.
The pending-list traversal at `0x57e999–0x57e9c0` passes each node to
`0x5735f0`. That helper compares the name and reads offsets `+0x48`, `+0x4c`
and `+0x50`; its writes are to the separate grouping object. Its sort
comparator `0x5735c0` reads node `+0x58`. The actual worker writes node
`+0x70`, `+0x78` and `+0x50`, while its completion callback writes `+0x70`
(`0x57e730–0x57e7d0`, `0x5735e0`). The pool initializer requests 0x7c-byte
nodes (`0x5736d0–0x5736e3`); this limits neither the constructor's unbounded
input nor writes through unidentified aliases.

## Rotation and idle

The initial car yaw is 305.772888 degrees (`0x7f608c`, copied at
`0x4eaf18`). Middle-button horizontal mouse counts are multiplied by 0.5 at
`0x4a5e0e–0x4a5e34`; `0x4d8a60–0x4d8a7a` multiplies that input by frame
seconds and 60, adds it to yaw, and `0x4d8b2a–0x4d8b6e` wraps at 360 degrees.
Thus a count contributes 0.5 degree at 60 Hz. With zero input this path holds
the angle; it does not continuously spin. The transform consumes the yaw at
`0x4a68d2–0x4a69ce`.

A separate idle path arms after more than 300 seconds (`0x4d88c1–0x4d8913`)
and cycles enabled camera and car-yaw presets, with more than 1200 settled
60 Hz ticks between steps (`0x4d8933–0x4d89cf`). Yaw interpolates along the
shortest arc at `0x4a5c76–0x4a5d3a` and `0x4d8a85–0x4d8b09`. Input resets
the idle clock. `src/fe_showroom.c` advances the idle timers using a dedicated
fixed-step showroom simulation clock; driving ticks cannot be used because the
front end pauses driving. Retail uses rounded 1/4000-second input timestamps
at `0x57a0aa–0x57a0c9` and a separate fractional 60 Hz counter with a minimum
one-tick increment per update at `0x57a051–0x57a09f`; The lot camera now applies those quantization rules to the supplied simulation delta; that delta still comes from the fixed-step showroom clock.

The in/out event handler at `0x4a5829–0x4a5893` accepts input only when
byte `0x8363f4` is nonzero. Digital IN/OUT produce negative/positive values
scaled by 1/255; analog INOUT is (byte − 128)/128. `0x4a56d2–0x4a56ea`
forwards changes to mover +0x140. `0x44ce1f–0x44ce43` subtracts input ×
30 × frame seconds from eye Y (+0xa4): full OUT moves away at 30 units/s.
The enabled gate skips the normal eye Y clamp [−6.5, −0.1] and eye Z clamp
[1.2, 5.2] at `0x44ce63–0x44cee0`; no enabled-path limit is established.
Nonzero accepted input resets the idle clock and cancels an armed cycle;
the gate itself blocks preset dispatch at `0x4d8919`, but not idle arming.
The byte is zero in the executable image and has no direct write reference.
A bytewise scan of the executable for its little-endian address finds only the
six literal read operands, not an additional file-backed pointer to the byte.
It does not rule out computed or runtime-constructed pointers.
The adjacent float at `0x8363f0` has literal stores at `0x4d85dc`,
`0x4d85ed`, `0x4d870f`, `0x4d8734` and `0x4eacd5`; each writes four bytes
and ends immediately before the gate. Its literal uses do not pass its address
as a pointer. This does not exclude an indirect or wider overlapping store.
**UNVERIFIED:** indirect activation, enabled-path limits elsewhere, and retail
device binding. The host leaves the gate disabled and exposes no in/out binding.

The other nearby address passed by value is `0x836304`, 0xf0 bytes before
the gate. Its initializer calls the bounded byte-copy helper `0x43dc00` with
count 31 (`0x4bc685–0x4bc68d`), so that call cannot reach the gate. Its
other literal use passes the address to `0x537980` (`0x4b8c01–0x4b8c07`),
whose `0x5377a0` path retains the pointer in a list node at `+8`; the list
lookup compares that field as a string (`0x5377d6`, `0x51cce1–0x51ccee`).
The subsequent list refresh passes each stored pointer to package lookup
`0x52cef0`, then writes the list node and any returned package object rather
than the stored string (`0x5376c0–0x5376d9`). This does not establish all
later users of that retained pointer or rule out other computed addresses.
The nearby word `0x8363dc` is loaded as an object pointer. Its two direct
stores clear it or install the result of a 0x3c-byte allocation followed by
constructor `0x4f3ea0` (`0x4a46a0`, `0x4f41a7–0x4f41d2`); that constructor
returns its input object pointer (`0x4f3eb9`, `0x4f4158`). The traced object
accesses therefore do not use the global word itself as the object's base,
assuming those stores and the allocator result remain intact. Runtime pointer
corruption and unidentified aliases are not excluded.

One nearby absolute pointer is `0x8363a0`, 0x54 bytes before the gate. Its
direct uses include a string copy at `0x4e7890`–`0x4e789a` and comparisons or
clearing at `0x4d6356`–`0x4d637c` and `0x4d6439`–`0x4d6476`. The copy's
source is the short package name at `0x7962e4`; that particular write does not
reach the gate. This does not rule out other indirect writers or activation.

The other nearby copy, to `0x836390` at `0x4a16ac`–`0x4a16b7`, receives
text from `0x83a8b0` through `0x50ced0`. Its owner is constructed at
`0x4bd310`: it clears the first 16 destination bytes and opens a text field
with an empty initial string and limit 12 (`0x4bd34a`–`0x4bd3a2`);
`0x555f80` passes the limit to `0x4ff3b0`, which stores it at field `+0x20c`, and
keyboard insertion checks it at `0x5512f8`–`0x55130d`. The accept event
forwards that field to the copy at `0x54c7f0`–`0x54c82c`. Those particular
keyboard entries cannot reach the gate 100 bytes after the destination; this
depends on the source remaining terminated and does not exclude other indirect
writes or other input paths.
The other address-taking use of `0x836390`, at `0x4e6833`, passes it as a
source to a stack-buffer copy in `0x4bcdd0`–`0x4bcde8`. The copy to the
earlier `0x836304` buffer at `0x4bc676`–`0x4bc68d` has a 31-byte limit;
neither operation writes as far as the gate.


## Checks

The newer capture loads the lot at frame 3733. The streamed UP vertex
capture shows the first rating quads at 3735; their alpha reaches `0xfe`
at 3737. The selection refresh is visible at **3847**, and returns at
**4001**: the acceleration and handling fills and the manufacturer texture change on
those frames (the speed fill remains at its minimum). These are first observed draw changes, not necessarily input frames.
The first set returns through frame 4192; fading quads recur at 4226–4227
and 4264 during exit. The capture ends during the subsequent load.

At frames 3800 and 3900 the ordinary fill quads use
`WHITE16X16_PURE_WHITE` (handle 52729600), ARGB `0xfe315811`. The caps use
`U2_TEMP_SLIDER_FILL_COR` with the same colour; the handles use
`U2_SLIDERBAR_TAB`, `0xfe7f7f7f`. In acceleration, speed, handling order:

| Frame | Fill NDC widths | Widths on 640 canvas | Matching stock ratings |
| --- | --- | --- | --- |
| 3800 | 0.0650, 0.0154, 0.1628 | 20.80, 4.93, 52.10 | PEUGOT: 0.12672, 0.03000, 0.31764 |
| 3900 | 0.0441, 0.0154, 0.1692 | 14.11, 4.93, 54.14 | FOCUS: 0.08597, 0.03000, 0.33013 |

Vertex positions are rounded to four decimal places. The inferred models are
identified by matching all three widths to stock ratings; this is consistent
with the lot order. The widths agree with `164 * rating`. Frame 3800 calls
101835883, 101835729, 101835751 and frame 3900 calls 103538319,
103538165, 103538187 correspond to those bars in the same order.
**UNVERIFIED:** these model identifications are inferred from the bar widths,
not read directly from the capture.

The make image draw is call 101836037 at frame 3800 and 103538473 at
3900. Both span NDC x −0.7 to −0.3 and y 0.4708 to 0.7375, a 128×64
quad on the 640×480 canvas, with ARGB `0xff7f7f7f`. Handles are 393861856
and 104845984, respectively, and their uploaded DXT3 MD5s are
`19e8ae04fdd5e2946d030161be8e7f3c` and
`cdf21fd019ed1613d1fe158fd1cd7040`. The texture-name table has no name for either upload, but hashing the 8192
level-zero DXT3 bytes of the installed textures selected by the full keys
`CARSELECT_MANUFACTURER_PEUGEOT` and `CARSELECT_MANUFACTURER_FORD` gives
those same MD5s, respectively. The existing authored placement and binding
agree.

The index contains a first car shader draw in 505 of frames 3759–4264;
frame 4017 has no such draw. In every one, register 14's first three terms
are `(0.58455, 0.81135, 0)`: no per-frame yaw change is observed. The first
three terms of projection registers 10–13 also remain constant across those
505 draws, while their fourth terms change, including the entry animation and
selection changes. These are rounded indexed constants and describe the
observed car draw, not proof that every independent camera parameter is fixed.
The lot implementation's no-input yaw and selected-car positioning are
consistent with this observation.

In an earlier capture, zero-based frame 1200, UP draws 3895063, 3895085 and
3895107 use `U2_TEMP_SLIDERBG`; their NDC widths are 0.8 (256 units on a
640-wide canvas). Draws 3896460 and 3896592 use `WHITE16X16_PURE_WHITE`
and span x = -0.8625 to -0.7425 and -0.7425 to -0.7243 respectively;
draw 3896669 uses `U2_SLIDERBAR_TAB` and spans -0.7706 to -0.7206.
Texture identities are from `texnames_SPEED2.tsv`; positions are from
`vtx.py`. This frame contains adjacent fill segments, so it does not by
itself establish the ordinary single-fill mapping or selected car.

`make car-rating-test fe-lot-test fe-showroom-camera-test` checks retail rating
vectors, lot package bindings and bar layout, logo selection, manual yaw, and
idle cycle behavior. The lot test exercises package-dependent checks when the
retail data root is available. No game execution is needed.
