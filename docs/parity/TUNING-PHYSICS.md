# Career tuning physics trace — partial

Status: **incomplete**. This records the static trace recovered so far; it does
not establish every requested consumer, interval, or special setter formula.
Addresses are retail VAs in `speed2.nocd12.exe`; data in the executable may be
runtime-initialised. No game execution was used. The starting save and UI trace
is `../wt-dyno/docs/parity/CRIB-DYNO.md`.

## Record and application

The five slots are Circuit, Drag, Drift, Street X and URL Race, not five
different parameter types (slot names `0x557410–0x55760b`; five copies
`0x50fae0–0x50fc1a`). Each is 41 bytes: IDs 0–22 occupy one byte each,
then IDs 23 and 24 occupy nine bytes each (`0x59aeea–0x59af2a`). A byte b
reads as `clamp((b-100)/100,-1,1)` (`0x59aee0–0x59af71`); initialization
uses 100 (`0x59afe0–0x59affb`).

During configuration `0x5b4dc0–0x5b4e1f` builds the effective block and,
when tuning descriptors exist, calls `0x5b4780`. For available scalar IDs
that routine first captures the effective baseline B (`0x5b47f0–0x5b4867`),
then computes `B + normalized * (high - low)` (`0x5b48f5–0x5b4927`).
It applies available forward gears a second time after the first pass
(`0x5b495e–0x5b4a24`); availability is gated by descriptor and actual gear
count (`0x5b480c–0x5b4831`). Each curve point similarly starts from its
captured baseline and its own interval (`0x5b4ab0–0x5b4b52`). After the
curve passes, the routine compares the primary-curve sum with its pre-curve
sum and conditionally calls `0x59b3c0`, which distributes a correction across
the nine primary points (`0x5b4a2a–0x5b4a4f`, `0x5b4b6d–0x5b4ba5`,
`0x59b3c0–0x59b45f`). The threshold and all rounding details have not been
verified. Do not equate the interval with the actual output range: special
setters and coupling can further change the result.

## Range selection

`0x59ae40` selects the highest signed grade among applicable descriptors
matching the ID, based on installed part. Each descriptor is 24 bytes, with
part reference +0, grade +4, ID +5, rule +6 and floats +8/+0xc
(`0x59ae40`, `0x5b29eb–0x5b2b35`). The table comes from GLOBALB chunk
`0x34a1a` (`0x512d54–0x512d60`). `0x5b2980` also obtains the current
car/part interval and baseline from `0x5aca50` and `0x5a79f0`
(`0x5b29a7–0x5b29ca`); curve bounds have an additional adjustment via
`0x5ace80` (`0x5b29ce–0x5b29e6`). Rule 1 offsets baseline by descriptor
bounds and clips to the available interval (`0x5b2af0–0x5b2b27`); rule 4
uses descriptor bounds directly (`0x5b2b29–0x5b2b35`). Rules 0, 2 and 3
have additional directional and ID-dependent clipping (`0x5b29eb–0x5b2aee`).
Their finite-input equations are recorded below; installed-part/car intervals
remain incomplete. Display conversion may swap endpoints (`0x5b2b37–0x5b2b74`).

Examples of rule-4 descriptor intervals, not guaranteed final physics
ranges: IDs 16, 17, 18 grades 1/2/3 are respectively `1..3/1..7/1..11`,
`0.4..0.6/0.25..0.75/0.1..0.9`, and
`0.4..0.6/0.325..0.675/0.25..0.75` (GLOBALB.BUN file offsets
`0x76122c–0x7612bb`, `0x761574–0x7615bb`; selection `0x59ae40`, rule
`0x5b2b29`).

## Effective fields and candidate OpenUG2 inputs

E offsets below are relative to the configured retail block passed to
`0x59b200`, **not** to the 0x890-byte car row; the base subrecord starts at
row +0x110 (`0x5b4790–0x5b47ad`). The labels follow the language lookup
`0x50fe90`, while the address selector is `0x59b200–0x59b355`. Target names
are candidate mappings [inferred] from the corresponding effective fields and
existing cleanroom specifications; they do not prove an integration exists.

| ID | Label | E field selected by retail | Candidate OpenUG2 input |
|---|---|---|---|
| 0, 4 | front/rear springs | `+0x174`, `+0x194` (`0x59b216`, `0x59b240`) | `CtCar.axle[].stiffness`, `src/contact.h:7`; spring force `src/contact.c:56` |
| 1, 5 | front/rear shocks | `+0x178+4i`, `+0x198+4i` (`0x59b222`, `0x59b24c`) | `CtAxle.d_positive`, `d_nonpositive`, `src/contact.h:7`; `src/contact.c:56` |
| 2, 6 | front/rear sway | `+0x180`, `+0x1a0` (`0x59b234`, `0x59b25e`) | `CtAxle.antiroll`, `src/contact.h:7`; `src/contact.c:56` |
| 3, 7 | front/rear lowering | wheel mount `+0x18+0x30i`, `+0x78+0x30i` (`0x59b26a`, `0x59b27f`) | `CtCar.mount`, `src/contact.h:9`; geometry `src/contact.c:68` |
| 8 | steering ratio | `+0x270` (`0x59b294`) | `LatCar.gain`, `src/lateral.h:7`; legacy `N2PhysicsAttr.steer_ratio`, `src/physics.c:325` |
| 9 | final drive | `+0x1b8+4i` (`0x59b300`) | `DrvCar.final_front`, `final_rear`, `src/drivetrain.h:68`; legacy `N2GearboxAttr.final_drive`, `src/nfsu2.h:3303` |
| 10–15 | forward gears | `+0x1b0+4*ID` (`0x59b312`) | `DrvCar.ratio[2..7]`, `src/drivetrain.h:73`; legacy `N2GearboxAttr.forward`, `src/nfsu2.h:3303` |
| 16, 17 | nitrous depletion / torque | `+0x2a0`, `+0x2ac` (`0x59b2f4`, `0x59b2e8`) | `DrvCar.nos_capacity`, `nos_torque`, `src/drivetrain.h:80` |
| 18 | brake bias | `+0x27c` (`0x59b2dc`) | `BrkCar.rear_share`, `src/braking.h:9`; distribution `src/braking.c:14` |
| 19, 20 | front/rear tire grip | `+0xdc/+0xe0`, `+0xfc/+0x100` (`0x59b320`, `0x59b33c`) | `DrvCar.mu_peak[]`, `mu_slide[]`, `src/drivetrain.h:65` |
| 21, 22 | front/rear downforce | `+0x264`, `+0x268` (`0x59b2c4`, `0x59b2d0`) | `ResCar.front`, `rear`, `src/resistance.h:9`; `src/resistance.c:40` |
| 23, 24 | ECU/turbo curves | `+0x200+4i`, `+0x224+4i`, i=0..8 (`0x59b2a0`, `0x59b2b2`) | `DrvCar.torque_primary[]`, `torque_secondary[]`, `src/drivetrain.h:76`; legacy `N2PhysicsAttr.torque[]`, `src/physics.c:416` [inferred; composition matters] |

`0x5b3fa0` includes separate paired-field, gear and curve paths
(`0x5b3ffe–0x5b413e`); its scalar argument is not simply written to all listed
fields. In particular the paired path normalizes against one pair's bounds and
interpolates both entries (`0x5b3ffe–0x5b408c`), while another path subtracts
the argument from each baseline field (`0x5b40d3–0x5b4113`). The switch
assignments and transformations are traced below, with remaining uncertainties
noted there. The unique upgrade routine adds the same enabled secondary contribution to both primary
and secondary samples (`0x5998da–0x599923`), so blindly summing both after
composition risks double counting. See `docs/cleanroom-driving-physics/test350z-effective/SPEC.md:30`
for the separate bounded, no-manual-tuning composition contract.

## Outstanding evidence

The tables immediately above and below are the slider-to-field and range
index: IDs 0–24 cover the sliders, while IDs 23 and 24 each have nine saved
point bytes. The event slots do not denote vehicle classes. For an installed
grade, the numerical nitrous intervals are `[1,3]`, `[1,7]`, `[1,11]` for
ID 16 and `[.4,.6]`, `[.25,.75]`, `[.1,.9]` for ID 17; brake bias ID 18 is
`[.4,.6]`, `[.325,.675]`, `[.25,.75]` (grades 1–3 respectively). These
are descriptor intervals selected by rule 4 (`0x5b2b29–0x5b2b35`), not
vehicle classes; the paired nitrous setter can subsequently move the other
field. Other numerical limits depend on the actual source row and baseline,
and the grade-dependent values in the descriptor table are not themselves
the final slider endpoints.

For example, ID 9 at grade 3 uses rule 0, `a=-.2`, `b=.4`. If a car's
stock and upper final-drive source values are 4 and 4.5, and its captured
baseline is 4, its transformed envelope and final interval are `[3.8,4.9]`.
With an upper source of 5.5 instead, they are `[3.8,5.9]`. These are
synthetic examples of `0x5acd58–0x5acd7a`, `0x59b1c6–0x59b1d3`, and
`0x5b2a95–0x5b2aee`, not measurements of retail cars. The host regression
checks both values reach the drivetrain.

The descriptor rows, rule 0/2/3 equations and car-dependent envelope sources
are traced below (selection `0x59ae64–0x59ae87`, envelope `0x59b160`, interval
`0x5b2980`). Individual per-car bounds and all runtime consumers are not
established by that table. The candidate OpenUG2 fields above are not proof
that its current physics consumes career tune bytes. This document is not a
complete parity specification.

## Runtime integration and class-dependent limits

The five saved configurations are event slots, not car classes. The interval
selector reads the selected car row and installed descriptor; the traced
selection at `0x59ae40–0x59ae87` and envelope construction at
`0x5aca50–0x5acdbf` do not establish a separate class-indexed bounds table.
The grade-specific descriptor limits and per-car source offsets below are the
recoverable range specification; the installed baseline and rules determine
the final interval. **TODO (`0x5aca50–0x5ace80`, `0x5b2980–0x5b2b89`):**
resolve numeric intervals for each car and any additional class-specific
selection before claiming ranges for car classes. Curve point constraints and
gear conversions also depend on the composed configuration.

The port routes the saved record and installed descriptors through the career
setup into the Stage 1–5 readers. Suspension and tire pairs feed the contact
forces, lowering feeds wheel geometry, steering feeds lateral steering, final
drive and gear ratios feed the drivetrain, nitrous feeds bottle and engine,
brake bias feeds brake distribution, aero feeds resistance, and ECU/turbo
curves feed engine torque. The detailed retail addresses and limits are in
the tables and integration traces in this document; these mappings do not
resolve the remaining backend and composition uncertainties.

For tire IDs 19 and 20, the getter removes unique contributions while capturing
the baseline (`0x5a7da4–0x5a7dd3`) and the setter restores them around its
write (`0x5b414f–0x5b416c`). The port applies the paired grip tuning before
adding the unique tire fields, so the two grip contributions survive tuning.
This ordering does not establish exact rounding parity for the remove/reapply
sequence. **TODO (`0x5aca50–0x5ace80`, `0x5b2980–0x5b2b89`):** numeric
per-car and car-class intervals remain unverified; the symbolic envelopes
and grade-dependent descriptor ranges below must not be presented as such.

A centered byte is still applied when its descriptor is available:
`0x5b4870–0x5b4911` tests descriptor availability and reads the saved value,
without a centered-byte shortcut. The subsequent setter may clamp the baseline
(`0x5b3f1c–0x5b3f67`). Career setup must therefore retain tuning even if all
41 bytes are 100; otherwise, for example, an out-of-range brake baseline
escapes the selected rule-4 interval.

The two forward-gear passes test availability independently for each ID and
skip IDs beyond the installed gear count (`0x5b4870–0x5b48be`,
`0x5b4963–0x5b49aa`). The current port instead requires all six gear
descriptors before applying any of them (`src/drive_stage1.c`, `tune_gears`).
The shipped descriptor rows listed below install all six together, but that
guard is not established for arbitrary descriptor data. **TODO
(`0x5b2ed0–0x5b3055`, `0x5b2980–0x5b2b89`):** trace bounds used by the
recursive setter when a neighboring gear has no applicable descriptor before
changing the guard. The interval helper itself returns without writing its
output pointers if descriptor lookup fails (`0x5b2995–0x5b29a1`, `0x5b2b8c`),
so the caller's initialization matters in that case. The nitrous port
likewise requires both descriptors; the shipped rows share a component, while
the behavior with only one available
remains **TODO (`0x5b3100–0x5b31d7`)**.

## Further trace: descriptor data and interval arithmetic

The chunk header is at GLOBALB.BUN file offset `0x76114c`; the first
24-byte descriptor is at `0x761154` (the chunk is not an executable VA).
The part column below is the component index as stored in the file; the loader
must resolve it before `0x59ae40` tests the selected byte at
`component_index + selection + 0x50` (`0x59ae64–0x59ae84`). Each row lists
`grade:component:rule:(a,b)`; endpoints are decimal renderings of binary32
values. Missing grades have no descriptor in this table. Selection is highest
applicable grade, not a sum of the rows (`0x59ae76–0x59ae87`).

| ID | Descriptor rows (GLOBALB.BUN file offset of first row) |
|---|---|
| 9 | `1:08:1:(-.05,.1)`, `2:09:1:(-.1,.2)`, `3:0b:0:(-.2,.4)` (`0x761154`) |
| 10–15 | grade 3 component `0b`, rule 1: ID 10 `(-.8,1)`, 11 `(-.6,.8)`, 12 `(-.4,.6)`, 13 `(-.3,.4)`, 14 `(-.1,.25)`, 15 `(0,.1)` (`0x76119c–0x761214`) |
| 16 | `1:0c:4:(1,3)`, `2:0d:4:(1,7)`, `3:0e:4:(1,11)` (`0x76122c`, `0x76125c`, `0x76128c`) |
| 17 | `1:0c:4:(.4,.6)`, `2:0d:4:(.25,.75)`, `3:0e:4:(.1,.9)` (`0x761244`, `0x761274`, `0x7612a4`) |
| 24 | `1:1a:1:(-.03,.015)`, `2:1b:1:(-.035,.02)`, `3:1c:1:(-.04,.025)` (`0x7612bc–0x7612ec`) |
| 0, 4 | grades 1/2/3, components `1d/1f/23`, rule 2: `(-.2,.1)/(-.3,.1)/(-.4,.2)` (`0x761304`, `0x761334`, `0x7613c4`, `0x7613f4`, `0x76149c`, `0x7614cc`) |
| 1, 5 | grades 1/2/3, components `1d/1f/23`, rule 2: `(-.2,.1)/(-.3,.1)/(-.4,.1)` (`0x76131c`, `0x76134c`, `0x7613dc`, `0x76140c`, `0x7614b4`, `0x7614e4`) |
| 3, 7 | grades 1/2/3, components `1d/1f/23`, rule 2: `(-.1,.1)` at all grades (`0x761364`, `0x76137c`, `0x761424`, `0x76143c`, `0x7614fc`, `0x761514`) |
| 2, 6 | grades 1/2/3, components `1e/20/25`, rule 2: `(-.15,.1)/(-.15,.1)/(-.15,.2)` (`0x761394`, `0x7613ac`, `0x761454`, `0x76146c`, `0x761544`, `0x76155c`) |
| 8 | `2:24:1:(-.05,.05)`, `3:23:1:(-.1,.1)` (`0x761484`, `0x76152c`) |
| 18 | `1:28:4:(.4,.6)`, `2:29:4:(.325,.675)`, `3:2c:4:(.25,.75)` (`0x761574–0x7615a4`) |
| 23 | `1:30:1:(-.06,.03)`, `2:2e:1:(-.07,.04)`, `3:33:1:(-.08,.05)` (`0x7615bc–0x7615ec`) |
| 19, 20 | grades 1/2/3, components `35/36/37`, rule 2: `(0,0)` (`0x761604–0x76167c`) |
| 21, 22 | grades 1/2/3, front components `38/39/3a`, rear `41/42/43`, rule 2: `(-.15,0)/(-.15,0)/(-.15,.1)` (`0x761694–0x76170c`) |

For finite values, let initial car-dependent envelope be `[l,h]`, descriptor
floats `(a,b)`, and `d=h-l`. The helper `0x59b160` transforms the envelope:

* rules 0/1: `[l+a,h+b]` (`0x59b1c6–0x59b1d3`);
* rules 2/3: `[l+d*a,h+d*b]` (`0x59b1da–0x59b1ea`);
* rule 4: `[min(l,a),max(h,b)]` (`0x59b19d–0x59b1bb`; min/max helpers
  `0x401070/0x401050`).

Then `0x5b2980` uses the resulting `[L,H]`, captured scalar/point baseline
`B`, and `D=H-L`. Its interval before optional display conversion is:

* rule 0, ID 3/7/9: `[max(L,B-b),H]`; other IDs: `[L,min(H,B+b)]`
  (`0x5b2a95–0x5b2aee`; direction `0x59b6c0`).
* rule 1: `[max(L,B+a),min(H,B+b)]` (`0x5b2af0–0x5b2b27`).
* rule 2, ID 3/7/9: `[max(L,B-D*b),H]`; other IDs:
  `[L,min(H,B+D*b)]` (`0x5b29eb–0x5b2a64`).
* rule 3: `[max(L,B+D*a),min(H,B+D*b)]` (`0x5b2a69–0x5b2a93`).
* rule 4: `[a,b]` (`0x5b2b29–0x5b2b35`).

The formula uses the post-helper envelope; descriptor offsets therefore appear
both in the envelope and in the clipping stage. A degenerate interval gets
its upper endpoint increased by binary32 `0.01` (`0x5b2b76–0x5b2b89`,
constant `0x78425c`). The executable contains no rule-3 row in this asset;
its behavior is still present in code. The slider's pre-set requested value is
`B + clamp((byte-100)*0.01,-1,1)*(high-low)`; the nominal requested extrema
are therefore `B ± (high-low)`, not necessarily the interval endpoints
(`0x59aee0–0x59af71`, `0x5b4916–0x5b4927`). Subsequent setters may clamp or
couple this value.

Envelope inputs come from the selected car's source subrecord S (row +0x110),
not fixed universal constants. `0x591320` expands an envelope to include a
value. Before `0x59b160`, `0x5aca50` builds it from:

| IDs | Initial envelope source, relative to S |
|---|---|
| 0,4 | min/max of `+174,+194,+5c4,+5e4` (`0x5acad5–0x5acb19`) |
| 2,6 | min/max of `+180,+1a0,+5d0,+5f0` (`0x5acb21–0x5acb65`) |
| 3,7 | min/max of `-S[+604],-S[+608],0` (`0x5acc58–0x5acc92`) |
| 8 | min/max of `+270,+5bc` (`0x5acb6d–0x5acb8f`) |
| 9 | min/max of `+1b8,+3d8` (`0x5acd58–0x5acd7a`) |
| 10–15 | transformed constants read at `0x7a1ad4` and `0x7a1ad0`, via `0x59b5c0` (`0x5acd7f–0x5acda2`); final interval also depends on current transmission |
| 16 | `1..11` (`0x5acda4–0x5acdb2`, constant `0x7a2380`) |
| 17 | `.1.. .9` (`0x5acdb4–0x5acdbc`) |
| 18 | `0..1` (`0x5acb97–0x5acba7`) |
| 1,5 | individual damping endpoints `S[178+4i]`, `S[5c8+4i]`, rear `S[198+4i]`, `S[5e8+4i]`; each descriptor is applied before selecting a pair or its mean (`0x5a7cb0–0x5a7d8d`) |
| 19,20 | individual grip endpoints front `S[dc/e0]` and `S[54c/550]`, rear `S[fc/100]` and `S[56c/570]`; each descriptor is applied before selecting a pair or mean (`0x5a7b80–0x5a7c99`) |
| 21,22 | min/max over both axles: `S[264]`, `S[264]+S[590]+S[5a0]`, `S[268]`, `S[268]+S[594]+S[5a4]` (`0x5acbac–0x5acc12`) |
| 23,24 | nine-point min/max, source and upgrade curves, followed by nonnegative clipping and the point-dependent constraint `0x5ace80` (`0x5acc9a–0x5acd53`, `0x5b29ce–0x5b29e6`); the cap equation is detailed below |

For 1/5/19/20, the pair-specific helper returns directly from `0x5aca50`
(`0x5acc1a–0x5acc53`), so applying `0x59b160` a second time would be wrong.
These equations provide the car dependence symbolically; numeric results need
the actual car row and installed components.

## Further trace: writes, coupling and consumers

The setter dispatch is a byte-indexed switch at `0x5b3ff0–0x5b3ff7`,
with table `0x5b4178` and index map `0x5b4194`:

| IDs | Setter behavior |
|---|---|
| 0,2,4,6,8,18,21,22 | Write the scalar returned by `0x5b3ee0` to the selected E field (`0x5b4127–0x5b413c`); that helper first clamps the request to the interval (`0x5b3f1c–0x5b3f67`, called at `0x5b46a0–0x5b46bb`). |
| 1,5,19,20 | The caller first clamps the request to the selected descriptor interval. The paired setter then clamps that value to the mean car envelope and maps its fraction independently onto each element's car envelope (`0x5b3f1c–0x5b3f67`, `0x5b3ffe–0x5b408c`, `0x5aca50`, `0x5a7b80`, `0x5a7cb0`). With mean envelope `[m0,m1]`, element envelope `[li,hi]`, and the caller-clamped value x, the write is `li + (hi-li)*(clamp(x,m0,m1)-m0)/(m1-m0)`. Degenerate pair behavior has not been resolved. |
| 3,7 | Each of the two axle wheel-mount z fields becomes its original source S value minus the requested lowering (`0x5b40d3–0x5b4113`); the getter returns original front wheel mount minus effective mount (`0x5a7e73–0x5a7ea7`). |
| 9 | Write the requested final-drive value to both `E+1b8` and `E+1bc` (`0x5b40ac–0x5b40c2`, `0x5b412c–0x5b413c`). |
| 10–15 | `0x5b3060` snapshots the six ratios, invokes recursive constraint routine `0x5b2ed0`, zeroes unused forward slots according to `E+1c8`, then writes all six back (`0x5b3060–0x5b30e9`). The recursion and its 0.05 spacing are detailed below. |
| 16,17 | `0x5b3100` writes selected value x and writes the other value as `B_other - (x-B_selected)*(H_other-L_other)/(H_selected-L_selected)`, using the captured baselines and the two `0x5b2980` interval widths (`0x5b310c–0x5b31d7`). The later integration trace covers runtime bottle consumption. |
| 23,24 | `0x5b2c00` clips the edited point and may distribute changes to other points when its flag is set (`0x5b2c23–0x5b2db2`). For ID 23, it writes the edited ECU component plus the retained secondary curve to primary `E+200` (`0x5b2db8–0x5b2df6`). For ID 24, it replaces secondary `E+224` and adjusts primary by the same secondary delta (`0x5b2e02–0x5b2ebd`). The configuration loop passes the no-propagation flag (`0x5b4b1b–0x5b4b52`). |

## Forward gear setter `0x5b3060`

For finite values, let `r[id]` be the six current ratios, IDs 10–15, and
`[L(id), H(id)]` the unconverted interval returned by `0x5b2980`. The setter
copies these ratios into a temporary array, calls the following recursive
operation, then writes all six to `E+0x1b0+4*id` (`0x5b306c–0x5b30e9`):

1. For request `x` at `id`, calculate `c=clamp(x,L(id),H(id))`. If `x` equals
   the old `r[id]`, return zero without changing it (`0x5b2ed0–0x5b2f4f`).
2. Set residual `d=x-c`. If `x>r[id]`, choose neighbor `id-1` if it exists;
   if `x<r[id]`, choose `id+1` if it exists (`0x5b2f52–0x5b2f92`).
3. For the lower-numbered neighbor, request `max(r[id-1],x+0.05)` if
   `r[id-1]<x+0.05`. For the higher-numbered neighbor, request
   `min(r[id+1],x-0.05)` if `r[id+1]>x-0.05`. Recursively add the neighbor's
   returned residual to `d` (`0x5b2f98–0x5b303e`; spacing constant
   `0x7a1acc`).
4. Write `r[id]=x-d` and return `d` (`0x5b303f–0x5b3055`). Thus bounds
   that prevent a neighbor moving can push the originally edited ratio back;
   ordering and 0.05 spacing are targets, not unconditional postconditions
   for arbitrary starting ratios or incompatible intervals. The recursion
   follows one direction and stops at ID 10 or 15.

After recursion, slots with zero-based forward index at least `E[+0x1c8]`
are zeroed before writeback (`0x5b30a5–0x5b30c3`). Recursion itself visits
the six slots before this clearing. The application pass repeats available
gear setters (`0x5b495e–0x5b4a24`).

## Nitrous setter `0x5b3100`

For selected ID `s` in 16/17, let `o` be the other ID, `B` the captured
baseline and `W=H-L` the corresponding unconverted `0x5b2980` interval
width. The writes are

`E[s]=x; E[o]=B[o] - (x-B[s])*W[o]/W[s]`

(`0x5b310c–0x5b31d7`). Neither write is clamped in this routine; `x` is
the value passed to it, and coupling uses captured baselines, not the other
field's current value. The interval helper expands equal endpoints by 0.01
(`0x5b2b76–0x5b2b89`), though non-finite inputs remain uncharacterized.
ID 16 addresses `E+0x2a0`, ID 17 `E+0x2ac` (`0x59b2e8–0x59b2f9`).
The setter performs no reciprocal, time or torque-unit conversion: both
values are stored directly in the effective block's native representation.

The UI labels ID 16 depletion and ID 17 torque. The runtime consumers below
establish capacity in seconds and a multiplier on the active nitrous torque
curve. An enabled unique nitrous upgrade additionally adds source `+0x2b8`
to `E+0x2ac` during composition (`0x59981c–0x59982f`).

## ECU and turbo curve setter `0x5b2c00`

Let `P[i]=E[+0x200+4i]`, `T[i]=E[+0x224+4i]`, and the getter samples
`C[i]=P[i]-T[i]` for ID 23 or `C[i]=T[i]` for ID 24
(`0x5a7e3d–0x5a7e57`, `0x5a7ead–0x5a7ec0`). The setter snapshots all
nine, computes raw `delta=x-C[k]`, and sets
`C[k]=clamp(x,L(k),H(k))` using `0x5b2980` (`0x5b2c10–0x5b2c79`).
If raw `delta` is exactly zero it returns without writes (`0x5b2c7d–0x5b2c8c`).

With propagation disabled, all other `C[i]` remain as captured. With it
enabled and `abs(delta)>1e-7`, the editor visits offsets `+1,-1,+2,-2,...`
from `k`, skipping out-of-range points. It maintains `remaining=delta`:
for the first nine entries of the runtime table at `0x7fc674`, propose
`delta*table[j]`, limited to at most `remaining` for positive remaining or
at least `remaining` for negative remaining; for later entries propose
`-remaining`. For each in-range point, clamp `C[i]+proposal` to its own
interval and add its actual change to `remaining`; stop when its absolute
value is at most `1e-7` or the 20-entry table is exhausted
(`0x5b2c92–0x5b2db2`; epsilon `0x7a0354`). The table cursor advances only
when an in-range point is processed. The initial remaining value is the raw
request delta, not the clamped edited-point change. The writable table's
runtime weights have not been established, so numerical propagated samples
cannot be recovered from the on-disk image alone.

Finally, for every point ID 23 writes `P[i]=C[i]+T[i]`; ID 24 writes
`P[i]=P[i]-T[i]+C[i]` and `T[i]=C[i]` (`0x5b2db8–0x5b2ebd`).
The latter preserves the ECU component while replacing turbo. These equations
describe the effective block during the setter's composition context; the
outer lazy composition can remove/reapply unique effects. An enabled unique
secondary upgrade adds its source `+0x318+4i` to **both** `P[i]` and `T[i]`,
while other unique curve additions affect primary (`0x5998a0–0x599923`).
Consequently `P-T` excludes that shared secondary addition, and adding the
two effective curves as independent torque contributions double counts it.
Configuration invokes this setter with propagation disabled for each point,
then may apply the separate primary-sum correction described below
(`0x5b4b1b–0x5b4ba5`).

The curve getter for ID 23 returns primary minus secondary
(`0x5a7e3d–0x5a7e57`; switch map `0x5a7f00/0x5a7f14`), making the ECU
component distinct from already-composed primary torque. After both curve
passes, if the absolute primary-sum difference exceeds `0.001` (binary32
`0x78435c`), `0x59b3c0` adds one ninth of the difference to every primary
point (`0x5b4b6d–0x5b4ba5`, `0x59b3c0–0x59b45f`, constant `0x79da34`).
This final correction does not itself clamp the points. The editor's optional
propagation uses a table at `0x7fc674–0x7fc6c3` and an epsilon at `0x7a0354`
(`0x5b2c92–0x5b2db2`); the table is in writable data, so its on-disk contents
alone do not establish its runtime contents.

In the inspected image, the first eight words at `0x7fc674` are floats
`0.25, 0.25, -0.25, -0.25, -0.25, -0.25, -0.25, -0.25`; the ninth word
at `0x7fc694` is integer bit pattern `3`, which would be read as a subnormal
float if the cursor reached it. The loop can revisit points after alternating
through the offsets, and at or beyond `0x7fc698` it uses `-remaining` instead of
loading a weight. A bytewise scan of the code for every address in
`0x7fc600–0x7fc697` found the `0x7fc674` reader and an immediate reference
to `0x7fc694` in `0x5a80d0`; that function returns the latter address and is
slot `+0x20` of vtable `0x7a20c4`, installed by `0x5a7f30`. One generic
virtual call at `0x5aa4e4` discards its returned pointer, but other virtual,
computed or bulk writes have not been excluded. These are image values, not
proof of the runtime weights.
Searching the whole inspected file, rather than only its code region, for
the exact little-endian addresses `0x7fc674` and `0x7fc694` finds only the
two instruction operands at `0x5b2caa` and `0x5a80d1`. This also finds no
literal copy of either pointer in file-backed data; pointers formed from
other bases at runtime remain possible.
The constructor's object is also linked into the integrator's list by
`0x5b5d6d–0x5b5d9d` and `0x5b6d9f–0x5b6dcf`. In the observed integrator
path, `0x5aa480` obtains a count of 32 from slot `+4`, an object-local
destination at object `+0x20` from slot `+0xc`, and calls the weight-adjacent
pointer getter through slot `+0x20`. The subsequent updates use the local
destination, not the returned global pointer (`0x5aa4c6–0x5aa567`,
`0x5a80b0–0x5a80d5`). This accounts for that list-based caller but does
not rule out other uses of the global address.
Scanning code immediates back to `0x7fc600` finds no preceding base in that
range. The nearest preceding referenced base is `0x7fc394`; `0x5a7830`
selects one of three records at stride `0x144` and passes it as the source
to `0x5a7530` (`0x5a7830–0x5a7882`). Its furthest source read is `+0x54`,
ending at `0x7fc673` for the highest indexed record; its writes use the
separate destination argument (`0x5a7530–0x5a7670`). That observed indexed
path therefore does not write the weight words.
The interactive setter `0x5b4670` calls `0x5b3fa0`, whose curve dispatch
passes propagation flag 1 to `0x5b2c00` (`0x5b46a0–0x5b46bb`,
`0x5b4093–0x5b40a2`). This differs from the saved-record application, which
calls the point setter with propagation disabled.
After the interactive setter returns, `0x5b4670` reads and exports all nine
points for the selected curve (`0x5b4754–0x5b4777`). For each point,
`0x5b3ee0` clips its physical value to the point interval and computes
`(value - captured_baseline) / (high - low)` (`0x5b3ee0–0x5b3f82`).
`0x59af80` multiplies by 100, adds 100.5, converts to an integer, clamps to
0–200, and writes the byte at record offset `23+i` or `32+i`
(`0x59af80–0x59afd3`). This connects propagated values to all nine stored
bytes, but the runtime weight source and precise rounding remain relevant.
`tune_curve_propagate` implements the bounded point sequence for caller-supplied
weights and intervals, and `tune_curve_export` encodes the resulting nine
values for caller-supplied baselines. They are host helpers; the editor does
not yet supply the runtime weights or use them. The helpers reject nonfinite
inputs and use host floating-point arithmetic, so exceptional behavior and
exact x87 rounding are outside their verified scope.
For the graph editor, `0x557921–0x557956` constructs the object whose vtable
`0x79beb8` maps slot `+0x20` to `0x522f10`. Its initializer obtains each
point's display bounds through `0x5b2ba0` and `0x5b2bd0`, and the node
builder sets its step to `0.1 * (display_high - display_low)`
(`0x5506a0–0x55077a`, `0x549f7c–0x549f8d`). The initializer substitutes
1 for an unavailable or zero high bound and 0 for an unavailable low bound
(`0x5506a0–0x550726`). The handler applies that step
through `0x5101e0` or `0x510240`, then passes the selected point and value
through `0x522500` to `0x5b4670` with display conversion enabled
(`0x522f20–0x522f61`, `0x522518–0x522530`). The port's current one-byte
graph edit does not reproduce this physical step and propagation path. After
the change, the graph calls its slots `+8` and `+0xc`; the first walks all
nine nodes and reloads their converted values from the updated record, and
the second refreshes their visual positions (`0x522f66–0x522f71`,
`0x522e30–0x522e9f`, `0x531270–0x5312b6`).

The point-envelope function `0x5ace80` collects the nine stored baselines,
raises the upper bound to at least their maximum, and applies an additional
rpm-dependent upper restriction before clamping bounds nonnegative
(`0x5ace80–0x5ad21c`). It constructs a nine-sample lookup with
`0x5ac980`, and computes point rpm from `E+1f0`, `E+1f8`, point index and
`0.125` (`0x5ad157–0x5ad190`). The cap equation and the port’s finite-input implementation are described below.

The connection to vehicle simulation is more direct than a later opaque copy.
The constructor `0x5b5cc0` keeps a pointer to E at object `+0x54`
(`0x5b5cfc–0x5b5d16`). For each wheel it passes `E+0x10+0x30*i`,
`E+0xd0+0x20*(i/2)`, and `E+0x270` to `0x5a8160`
(`0x5b5e30–0x5b5e76`), and `E+0x170+0x20*(i/2)` to `0x5a86c0`
(`0x5b5eb9–0x5b5ee0`); the constructors retain these pointers
(`0x5a818f–0x5a81e4`, `0x5a86dd–0x5a871e`). The engine constructor is
passed `E+0x1f0` (`0x5b5fa7–0x5b5fb7`) and retains pointers to its nine
primary and secondary samples at `E+0x200` and `E+0x224`
(`0x5aa5be–0x5aa632`). The gearbox constructor receives `E+0x1b0`
(`0x5b6078–0x5b607f`). The configuration is rebuilt at
`0x5b60bf–0x5b6134` under the shown object condition; the wheel and engine
objects retain pointers, so they observe the block used by the rebuild.
The remaining downstream force formulas require direct retail verification;
the nitrous consumer is traced below.

A selected record reaches the setup object through `0x516ac0`: it copies
41 bytes from saved car body `+0x348+0x29*slot` to destination `+0x398`,
then calls `0x639ce0` (`0x516ae0–0x516b16`). Its wrapper `0x516ca0`
receives the slot as a caller argument (`0x516ca0–0x516cba`); saved-car
wrapper adds `+0x18`, yielding object `+0x360+0x29*slot`. Which race-mode
caller supplies which slot is not established by this function alone.

A further retail read of an object whose first pointer supplies a block with
`+0x2a0` and `+0x2a4` occurs at `0x591cd0–0x591d59`. It converts `+0x2a0`
with `round(4000*x+0.5)` to two integer counters and, when `+0x2a4 > 0`,
converts `4000*x/+0x2a4+0.5` to a third counter (`0x591cd7–0x591d41`,
constants `0x784264`, `0x784260`). Related counter reads and updates occur at
`0x592483–0x592858`; the gauge and runtime engine paths connect these
counters to nitrous duration and strength as described below.

## Baseline snapshot and direction

`0x5a79f0` reads the previously captured baseline snapshot on the tuning
object: scalar ID `i` at object `+0x40+4*i`, ECU points at `+0x9c+4*i`,
 turbo points at `+0xc0+4*i`. For IDs 0/4, 2/6 and 21/22 it returns the
maximum of the two corresponding scalar baselines; for 3/7 it returns the
minimum. ID 9 takes the minimum of its one scalar entry. The snapshot is
populated from the effective configuration (`0x5b47f0–0x5b4867`), so installed
parts matter and the stock row alone cannot reconstruct every baseline. The
pair parameter selects a curve point, not a separate shock/grip baseline.

`0x59b6c0` returns -1 for IDs 3, 7 and 9 and +1 otherwise. The comparison
value `0x7d7d3c` is binary32 zero in the executable's `.rdata` section, not
runtime writable `.data`; the two branches in the equations above therefore
have the indicated directions. The row source remains GLOBALB chunk
`0x34600`, row stride `0x890`, subrecord row `+0x110`. Offsets in the
interval table above are relative to that subrecord. Values are in the
native source representation; the physical units of several fields have not
been established.

The partial `tune_range` module implements the scalar envelopes and all five
rule equations. Forward gears and curve IDs deliberately return failure until
the transmission-dependent conversion and point cap are implemented. It
requires the captured composed baseline as input; `N2PhysicsAttr` by itself
does not retain all fields required for the envelope or that snapshot.

## Gear envelope conversion: additional static observations

For finite values, `0x59b5c0–0x59b6b5` selects radius `E+0x50` when
`E+0x1c0 < 0.2`, `E+0x80` when `E+0x1c0 > 0.8`, and otherwise
`(1-E[+0x1c0])*E[+0x50] + E[+0x1c0]*E[+0x80]`. Its nonzero-input
result is `(E[+0x1f4] * 0.10471966862678528 / E[+0x1b8]) * radius / x`;
the two direction branches differ in arithmetic order (`0x59b689–0x59b6b0`).
Zero x returns zero (`0x59b676–0x59b686`, `0x59b69d–0x59b6a0`). The
port now supplies these effective fields to its gear setup and implements the
recursive setter at `0x5b2ed0–0x5b30e9`; see the integration trace below.

The two inputs to the gear envelope conversion at `0x5acd7f–0x5acda2`
are binary32 values approximately 111.75682 and 1.1175681, read from
`0x7a1ad4` and `0x7a1ad0`, respectively. The conversion at `0x59b5c0`
uses the configured block's `+0x1f4` scaled by the binary32 constant at
`0x7a1d38` (approximately 0.10471967), its `+0x1b8`, and a weighted
choice between `+0x50` and `+0x80` controlled by `+0x1c0`
(`0x59b5cc–0x59b660`). Its reciprocal branch and zero check are at
`0x59b662–0x59b6b5`. The gear-case return and subsequent descriptor rules are described in the
integration trace below.

## DY8 curve point power cap

At `0x5acc9a–0x5acd03`, the initial curve envelope includes, for
each point, two source-subrecord values: ID 23 includes `S[0x200+4i]`
and `S[0x200+4i] + S[0x420+4i] + S[0x4e0+4i]`; ID 24 includes
`S[0x224+4i]` and `S[0x510+4i]`. The descriptor expansion and
nonnegative clipping follow the nine-point scan. This establishes the source
arrays but not the complete race-start selection or a replay-verified curve
application, including its sum correction and exceptional inputs.

The previously unresolved restriction in `0x5ace80` is a peak-power cap.
It uses the captured nine baseline samples for the selected curve, not the
current edited samples. `0x5ac980` linearly interpolates those samples from
engine minimum to maximum RPM and finds the largest nonnegative
`sample * 1000 * rpm * 0.00010471203859196976`, stepping RPM by 50 and
including the maximum only if reached by that stepping. Call this peak `K`.
Before applying the cap, the upper endpoint `H` is raised to at least the
largest baseline sample. For point `i`, `r = min_rpm + (max_rpm-min_rpm)*i/8`.
If `H*1000*r*0.00010471203859196976 > K`, the code replaces H by
`max(0, H + (K-H*1000*r*0.00010471203859196976)/
(r*0.10471203923225403))`; both endpoints are finally clipped to zero.
The distinct binary32 constants and intermediate x87 arithmetic matter for
exact reproduction (`0x5ac980–0x5aca47`, `0x5ad138–0x5ad21c`).
Zero RPM, nonfinite inputs and rounding have not been verified by replay.

TU3 static check: `0x5b4a2a–0x5b4a4f` stores the running pre-edit
primary sum as binary32 after each addition. `0x5b4b6d–0x5b4ba5`
compares the absolute difference against binary32 `0.0010000000474974513`
at `0x78435c`, and invokes `0x59b3c0` only when it is larger. The latter
adds `(target - current sum) * 0.1111111119389534` (binary32 constant
at `0x79da34`) to every primary point, storing each result as binary32;
its sum and adjustment remain in x87 registers. The operation is implemented in `tune_curve_correct` and applied during
vehicle configuration in `drive_stage1.c`; composed baselines and unique-part
ordering remain subject to the limitations described below.

The saved-car wrapper `0x516ca0` occupies slot `+0xc` of the vtable at
`0x79b12c`. The constructor `0x516b30` installs that table at `0x516b66`.
One indirect call is in `0x4e83a0`: it obtains an object from `this+0x1b8`,
initializes it via `0x516b90` when its ID differs, then calls slot `+0xc`
with first and third arguments zero and a local record as the second
(`0x4e83e9–0x4e8436`). When the object has that vtable, the third argument
selects saved tune slot 0 in `0x516ac0` (`0x516ae0–0x516ae7`). The
call is in a destructor path: `0x4f2c80` calls `0x4e83a0` and optionally
frees the object. This establishes one slot-0 dispatch, not the slot used
for race setup; other virtual callers still need tracing. The constructor
`0x4fb320` initializes `this+0x1b8` to zero, then copies global `0x836338`
into it (`0x4fb34e`, `0x4fb493–0x4fb49c`). One writer sets that global
to the return from `0x503510` when `0x7f444c` equals `0x10`, and otherwise
clears it (`0x4fcb23–0x4fcb5d`); the destructor later writes the same
object back to the global (`0x4e84c0–0x4e84d9`). These conditions do not
establish which race uses this object. One writer of `0x7f444c` copies
`[0x83aac0 + 0xab4c * [0x85ad28]]` at `0x4f9e6d–0x4f9e97`.
The destructor also sets byte `0x7f4450` to 1 after preserving the object
(`0x4e84c0–0x4e84ea`). In the constructor path, when `0x850078` is 8
or `0x100`, a nonzero string comparison from `0x43dc30` and that byte being nonzero cause
both the indexed field and `0x7f444c` to be set to `0x10`, then clear the
byte (`0x4f9f6a–0x4f9fec`). For other `0x850078` values, an existing
`0x10` is instead replaced by 3 in both fields (`0x4f9f6a–0x4f9fa4`).
The segmented scan also finds paired stores of these two fields at
`0x4eebd5–0x4eebdb`, `0x4eecea–0x4eecf0`, `0x4eef92–0x4eef98`,
`0x4ef181–0x4ef189`, `0x4fc54d–0x4fc555`, and
`0x4fcc16–0x4fcc1c`; stores through an alias are not excluded. The first
two set them to 3 when `0x534850` returns zero. That function counts up
to 91 records whose `+0x14` bitmask intersects the requested value and
which pass additional record checks (`0x534850–0x5348dc`). These are
selection constraints, but do not establish the field's mode name or the
slot chosen for race setup. The segmented scan has boundary omissions, so
this is not a complete writer inventory.

A second slot-0 virtual dispatch occurs before the global object is saved:
`0x4fcb14–0x4fcb52` sets `0x850078` to `0x100`, looks up the selected
record through `0x503510`, and, when `0x7f444c` is `0x10`, passes that
record to `0x552e30`. The latter calls its vtable slot `+0xc` twice with
third argument zero, writing separate destination records at `0x8392c0` and
`0x8389d0` (`0x552e3e–0x552e7c`). If the record has the vtable at
`0x79b12c`, both calls select saved tune slot 0. `0x503510` searches up
to 91 pointers by ID (`0x503510–0x503544`); it does not prove which
vtable the returned object has or that either destination becomes the
player's race vehicle. Those links still need tracing.

A separate record serialization path carries the already-selected tune, rather
than selecting one of the saved slots here. `0x5f0320` rebuilds its vehicle
argument (`0x5f032b–0x5f0338`), then passes the 41 bytes at vehicle `+0x398`
to `0x583fe0` (`0x5f03fb–0x5f0406`). The inverse path `0x5f04d0` reads
41 bytes through `0x584020`, copies them to vehicle `+0x398`, and calls
`0x5b4fc0(1, 1, 1)` on vehicle `+0x10` (`0x5f05b7–0x5f05e9`). The
serializer is called from `0x5876a1` and `0x5fe5b4`; the latter obtains its
vehicle from a record returned by `0x5ed920`. The inverse is called at
`0x585622`. These copies establish propagation of a selected tune through
this path, but do not identify which saved slot was selected before writing.

## DY3 capture: submitted slider geometry

In `SPEED2.trace`, frame numbers are zero-based. The `U2_TEMP_SLIDER_FILL_COR`
texture (handle 52814336, generation 1) is submitted at 1668, 1670–1683,
1715 and 1717–1724. Comparing the complete sets of its raw UP quad positions
per frame gives the following; repeated ranges have identical position sets,
although alpha changes during transitions. This is a geometry observation,
not a reading of the tune bytes or a claim that the quads are visible.

| Frames | Submitted fill-texture geometry |
|---|---|
| 1668 | 9 quads; first x `1.6391..1.6859`, y `-1.8104..-1.7479`; rows step by approximately 0.1667 in y. |
| 1670–1683 | 18 quads; two x bands `1.6391..1.6859` and `1.7516..1.7984` across eight rows, plus one quad in each band at y `-1.5521..-1.4896`. |
| 1715 | One quad x `-0.3766..-0.3297`, y `-1.3896..-1.3271`. |
| 1717–1724 | Two quads, the preceding one and another x `0.3953..0.4422`, at the same y. |

Example frame 1675 calls 15090865 and 15091041 submit quads in the two
bands; shader `6f08f45c` has identity constants 0–3 at those calls. These
coordinates do not establish which setting was edited, a fill percentage,
or a mapping to the stored value. The independently established storage
conversion remains `(byte - 100) / 100` at `0x59aee0–0x59af71`, with setter
at `0x59af80–0x59afd3`; it does not by itself prove a visual fill mapping.

The `U2_SLIDERBAR_TAB`/`U2_SLIDERBAR_TAB_LAYER1` hash-identical
texture at handle 53072768 supplies fixed tab geometry in both visits:
frames 1669–1683 contain nine tab quads with the same positions each
frame; the first has center x `0.5789` on a background spanning
`0.0894..0.7294` (frame 1675 calls 15092119 and 15090634). Frames
1716–1724 contain one fixed tab with center x `-0.3437` on a background
spanning `-0.3687..0.4312` (frame 1720 calls 16866794 and 16866189).
These correspond to geometric fractions approximately 0.765 and 0.031
of those backgrounds, measured at tab centers. The two visits have
different layouts; they do not prove a change of the same parameter, a
calibrated value, or a particular fill rule. Static category routing is at
`0x557680–0x557701` and `0x55ab80–0x55abef`.

## DY4 additional submitted tab geometry

In `SPEED2.2.trace`, all frames 1250–1277 submit three tab quads with
x centers `0.5243`, `-0.2419`, and `-0.8235` (the first two rows' y
bounds are `-0.7755..-0.7088`, and the third differs by 0.0001 at the
lower bound). All frames 1906–1923 submit three tabs at x centers
`-0.8163`, `-0.2440`, and `0.5159`, y `-0.6667..-0.6000`.
The x positions are constant within each interval. These are submitted
coordinates of generic `U2_SLIDERBAR_TAB` art, not decoded settings;
the two intervals have different layouts, and no before/after tuning
value follows from comparing them. The generic art alone does not establish
that either interval is a tuning screen. Retail parameter IDs are resolved
by `0x50fe90`, and stored values are read by `0x59aee0`.

## Integration trace: gear tuning and consumer

The executable passes `E+0x1b0` into the gearbox constructor at
`0x5b6078–0x5b607f`. The effective forward slots are `E+0x1d8..0x1ec`;
`0x59b312` returns their indexed addresses and `0x5b30d0–0x5b30e7`
writes through those pointers after the recursive setter. The source stock
ratios are row `+0x2e8..0x2fc`, while installed transmission blocks replace
the gearbox record. The port uses the resulting ratio for wheel-side engine
speed and torque (`src/drivetrain.c`, `drv_wheel_side_speed` and
`dist`).

The gear case at `0x5acd7f–0x5acda2` returns directly without descriptor
expansion: its low and high are the conversion of 111.75682 and 1.1175681,
respectively. `0x5b2980` then applies each descriptor rule against the
captured gear baseline. In the port, the conversion uses composed shift RPM,
front final drive, rear torque share, and wheel 1/2 radii. The saved tune is
applied in two passes: the first passes the requested value into the recursive
setter, the second first clamps it to its interval. Each setter clears unused
slots after recursion. Integration requires all six gear descriptors because
the recursive path can visit unused gears; if they are missing, the port
leaves the gearbox unchanged. This is a conservative boundary for incomplete
descriptor sets. No runtime replay or exhaustive alias-aware proof of all
writes to the effective array has been performed.

## Integration trace: nitrous physics

The car builder copies the effective block and writes capacity `+0x2a0` and
strength `+0x2ac` at `0x5ac56d–0x5ac599`; the unique upgrade adds to strength
at `0x59981c–0x59982f`, and its removal writes at `0x599dc0–0x599dcc`.
The tuning dispatcher writes through the addresses returned by `0x59b200`:
`0x5b4118–0x5b4120` calls the coupled setter `0x5b3100`, whose two indirect
stores are at `0x5b31c5` and `0x5b31d7`. The saved-tune pass applies available
IDs in ascending order (`0x5b4870–0x5b4958`), with each requested value
clamped before the coupled setter. These include the indirect writes, which
are not found by searching for the field displacements alone.

The runtime initializer converts capacity to 4000 units per second at
`0x591cd7–0x591d0b`; the HUD reads the remaining counter and normalizes it by
that capacity (`0x592480–0x59261d`). The active engine path samples the NOS
curve and multiplies it by `+0x2ac` and the level factor at
`0x594360–0x5943b4`. The tuning getter temporarily removes unique additions (`0x5a7da4–0x5a7dd3`)
before capturing the baseline, and the setter restores them afterward
(`0x5b414f–0x5b416c`). The port applies the coupled values before unique
additions and uses them for bottle drain and engine torque. Both descriptors
are required for the coupled ranges.

## Integration trace: unresolved aero consumer

The object created at `0x5b6273–0x5b6286` retains `E+0x260`. The per-frame
path `0x5ab990` reads that pointer at `0x5ab9d4` and, at
`0x5aba29–0x5aba36`, multiplies `(E[+0x264]+E[+0x268])` by the object's
`+0x30`, another runtime factor, and `E[+0x26c]`. This establishes a consumer of the sum. The separate front and rear
force reads and applications are at `0x59e814–0x59e906`, as detailed
below. The host now composes the two aero axes and applies tuning to the
resulting Stage 2 fields; the package-selection history and exact baseline
remain subject to the limitations below.

## Integration trace: unresolved curve consumer

The engine constructor at `0x5aa5da–0x5aa5e0` retains `E+0x200` as a
nine-point lookup, and `0x5aa60f–0x5aa62f` separately retains `E+0x224`.
The turbo composition at `0x5a6e30` adds the secondary curve into primary;
the tuning setter then uses the component equations at
`0x5b2db8–0x5b2ebd`, followed by the sum correction at `0x5b4b6d–0x5b4ba5`.
The subsequent consumer and current integration are detailed below. The port
stores the primary component separately from secondary and combines them at
finalization; retail stores the combined primary curve.

### Aero follow-up: setter and configuration dependencies

For IDs 21 and 22, the dispatch bytes at `0x5b4194` select the default
scalar write at `0x5b4127–0x5b413c`. The saved-byte path first computes
`x = B[id] + clamp((byte-100)/100,-1,1)*(H-L)` at
`0x5b48f5–0x5b4927`, clamps x to `[L,H]` in `0x5b3ee0–0x5b3f63`,
and stores it at `E+0x264` or `E+0x268`. `0x5b47c2–0x5b4867`
zeros the baseline array and captures only IDs with applicable descriptors;
therefore an absent other-axis descriptor leaves its snapshot entry zero
when `0x5a79f0` takes the maximum of the pair.

Composition precedes this snapshot: `0x5b4dfc`, `0x5b4e07`, then
`0x5b4e1f`. In `0x5a74a0–0x5a7517`, front gains
`axis[0]*(S[0x590]+S[0x5a0])`, rear gains
`axis[1]*(S[0x594]+S[0x5a4])`, and `E+0x26c` gains the category
level times `S[0x598]+S[0x5a8]`, where S is the source subrecord.
The preceding conditional `0x5ac5d7–0x5ac657` can replace the selected
category-9 package via `0x5a6880` before these additions. The host passes
the reconstructed category fractions to `stage2_car_read_upgraded`, which
composes the two coefficients and applies available tune bytes. Vehicle construction calls `0x5b4dc0` with the third argument set to 1
at `0x5b612d–0x5b6134`; that argument reaches the package-selection test
at `0x5ac5d7`. The executable initializes byte `0x7fc290` to 1, and a linear
code scan found direct reads at `0x5ac5df` and `0x639a92` but no direct
writes; a bytewise scan finds those operands and no additional file-backed
pointer to the flag. Indirect writes and the package chooser remain unresolved for race
setup. Thus supplying the two axis values alone
does not establish the baseline in all modes.

On the conditional substitution path, the chooser input before clamping is
`(S[0] + S[0x14] + S[0x20]) / 9`: both multiplications use the
file-backed float approximately `1/3` (`0x5ac5e8–0x5ac604`). The call
passes a one-element category list containing 9 to `0x5a6880`
(`0x5ac5eb`, `0x5ac644–0x5ac657`). That helper searches candidate tiers
up to 3, compares its evaluated value against the target with tolerance
approximately `0.05`, and tracks a best candidate copy
(`0x5a68bc–0x5a695c`, `0x5a69dc–0x5a6a4b`). Candidate enumeration
uses `0x500100`, which matches category and tier in `0x17c`-byte records;
`0x500000` builds its pointer table from the `0x34a15` payload
(`0x500100–0x500144`, `0x500000–0x500061`, `0x512cca–0x512cd2`).
In both inspected leaves, category 9 has four entries per tier: IDs
`0x38,0x3b,0x3e,0x41`; `0x39,0x3c,0x3f,0x42`; and
`0x3a,0x3d,0x40,0x43`, for tiers 1, 2 and 3. Conflict and prerequisite
handling in `0x5a6320`, scoring, and runtime source values still matter
to the final choice.
For category 9, `0x5a6580` uses two score axes. It visits that category's
three tier records, and `0x5a61a0` accumulates each selected entry's
axis values at entry `+0x30` and `+0x34`, ignoring `-1` values
(`0x5a6599–0x5a6602`, `0x5a61c3–0x5a61ea`). The helper averages the
axes, has a conditional per-axis clamping path, and stores the resulting
category score multiplied by 3 (`0x5a6604–0x5a666e`,
`0x5a678c–0x5a6827`). Selection state, dependencies and the exact
floating-point branches still determine the result.
Because `0x5a6580` stores category `c`'s score at `S + 4*c`, the three
inputs to the substitution target are category scores 0, 5 and 8. The
caller's division by 9 averages their three normalized scores after the
helper's factor-of-three storage convention. The actual values depend on
the selected parts and the helper's clamping branches.
The inspected category-9 records are byte-identical across the two leaves.
For each tier, the first two IDs have axis pairs `(v, 0)` and the last
two have `(0, v)`, with `v` approximately `0.166`, `0.33` and `0.5`
for tiers 1, 2 and 3. Each entry's first two exclusion IDs point to the
other tiers in the same column, while the other three exclusion
slots and both dependency slots are `-1`. The selection order and
existing installed-state marks still affect the chooser's result.
Candidate ranking calls `0x591130`, which counts non-`-1` values among
four floats at entry `+0x30..+0x3c` and averages that many leading
values (`0x591130–0x5911b1`). In the inspected category-9 entries the
last two floats are `-1`, so all four entries of a given tier have the
same ranking value `v/2`. The equal-score comparisons in `0x5a6210`
retain the earlier candidate (`0x5a627e–0x5a62c6`), making the loaded
record order relevant when those entries are eligible.

A separate consumer, `0x5919a8–0x5919bc`, reads the sum and multiplies it by
object `+0x20/+0x10` and `0x784260`; `0x59ea32–0x59ea64` uses the
same sum and ratio, divides by `E+0x110`, and adds `0x7fbef0`. Their object state and scheduling still need tracing.
The first consumer belongs to a distinct selectable vehicle backend:
selector value 4 constructs `0x5a9030`, which installs vtable `0x7a2144`;
its slot `+4` is `0x59ec80`, and that method calls `0x591950` at
`0x59eee1` (`0x5f474b`, jump table `0x5f493c`,
`0x5f4873–0x5f4895`, `0x5a9030–0x5a9067`). The method reaches that call
only after checks involving its object's `+0x10`, `+0x1c`, `+0x20`,
`+0x24` and the word at its `+0x14` target's `+0x1e`
(`0x59ec90–0x59ed1b`). It then uses the returned float in a vector passed
to `0x574b90` (`0x59eee1–0x59ef31`). This identifies the backend and
immediate use, but not when selector 4 is active or the vector's complete
physical meaning.
The vehicle update at `0x6012b0` dispatches through slot `+4` of the
selected backend pointer at vehicle `+0x34` (`0x6012b0–0x6012ce`). It is
called by `0x5a9f10`, slot `+0x2c` of vtable `0x7a2470`, after an initial
update call (`0x5a9f10–0x5a9f2a`, `0x5aec5f`). This connects the alternate
consumer to a vehicle update entry point while leaving actual dispatch
frequency and the current backend selection dependent on runtime state.
The second consumer, `0x59ea20`, is called earlier in the same backend
method only when the vehicle pointer's `+0x5cc` is nonzero. Its return is
compared with the constant at `0x7a17e0`; on one side of that comparison the
method calls `0x591540` on the vehicle's `+0x2c` object
(`0x59ed2e–0x59ed79`). The helper also samples two object-dependent paths
at `0x591ad0` and `0x591b70`, so the aero coefficients alone do not
determine its result (`0x59ea20–0x59eb88`).

The separate point-force path is `0x59e620–0x59e906`: it reads the
retained `E+0x260` pointer at `0x59e636` and `0x59e814`. For nonzero
contact state `+0x14`, `0x59e842–0x59e85a` multiplies each of the
front and rear coefficients by the common orientation, upright and speed
factors; at zero it instead scales the sum by the two constants at
`0x7a1e4c` and `0x7a1f18` (`0x59e818–0x59e83c`). The resulting forces
are applied separately by calls to `0x59bb00` at `0x59e8cc` and
`0x59e906`. This agrees with the existing Stage 2 force contract; the package
baseline remains unverified. A later trace covers career event slot selection.

### Aero integration fallback — UNVERIFIED

The stock front and rear coefficients are car-record fields `+0x374` and
`+0x378`; the installed category-9 axes scale the car-record additions
`+0x6a0/+0x6b0` and `+0x6a4/+0x6b4`, respectively, as in the composition
above. These coefficients do not come directly from a part attribute. The
automatic package substitution at `0x5ac5d7` remains unresolved, so the port
uses the owned-part fractions as its baseline. That choice is UNVERIFIED for
retail race setup. The later career event trace describes slot selection.
Descriptors select the captured axes,
and the tuned coefficients feed the existing separate point forces.

The chooser at `0x5ac5d7–0x5ac657` runs only when its stack flag is set
and byte `0x7fc290` is clear. It combines source fields `+0x00`, `+0x14`,
and `+0x20`, multiplies by the same constant twice, clamps to zero and one,
and passes that value with category 9 to `0x5a6880`. The meaning and origin
of the stack flag and the three source fields at this call site remain the
blocker for selecting this path during race setup; assuming the chooser always
runs would overwrite an installed-package baseline without evidence.

The three chooser inputs are category results produced in this same pass, not
unexplained external object fields. `0x5ac533–0x5ac53c` clears ten floats;
the category evaluator writes its scaled result to `object + 4*category` at
`0x5a681b–0x5a6827`. Calls at `0x5a6b50–0x5a6b60`,
`0x5a6fa0–0x5a6fb3`, and `0x5a7360–0x5a7370` evaluate categories 0, 5,
and 8 respectively, before the chooser reads those slots. The evaluator
accumulates enabled part records via `0x5a61a0` and clamps its aggregate at
`0x5a663c–0x5a681b`.

The chooser flag is the third argument to `0x5b4dc0`, forwarded to
`0x5ac4f0` at `0x5b4de2–0x5b4dfc`. The wrapper at `0x5b4fc0` forwards
its second argument as that flag (`0x5b5038–0x5b5043`); one lazy rebuild
path supplies 1 directly at `0x5b5a4e–0x5b5a55`. These call sites do not
by themselves establish the race setup value or whether the global byte can
change during execution.

The vehicle construction branch at `0x5f4792–0x5f47c5` first calls
`0x5b5350` with argument 1 and then passes its returned record to the
constructor `0x5b5cc0`. The accessor calls `0x5b4fc0(1, 1, 1)` when
its byte `+4` is `0xff` (`0x5b5353–0x5b5367`). The constructor also
checks that same sentinel through its fourth argument's `+0x10` pointer;
if still `0xff` and the pointed-to record ID is not -1, it calls
`0x5b4dc0` with the chooser flag 1 (`0x5b60bf–0x5b6134`). This links
the flag to a vehicle construction path, but does not establish that the
chooser executes: it still requires the separate global byte to be zero.
The initializer `0x5a7890` sets the record ID from its argument and sets
the sentinel to `0xff` at `0x5a78a5–0x5a78a7`; `0x6102cd–0x6102d9`
calls it on the vehicle-associated object's `+0x10` subobject. A rebuild
stores a computed byte at `0x5b4ef1` or the value 3 at `0x5b4eff`.
The dispatch values selecting this construction branch and any other
sentinel writers need further tracing.

The dispatch table at `0x5f493c` maps selector 1 to `0x5f4792`.
Before dispatch, `0x5f46bb–0x5f46e4` can replace the requested selector
with `0x8021ac`, and `0x5f471e–0x5f4740` can replace nonzero selectors
other than 4 with 0 or 4 when object byte `+0x5c0` is clear. One activation
path obtains its requested selector from `0x5f4400` and passes it to
`0x5f46a0` (`0x5f6dbd–0x5f6dc9`). That selector can be 1 under several
conditions and can itself be overridden by `0x8021ac`
(`0x5f4494–0x5f44b6`); the field and global meanings have not yet been
established. Thus selector 1 is necessary at the table, but its source does
not establish the choice for a particular race.
For the same override, if the gate is clear and the requested selector after
the global override is 1, 2, 3 or 5, object `+0x24 == 1` changes it to 0;
any other value changes it to 4 (`0x5f471e–0x5f4740`). A requested 4 is
retained at that gate. This identifies a route to the alternate aero
backend above without assuming the value of the object field at activation.
The vehicle constructor initializes `+0x24` to zero (`0x6044f1–0x6044f9`).
One later writer is `0x5eba30`, which stores its argument there before
selecting a controller from a six-entry jump table (`0x5eba30–0x5eba63`).
In the activation path that then calls the vehicle selector, it receives 1
when the object at vehicle `+0x14` has dword `+4 == 1` and byte `+0x900`
clear; if the byte is set it receives 5; otherwise values 2 and 3 of that
dword select 3 and 4 respectively (`0x5f6d50–0x5f6dc9`). Other dword
values leave the preceding `+0x24` unchanged on this path. The restoration
path clears the field, then calls the same setter with the serialized
value before selecting the backend (`0x5fb811–0x5fb8eb`). The segmented
inventory contains additional direct calls to the setter, and neither
those callers nor indirect or interior-pointer writes are excluded.
The participant constructor `0x6373e0` stores its type argument at `+4`
and clears `+0x900`; `0x601600` copies the constructed record through
`0x5fc130`, which copies both fields (`0x637409–0x63743d`,
`0x601643–0x601665`, `0x5fc14f–0x5fc167`). In the observed career
participant construction, the local entry passes type 1 and the opponent
entry passes type 2 (`0x526016–0x52602a`, `0x5263ea–0x526408`). The
vehicle constructor stores its participant argument at vehicle `+0x14`
(`0x6042dc–0x604309`). This establishes the inputs for those construction
and copy steps, subject to later participant changes and route selection.
The same participant copy helper is also used during list compaction:
`0x5fc210` removes entries matching an ID and moves subsequent 0x940-byte
entries down through `0x5fc130` (`0x5fc223–0x5fc280`). Its observed
direct callers include `0x5fe3ba`, `0x609a12` and `0x609a51`; the last
two occur in the state-2 removal branch (`0x6099f8–0x609a5a`). Compaction
copies the source byte, so an entry address alone does not establish
which participant or byte value remains there after removal.
A second disassembly with segment starts shifted by `0x800` found an
additional direct `+0x900` store omitted by the first scan: `0x50f97f`
clears a dword in the object passed to `0x50f970`. Its observed direct
caller passes the fixed object `0x839c40` (`0x55a7e2–0x55a7e7`);
`0x50f9b0` also treats that member as a pointer. This is a different
observed object from the participant records, although an indirect call
could supply another object. The shifted scan found no additional common
explicit stores at `+0x734` or `+0x5c0`; neither scan covers every
possible instruction alignment, indexed destination or bulk write.
For a type-2 participant with `+0x900` clear, this activation sets control
type 3. With that type unchanged, `0x5f4400` returns 1 or 3 regardless of
its intermediate controller and global tests (`0x5f4418–0x5f44c9`); the
global override at `0x5f46bb` applies only to type 1 with `+0x900` clear.
If the vehicle gate `+0x5c0` is clear and these inputs remain unchanged
through dispatch, either returned selector becomes 4. This is a conditional
route for such an opponent, not proof of the gate or backend in every race.
The optional participants appended by `0x4fe9f0` use constructor type 3
(`0x4fea7e–0x4feaac`); the constructor clears their `+0x900` byte.
If that type and byte remain unchanged until activation, `0x5f6d50` sets
control type 4, and `0x5f4400` immediately returns selector 2
(`0x5f6d9e–0x5f6dc9`, `0x5f4405–0x5f4417`). The later override at
`0x5f46bb` applies only to type 1 with the byte clear. When selector 2
differs from the existing selector and the vehicle gate is clear, the
gate changes it to 4, which selects the alternate consumer above
(`0x5f46bb–0x5f474b`). If the existing selector is already 2, the
equality check returns before the gate (`0x5f46ea–0x5f46ed`). This is
conditional on participant creation and later state, not evidence that
every additional participant takes that backend.
The shifted scan also finds `0x5f946d`, a clear at displacement `+0x24`
when its object's first dword is 3. Its observed direct caller passes
the fixed object `0x89cf48` (`0x57a74b–0x57a75e`), rather than the vehicle
pointer on the activation path. An indirect call could supply a different
object.
The type-3 controller is constructed by `0x4260b0` with vtable `0x785370`;
its slot `+0x50` is `0x41e510`, which returns true when controller dword
`+0x734` is neither zero nor `0x7fffffff`. Its base constructor clears that
dword (`0x5ebaea–0x5ebb0a`, `0x4260cf–0x4260db`, `0x41e510–0x41e533`,
`0x420525–0x42056b`). A segmented all-register search for direct stores
at this displacement also finds stores at `0x4024b0` and `0x42c25a`, both
from floating-point conversion, besides the constructor's two clears.
Those stores occur in methods at slots `+0x38` and `+0xc` of the same
type-3 vtable (`0x7853a8`, `0x78537c`); their execution conditions,
computed writes and scheduling still matter for the value at selection.
The other writer is in the method at `0x402450`. If its first argument
is nonnull with dword `+0x18` nonzero, or its second argument is nonzero,
it writes `+0x734` and initially requests selector 1; otherwise it asks
`0x5f4400`. A null vehicle pointer at `+0x5cc` replaces that request
with 4, and a request differing from the current selector is passed to
`0x5f46a0` (`0x40247d–0x4024da`). `0x5f4960` calls controller slot
`+0x38` with its argument and zero, and `0x593940` calls that wrapper
with either its incoming object's `+0x130` pointer or zero according to
the incoming pointer and byte `+0x11` (`0x5f4960–0x5f4972`,
`0x593940–0x593963`). Reaching this writer requires the controller
vtable above and a qualifying argument. `0x593940` is slot `+0x48` of
vtable `0x7a2470`; `0x5aec20` installs that vtable, and the vehicle stores
its constructed object at `+0x3c` (`0x5aec5a–0x5aec5f`,
`0x6011e6–0x60120b`). The invocation of that slot still needs identification.
The manager update iterates three ranges of its vehicle-pointer array and
calls slot `+0xc` on each vehicle's controller at `+0x2c`
(`0x609ee1–0x609f9f`). Thus its type-3 branch can reach the writer at
`0x42c25a` during an update, subject to that method's own conditions and
the order relative to selector evaluation. Earlier in that same manager
update, `0x609d10` calls `0x5f6cd0` for each entry, updating the vehicle
gate before those controller calls (`0x609d04–0x609d20`). This local order
does not determine the position-lookup result or the order of a separate
activation call.
Within the type-3 controller update, the `0x42c25a` store is reached only
after `0x5eeef0` returns zero and both `0x89e7d8` and `0x890108` are zero;
earlier branches can return before the check (`0x42c0c0–0x42c25a`). The
stored value comes from conversion of the constant at `0x783518` scaled by
`0x784264` and offset by `0x784260`. These are necessary local conditions,
not evidence that the store runs before a particular selector call.
The original segmented scan finds five direct stores to `0x89e7d8`: `0x4feff7`
and `0x53f6a8` write 1, `0x5269ab` and `0x5407f1` write 0, and
`0x540018` writes the nonzero test of a value loaded from `0x864fc0`
on one setup branch (`0x53ff85–0x540018`). The other branch clears that
source and uses zero (`0x53fed6–0x53ff83`). The special setup at
`0x526970` clears the byte first but can subsequently dispatch to
`0x4feff0`, which sets it to 1 (`0x5269ab–0x5269f2`). Thus its initial
clear alone does not establish the value after setup. The shifted scan
also found `0x5323aa` and `0x5323b3`: the event setup writes 1 exactly when
event byte `+0x34` is not 2 and byte `+0xf` is 4, and writes 0 otherwise
(`0x5323a0–0x5323ba`). If that 1 persists to the controller update, it
prevents the `0x42c25a` write described above. The fields correspond to
event category and type in the host reader; type 4 is drag. In the inspected
224-record event leaf, the 34 type-4 records comprise ten category-1 and
24 category-3 rows, so each satisfies that local test if passed unchanged
(`0x5323a0–0x5323ba`). A separate event-results path reads the same fields
from the loaded record and increments its `+0x18` counter for the same
category-not-2/type-4 condition (`0x528b98–0x528ba4`, `0x528c14–0x528c2b`).
The known callers and event-record sources of
`0x5322e0` are described in the participant setup follow-up below. The direct scan of
`0x890108` finds reads but no absolute store; indexed or indirect stores
must also be considered. In particular, `0x5f1670` stores through
`0x8900ac + 4*index` and `0x8900b4 + 4*count`
(`0x5f170a–0x5f1725`). Its two observed direct construction calls
supply indices 0 and 1 (`0x5f42bf–0x5f42c4`, `0x5f430e–0x5f4312`);
the second store uses the separate count, so these call arguments alone
do not bound that store. The table at `0x890020` has another indexed
writer `0x5f0c90`; its two observed callers iterate the twelve entries of
the table at `0x802300`, using indices 0–11
(`0x605812–0x605849`, `0x605866–0x60588d`, `0x605bb5–0x605bc6`).
For ordered finite values, `0x5eeef0` returns true when its object's first
dword is 4, or when `0x89e7b8` is positive and that dword is at least 3
(`0x5eeef0–0x5eef11`). The controller passes the object at `0x890118`.
Participant setup copies `0x864fe0` into `0x89e7b8` (`0x54006a–0x540086`).
The reset at `0x5ed5f0` clears the containing object, and its serializer
passes object `+0x18` to `0x571770` (`0x5ed71b–0x5ed721`); when its
write-to-buffer flag is clear, that helper forwards the address to
`0x571640`, whose restore path can copy into it
(`0x5717d6–0x5717e1`, `0x571670–0x57168a`). These are additional ways
the input can change; they do not establish its value during an update.
The source `0x864fe0` is in the zero-initialized virtual tail of `.data`.
The nonzero-`0x8650b0` setup branch clears it (`0x53fed6–0x53feec`,
`0x53ff67`); a whole-file search for its exact address finds that store
and the later load at `0x54006a`. Computed, bulk or indirect writes are
not covered by the exact-address search.
An indexed store can also address this region: `0x571130` clears
`0x864f80 + 4*index`, which would reach `0x864fe0` at index 24
(`0x571130–0x57113f`). The four direct calls found in the segmented
disassembly all occur in `0x5db010` and pass 0, 1, 2 and 3
(`0x5db010–0x5db03d`). That routine is reached by the tail jump from
`0x5e6a70` at `0x5e6bf6`. These calls clear only `0x864f80–0x864f8c`;
the indexed reader at `0x57a510` also iterates indices 0–3
(`0x57a515–0x57a574`). Index 76 would instead address `0x8650b0`, another
control discussed below. An indirect call or an omitted instruction could
still supply another index.
The nearest earlier code references are byte reads at `0x864fdc` and
`0x864fd8` and dword accesses at `0x864fd4`; these observed direct accesses
end before `0x864fe0` (`0x540040–0x54004e`, `0x53ff3f–0x53ff45`,
`0x53ffff–0x540004`).
One manager path calls the activation routine for entries whose participant
is not type 1 with `+0x900` clear, after additional event-state checks
(`0x609916–0x609940`). A different loop calls it for each nonnegative
index in a separate eight-entry array (`0x437a3b–0x437a5e`). These call
sites show distinct routes for activation and do not establish which runs
first for an individual participant.

The record constructor at `0x5ac6e0` also initializes the sentinel to
`0xff` at `0x5ac791`, alongside the later reinitializer at `0x5a78a7`.
The saved-record load path can invoke the latter at `0x631ada–0x631ae1`
and then rebuild with three arguments of 1 at `0x631b61–0x631b77`.
The existing segmented disassembly omits some instructions at segment
boundaries (including the known store at `0x5b4ef1`), so a search of that
file alone is not a complete writer inventory.

### Curve consumer and remaining integration audit

The engine constructor initializes its first nine-sample lookup at object
`+0x24` with `E+0x200` (`0x5aa5c8–0x5aa5e0`). The running torque path
samples that lookup at `0x594303–0x594320`, then applies runtime multipliers;
its nitrous contribution is added at `0x594360–0x5943b4`. The constructor
also creates a separate lookup at object `+0x4c` for `E+0x224`
(`0x5aa60f–0x5aa632`); this observation alone does not establish all uses
of that lookup. Turbo composition writes each secondary point and adds it to
primary (`0x5a6e49–0x5a6e67`, repeated for the remaining points). The port
stores the uncombined components and combines them in `drv_car_finalize`;
converting representations is necessary when applying retail's setter.

The saved curve bytes occupy offsets 23–31 and 32–40 (`0x59aeff–0x59af2a`).
The saved-tune pass uses the no-propagation setter for each point
(`0x5b4b1b–0x5b4b52`); its writes are indirect at `0x5b2df4` and
`0x5b2ea2–0x5b2ebb`. This is not a complete inventory of all writes to the
curve fields. The physics integration applies the point cap and correction before unique
curve additions; exact floating-point effects of unique-part removal and
reapplication remain unverified at `0x5997e0–0x599923` and
`0x599d80–0x599e8b`. The port applies the no-propagation setter and sum
correction in vehicle configuration. The ordinary career chart now rebuilds
that vehicle with the editor's current bytes; the empirical ECU fit is a
fallback if that reconstruction fails.

Current row coverage in the port (availability is descriptor-dependent;
career event slot selection is conditional as described below):

- Springs, shocks and sway (0–2, 4–6): implemented in `drive_contact.c`; retail paired setter lead `0x5b3ffe–0x5b408c`.
- Ride height (3, 7): implemented in `drv_tune_lowering`; retail wheel mount setter `0x5b40d3–0x5b4113`.
- Steering ratio (8): implemented in `stage4_car_read_upgraded`; retail selector `0x59b294`.
- Final drive (9): implemented in `stage1_car_read_upgraded`; retail selector `0x59b300`.
- Forward gears (10–15): implemented in `tune_gears`; retail range conversion `0x59b5c0` and recursive setter `0x5b2ed0`.
- Nitrous capacity and strength (16–17): implemented in `tune_nitrous`; retail coupled setter `0x5b3100`.
- Brake bias (18): implemented in `stage3_car_read_upgraded`; retail selector `0x59b2dc`.
- Tire grip (19–20): implemented in `tune_tires`; retail paired setter `0x5b3ffe–0x5b408c`.
- Aero balance (21–22): implemented with an **unverified** installed-package baseline; retail package selection `0x5ac5d7–0x5ac657` remains a lead.
- ECU and turbo curves (23–24): saved-point setter, power cap and sum correction are integrated in physics and used by the ordinary career chart; its fallback uses an **unverified capture fit** for ECU only.

### Curve integration and remaining blockers

The port builds each ECU/turbo point envelope from the source arrays at
`0x5acc9a–0x5acd53`, the captured component at `0x5b4ab0–0x5b4adb`,
and the power restriction at `0x5ace80–0x5ad21c`. It applies the saved
bytes through `0x5b4b1b–0x5b4b52` and preserves the primary sum through
`0x59b3c0`. Vehicle construction performs these operations before unique
curve additions, storing the resulting primary without secondary for its
existing finalizer. Finite, positive RPM inputs are supported; zero RPM and
nonfinite behavior remain unverified at `0x5ad1aa–0x5ad1d3`.

The ordinary career chart reconstructs the car using installed parts,
descriptors and the current tuning bytes. It can still differ from the live
retail physics state, and its failure fallback does not implement turbo
tuning. Forward gears use the transmission-dependent conversion at
`0x59b5c0–0x59b6b5` and recursive setter. Aero retains the unverified installed
package baseline because the race setup chooser at `0x5ac5d7–0x5ac657`
is unresolved. The later career event trace establishes conditional event-type slot dispatch.

### Follow-up: one drift setup's saved tuning slot

The drift setup `0x53f830` sets `0x89e7d9` and passes slot 2 to
`0x525ed0` at `0x53fa03`. The latter forwards it through the selected car's
virtual slot `+0xc` at `0x525ffb`. For the object initialized with vtable
`0x79b12c` by `0x516b30`, that slot is `0x516ca0`, which forwards to
`0x516ac0`; the latter copies 41 bytes from saved-car `+0x360 + slot*0x29`
into constructed-car `+0x398`. This proves slot 2 for that setup and
vtable, not every drift entry path. The host applies conditional event-mode
selection as described below; profile reload remains a separate question.
A second setup at `0x5322e0` selects slot 2 from jump table `0x5325a4`
when its mode byte `+0xf` is 5, the same value that selects its drift byte
when `+0x34 != 2`. It passes that slot to `0x528600`; when no special car
override is available, `0x528600` forwards it through saved-car vtable slot
`+0xc` at `0x52865f`. The special override branch does not take this path.
In the special setup `0x526970`, selector 2 calls the drift setup `0x4ff070`
and is passed to the saved-car virtual slot at `0x526b09`, but the next
copy at `0x526b0c–0x526b2a` overwrites the constructed car's 41-byte tune
with global `0x83a611`. The special path therefore cannot be modeled by
assuming the ordinary saved slot is its final value.
The later participant setup follow-up traces additional event-type dispatch.

### Participant setup follow-up

The setup routine at `0x53feb0` has another slot-0 dispatch. For each
participant it searches the current profile's pointer array by record ID
(`0x5401bc–0x54021e`) and calls slot `+0xc` with the participant index,
a local vehicle record, and zero (`0x540222–0x540239`). When the record
uses the saved-car vtable `0x79b12c`, `0x516ac0` copies saved tune slot 0
to that vehicle's `+0x398` and rebuilds it. The setup then constructs a
participant from the local vehicle (`0x54023c–0x540258`, `0x6373e0`),
rebuilds it (`0x5402e1–0x5402fb`), and adds a copy to the session array
(`0x540300–0x54030d`, `0x60163d–0x60166a`). Both participant construction
and array insertion use the vehicle copy routine `0x413440` (`0x637449`,
`0x5fc15c`), which copies the tune-containing region. This is stronger
evidence than the destructor dispatch, but is conditional on the selected
record's vtable and this setup path being used for the race in question.

The profile pointer array is initialized by `0x5036f0`: its first 48
entries point at 0x1c-byte objects, the next 20 at 0x434-byte objects,
followed by other embedded objects (`0x5036f3–0x5037e5`). The profile
constructor calls `0x503a00` for the first group and `0x516b30` for the
20 saved-car objects (`0x52a5e8–0x52a620`); the former installs vtable
`0x79aadc`, the latter `0x79b12c`. Thus a successful ID search alone does
not establish that the saved-car slot method was called.

The rebuild also exposes an earlier aero selection path. The call from
`0x5402e1` supplies zero as the first argument of `0x639ce0`, which calls
`0x6399d0(0, 0)` before `0x5b4fc0(1, 1, 1)` (`0x639ce8–0x639d0b`).
When byte `0x7fc290` is nonzero, `0x6399d0` examines the visual part at
vehicle `+0x5a8`: if its byte `+5` shifted right five is positive, it
replaces category 9 with level 3 via `0x5a64a0(3, 9)`; otherwise it
clears that category and examines four groups of visual part pointers
(`0x639a92–0x639ba7`). The latter path enables components selected by
their shifted levels through `0x599680`; `0x5a6320` changes the component
selection bytes and resolves dependencies. This happens before the
effective-block chooser discussed above and is therefore another input to
the installed-package baseline. Its visual-part inputs and the race's
global-byte value still require tracing.

In the examined executable, the initialized data byte at `0x7fc290` is 1.
The segmented code scan found direct reads at `0x5ac5df` and `0x639a92`
but no direct stores to that address. This is an initial value, not proof
of its race-time value: indirect or bulk writes and scan boundary omissions
remain possible.

For a saved-car record, `0x516ac0` first calls `0x503880` on the saved
subrecord at object `+0x18`. That routine iterates 170 stored part keys,
resolves nonzero keys through `0x61b980`, and writes each resulting pointer
through `0x631d20` (`0x5038cd–0x503913`). The latter stores index `i` at
vehicle `+0x590+4*i`, except for its special index cases
(`0x631d20–0x631d54`). Consequently the visual input at vehicle `+0x5a8`
comes from index 6, whose stored key is saved-car object `+0x3c`.
The inverse capture `0x503950` reads each vehicle part via `0x6102f0`
and stores a packed pair of 16-bit fields, or zero for a null pointer
(`0x503980–0x5039ac`). `0x503880` also copies the saved selection bytes
into vehicle `+0x2f0` and rebuilds before `0x516ac0` applies the tune
(`0x503915–0x503936`). This identifies the source of the category-9
visual input but does not establish a particular saved key or its resolved
part level.

### Participant record and selector follow-up

The saved-car initialization at `0x516b90` writes its first argument to
record `+8` (`0x516bbd–0x516bc0`), the field used by the participant ID
search. It captures an initial vehicle and initializes all five tune slots
(`0x516c4a–0x516c6f`). One creation path calls `0x5036c0`, which scans
the 20 saved-car records for a zero ID and returns the first such record
(`0x5036c0–0x5036e9`); `0x52a7b3–0x52a7dd` then initializes that record.
The setup search visits the first 48 profile records before these 20 saved
records, so an earlier matching ID would win. The ID sources and uniqueness
conditions still need tracing before generalizing the slot-0 result.
In that creation path, `0x503550` searches the first record group for the
input ID (`0x503550–0x50357f`), whereas the new saved-car ID is produced
by `0x50b990` from a table value and the chosen saved-record index
(`0x52a7b7–0x52a7dd`). A sibling branch also generates the saved-car ID
from that index and copies an existing saved subrecord
(`0x52a72d–0x52a787`). These are distinct ID assignments; their possible
collisions have not been established.

For the selector gate at vehicle object `+0x5c0`, construction initializes
the byte to zero (`0x604673`). The update at `0x5f6cd0` calls
`0x5e68d0` using the object's position at `+0x60` and zero radius, then
sets the byte to whether the pointer at object `+0x5cc` is non-null
(`0x5f6cd3–0x5f6d00`). That helper searches using the position and can
change the pointer via `0x5e6890` (`0x5e68d0–0x5e6967`); the latter
links the object into the selected structure (`0x5e6890–0x5e68bb`). The
byte therefore reflects this runtime lookup on that update path. A separate
serialization path can also restore the byte, as described below. The identity
of the selected structure and its availability during a particular race remain
to be established.

The `+0x5cc` lookup targets a loaded track-collision section. The lookup
at `0x591380` indexes the section table through `0x5d3c10`; the latter
normalizes the signed section ID using `0x800dfc`. The section loader
`0x5e78a0` handles a `0x80034130` chunk, constructs a section object, calls
`0x5d8140` to load its leaves, indexes it by its `+0x30` section ID, and
calls `0x5e6980` (`0x5e78a5–0x5e7955`). The parser copies that ID from
leaf `0x34131` and records the polygon and spatial-index leaves
(`0x5d8160–0x5d8225`); their format is documented in
[FORMATS.md](../FORMATS.md#packed-track-collision-0x80034130).
When a section is loaded, `0x5e6980` walks the waiting-object list and
attaches matching objects to the section's `+0x68` list
(`0x5e6980–0x5e69d8`). Thus the selector gate depends on the position's
section and its streaming state, not solely on a race-mode value. The
precise section availability at vehicle activation still needs tracing.
The multi-object update at `0x609ff0–0x60a0a2` calls `0x5f6cd0`
three times per object around other update passes; on a transition to a
non-null section the helper calls `0x5f5010`, and on a transition to null
it updates four indexed entries (`0x5f6cf1–0x5f6d2f`). A section that
becomes available later can therefore affect the gate on a subsequent update.

### Participant ID trace in progress

The saved-record ID format at `0x79b8cc` is `TUNED_CAR_%d`.
`0x50b990` formats the string and passes it to `0x43db50`, which starts
at `0xffffffff` and, for each byte, multiplies by 33 and adds the byte
modulo 2^32. The 20 slot indices generate distinct values: indices 0–9
produce `0x6996c983` through `0x6996c98c`, and 10–19 produce
`0x9c6ffa34` through `0x9c6ffa3d`. This only proves uniqueness within
those generated IDs, not against other record groups or loaded data.

The first profile group is populated by `0x516500`, called from
`0x52a8a8` during profile setup. It walks records at `0x8a1ccc` in
`0x890`-byte strides, filters them by fields `+0x40`, `+0xda`, and
`+0x844`, and stores up to 48 IDs at record `+8`
(`0x516537–0x5165ad`). Each ID is generated by `0x50b990` using format
`STOCK_%s` at `0x79b120` and the source record pointer as the string
argument. The source strings and other possible writers still need an
inventory before the earlier-match condition can be resolved.
The source pointer is assigned by the `0x34600` chunk handler at
`0x636be0–0x636c28`: `0x636bf7` stores the aligned chunk payload in
`0x8a1ccc` and visits 46 rows. This connects the strings to the loaded
car table; it does not rule out different table contents or other record-ID
writers.

For the installed `GLOBAL/GLOBALB.BUN` examined here, chunk `0x34600`
starts at file offset `0x6c5d00` and contains 46 rows. Hashing `STOCK_`
followed by each row's model string with the routine above yields no match
for any of the 20 generated `TUNED_CAR_%d` IDs. This covers all 46 rows,
including those excluded by the `0x516500` filters, but only for this data
file and IDs generated from indices 0–19. It does not exclude other writers,
modified data, or IDs restored from a save. The initializer clears the
first group's ID fields before populating them (`0x516517–0x51652d`), and
`0x52a8a0` invokes it before resetting the saved-record headers and building
the profile pointer array (`0x52a8a8–0x52a8fb`). The writer and save-load
inventory is still in progress.

A separate profile-data copy at `0x516850` restores six 32-bit fields for
all 48 first-group records from its input buffer; the second field goes to
record `+8` (`0x51685e–0x5168a9`). It then restores the first-group count
and the saved-car records (`0x5168ab` onward). Thus the table-only collision
check cannot establish the IDs in a restored profile. The profile deserializer calls this copy at `0x5344f3–0x5344ff`.
Its input validation and the provenance of the saved IDs remain to be traced.
The corresponding profile writer calls `0x5166b0` at `0x52a298–0x52a2a1`;
that routine writes the runtime first-group `+8` ID to each serialized row
at `0x5166d7–0x5166d9`. A profile produced by this writer therefore retains
those IDs across the copy, subject to the surrounding save/load paths.

The restore is reached through two entry paths. `0x534770` calls the full
profile deserializer at `0x5344d0` normally, but when state `+0x156a8` is
4 it instead selects a profile using index `+0x20358` and calls the same
record copy directly with length `0x993e` (`0x534770–0x5347ab`). The
other path at `0x5347c0` makes the same state-dependent choice from the
buffer at `+0x16778`, then frees that buffer (`0x5347c0–0x534834`).
The normal entry at `0x4a9931` is conditional on a successful operation:
fields `+0x28`, `+0x2c`, `+0x54`, and `+0x50` must respectively satisfy
`0x10d`, equal lengths, and zero status (`0x4a98f4–0x4a9931`). This
establishes a surrounding operation-status gate, not validation of the
individual restored IDs. Both restore paths copy the first-group ID words
from their input; neither establishes that a restored ID originated from
this installation's current car table. The other entry's buffer provenance
and the ID writer inventory remain under investigation.

A search of the segmented disassembly for stores to `+0x16778` with any
base register found the nonzero assignment at `0x52a496`: `0x52a460`
allocates a buffer of `0xd692` bytes and serializes the current profile
into it with `0x52a280` (`0x52a481–0x52a4b1`). The other matching stores
clear the pointer at construction or after freeing it (`0x53ee17`,
`0x5032d6`, `0x52a5b7`). The restore at `0x5347c0` therefore has an
identified in-memory snapshot producer, subject to the known gaps in the
segmented disassembly and any indirect writes. This narrows the provenance
question to the profile state at snapshot time; it does not resolve IDs
that the profile previously loaded from external data.
`0x52a280` writes its record block first by calling `0x5166b0`
(`0x52a28b–0x52a2a1`), so the snapshot's first-group IDs come from
that writer. `0x52a4c0` independently serializes the current profile,
compares it with the saved snapshot and frees both temporary and snapshot
buffers (`0x52a4db–0x52a5c1`).

### First-group virtual dispatch

The first-group vtable at `0x79aadc` has `0x503a80` in slot `+0xc`;
the preceding slot `+4` is `0x503a30`, which returns record `+0x18`.
Thus, if this group wins the ID search at `0x540201–0x540239`, the
setup invokes `0x503a80`, rather than the saved-car method `0x516ac0`.
The first-group method passes its record's `+0x18` to the vehicle
initializer `0x610270`, passes participant index plus one to `0x61c280`,
and calls `0x637040` with the participant index (`0x503a80–0x503ab0`).
The initializer clears the 170 part pointers at vehicle `+0x590` and
initializes its `+0x10` subobject (`0x61028c–0x6102d9`); `0x637040`
then resolves and installs default part pointers, with special handling for
some indices (`0x637050–0x637099`, `0x63709b–0x6370dc`, and
`0x63712b–0x637178`). Unlike `0x516ac0`, this method does not copy a
saved tune record to vehicle `+0x398`. The later participant rebuild still
runs, so this observation alone does not establish its final effective tune.

The first-group initializer assigns the table row index to record `+0x18`
at `0x51659d–0x5165a0`. The restore loop also copies that field from the
sixth word of each serialized row (`0x51689b–0x5168a7`). Consequently a
restored first-group match carries both a restored ID and a restored table
index into this virtual path; the current installation's initial table scan
alone does not establish either value after a restore.

The local vehicle's tune begins with neutral bytes even before this dispatch.
The constructor at `0x540197–0x54019b` calls `0x5ac6e0` on its `+0x10`
subobject; `0x5ac730–0x5ac738` calls `0x5a7970` on that subobject's
`+0x374`. The latter fills 41 bytes at `+0x14` with decimal 100
(`0x5a7973–0x5a79a6`), corresponding to vehicle `+0x398`. The subsequent
vehicle initializer `0x610270` calls `0x5a7890`, which resets the selection
subobject but does not itself write those bytes (`0x6102cd–0x6102d9`,
`0x5a7890–0x5a78da`). The stock method's `0x61c280` writes vehicle
`+0x584`, `+0x588`, and `+0x58c`, while `0x637040` installs part pointers
and invokes the part-dependent helper `0x61bcd0`. The latter's complete
effects and the later rebuild remain to be checked before concluding that
the effective tune stays neutral.

The part helper `0x61bcd0` initializes 170 visibility bytes at vehicle
`+0x838`, scans the 170 part pointers at `+0x590`, and handles several
indices specially. For index 6 it also resolves additional part pointers and
updates visibility bytes (`0x61bf19–0x61c259`); for index 9 it may replace
the pointer at `+0x5f4` (`0x61be3d–0x61bed3`). Its table-indexed store at
`0x61bdd9` uses an offset from `0x802de8`, so its possible destinations need
the table contents checked before ruling out an overlap with tune bytes.

The subsequent `0x5b4fc0` rebuild calls `0x5b4dc0`, which composes the
component block (`0x5ac4f0`, `0x5997e0`) and calls `0x59b0e0` on the tune
subobject. That routine counts applicable descriptors for indices 0–24,
with an additional gear-count condition for indices 10–15, and the rebuild
calls `0x5b4780` when the count is positive (`0x5b4e0c–0x5b4e1f`).
`0x59ae40` selects descriptors from the global array at `0x86b340`, using
an enable byte associated with the selected component and preferring the
highest descriptor priority (`0x59ae40–0x59ae8e`). Thus neutral stored
bytes and an empty descriptor set are separate conditions; this trace does
not yet establish the stock participant's final effective tune.
The descriptor pointer and count are assigned by `0x59ae20` from a
chunk payload pointer and its length divided by 24. The direct caller found
in the segmented disassembly is `0x512d5c`, inside the handler for parent
chunk `0x80034a10` (`0x512c00–0x512c50`, `0x512d54–0x512d61`). As noted in the range-selection trace above, the child is `0x34a1a`;
the inspected data contains 62 records. Which of those records apply to a
particular stock participant remains to be determined.

A segmented-disassembly search for common explicit stores to displacement `+0x5c0`
with arbitrary base registers found the two byte stores above, a dword store
at `0x5d1697`, and an indexed stack store at `0x5fea83`. The dword store
uses a pointer loaded from `[esi+0x1c]` amid a sequence of string-hash and
adjacent-field writes (`0x5d1636–0x5d16f8`); its object identity has not
been established. This inventory does not exclude indexed, aliased, bulk,
or omitted writes to the selector byte.
The `0x5d1697` store belongs to the constructor beginning at `0x5d0f80`:
that routine allocates a separate `0x988`-byte block, saves its pointer at
`[esi+0x1c]`, and fills successive string/hash entries in it
(`0x5d0f9f–0x5d102b`). It is therefore a store in that allocated block,
not a demonstrated writer to the selector's vehicle object.

### Stock part-helper table follow-up

In the inspected executable, the first words of the 170 entries at
`0x802de8` are respectively 0 through 169. The search at
`0x61bda3–0x61bdcb` can also terminate without a match with index 170;
the word at that index is zero. Therefore, for these table contents, the
indexed write at `0x61bdd9` addresses vehicle `+0x838` through `+0x8e1`,
and cannot overlap the tune bytes at `+0x398`. Index 69 is skipped by
`0x61bdcd–0x61bdd0`. The no-match case still performs a write, at `+0x838`.
This finding is specific to the inspected table and does not establish the
effects of the helper's callees or the subsequent rebuild.

The descriptor enable-byte input has a more direct initialization path:
`0x5a7890` calls `0x5a6450(-1)` on its `+0x2e0` selection object, then
stores that object's address in the tune subobject at `+0x37c`
(`0x5a789b–0x5a78d2`). The latter visits the available component groups and
calls `0x5a6400` with zero; that walks each group's entries and calls
`0x5a6320` to clear their selected bytes (`0x5a6450–0x5a6499`,
`0x5a6400–0x5a6445`, `0x5a6325–0x5a6371`). The descriptor lookup tests
those same selection-relative bytes at component offset `+0x50`
(`0x59ae6c–0x59ae74`). The subsequent rebuild can enable components again:
when its flag is zero, `0x5ac4f0` invokes `0x5a64a0` for each of ten
categories before recomposing the effective block (`0x5ac4f0–0x5ac542`).
Thus the initializer's clearing alone does not determine the descriptor set
at the later lookup.

### Participant upgrade selection before rebuild

The participant setup has an additional selection pass between the vehicle
copy and the `0x639ce0` rebuild. At `0x540270–0x5402df` it visits categories
0–9 and, for each level from 1 through a category-specific upper bound, finds
a matching group in the array at `0x8383f8` (group stride `0x17c`). It calls
`0x5a6400` with the group and value 1; that routine visits its `0x5c`-byte
entries and invokes `0x5a6320` to select them. The latter can refuse a
selection if either of its two prerequisite components is not selected, and
clears conflicting components before enabling a successful entry
(`0x5a6374–0x5a63ed`). Thus even the first-group stock path can acquire
selected descriptors before the participant rebuild; constructor neutrality
alone is not evidence that the descriptor count stays zero.

The upper bound is the global integer at `0x7faac0` when it is in 0–3;
otherwise it comes from the ten-word array at `0x865058`
(`0x54025d–0x54028e`). One setup branch, gated by nonzero `0x8650b0`, fills
that array with 3 and then resets category 2 to zero (`0x53fed6–0x53ff7d`).
The segmented scan finds the array initialization via `rep stosd` and that
direct category-2 store, but does not establish other indirect writers or the
values entering the other setup branch. The active global override, group
table contents, and entry prerequisites therefore matter to the resulting
descriptor set. This pass also runs after the saved-car vehicle copy, so it
is relevant to saved-car participants, not only the first-group path.

The stock method's default visual lookup explicitly requests level zero:
`0x637070–0x63707c` calls `0x61bc80`, which walks candidates until
`part[5] >> 5` equals the requested level (`0x61bc80–0x61bcc9`). The
part helper's indexed part-pointer writes do not replace indices 1, 2, 6,
11, or 12 (`0x61be3d–0x61c259`); those are the inputs used by the aero
selection branch at `0x639a9f–0x639ba7`. This narrows the stock visual
input, but the separate upgrade-selection pass above still has to be
accounted for before deriving its effective tune.

The group-array pointer and count are initialized by `0x500000` from a
child payload of `0x80034a10`; the handler calls it at `0x512cca–0x512cd7`.
The initializer also builds an index from each entry's component ID to its
entry address (`0x50001a–0x50006a`). The data and selection consequences
are examined below.

The jump-table entry for child `0x34a15` points to the group initializer at
`0x512cca` (table entry `0x512dec`). In the inspected GLOBALB, the two
`0x34a15` leaves at file offsets `0x75ccf0` and `0x764dc8` each contain
30 groups: every category 0–9 has a group at each level 1–3. The first
three words of each row are category, level, and entry count, respectively;
the corresponding component IDs agree between the two leaves. This establishes
that the setup's group lookup has a matching row for those categories and
levels in these data, but its final enabled set still depends on the active
bounds and the entries' prerequisite and conflict fields.

The two inspected `0x34a15` payloads are byte-identical. Their 30 groups
contain 66 entries in total; every entry's two prerequisite words at entry
`+0x54` and `+0x58` are `-1`. The conflict words are not all empty. For
example, category 8 has component IDs 53, 54, and 55 at levels 1, 2, and 3;
each excludes the other two. Starting with all three disabled, the setup pass
with a category-8 bound of 3 enables 53, then 54 clears 53, then 55 clears
54. It therefore leaves 55 enabled for this category at the end of that
pass. This is a data-specific result before the later `0x6399d0` and
`0x5b4fc0` calls, not a complete race-time descriptor selection.
At that point, the inspected descriptor table associates component 55 with
grade 3 for both tire-grip IDs 19 and 20 (`0x761604–0x76167c`), so the
example has applicable tire descriptors at the end of the setup pass. The
actual bound and any later selection changes must still be established for a
particular participant.

For the inspected group data, category 9 contains IDs 56–67. Every one of
its conflict references is also in 56–67, and its prerequisite words are
all `-1`. Consequently, the category-9 clearing and selection operations in
the visual-part branch of `0x6399d0` cannot themselves clear tire component
55 through the conflicts or recursively select a prerequisite that does so.
This is a property of the inspected data, not a proof about the helper's
other calls or all subsequent rebuild operations.

If the stock path reaches this branch with those five part pointers still
null or at the default level zero, the `+0x5a8` test takes the clear path,
and the four subsequent level tests enable none of IDs 56–67
(`0x639a9f–0x639ba7`). With `0x7fc290` nonzero, category 9 is therefore
cleared at this point. This conclusion is conditional on the pointers at
the call, including any effects between default-part installation and the
rebuild; it says nothing about the other categories.

The participant call supplies `(0, 1, 1, 1)` to `0x639ce0`; the latter
forwards `(1, 1, 1)` to `0x5b4fc0`, which passes its second argument through
`0x5b4dc0` to `0x5ac4f0` (`0x639ce8–0x639d0b`, `0x5b5038–0x5b5043`,
`0x5b4de2–0x5b4dfc`). With that argument nonzero, `0x5ac4f0` skips its
ten-category `0x5a64a0` loop (`0x5ac4f0–0x5ac533`). This eliminates that
specific reselection loop from this participant rebuild, while leaving its
other component-composition calls and earlier visual helper effects to trace.

### Visual inputs between stock installation and rebuild

The participant constructor copies all 170 part pointers from the local
vehicle to the participant vehicle (`0x637443–0x637449`,
`0x4134e2–0x4134f9`). Thus it preserves the five pointers used by the
category-9 visual test. The intervening category pass calls `0x5a6400`,
which calls `0x5a6320` for each group entry. Its selection and conflict
stores address selection-object `+0x50+component ID`
(`0x5a6325–0x5a6333`, `0x5a6365–0x5a6368`, `0x5a63c0–0x5a63ed`);
the pass supplies zero for recursive prerequisite selection
(`0x5a6420–0x5a642c`). In the inspected group table, entry IDs range from
0 to 67 and nonempty conflict IDs from 8 to 67. The resulting stores are
within vehicle `+0x340..+0x383`, away from the part-pointer array at
`+0x590`. Consequently the category-9
visual test sees the pointers left by the stock installer on this path.
The level-zero lookup and direct helper write inventory above narrow the
clear-path condition, but the helper's called routines and the global byte
still need examination.

### Stock part-helper callee follow-up

For the stock installer's level-zero or null index-6 part, the helper takes
`0x61c170` and does not enter the formatted-name branch at `0x61bf3a`.
The remaining part lookups at indices 6 and 9 call `0x61b980` with the
separate global object `0x8a2b68`, a car index, a part index, and lookup
arguments; they do not pass the vehicle pointer (`0x61beaa–0x61bece`,
`0x61c170–0x61c207`). `0x61b980` calls `0x6101e0` and `0x61b670`.
The former reads the car and part tables and may write the temporary globals
`0x8a0380` and `0x8a0384`; the latter searches part records and returns a
pointer (`0x6101e0–0x61025f`, `0x61b670–0x61b974`). Its callees
`0x610020`, `0x6100a0`, `0x502fd0`, `0x488c50`, and `0x43db50`
perform comparisons, lookup, or hashing, with no vehicle pointer passed.
The other helper calls `0x60fef0`, which searches part attributes, and
`0x50f1d0`, which reads a global byte (`0x60fef0–0x60ff6f`,
`0x50f1d0–0x50f1d5`). Subject to the table and pointer validity assumptions
already described, this closes the called-routine gap for preservation of
the five visual inputs on the stock level-zero path. It does not establish
the global byte's value or the participant's upgrade bounds.

### Executable defaults for participant selection controls

In the inspected executable's initialized `.data`, the dword at `0x7faac0`
starts at `-1`, and the byte at `0x7fc290` starts at 1. The participant
setup therefore uses the per-category array rather than the global 0–3
level override if the former value has not changed. With the latter byte
unchanged, the zero-first-argument branch of `0x6399d0` enters the visual
part selection at `0x639a9f`, while the category-9 chooser inside
`0x5ac4f0` is skipped (`0x5ac5d7–0x5ac5e6`). These are executable defaults,
not proof of the values at a particular race.

A bytewise search of the inspected executable for the little-endian address
`0x7faac0` found only the two direct reads at `0x54025d` and `0x5402d6`;
the corresponding search for `0x7fc290` found only the reads at `0x5ac5df`
and `0x639a92`. This narrows the direct-reference inventory but cannot rule
out computed addresses, bulk writes, or runtime patching. The category array
at `0x865058` lies outside the file-backed `.data` section, so its race-time
contents cannot be inferred from these initialized bytes. Its explicit
initializer under the `0x8650b0` branch is documented above.
Searching code immediates below the visual flag finds the nearest preceding
referenced bases at `0x7fc1d8` and `0x7fc120`; the observed accesses at
`0x5b08d3` and `0x5b089c` read indexed floats and write results through
the routine's separate object pointer. They are not direct indexed stores
through those bases. This narrows two nearby paths without proving that the
object pointer or another computed or bulk destination cannot alias the flag.
A bytewise search for the ten individual array-element addresses found only
`0x865058` at the two array references and `0x865060` at the category-2
store. This also does not exclude indexed, computed, or bulk writers.
The PE section header gives `.data` a virtual size of `0xd35f8` and raw size
of `0x35000`, placing this array in the loader-zeroed virtual tail. Its ten
entries therefore start at zero on image load, before any initialization or
runtime writes; this does not establish their values when participants are
constructed.

The segmented disassembly contains two direct calls to the participant setup
at `0x53feb0`. The call at `0x4eb39c` follows the event value
`0xed5a2448`; the call at `0x580e45` requires a nonzero `0x864fac` after
the preceding `0x580880` check (`0x580e2c–0x580e45`). These call-site
conditions do not by themselves establish the selection bounds.

The address `0x8650b0` is also passed as a four-byte buffer at `0x5fca4c–0x5fca58`,
when its value is nonzero and `0x89e830` is zero. The receiving routine
`0x57cb00` forwards that pointer through `0x6f876c` and `0x6f782c` into an
operation object; its execution invokes a virtual slot `+0x18` with the
buffer (`0x6f85b9–0x6f85d4`). The direction and target of that virtual
operation require further tracing before this reference can be classified as
a writer or excluded from the control's writer inventory.

The operation is also used by a formatted-output path. `0x579c10` allocates
a buffer, passes it to `0x43fbc0`, passes the returned length and that buffer
to `0x6f876c`, then frees the buffer (`0x579c10–0x579c63`). The formatter
passes the buffer into `0x43e950`, whose ordinary-character path stores
characters through the buffer pointer (`0x43fbe3–0x43fc06`,
`0x43ea31–0x43ea39`). This is evidence that the operation consumes a buffer
on that path, but it does not by itself identify the virtual target used for
the control's file or exclude a different target with different behavior.
The object supplying the virtual target is registered by `0x6f7266`, which
stores its argument at the worker's `+0x80` (`0x6f7266–0x6f7288`). Startup
registers `0x8ad618` and additional objects drawn from the table at
`0x813b08` (`0x6f7dfb–0x6f7e23`, `0x6faedf–0x6faf17`); another registration
occurs at `0x57cdc1`. The relevant backend and its slot remain to be traced.
That last registration receives the object returned by `0x57b640`; on its
successful allocation path the constructor assigns vtable `0x7a0428`
(`0x57b663–0x57b6b3`). Slot `+0x18` in that table is `0x570a70`, which
returns zero without touching the supplied buffer. This rules out a buffer
write by that particular slot; the worker chosen for the control's file
has not been established.

The startup registrations can also be classified. The initializer at
`0x7814fa` assigns vtable `0x7c2ed0` to `0x8ad618`; its slot `+0x18` is
also `0x570a70`. The 26 addresses in the table at `0x813b08` match the
objects initialized at `0x78153f–0x781900`, each with vtable `0x7c30f8`.
That table's slot `+0x18` is `0x6fae3f`, which calls the `WriteFile` import
at `0x783224` with the supplied buffer. Thus these startup backends consume
the buffer or leave it untouched, rather than filling it. This conclusion
assumes their initialized vtables are still in place and does not exclude
unidentified registrations or later changes to a backend object.

The remaining direct registration found in the segmented call inventory is
`0x48654f`. It registers the object returned by `0x6f6750`; on its
allocation path that calls `0x6f6b76`, which installs vtable `0x7c2e2c`
(`0x486530–0x48654f`, `0x6f6753–0x6f6768`, `0x6f6b76–0x6f6b85`).
The table's slot `+0x18` is `0x570a70`, which returns zero without writing
the buffer. This classifies the fourth direct registration site under the
same initialized-vtable assumption; the segmented scan alone does not rule
out indirect registration calls or subsequent vtable changes.

A bytewise search of the executable for the address `0x8650b0` finds 15
occurrences. Fourteen are direct loads in the segmented disassembly; the
remaining occurrence is the buffer argument at `0x5fca4e` discussed above.
This inventory does not exclude computed addresses, bulk writes, or indirect
backend registration, so it does not establish the control's race-time value.

### Selector gate writer follow-up

The selector override at `0x5f471e` tests byte `+0x5c0` on the vehicle
object. A direct displacement search of the segmented disassembly found a
byte store at `0x604673` during object initialization and an update at
`0x5f6d00`; it is not a complete inventory of computed or bulk stores.
The initializer has cleared `ebx` at `0x6042a6` and stores `bl` to the
byte. The update calls `0x5e68d0` on the subobject at `+0x5c4`, then sets
the byte to whether that subobject's `+8` pointer is nonzero
(`0x5f6cd0–0x5f6d00`).

The lookup can replace that pointer through `0x5e6890`, after consulting
`0x5dfeb0` and `0x591380` (`0x5e68ff–0x5e6967`). The pointer is also
cleared by `0x5dc9c0` (`0x5dc9c0–0x5dca0a`). The update is called for
each entry of the array at manager `+0x1c` in `0x609ce0`
(`0x609d04–0x609d20`), and from other paths including `0x5fbdd7` and
`0x5fbdec`. These observations identify the gate's immediate writer, but
do not establish the lookup result or the ordering of an update relative
to a particular selector dispatch.

The displacement inventory also includes an address passed to a serializer:
`0x5fb803–0x5fb80c` passes vehicle `+0x5c0` to `0x571640` with a one-byte
length. When serializer byte `+0x41` is set, that routine calls `0x5715b0`,
which copies a byte from the serializer buffer into the supplied address
(`0x571670–0x57168a`, `0x5715b0–0x5715ee`). When byte `+0x40` is set,
`0x571550` copies in the opposite direction (`0x571652–0x57166c`,
`0x571580–0x57158a`). Thus restoration is another possible gate writer,
not merely a direct byte store. The manager serialization loop passes its
serializer to `0x5fb5f0` for each object (`0x5ff9aa–0x5ff9da`). On the
`+0x41` path, that vehicle routine subsequently calls the selector twice,
first with zero and then with a restored value (`0x5fb843–0x5fb8eb`), so
the restored gate is relevant before any later position update. This does
not establish that a particular participant takes the restoration path.
The caller chain is `0x57c1d0 → 0x57bfe0 → 0x60a610 → 0x5ff890 →
0x5fb5f0`: `0x57c1d0` resets the serializer position, sets `+0x41`
around the call, and clears it afterward (`0x57c1d0–0x57c1eb`).
`0x57bfe0` selects the `0x60a610` route only after its string comparison
at `0x57bfeb–0x57c01a`. The companion `0x57c080` sets `+0x40` while
calling the same entry (`0x57c10f–0x57c131`), matching the opposite
copy direction.

One route into the restore is conditional on byte `0x89e7ad`: the code at
`0x60a89e–0x60a8b1` calls `0x57d190` when it is nonzero. That routine
looks up two records by name and calls `0x57c1d0` for each one found
(`0x57d1a3–0x57d1e0`). The first name, `REPLAY_MANAGER_STATE` at `0x7a08c0`, takes the special
`0x57ad80` return in `0x57bfe0`, bypassing `0x60a610`; the second name,
`REPLAY_RACE_SNAPSHOT` at `0x7a082c`, takes the general path to
`0x60a610` (`0x57bfeb–0x57c05c`). The lookup walks the manager's list and
compares record names (`0x578fd0–0x579018`). Another direct call to
`0x57c1d0` appears at `0x4c1166`; these call sites identify restoration
routes, not evidence that either is used for every race.

### Restore enable and record handoff

The direct byte-reference scan also finds a store of 1 to `0x89e7ad` at
`0x5791ee`. It follows a named-list search and calls `0x5ed5f0` and
`0x5ed6b0` on the object beginning at `0x89e7a0` (`0x579190–0x5791f6`).
The segmented call inventory finds `0x4fef60` calling this routine; it
then sets `0x864fac` to 1 (`0x4fef60–0x4fef6f`). At `0x580e2c–0x580e45`,
a nonzero result from `0x580880` selects that call, while a zero result
can select participant setup `0x53feb0` if `0x864fac` is nonzero. These
are alternate branches of that invocation, so this does not prove that
restore is enabled or a matching record exists when participants are built.
The direct byte scan does not exclude indirect or bulk writes to the flag.

The other restore call, `0x4c1166`, receives the pointer in object `+0xcc`.
The enclosing routine waits for a nonzero pointer, an elapsed-time comparison,
and a zero result from `0x5e7a40` before passing it on
(`0x4c10e3–0x4c1166`). The pointer is assigned by `0x4a4bf0` from its
argument and cleared after the restore (`0x4a4c74–0x4a4c78`, `0x4c11ae–
0x4c11b4`). One caller obtains that argument from the named-record lookup
`0x578fd0` (`0x4c1236–0x4c1260`); two others take it from an object
array (`0x4a4db3–0x4a4db9`, `0x4a4e64–0x4a4e6a`). The segmented
all-register displacement search includes other `+0xcc` stores belonging
to other objects; it is not proof of a complete writer inventory for this
object. These observations identify sources for the pointer, not when a
particular race restores it.

The callee `0x5ed5f0` is itself a flag writer: it clears 0x80 bytes at
its object argument with `rep stosd`, then explicitly clears byte `+0xd`
(`0x5ed5f0–0x5ed618`). With object `0x89e7a0`, this clears `0x89e7ad`.
The segmented scan finds calls with that object at `0x53fc28`, `0x53fd3a`,
`0x5791de`, and `0x57ff4b`, plus a tail call at `0x77eda5`. The call at
`0x5791de` precedes the set-to-one store described above; the others
show that the flag can be reset through a bulk or object-relative write
without another direct reference to its absolute address. Their ordering
relative to a specific race's restore remains to be established.
One reset route is conditional: `0x601c80` calls `0x53fd30` when
`0x864fac` is zero and `0x86676c` is nonzero (`0x601cc7–0x601cde`).
The same `0x864fac` is set after the flag-enable routine at `0x4fef65`;
this local condition alone does not establish the order of those routes.
In the intervening `0x5ed6b0` serialization, the first two fields cover
object `+0..+7`, followed by the dword at `+8`; the next field begins at
`+0x10` (`0x5ed6c9–0x5ed705`). Thus these initial serializer calls do
not cover flag byte `+0xd`. This observation alone does not classify every
indirect or bulk write elsewhere.

The array feeding those two `0x4a4bf0` callers is built by the object
constructor. It traverses the list at manager `+0x98` through `0x579020`,
filters records using their names and times, and stores each accepted record
pointer at object `+0x80+8*i`, alongside a converted value from record
`+0x28` (`0x4c0bf5–0x4c0cc5`, `0x579020–0x579041`). The constructor
itself also selects an array entry for `0x4a4bf0` (`0x4c0f20–0x4c0f46`).
The records available in that manager list still depend on runtime state.

### Restore record list and gate lookup follow-up

The restore's record list has a specific handoff. Before its two named
lookups, `0x57d190` splices the entire global list headed at `0x86519c`
onto manager `+0x98` (`0x57d193–0x57d19e`, `0x43beb0–0x43bed3`).
The earlier flag-enable routine searches that same global list for
`REPLAY_RACE_SNAPSHOT`, passes the resulting list position to the serializer
for `0x89e7a0`, and then sets the enable byte (`0x579190–0x5791f6`). The later lookup can therefore
find that same list member after the splice, provided it remains in the list
and no intervening operation removes or changes it. Between the two named
lookups, the restore calls `0x57aad0`, so that condition needs checking for
the snapshot specifically.

Manager construction initializes `+0x98` as an empty list. If byte
`0x865564` is nonzero, it splices the list at `0x865590` into it and takes
ownership of the pointer at `0x86558c` (`0x57a898–0x57a8a5`,
`0x57a96f–0x57a994`). The serialization entry `0x57c080` is another source
of manager records: when manager `+0x78` is nonnegative it moves a record
from manager `+0x90` to `+0x98`, assigns the supplied name and serializes
into it; an oversized result is moved back (`0x57c083–0x57c0da`,
`0x57c10f–0x57c179`). These paths describe record provenance without
assuming that a particular snapshot exists at race time.

The gate update passes the vehicle's two coordinates at `+0x60` and zero as
the extra distance to `0x5e68d0` (`0x5f6cd5–0x5f6ce3`). The lookup uses
a cached coordinate and distance in the subobject at vehicle `+0x5d0`;
when its comparisons request a new lookup, `0x5dfeb0` searches the list
headed by `0x883e70` and writes the selected entry at subobject `+8`
(`0x5e68d8–0x5e6918`, `0x5dfeb0–0x5dff44`). Its signed word at entry
`+8` is passed to `0x591380`, which indexes the table at `0x88f770` through
`0x5d3c10` (`0x5e691c–0x5e6941`, `0x591380–0x591392`). The returned
pointer becomes vehicle `+0x5cc` via `0x5e6890`, and the gate is set to
whether that pointer is nonzero. Thus the relevant inputs include position,
the spatial list, and the indexed pointer table, not just the requested
selector.

The indexed pointer table is initialized to zero by `0x5e81d0`, called for
`0x88f768` at startup (`0x77e6a0–0x77e6a5`, `0x5e81d1–0x5e81ea`). A
registered handler for chunk type `0x80034130` calls `0x5e78a0`
(`0x77e6c0–0x77e6d4`, `0x5e81c0–0x5e81ca`). With `0x864f60` zero,
that handler allocates and initializes an object, derives an index from its
word `+0x30`, and stores the object in the table
(`0x5e7903–0x5e7955`). Its counterpart can clear the indexed entry and
free the object (`0x5e8210–0x5e829c`). Consequently the zero-initialized
state is not sufficient to predict the gate after content is loaded or
unloaded; the relevant chunk and position must also be known.
The object's index word is copied from the aligned payload of nested chunk
`0x34131` by `0x5d8140` (`0x5d8160–0x5d8172`). After insertion,
`0x5e6980` walks a separate list and can attach matching subobjects to the
new object (`0x5e6980–0x5e69e9`). This is another object-relative writer
of a lookup subobject's `+8` pointer, so its value can change as a consequence
of content loading as well as a direct `0x5e68d0` lookup.
Other vehicle paths call `0x5e68d0` on that same `+0x5c4` subobject,
including `0x5fbcd5` and the conditional call at `0x6048ca`; each reads the
resulting `+8` pointer afterward (`0x5fbcda–0x5fbce7`,
`0x6048bf–0x6048d9`). These calls need not immediately update the separate
byte `+0x5c0`, which `0x5f6cd0` synchronizes in its own path.
In particular, `0x5dc9c0` clears the attached pointer and places that
subobject on the list headed at `0x88f748` (`0x5dc9f1–0x5dca21`), the
list subsequently scanned by `0x5e6980`. The loader compares the cached
spatial entry's signed word with the new object's word `+0x30` minus
`0x800dfc` before attaching it (`0x5e6980–0x5e69d8`).

The intervening `0x57aad0` call does not itself splice or unlink the
snapshot list in its visible instructions. On its allocation path it calls
`0x579080` eight times; that routine allocates a fresh record and appends it
to the separate list at manager `+0x90` (`0x57ab4a–0x57ac05`,
`0x579080–0x5790db`). Other calls in `0x57aad0`, and the earlier optional
manager-state restore, still need to be accounted for before treating the
snapshot's continued presence as established.

The spatial list has a content source as well. The wrapper at `0x5ea0f0`
passes the object at `0x883e70` to `0x5e9c10`, which accepts parent chunk
`0x80034150` and walks nested `0x34152` records. It links qualifying records
directly into the list at object `+0`; the rest go into the separate list at
`+8` (`0x5e9c10–0x5e9cb2`). The classification uses the signed word at
record `+8`, dividing by 100 and checking the quotient, remainder and
`0x800dfc`. The lookup `0x5db850` scans the first list, tests each record's
bounds and shape, and can move a matching record to the list head
(`0x5db850–0x5db8e0`). If no direct match exists it calls `0x5db770` for a
nearest candidate and compares its distance to a constant before returning
it or null. This ties the gate to loaded spatial records and their order,
but does not identify which records are present at a participant's position.
The cached-entry check at `0x5d7090` uses the same bounds and polygon tests
as the first-list search (`0x5d7090–0x5d70ca`, `0x5db867–0x5db893`).
A successful cached check avoids a fresh list search and refreshes the
cached distance (`0x5dfef5–0x5dff08`); list order alone therefore does not
determine every update's result.
The same chunk walker copies the first dword of nested `0x34151` into
`0x800dfc` (`0x5e9d69–0x5e9d78`). A search of the segmented disassembly
found this direct store and multiple direct reads, including the list
classification and attachment comparison. The walker processes nested
chunks in their encountered order, so the value used to classify a
`0x34152` record depends on the value already in the global at that point;
this does not establish a chunk ordering or exclude indirect writers.
The repository's existing district-format notes identify the record bounds
and polygon vertices, and its world-instance reader already parses those
records; see `docs/FORMATS.md` (instance-driven world districts) and
`src/world_instance.c` (`winst_parse_regions`). That parser alone does not
supply the gate's loaded-object table, cached attachment or update ordering.

### Restore handoff: intervening manager-state work

The optional manager-state restore at `0x57ad80` serializes manager fields
`+0x78`, `+0x7c`, and `+0xd4`, then a count-controlled array starting at
`+0xe0`, another count at `+0x40e4` and its 16-byte entries starting at
`+0x40ec`, and `+0x40e0` (`0x57ad9d–0x57af4e`). For valid counts,
these destinations do not overlap the record-list head at `+0x98`. Its
entry and exit helpers `0x578ce0` and `0x578d90` update serializer bookkeeping
rather than the manager list (`0x578ce0–0x578d85`,
`0x578d90–0x578e05`). Although the restore can change `+0x78`, the caller explicitly sets it to
-1 immediately before `0x57aad0` (`0x57d1bd–0x57d1c6`), so the restored
value does not control that routine's initial sentinel test on this route.

On that allocation path, `0x57aad0` initializes a newly allocated buffer
through `0x575020`, stores it at manager `+0x8c`, and calls `0x579080`
eight times (`0x57ab8a–0x57ac05`). `0x575020` initializes the supplied
buffer and does not receive the manager pointer (`0x575020–0x575080`).
The other calls on this path include allocators and state or capacity queries;
this narrows the intervening list-mutation question but does not establish a
complete indirect-write inventory or prove snapshot availability for a
particular race.

After that forced sentinel, `0x57aad0` still returns early if global
`0x89e7b0` is zero or 7, `0x89e7c0` is 2, or `0x5f00f0` returns nonzero
(`0x57aadd–0x57ab1a`). The last test reads byte `0x89cf69` and the two
dwords `0x8669f4` and `0x866a14` (`0x5f00f0–0x5f0111`). If those
conditions pass, its capacity check calls `0x43e910(0)`; that helper can
indirectly dispatch through slot `+0x18` of an entry selected from the table
at `0x82802c` (`0x43e910–0x43e930`). The selected backend and the writers
of those state inputs have not been established here.

A direct-store scan of the segmented disassembly finds several writers of
`0x89e7b0` and `0x89e7c0`, including participant setup: `0x53feb0` copies
`0x7faa28` and `0x7faa1c` into them, or sets both source values to 1 when
`0x8650b0` is nonzero (`0x53fed6–0x53ff8b`, `0x540080–0x54009e`).
Other direct stores include `0x60719e`, which writes 7 to `0x89e7b0`.
The state fields also belong to the serialized object at `0x89e7a0`, so
this direct-store scan is not a complete writer inventory. The backend table
at `0x82802c` has an indexed setter at `0x43cb00–0x43cb0f`; identifying
its registered entry requires tracing its callers and initialization.
The segmented call scan finds registration and removal calls at `0x5e4d42`
and `0x5e4dcf`. Registration builds a callback record at object `+0xf1c`,
installs `0x5def00` at its slot `+0x18`, and indexes it by the object's first
dword (`0x5e4d00–0x5e4d42`); removal clears that index. If that record is
selected for index zero and the alternate table entry is clear, the capacity
helper reaches `0x5def00`, which walks a list at the registered object
`+0x14` and returns the largest `+0xc` value among entries whose byte
`+0x10` is zero (`0x5def00–0x5def28`). The index, registration lifetime,
and list contents remain runtime inputs.
The direct constructor call at `0x5e4ed7` supplies index 1, not zero:
`0x5e4b70` copies its fourth argument into the indexed field
(`0x5e4bc7–0x5e4bd3`), and the caller pushes 1 for that argument
(`0x5e4ecc–0x5e4ed7`). It also initializes the first free-list entry with
the allocated buffer and its size (`0x5e4cac–0x5e4cd5`). The segmented scan
finds that one direct constructor call; it does not exclude indirect calls or
other writers to the table. Thus this registration alone does not establish
which backend, if any, is selected by `0x43e910(0)`.
If the alternate table's index-zero entry `0x828154` is nonzero,
`0x43e910(0)` instead returns `0x6300000`, enough to pass this capacity
comparison (`0x43e933–0x43e93c`, `0x57ab72–0x57ab84`). The initializer
`0x440360` installs such an entry at `0x828218` when its guard is clear;
the segmented scan finds a direct call at `0x5b7695`. Other routines also
write the table, so this does not establish its value at the restore.
The caller chain for that initializer includes `0x57ed10 → 0x5b7690 →
0x440360` (`0x57ed10–0x57ed1c`, `0x5b7690–0x5b7695`). This
establishes an initialization route, not the table's subsequent lifetime.
The caller `0x580e00` completes `0x57ed10` before choosing either
`0x4fef60` or `0x53feb0` (`0x580e1a–0x580e45`), so initialization precedes
both participant-setup branches on this route. The entry is not permanent:
the common free routine `0x440540` decrements an allocator's outstanding
count and, if the index-zero allocator's count is then zero, clears both
`0x828154` and its initialization guard `0x828510`
(`0x4405ef–0x44062e`). The indexed initializer `0x440330` can also replace
an entry (`0x440330–0x440355`). The value at snapshot restore therefore
still depends on intervening allocations, frees and registration.
During `0x57ed10`, the call to `0x5efe30` registers index 3, and
`0x4859b0` and `0x4ff680` register indices read from `0x7ec840` and
`0x7f6de4` respectively (`0x57ed5d–0x57ed62`, `0x57ed85`,
`0x57ed94`, `0x5efe30–0x5efe4f`, `0x4859d9–0x4859ec`,
`0x4ff72b–0x4ff74d`). Those two globals initially contain 6 and 5,
and the segmented scan found no direct stores to either. These observed
registrations do not replace index zero under those initial values; the
scan does not rule out indirect writes or other registration paths.
The index-3 registration first requests a `0x34800`-byte allocation with
flags zero and saves the returned pointer at `0x89cfa8`
(`0x5efe30–0x5efe4f`). Its corresponding object teardown unregisters index
3 and frees that pointer (`0x5efcb0–0x5efcef`). The allocation dispatcher
can instead use an index-zero callback if one is registered
(`0x4403be–0x4403dd`), so the retained buffer does not by itself prove
that the alternate index-zero allocator remains populated.
The indexed removal helper `0x43fb80` clears the entry selected by its
argument (`0x43fb80–0x43fb91`). The segmented call inventory finds the
teardown above passing index 3; it does not establish that indirect calls
cannot remove another entry.

A segmented all-register direct-store search for displacement `+0x21`
identifies `0x5fe2c1` as a writer of the query byte: `0x4a015f–0x4a0164`
passes `0x89cf48` as the object to `0x5fe2b0`, which clears object `+0x21`
(`0x5fe2b0–0x5fe2c1`). That call is conditional on `0x8500d0 >= 2`.
The displacement search also finds stores on unrelated objects and cannot
exclude indexed, indirect, or bulk writes; it does not determine the byte's
value on the restore route.
The same reset routine conditionally calls `0x58eb70` when `0x5838a0`
returns nonzero (`0x5fe2b3–0x5fe2bc`). If `0x866a14` is positive,
`0x58eb70` calls several helpers and clears that dword
(`0x58eb7e–0x58ebaa`); it also conditionally calls `0x588fb0` when
`0x8669f4` is positive. Other direct writers of `0x866a14` set it to 2, 3,
or 4 at `0x5899e0`, `0x589920`, and `0x589980`, respectively. These
paths show that the three inputs to `0x5f00f0` can be affected during the
same reset sequence, without proving that the sequence precedes a restore.
A separate `+0x21` store sets this same byte to 1: the direct call at
`0x4e52cd–0x4e52d2` supplies `0x89cf48` to `0x601c80`, which writes 1 at
`0x601cf0` on the path through `0x58f630`. An earlier conditional branch
can return before that store (`0x601c81–0x601c90`), so the call alone does
not guarantee the new value. The caller and reset routes are evidence of
both values, not of their ordering at snapshot restore.

The startup constructor is another writer of that byte, missed by the
segmented scan: `0x77ede0` passes `0x89cf48` to `0x5f9050`, which clears
object `+0x21` at `0x5f9203`. This establishes its initial value after
construction, not its value at a later restore. The apparent `+0x21` writer
at `0x5f17f8` belongs to a different construction path: `0x5f1670` uses
its supplied object pointer, and the direct calls found at `0x5f42c4` and
`0x5f4312` pass newly allocated `0x9c0`-byte objects. The segmented scan
therefore cannot be treated as a complete inventory even for direct
displacement stores.

A second route can set the same byte through `0x601c80`: `0x58147f–0x581484`
passes `0x89cf48` to `0x60aee0`. If its dispatch reaches `0x60af01`,
global `0x7fbe08` is zero, and `0x864fac` is nonzero, it calls `0x601c80`
with that same object (`0x60af01–0x60af25`). Under those conditions the
early return in `0x601c80` is bypassed and the byte is set to 1. This
identifies an additional update route; it does not determine the dispatch
state or its ordering relative to restore. The call is inside `0x5811c0`,
which `0x580e00` calls after its setup branch (`0x580e2c–0x580e70`);
`0x5811c0` skips this body when `0x864f4c` is nonzero
(`0x5811d4–0x5811dd`).

The common allocation dispatcher also lazily initializes the alternate
index-zero entry when its guard is clear, after first checking the indexed
callback table (`0x4403be–0x440410`). For example, the index-3 setup's
preceding `0x440820` allocation uses flags zero, so it reaches this lazy
initialization if the index-zero callback is absent and the guard is clear
(`0x5efe30–0x5efe3a`, `0x440820–0x440832`). The restore's capacity query
occurs before its own buffer allocation (`0x57ab72–0x57ab96`), so that
later allocation cannot establish the value seen by the query. Other
allocations and frees between setup and restore still matter.

The reset at `0x5fe2b0` also changes the dispatch state in object `+0`.
After clearing the query byte, if the state was 2, `0x7fbe08` is nonzero,
 and its argument byte is zero, it sets state 1; otherwise it sets any
nonzero state to 0 (`0x5fe331–0x5fe367`). The call at `0x4a015f` passes 1 (`0x4a015d`), so on that route the
state ends at 0 as well as the query byte being cleared. The dispatch at `0x60aee0` indexes its jump table
with state minus 1; the state-1 entry reaches `0x60af01`. While `0x7fbe08`
remains nonzero that entry calls `0x58a0e0` and `0x586760`, rather than the
`0x601c80` path (`0x60aeed–0x60af3b`). When `0x601c80` does reach its
byte store, it sets state 1 first and state 2 after the store
(`0x601c92–0x601cf6`). The ordering and subsequent writers of the state and
global still require tracing.

The state is also changed by `0x609360`, called with the same object from
`0x60b0de` and `0x5815d9`. With argument zero, it sets state 6 if the
state is not already 6 (`0x60967a–0x609694`). With a nonzero argument,
or when state is already 6, it examines byte `+0x11a`: a nonzero value
leads to state 3, while zero leads to `0x5fe2b0(0)`
(`0x609697–0x609733`). The latter can produce state 1 when the previous
state is 2 and `0x7fbe08` is nonzero; otherwise a nonzero state becomes 0.
The call at `0x5815d9` passes 1 only when `0x5f00f0` is nonzero
(`0x5815c0–0x5815d9`). These transitions supply additional paths into the
query dispatch but do not establish which path preceded a particular restore.

A segmented all-register store search for `+0x11a` identifies further
writers relevant to that transition. The call at `0x4e9b11` passes the
same global object to `0x601d00`, which sets the byte according to whether
`0x5f9790` counts any qualifying entries among the six pointers at `+8`
(`0x601d00–0x601d12`, `0x5f9790–0x5f97c9`). One route to the call requires `0x5fe500` to return nonzero
(`0x4e9afa–0x4e9b11`); another jumps directly to the call at
`0x4e9aa4`. On the former route, `0x5fe500` itself requires a positive
count, so the setter writes 1 (`0x5fe500–0x5fe52c`). Other calls on the
same object clear the byte via `0x5f0730` and `0x5f0160`
(`0x4d27d5–0x4d27da`, `0x5f0742–0x5f074b`,
`0x587ca5–0x587caa`, `0x5f0160–0x5f0168`); `0x609750` also clears it
when `0x86676c` is nonzero and is called on that object at `0x4e9ac2` and
`0x4ebf8e`. The displacement search does not cover indirect or bulk stores.
The caller at `0x4e9a20` selects those two routes by its first argument:
`0x34dc1bec` reaches the direct call, while `0xc519bfc0` reaches the
conditional route (`0x4e9a20–0x4e9a44`, `0x4e9a9d–0x4e9b11`). For the
latter, `0x5fe500` additionally requires `0x86676c` nonzero, byte
`0x850098` zero, and `0x850088` unequal to 8. This identifies the input
conditions but not the origin or timing of those dispatch arguments.

The startup constructor `0x5f9050` also clears byte `+0x11a` and state
`+0` (`0x5f90c0`, `0x5f91e2`); its startup call supplies `0x89cf48` as
noted above. A separate state-3 transition is `0x5f9250`, which reads
`0x7fbe08` before setting state 3 (`0x5f9250–0x5f9267`). Calls on the
same global object occur at `0x587d23` and `0x58eed4`, under their
respective preceding tests. The segmented scan omits this read and the
constructor's `+0x11a` store, reinforcing that it is not exhaustive.

The `0x5fe4c0` query is itself another writer of byte `+0x11a`: unless
state `+0` is 3, it clears the byte when `0x5f9790` returns zero, the
pointer at `+4` is null, or that pointed object's state is 0, 4, 5, or 6;
it then returns the byte (`0x5fe4c0–0x5fe4f7`). The direct call at
`0x587d07–0x587d13` uses the global object. If this query returns zero
and `0x8669f4` is less than 4, the caller invokes `0x5f9250`
(`0x587d15–0x587d23`). That helper sets state 3 whether `0x7fbe08` is
zero or nonzero; the nonzero case additionally calls `0x5f0760` before the
state assignment (`0x5f9250–0x5f9267`). Thus a state-3 transition can
follow a query that cleared `+0x11a`, and state 3 alone does not establish
that byte's value. This does not establish the route's ordering at restore.

The `0x609360` transition can also update the byte before examining it.
On the path through `0x609626`, a nonzero result from `0x5027b0` makes
`0x609674` write zero; otherwise the routine counts qualifying pointers
among the six entries at `+8`, excluding the pointer at `+4`, and writes
whether the count is positive (`0x609626–0x609674`). On the later
non-state-3 path, it can clear the byte again using the same count and
`+4` object checks as the query (`0x609697–0x6096f4`). Consequently, the
byte tested for the state-3 transition may have been recomputed within the
transition itself; the earlier summary of that transition is not a claim
that it always reads the pre-call value.
The `0x5027b0` input on this route is object `0x83aab4`. The helper
returns zero immediately when its dword `+0x108` is 6; otherwise it
compares the maximum of bytes `+0x114` through `+0x117` with the signed
byte indexed by that dword in the table at `0x7992cc`, returning nonzero
only when the maximum reaches the table threshold and is unique
(`0x5027b0–0x502838`). The table values and those object fields still need
to be tied to the restore route.
Before that helper call, the transition takes this path only when
`0x850088` equals 8; it loops over the count at `0x890118` object `+0x24`
and adds table bytes from `0x7a547b`, indexed by each entry's signed byte
`+0xc`, into `0x83abc8` indexed by a signed word from the entry's pointed
object `+0xa` (`0x6095ce–0x609626`). Thus the threshold inputs can be
modified immediately before the check, not merely supplied by earlier
setup. The entries, their indices and the table contents remain inputs to
trace.

The `0x4e9a20` dispatch calls `0x4bff80` immediately after `0x601d00`
(`0x4e9b0c–0x4e9b1c`). If that helper's pointers at `+0x34` and `+0x38`
are equal and `0x850078` is 8 or `0x200`, it calls `0x5fe4c0` on the same
global object (`0x4bff80–0x4bffec`). Therefore the setter's positive count
on the conditional route does not by itself guarantee the byte remains 1
on return: the subsequent query can clear it when its additional checks
fail. If the two pointers differ, `0x4bff80` returns through a different
path without that query.

A displacement-store search found `0x502a20` writing the threshold index
at object `+0x108`. Two direct callers supply `0x83aab4`: one sets it
from `0x850090` when `0x850088` is 8 (`0x4d27e5–0x4d280b`), while
`0x4b3ba0` adjusts the existing index in the range 0–6 for two dispatch
values before writing it (`0x4b3ba4–0x4b3bda`). This links the threshold
selection to both setup state and a later dispatch, without establishing
their ordering on the restore route; the displacement scan also includes
unrelated objects and is not an exhaustive indirect-writer inventory.
The setup source `0x850090` itself has direct stores at `0x4b361e` and
`0x58b1f8` in the segmented scan. The former adjusts it with the same two
dispatch values and wraparound rules as the object index; the latter saves
the result of `0x7420b0` during the conditional setup path
(`0x4b35f0–0x4b361e`, `0x58b1cb–0x58b1f8`). This identifies two sources,
not their runtime ordering or all possible indirect writes.
A direct-store scan also finds updates to the first two threshold bytes
at `0x607076–0x60709c`: when `0x850078` is 4 and `0x83aab4` is 8, this
path adds 6 or 10 to one of `0x83abc8` and `0x83abc9`, selected by an
object field. Other direct additions appear at `0x6075b0`, `0x608102`,
`0x608543`, and `0x608887`; their enclosing conditions need separate
tracing before inferring values for the mode-8 transition.

The threshold table at `0x7992cc` contains signed bytes `10, 20, 30, 40,
50, 100, -1` for indices 0 through 6. The query returns early for index 6,
so the `-1` entry is not used by that query. Its four counters are unsigned
bytes and the additions wrap at 256 (`0x5027b0–0x502838`,
`0x6095f0–0x609603`). The mode-8 accumulation table at `0x7a547b` starts
with bytes `0, 10, 6, 3` for entry-byte indices 0 through 3. No bounds
check precedes that lookup, so these four values do not establish every
possible contribution.

The entry byte used as that table index is assigned on several paths by
`0x5eef70`, which searches from 1 upward for the first positive number not
already present in the list (`0x5eef70–0x5eefa7`). For example,
`0x607511` and `0x608404` store its result at entry `+0xc`; another path
can store an explicit argument instead (`0x6074e3–0x6074ed`). The related
helper `0x5eefb0` returns the one-based position of the last zero-valued entry found
while scanning backward, or delegates to `0x5eef70` if there is none
(`0x5eefb0–0x5eefe7`). These assignments help explain how the indices arise,
but do not establish the list or its values at the transition.

The four other direct addition sites noted above repeat the same mode and
object checks as the first: `0x850078 == 4`, `0x83aab4 == 8`, and a
non-null participant pointer. They likewise add 10 when the related object's
word `+0x10` is 6, otherwise 6, selecting the first or second counter from
the participant's dword `+0x10` (`0x607576–0x6075dd`,
`0x6080ce–0x60812e`, `0x60850f–0x608569`, `0x608853–0x6088ad`).
These are separate from the `0x850088 == 8` indexed accumulation and can
also contribute to the values consumed by the later query.

One list-population route is `0x601860`: it constructs each `0x1f0`-byte
entry in the manager's inline storage, using pointers from the object at
`0x890080`, and appends the entry pointer at manager `+0xbd0` while
incrementing `+0x24` (`0x601860–0x60191e`). Entry initialization clears
`+0xc` (`0x5fc2a0–0x5fc2d2`). The later route at `0x6071e2–0x60723d`
can append more entries using the same initializer. This establishes their
initial table index, while later assignment and reordering still matter.
On the mode-8 path through `0x6097d0`, the later append routine is called
on manager `0x890118` immediately after `0x5f8490`
(`0x6097ef–0x609809`). The earlier population routine is called at the
start of `0x605250` (`0x605267–0x605269`); these calls alone do not prove
that all later list mutations precede a given restore.
The preceding `0x5f8490` call rebuilds the list from its first
`0x890080` object `+0x14` inline entries, clears later list slots, and sets
the manager count to that first count (`0x5f84e1–0x5f8599`). The append
then adds entries from that count up to the source object's `+0x18` count.

`0x5028d0` clears all four threshold counters in one dword store and sets
the following byte to `0xff`. The mode-8 setup at `0x4d27f5` invokes it
before setting the threshold index from `0x850090`; the dispatch handler at
`0x4b2cd0` also invokes it for argument `0x0c407210`
(`0x4d27e5–0x4d280b`, `0x4b2cd0–0x4b2ceb`). Counter values therefore
depend on additions after the most recent such reset.

The mode input `0x850088` has additional direct writers. In the setup path
at `0x58b070`, when the check at `0x58b0a5` succeeds, bits in the input
object's dword `+0x110` select the first matching value in this order:
`0x04000000 -> 0`, `0x08000000 -> 1`, `0x02000000 -> 8`,
`0x10000000 -> 2`, `0x20000000 -> 3`, `0x40000000 -> 10`, and
`0x80000000 -> 4`. If none is set, this sequence leaves the prior value
unchanged (`0x58b0e5–0x58b16c`). In particular, bit `0x02000000` can
select the mode-8 accumulation path, but only if neither earlier bit wins.

Another writer, `0x4a0b80`, cycles the mode through `0, 1, 2, 3, 10, 4,
8` using its signed argument modulo seven; an unrecognized current value
starts from index zero (`0x4a0b80–0x4a0c08`). The dispatch at `0x4bcce0`
passes -1 for `0x9120409e` and 1 for `0xb5971bf1`, then invokes virtual
slots `+0x40` and `+0xc` (`0x4bcce0–0x4bcd16`). A separate setup call
passes zero after constructing an object with vtable `0x794e90`
(`0x4d45c0–0x4d45ee`). These writers make the selection dependent on both
setup flags and subsequent dispatches; their ordering relative to restore
has not been established by these observations.

The `0x58b070` callback does not receive the mode flags directly from the
request builder. It calls `0x7449f0` with the response text and a destination
at callback argument `+0x1c` (`0x58b082–0x58b08e`). That parser clears the
`0x4e0`-byte destination, looks up the field identified by `0x7a1688`,
converts it using `0x7420b0`, and stores the result at destination `+0x110`
(`0x744a0c–0x744a19`, `0x744ad6–0x744afa`). The callback tests those
parsed bits only after the comparison at `0x58b0a5` succeeds. The parser
also fills `+0x114` from the field identified by `0x7a15a8`
(`0x744af2–0x744b19`).

One request path, `0x58d340`, builds the `0x7a1688` field from its input
object: dword `+8` values 0, 1, 2, 3, 4 and 8 map to mode bits
`0x04000000`, `0x08000000`, `0x10000000`, `0x20000000`,
`0x80000000` and `0x02000000`, respectively; values 5 and 10 both map
to `0x40000000` (`0x58d4c7–0x58d526`, `0x58d568–0x58d57b`). The
request registers `0x58b070` as its callback (`0x58d676–0x58d694`);
another request at `0x58d6b0` registers the same callback
(`0x58d7c3–0x58d7e6`). The former has a direct caller at `0x4e479b`,
and the latter has direct callers at `0x4f17a3` and `0x55bac8`. The
former passes `0x850080` as the input object (`0x4e4785–0x4e479b`),
so its mode source at `+8` is the same global `0x850088` written by the
callback. These observations link the encoded request to the parsed response field but do
not establish that a response echoes the request or when the callback runs.

### Participant index writers in the update path

The participant update at `0x6076d0` is called on manager `0x890118` at
`0x60a28f`, after the same update loops over its vehicles and calls `0x5f6cd0`
(`0x60a040–0x60a04a`, `0x60a282–0x60a28f`). Within that participant
update, one branch processes the first two list entries. If byte `0x89cf69`
is zero and both signed dwords `0x8669f4` and `0x866a14` are nonpositive,
it writes index 1 to the first entry and index 2 to the second
(`0x608334–0x60834f`, `0x6083da–0x6083f3`, `0x6084c0`,
`0x6086a2–0x6086a8`, `0x608720–0x608739`, `0x608805`). Otherwise it
preserves each nonzero index, assigning the first unused positive index with
`0x5eef70` for the first entry or using `0x5eefb0` for the second when its
index is zero (`0x6083f9–0x608409`, `0x60873f–0x60874f`). These
assignments occur only if this branch is reached, and do not establish the
indices at a subsequent restore.

The general entry update `0x606cb0` is called repeatedly by `0x6076d0` and
also by `0x608d70` after the latter finds the supplied entry in the manager
list (`0x607842`, `0x608d70–0x608db1`). When any of those three inputs
is positive or nonzero as above, `0x606cb0` preserves a nonzero index; for a zero index it chooses `0x5eef70`
when its final argument is 1 or 6, and `0x5eefb0` otherwise
(`0x606d8b–0x606da9`, `0x606df4–0x606e14`). On the other branch, a
positive index argument is stored directly; a zero argument selects
`0x5eef70`, and a negative argument leaves the index unchanged
(`0x606f41–0x606f8f`). This is another object-relative writer of the byte
used by the mode-8 table, in addition to the earlier `0x607180` paths.
The segmented scan can miss instruction-boundary and indirect stores, so
these observations are not an exhaustive writer inventory.

The state-3 route already described at `0x587d07` also changes one of
those three inputs: after the query returns zero and `0x8669f4` compares
less than 4, it calls `0x585e10(4)`, which stores 4 to `0x8669f4`
(`0x587d15–0x587d2a`, `0x585e10–0x585e21`). If the value remains 4
until the participant update, that update takes the helper/preserve branch
regardless of the other two inputs. The direct-store scan also finds writes
of 2, 4, 5, 6, and 7 to this dword, as well as a store from an argument;
the timing of those writes relative to the update remains material.

The same `0x6076d0` routine also inlines the index search for another
entry. On the helper/preserve side of the three-input test, an existing
nonzero byte is kept; for zero, the code scans the list backward for a
zero byte and stores its one-based position, or scans upward for the first
unused positive value if none is zero (`0x607e8e–0x607f0e`). On the
other side, a positive supplied value is stored and a negative one leaves
the byte unchanged; zero searches for the first unused positive value
(`0x607fd2–0x60808a`). These are additional inline writers, rather than
calls to the two index helpers, and are subject to the surrounding update
branch and the list's current contents.

The non-state-3 transition's zero-byte branch reaches that same reset:
`0x60972f–0x609733` calls `0x5fe2b0` on its manager object after the
`+0x11a` test. If signed `0x866a14` is positive at that point,
`0x5838a0` necessarily returns 1, so the reset calls `0x58eb70`. That
routine first calls `0x588fb0` if `0x8669f4` is positive, then clears
`0x866a14` after its cleanup calls if it is still positive
(`0x5838a0–0x5838ba`, `0x58eb70–0x58ebaa`). A later participant update may therefore take a
different index-selection branch, depending also on `0x8669f4` and
`0x89cf69`. This is a conditional transition, not proof that the reset
precedes a particular update.

One main-loop route gives a partial ordering: the call to `0x609ce0` at
`0x581407` reaches the participant update at `0x60a28f` when manager
`0x890118` is non-null; after that call returns, the same route calls
`0x60aee0` on `0x89cf48` at `0x581484` (`0x5813c4–0x581484`). The
latter can call `0x609360(0)` at `0x60b0de`, and thus can reach the
reset branch. On this route that reset follows the participant update in
the same loop iteration; it may affect a later update. The branches
entering `0x609ce0` and `0x609360` still govern whether this ordering
applies.

Another routine, `0x58ebc0`, advances `0x866a14` based on its current
value and other state. From 1 it can call `0x5f9250` on `0x89cf48` and
write 2 when a count of qualifying records equals positive `0x7fbdb8`;
from 4 it can write 5 when another count equals positive `0x866a24`;
from 5 it can write 6 after a time comparison and a call to `0x5f0160`
on the same object (`0x58ebc0–0x58ebef`, `0x58ed1b–0x58ed2d`,
`0x58ed8b–0x58ee13`, `0x58ee5f–0x58eee1`). All three writes leave the
signed value positive.

On the `0x5813c4` loop route above, `0x5f0130` runs immediately before
`0x609ce0`. It calls `0x58f690` when either signed state dword is positive.
If byte `0x7fbe78` is nonzero and `0x866a14` remains positive after
`0x5877d0`, that helper invokes `0x58ebc0` before the participant update
(`0x5813f2–0x581407`, `0x5f0130–0x5f013e`,
`0x58f690–0x58f6be`). Thus the 1-to-2, 4-to-5 and 5-to-6 transitions
above can precede the update on this route, subject to their own tests.
The segmented scan missed the direct call at `0x58f6be`.

The state-3 transition at `0x609711–0x609721` calls `0x58c290`, which
tail-jumps to the writer of 2 at `0x5899d0` if `0x866a14` is positive;
otherwise it jumps to `0x587a90` (`0x58c290–0x58c29e`). The related
dispatchers `0x58c250` and `0x58c270` similarly select the writers of
3 and 4 when that dword is positive. These calls explain additional
state-dependent writers without fixing the value at the next update.

### Aero package preparation before participant rebuild

The saved-car slot-0 routine and the participant setup rebuild both call
`0x639ce0` with first argument zero (`0x516b0b–0x516b16`,
`0x5402e1–0x5402fb`). For a valid record, that routine passes the
first argument's truth value to `0x6399d0` before forwarding its other
three arguments to `0x5b4fc0` (`0x639ce0–0x639d0b`). Thus both calls
enter the zero-argument branch of this earlier package preparation.

That branch tests the same byte `0x7fc290` as the later automatic chooser.
If the byte is zero it skips the category-9 preparation; if nonzero, a
non-null part at vehicle `+0x5a8` with a positive high-three-bit value in
its byte `+5` causes a call to `0x5a64a0(3, 9)`. Otherwise it calls
`0x5a6450(9)` and examines four part pointers, at indices 1, 2, 11 and 12
in the vehicle's pointer array at `+0x590`. For each present part it takes
the high three bits of byte `+5`, caps the value at 3, and for positive
values invokes `0x599680` with an ID selected from a stack table
(`0x639a92–0x639ba7`, `0x639c30–0x639c3e`). The table begins with
`1, 2, 11, 12, 56, 57, 58, 62, 63, 64, 59, 60, 61, 65, 66, 67`.
`0x5a6450` visits matching category records and calls `0x5a6400` with
zero; `0x5a64a0` first performs that clearing operation and then visits
levels through its first argument (`0x5a6450–0x5a6499`,
`0x5a64a0–0x5a656c`). This is an additional source of category-9 state
before composition, conditional on the global byte and part pointers; it
does not establish their values for every race participant.
The selected IDs for the four pointers, at levels 1 through 3, are
respectively `56–58`, `62–64`, `59–61`, and `65–67`. The calls pass an
enable value of 1 and a dependency flag of 0; `0x599680` looks up each ID,
and `0x5a6320` changes its corresponding enabled byte when the lookup and
the routine's dependency checks succeed (`0x639b84–0x639b99`,
`0x599680–0x5996ad`, `0x5a6320–0x5a63fa`).
The visual-rating trace identifies slots 1, 2 and 11 as front bumper, rear
bumper and skirt respectively (`CAREER-COVERS.md`, `0x5234eb–0x523559`).
On the saved-car load path, `0x503880` initializes the vehicle and then
visits all 170 saved keys. It supplies null for a zero key or the result
of `0x61b980` for a nonzero key to `0x631d20` on each iteration
(`0x50389c–0x503913`). The latter's special cases exclude slots 1, 2, 6,
11 and 12, so these slots are overwritten by those results
(`0x631d20–0x631d54`). The resolver uses the installed slot and car to
select candidate families (`0x61b980–0x61ba06`, `0x6101e0–0x610262`).
The port represents the first three slots' geometry in `GarageConfig`,
while its extra visual keys include slots 6 and 12; reconstructing the
saved keys and resolving the appropriate families remains necessary. The
visual-data reader already records each retained part's packed first four
bytes and its `+5 >> 5` level; it omits ordinary level-zero rows, which
have the same zero level as a null pointer for this branch.
For example, the inspected visual data contains `350Z_KIT01_FRONT_BUMPER`
at level 1, `350Z_KIT02_REAR_BUMPER` at level 1,
`350Z_KIT03_SKIRT` at level 3, and `SPOILER_STYLE01` at level 3. If those
four records resolve into their respective slots and the widebody slot is
null, this branch selects IDs `56,62,61,67`. The inspected
`350Z_KITW01_BODY` is level 4, so if it resolves in slot 6 this branch
instead selects the level-3 set; these examples do not assert a particular
save or family resolution. In the inspected `0x34607` family table, these
five slots have no 350Z-specific override. The default first family is the
car family for each; slot 12 additionally has a spoiler family. The five
example keys each have one retained visual row, and its family is the car
family for the four 350Z-named records or that spoiler family for
`SPOILER_STYLE01`. The resolver also requires the mapped part type, optional
key and requested level to match, then checks the `EXCLUDE_UG1`,
`EXCLUDE_UG2` and `EXCLUDE_SUV` attributes according to the car-family
tests (`0x61b775–0x61b8f1`, `0x610020–0x61010d`). The 350Z family is in
the first test and neither of the other two. In the inspected data the
front, rear, skirt, spoiler and widebody examples have no nonzero
`EXCLUDE_UG1` attribute; their recorded types match their slots, and the
saved loader passes level `-1`, accepting any level. These checks support
the example for those loaded records, but do not establish which keys a
particular save contains or exclude another loaded parts database.

In the inspected `0x34a15` group data, category 9 has four independent
conflict sets: `56–58`, `59–61`, `62–64`, and `65–67`. Each entry
conflicts with the other two in its own set, and all have absent
prerequisites. On the visual-part branch, clearing category 9 and then
selecting at most one ID from each set therefore leaves exactly the IDs
corresponding to the four nonzero, capped visual levels, assuming those
group records are active. On the alternative call `0x5a64a0(3, 9)`,
levels are visited in ascending order (`0x5a64db–0x5a655f`), so the
same data leave IDs 58, 61, 64 and 67 selected. These conclusions concern
the selection state immediately after preparation; later changes and the
actual visual parts at race setup remain to be traced.

The indexed part-pointer writer at `0x6375f0` is in `0x6374b0`, which
chooses from a table at `0x802c50` using category levels and a random draw;
its alternate store at `0x637608` clears the selected pointer. Both paths
skip indices `0x61..0x68` and `0x19`, and call `0x61bcd0` after a store
(`0x637533–0x637615`). The direct call found in the segmented scan is at
`0x639a88`, on the nonzero-first-argument branch of `0x6399d0`, conditional
on that function's second argument (`0x6399d7–0x6399de`,
`0x639a78–0x639a88`). The wrapper `0x639ce0` always passes zero as the
second argument, including in participant setup (`0x639cf1–0x639cf4`,
`0x5402e1–0x5402fb`). Thus this particular indexed writer is not invoked
by that wrapper call; other writers and later calls still need tracing.
The inspected executable's table count at `0x802dd8` is 14; the entries at
`0x802c50` have stride `0x1c` and slot IDs `9, 7, 12, 16, 32, 15, 14,
159, 153, 63, 73, 74, 154, 1` in order. For each entry, the selected
four-byte weight row is chosen from the calculated category level, then a draw in `[0,100)`
is compared with its cumulative signed-byte weights. A matching position
is passed with the part slot to `0x631cb0`, which counts matching parts and
uses another draw to select one. The position is matched against the part
record's `+5` byte shifted right five (`0x61b8d9–0x61b8f1`). If no
weighted position is selected, table byte `+4`
selects either a default lookup or a cleared pointer
(`0x637548–0x637615`, `0x631cb0–0x631d0f`). The chosen weight rows and
part lists depend on the constructed vehicle and loaded data.
In that table, the slot dwords at `0x802c88` and `0x802dbc` are 12 and 1,
respectively, so the weighted loop can write two of the four category-9
visual inputs. The subsequent special handling of index 1 can also update
indices 2 and 11 as described below.
For both slots, the jump table selects the rounded category-9 level
(`0x637501–0x637513`, `0x637560–0x637586`). In the inspected executable,
their four weight rows are identical: levels 0, 1, 2 and 3 use
`[60,30,10,0]`, `[20,60,20,0]`, `[0,20,60,20]` and `[0,10,20,70]`.
Each row totals 100, so those rows always choose a position for a draw in
`[0,100)`; `0x631cb0` can still return null when no part matches.
The draw helper `0x43c1c0` returns the current unsigned state at `0x7ea624`
modulo its argument and then updates that state (`0x43c1c0–0x43c1e7`).
Startup calls `0x57ecb0`, which chooses an input using runtime flags and
passes it with the address of that state to `0x43e6b0`; the latter writes
through the supplied pointer (`0x57ecb0–0x57ed0c`, `0x57ed42–0x57ed4c`,
`0x43e6b0–0x43e6cd`). Another path can replace the state at `0x58179f`.
Thus a static table inventory does not by itself determine these draws.
That same `0x6374b0` invocation later calls `0x632ec0` at `0x6377fc`.
The latter contains another indexed part-pointer writer at `0x6334cd`
and its zeroing alternative at `0x6334e5`, driven by index `0x802d4c`;
both likewise skip indices `0x61..0x68` and `0x19` and call `0x61bcd0`
after a store (`0x633458–0x6334ee`). The segmented scan found no other
direct call to `0x632ec0`, so the wrapper's zero second argument also
excludes this observed route to those stores. Indirect calls and other
routes are not excluded by that scan.

The same `0x6374b0` routine also has direct stores to three of the four
visual inputs. After its indexed loop, it reads index 1. If that pointer
is non-null, it uses the low five bits of its byte `+5` to construct two
lookup keys for indices 2 and 11. Only if both lookups succeed does it
store the original index-1 pointer and the two results. If index 1 is null,
it instead performs zero-key lookups for indices 1, 2 and 11 and stores
all three results, including null results. Each store is followed by
`0x61bcd0` (`0x637634–0x637756`). These direct stores are distinct from
the indexed stores above, but share the same observed caller and are also
excluded by the wrapper's zero second argument. This does not exclude
other callers or indirect writes.

Those same entries carry axis shares in their `+0x30` and `+0x34`
floats. IDs 56–58 and 59–61 contribute to the first axis; IDs 62–64
and 65–67 contribute to the second. Within each set, levels 1, 2 and 3
carry approximately 0.166, 0.33 and 0.5 respectively on that axis and
zero on the other. Thus the four level-3 selections contribute 1.0 to
each axis before the evaluator's bounds processing. The evaluator
accumulates enabled entries across the three groups and passes two axis
values to the aero composition (`0x5a65cd–0x5a6602`,
`0x5a74a4–0x5a74b3`).

The inverse serialization path also supplies visual-part pointers, but only
*after* its tune rebuild. After `0x5b4fc0(1, 1, 1)` at `0x5f05e9`,
`0x5f04d0` reads a selector: zero calls `0x637040(0)`, while a positive
value loops over 170 serialized part IDs, resolves IDs below `0x3e80` with
`0x61b630`, and passes successful results and their indices to `0x631d20`
(`0x5f05ee–0x5f069a`). The setter excludes indices `0x61..0x68` and
`0x19`, otherwise replacing the pointer and invoking `0x61bcd0`
(`0x631d20–0x631d5c`). This includes the four indices 1, 2, 11 and 12
used by category-9 preparation. The zero-selector default path searches for
parts with high-three-bit level zero using `0x61bc80`, and stores each
successful lookup without clearing a pointer on lookup failure
(`0x637050–0x637099`, `0x61bc80–0x61bcc9`). The serializer's caller at
`0x585622` passes the destination vehicle to `0x5f04d0`; this ordering
alone does not establish a subsequent category-9 preparation or the
serialized selector and IDs for a particular participant.
The matching serializer `0x5f0320` writes zero for that selector when its
third argument's low byte is zero; otherwise it writes `0xaa` and serializes
170 part IDs, using `0x3e80` for a missing pointer
(`0x5f040b–0x5f04be`). Thus the serialized branch is controlled by the
producer's argument, rather than by a test of the vehicle's current parts.
Both observed direct calls to `0x5f0320` pass that argument as 1
(`0x587671–0x5876a1`, `0x5fe5ab–0x5fe5b4`), so each writes the 170-ID
form. The latter does so only after `0x5ed920` returns a record. This does
not exclude other or indirect producers, nor does it identify the origin of
the particular serialized buffer consumed at `0x585622`.
The serialized IDs are positions in the loaded part-record lists, not
stable part hashes: `0x61b520` searches successive lists of `0xe`-byte
records and returns a running zero-based index for the matching fields;
`0x61b630` walks the same lists by that index and returns the addressed
record (`0x61b520–0x61b5c0`, `0x61b630–0x61b667`). Interpreting a
serialized ID therefore also requires the loaded list contents and order.

In the saved-car path described above, the four additional visual inputs
at indices 1, 2, 11 and 12 originate in saved-car object offsets `+0x28`,
`+0x2c`, `+0x50` and `+0x54`, respectively. These indices are not among
`0x631d20`'s exclusions; a zero key or failed lookup produces a zero
pointer. The first preparation at `0x503936` and the second at `0x516b16`
therefore both see the restored pointers, subject to any effects of their
intervening calls.

A separate indexed writer, `0x637270`, obtains a record using its argument
and iterates 170 part keys at record `+0x4c`. A key of zero clears the
corresponding pointer; a key of 1 leaves it unchanged; other keys are
resolved through `0x61b980` and the result is stored. The usual index
exclusions apply, and index 8 has an additional default lookup
(`0x637270–0x63736c`). After processing the parts it applies either per-ID
enable bytes or a level, then calls `0x5b4fc0(1, 1, 1)`
(`0x637372–0x6373d6`). Thus this path rebuilds after writing the visual
pointers, unlike the inverse serialization path above. The segmented scan
finds callers at `0x4df20f`, `0x5039e2` and `0x5261d1`; their record
selection and relevance to a particular participant remain to be established.
Another indexed setter at `0x6371a0` has a scanned call at `0x53f0a0`
with index `0x9a`, outside the four inputs under investigation.

### Preset participant record dispatch

The profile's pointer array also includes twelve `0x1c`-byte records at
profile `+0x9a84` (`0x50377a–0x503799`). Their constructor installs vtable
`0x79ad18` (`0x52a669–0x52a683`, `0x5118e0–0x5118f9`), whose slot
`+0xc` is `0x5039d0`. Thus the participant ID search can select the preset
writer at `0x5039e2` as well as the stock and saved-car methods already
traced. This method supplies its record's `+0x18` to `0x637270` and then
calls `0x61c280` with participant index plus one (`0x5039d0–0x5039f5`).

`0x5163c0` initializes eight of these records from the pointer table at
`0x7f7c6c`: the strings are `CHINGY`, `CAPONE`, `D3`, `SHINESTREET`,
`DAVIDCHOE`, `JAPANTUNING`, `SNOOP_DOGG`, and `THE_DOORS`. It stores
`0x50b990(name)` at record `+0x18` and `0x50b990("SPONSOR_%s", name)`
at `+8` (`0x5163f8–0x516477`). The latter is the field compared by the
participant search at `0x540207`. The preset lookup `0x61c460` compares
its argument with `0x505450` of each loaded list entry's string at `+0x28`
(`0x61c460–0x61c4a0`). A successful match lets `0x637270` install the
preset's parts before rebuilding; a missing match skips the part loop but
still reaches the rebuild (`0x637280–0x637285`, `0x6373cd–0x6373d6`).
The selected ID, loaded preset list and later participant selection pass
still govern the resulting aero baseline.
The profile initialization routine calls `0x5163c0` before it constructs
its pointer array with `0x5036f0` (`0x52a8da–0x52a8fb`). The preset-name
hash at `0x50b990` uses `0x43db50`, which preserves letter case; the list
lookup's `0x505450` uppercases ASCII lowercase letters first. The eight
initial table names are uppercase, but this difference matters if a record
is subsequently assigned another key. The remaining four initialized
records have zero ID fields; no claim is made here about later writers.
The inspected `GLOBAL/GLOBALB.BUN` preset table contains entries with all
eight names; their record layout and the table's other entries are documented
in [PRESET-CARS.md](PRESET-CARS.md). Their presence in that file does not
by itself establish that the corresponding list is loaded or that one of
these records wins a particular participant search.

The `0x5261d1` preset writer is in a separate participant-building loop,
not the profile-record method. `0x5260b0` takes a structure whose signed
byte at `+0x7c` bounds the loop. It starts at structure `+0x42`, advances
by 12 bytes per entry, and uses the dword at entry `+2` as the preset key.
If that key equals the hash of the string at `0x79b87c`, it calls
`0x4feaf0` instead; otherwise it passes the key to `0x637270` and calls
`0x61c280` on the temporary vehicle (`0x5260d8–0x526140`,
`0x52618a–0x5261db`, `0x52643b–0x52644b`). After subsequent tuning
operations, this loop calls `0x6399d0` with first argument 1 and a second
argument held in a local byte, then constructs a participant record and
passes it to `0x601600` on `0x89e7a0` (`0x5263da–0x526422`). Unlike the
zero-first-argument wrapper route, this call can reach the random visual
part writer at `0x6374b0` if its second argument is nonzero. The local byte
is set to 1 on the special-key path and initialized to 0 otherwise
(`0x52618d–0x5261c2`); other effects between that assignment and the call
must be considered before treating it as the final value. This route's input
structure and dispatch remain under investigation.

A bytewise relative-call search found a call omitted by the segmented scan:
`0x5324f2` calls `0x5260b0` with the same structure passed as the first
argument to `0x5322e0`. The call is on the path where the low byte of the
second argument is nonzero; immediately beforehand that path constructs
and adds another participant to `0x89e7a0` (`0x532341–0x532348`,
`0x53244a–0x5324f7`). Identifying callers and writers of this structure is
the next step; the presence of the call alone does not establish its inputs
for a particular race.

Two direct calls to `0x5322e0` were found by the same search. `0x5325e0`
forwards its first argument with second argument 1, so it enables the loop;
one caller obtains that first argument through `[object + 0x144]`, then
`[value + 0xc]`, then `[value + 0x34]`, and checks it for null before
calling (`0x4e125b–0x4e128a`, `0x5325e0–0x5325f3`). The other call uses
the pointer at `0x863470` and enables the loop only when `0x7faa08` equals
`0x10`, on the branch where `0x850078` equals 1 and that pointer is non-null
(`0x58190c–0x58192f`). These are two concrete sources for the structure
pointer, not yet an inventory of its field writers.

The event table is retained directly from the loaded chunk: the handler for
parent `0x80034a10` dispatches child `0x34a11` to `0x512c8c`, which stores
the child payload address at `0x8383e0` and its record count at `0x8383e4`
(`0x512c00–0x512c50`, `0x512c8c–0x512ca0`, table `0x512ddc`). The accessors
used by the menu return that count and `payload + 0x88*index`
(`0x4ffd80–0x4ffdae`). Thus the `+0xf` and `+0x34` inputs originate in
the loaded event payload on this route; later writes through an alias and
the lifetime of that loaded chunk still affect a particular invocation.

The input layout matches the `0x34a11` career event records documented in
[FORMATS.md](../FORMATS.md#career-events-and-opponent-descriptors): their
five 12-byte descriptors begin at `+0x40`, the descriptor key is at `+4`,
and their count byte is at `+0x7c`. The string at `0x79b87c` is `RANDOM`,
so the special-key comparison selects the random-car builder for those
entries. The examined data's counted descriptors mostly contain that key;
the other counted keys include named presets. This connects the static
record fields to the observed dispatch, while the actual pointer provenance
and selected event still determine which data reach this loop. In the
random builder, the override at `0x7faa78` and the per-index overrides at
`0x7faa7c..0x7faa8c` can bypass the shuffled candidate-list path when they
are not `-1` (`0x4feaf0–0x4feb93`).
Participant setup writes 19 to the global override when `0x8650b0` is
nonzero (`0x53fed6–0x53ff6d`). In the inspected car table, index 19 is
`ECLIPSE`; this branch therefore supplies that index to the random builder
if the override is still present when it runs. The segmented scan finds no
other direct stores to these six override addresses, but indirect and bulk
writes and other executable paths are not excluded.

The local byte passed as the second argument to `0x6399d0` at `0x5263da`
remains the value assigned by the key branch: zero for a named preset and
one for `RANDOM`. Accounting for the intervening pushes, both stores at
`0x526192` and `0x5261bd` address the same local at `[esp+0x28]` after
stack restoration. The intervening instructions do not write that local or
pass its address to a callee; they pass other locals and the temporary vehicle
instead (`0x5261e0–0x5263d8`). Consequently, for this loop the named-preset
path skips the direct call to `0x6374b0` in `0x6399d0`, while the `RANDOM`
path reaches it through the nonzero/nonzero branch of `0x6399d0`. This is a property of the observed
loop, not proof that a particular event or random candidate was selected.

Both key paths pass first argument 1 to `0x6399d0`. Before the conditional
visual-part writer, that branch calculates a category-9 target from the
category 0, 5 and 8 values. `0x599600` scales each by the float at
`0x786348` (`0x3eaaaaab`, approximately one third); the caller sums them,
scales by that same float, clamps the
result to `[0,1]`, and invokes `0x5a6880` for category 9
(`0x6399e4–0x639a71`). Thus this participant loop can replace the category-9
selection for named presets as well as `RANDOM` entries, independently of
whether the separate visual-part writer is called. The existing values and
the chooser's resulting selection must be traced for each participant.
Immediately after that call, the loop constructs a participant and adds it
to the session list (`0x5263da–0x526422`). Both operations copy the vehicle
through `0x413440`, whose copied range includes the category selection
(`0x637443–0x637449`, `0x5fc152–0x5fc15c`, `0x413467–0x41347c`). The
chooser result therefore reaches the inserted participant, subject to later
mutations or rebuilds.
One later vehicle initialization path does rebuild this selection. The
participant constructor stores its type at `+4`, and the loop above passes
type 2 (`0x637409–0x637415`, `0x5263f3–0x526408`). In `0x601110`, the
vehicle is copied into the participant's `+0x10` subobject, then
`0x639ce0` receives a nonzero first argument exactly when participant type
is 2 (`0x60112d–0x601137`, `0x601172–0x601185`). That wrapper calls
`0x6399d0(1, 0)` before rebuilding (`0x639ce8–0x639d0b`), so the
category-9 chooser can run again without the random visual-part writer. The
constructor at `0x604260` invokes this initialization (`0x60469b–0x6046aa`),
and `0x42c7ba` calls that constructor; this does not establish that every
inserted participant takes that path or that its inputs remain unchanged.
The target uses cached category values, whose provenance matters at a shop
edit. `0x5a6580` writes three times its category fraction to the selection
object at `category*4` (`0x5a681b–0x5a6827`); `0x599600` scales that cached
value by approximately one third. Rebuild `0x5ac4f0` clears the ten cached
values, then calls builders that recalculate categories 0, 5 and 8 through
`0x5a6580` (`0x5ac533–0x5ac54b`, `0x5ac5b3–0x5ac5d2`,
`0x5a6b50–0x5a6b60`, `0x5a6fa0–0x5a6fb3`, `0x5a7360–0x5a7370`).
For the direct component and package edit paths, `0x5213d0` and `0x521340`
change enabled bytes via `0x5a6320`, then call `0x639ce0`; the wrapper calls
`0x6399d0` before the rebuild (`0x521371–0x521399`, `0x5213e2–0x521400`,
`0x639ce8–0x639d0b`). The installer does not refresh these category caches,
so the chooser sees the pre-rebuild values on this path. A host integration
must retain the preceding values rather than derive the target solely from
newly edited component bits. One frontend package path calls `0x530140` to
copy the vehicle at owner `+0x940` to owner `+0x50`, then calls `0x521340`
with the latter as its destination (`0x56237d–0x5623a1`,
`0x530140–0x53014b`). This carries the prior cache into that preview; the
full rating display and all other edit paths still require confirmation.
For this one-category call, `0x5a6880` clears the category, evaluates its
initial value, and searches candidate component changes using temporary
copies of the selection state. It evaluates each changed state with
`0x5a6580`, retains a state when its absolute error from the target is
smaller, and finally copies the retained state back
(`0x5a68e0–0x5a6939`, `0x5a6994–0x5a6a3d`, `0x5a6af7–0x5a6b17`). Candidate
enumeration uses `0x5a6210`; applying a component through `0x5a6320` can
enable prerequisites and clear conflicting components
(`0x5a6252–0x5a62c9`, `0x5a6374–0x5a63ec`). The search order and its
early-exit conditions matter when reproducing the exact selected mask.
`0x5a6210` ranks eligible candidates by the value returned from `0x591130`;
its direction argument selects the larger or smaller value
(`0x5a6270–0x5a62c9`). The chooser tries the larger direction, the smaller
direction, then alternates them on its third pass
(`0x5a6994–0x5a69bb`, `0x5a6a56–0x5a6aa8`). It stops searching after an
absolute error below the float `0.05` at `0x7844f4`
(`0x5a6932–0x5a694b`, `0x5a6a23–0x5a6a4d`). For the clamped nonnegative
target on this path, its maximum searched level is
`min(3, trunc(3 * target + 0.5) + 1)` (`0x5a68bc–0x5a68d1`,
`0x5a694d–0x5a6962`).
Within each pass, candidates accumulate in a working copy; a strictly
closer result replaces the separate best copy. At the end of each pass the
working copy is reset from the level baseline. Before the next level,
`0x5a64a0` clears the category and enables its components through the
completed level, creating the next baseline (`0x5a6a8d–0x5a6adc`,
`0x5a64a0–0x5a655f`). Finally the best copy is written back
(`0x5a6af7–0x5a6b07`). Candidate rank `0x591130` averages descriptor
floats beginning at `+0x30`, with the count determined by non-`-1` values
among the first four floats (`0x591130–0x5911b5`). These rules matter for
targets between the examples below and for modified group data.
`crat_aero_package` implements this single-category search on a supplied
component mask and target, retaining unrelated bits and unique upgrades.
It retains per-package descriptor values, prerequisites and exclusions from
`0x34a15`; it rejects invalid component references, unsatisfied candidate
prerequisites and nonconvergent cycles without changing the caller's mask.
Its finite arithmetic uses host double precision to approximate x87, with
float stores at the observed ranking, accumulator and comparison points.
`tools/car_rating_test.c` covers inspected-table targets, the 0.05 threshold,
candidate ranking, exclusions, unrelated bits and a failed prerequisite. The
performance-shop rating preview applies it after projecting the package onto
a rebuilt installed mask. It reconstructs the prior category cache from that
previous mask; this assumes the source cache reflects a completed rebuild.
The preview does not mutate saved ownership, and an unsupported chooser input
leaves the projected mask in place. Race participant construction remains
separate.
As a data-specific example, a target of 0.1 starts with the cleared
category, whose error is 0.1. In the inspected group table, the four
level-1 candidates have equal ranking values and begin with ID 56. Enabling
56 gives category-9 axes approximately `(0.166, 0)`, hence a returned
category fraction of approximately 0.083. Its error is below 0.05, so this
call retains ID 56 and stops. This example does not identify a runtime
participant's target.
With the same inspected groups and a target of 0.5, the level-1 pass is too
far from the target. At level 2, IDs 57 and 60 replace 56 and 59; the
resulting axes are approximately `(0.66, 0.332)`, whose mean 0.496 is
within the stop tolerance. The retained set is therefore `57, 60, 62, 65`.
At target 1.0 the corresponding result is `58, 61, 64, 67`.

The `0x4e128a` input has a concrete static-record source in the menu's
construction path. `0x4e0ce0` calls `0x4b1360` to populate a temporary list.
That routine enumerates the loaded event records through `0x4ffd80` and
`0x4ffd90`, filters them, and passes each accepted record pointer to
`0x4b1200`; the latter stores that pointer at its new object's `+0x34`
(`0x4b13a4–0x4b13d3`, `0x4b13e5–0x4b1439`, `0x4b1200–0x4b120b`).
The list node retains the object pointer, and `0x4e0ce0` copies it to a new
menu entry's `+0xc` before inserting that entry in the menu at owner `+0x138`
(`0x4b1440–0x4b1465`, `0x4e0d57–0x4e0d99`). The selected-entry field at
menu `+0xc` is owner `+0x144`; the later `0x4e1264–0x4e128a` dereferences
that entry's `+0xc` and then the object's `+0x34`. An additional entry is
created with a null record pointer (`0x4e0b6c–0x4e0b75`, `0x4e0c30–0x4e0caa`),
which is consistent with the null check at `0x4e1270`. Selection and lifetime
still determine which accepted record reaches the participant loop.

In each 12-byte event descriptor, the formerly opaque `+2` and `+3` bytes
also affect this loop. For `+2 == 0`, `0x52615d` converts `+3` as a signed
byte to a float. For `+2 == 3`, it obtains a float from `0x5132e0`. The
result is passed to the random-car builder when the key is `RANDOM`
(`0x526140–0x5261c2`). After vehicle construction, `+2 == 1` calls
`0x5b7570` using the reference participant, while `+2 == 2` skips the
intermediate tuning branch; the other values take the branch beginning at
`0x52625a`. Both paths still converge on `0x6399d0`
(`0x526201–0x52625c`, `0x5263da`). These branch observations do not yet
establish complete performance equations or the intended names of the modes.

The participant constructor also receives two signed descriptor bytes. The
first is selected from descriptor `+8..+10` using `0x89e7f4`, and the second
comes from `+11` (`0x5261e0–0x5261f3`, `0x5263ea–0x526408`). The
constructor stores them at participant `+0x901` and `+0x902`
(`0x63740d–0x637437`). On entry, `0x5322e0` copies `0x83ac30` to
`0x89e7f4` (`0x532306–0x53230b`). One UI handler adjusts `0x83ac30` with
wrapping between 0 and 2 when it receives either of two input codes
(`0x49af20–0x49af4e`). Its display routine binds the language keys for
“Career Difficulty” and values “Easy”, “Medium” and “Hard” for indices
0, 1 and 2 (`0x49af70–0x49afc7`; inspected `LANGUAGES/English.bin`).
Other writers and later changes still matter.
For a career event, the port now selects the source record by the career
event hash and uses the profile's Career Difficulty when available. It keeps
the explicit debug source choice, and falls back without a source record
if the first record with that hash does not match the track and participant
count. This matters for the inspected data: seven event hashes occur in
both leaves, and one pair has different track IDs.
The source pace model remains an approximation and this does not yet build
the retail opponent vehicles.
`0x610510` returns participant `+0x901`, except that nonzero `0x8650b0`
replaces values other than `-2` and `-1` with 9; `0x402580` exposes the
result as a signed integer (`0x610510–0x610529`, `0x402580–0x40258e`).
Participant `+0x902` indexes eight-byte rows in the loaded `0x34b00`
payload: `0x4142a1` reads byte `+0x938` and `0x4143d1` reads dword
`+0x934`; the chunk loader installs that payload at `0x81cb60`
(`0x408200–0x408214`). In the inspected GLOBALB, entries 0 and 1 both
have dword 200 and byte 1 at those positions. Their broader meanings and
the effect of other runtime values require further tracing. Two additional
call paths read the same indexed dword and compare it with a local integer
before conditionally calling `0x414130` (`0x42d32d–0x42d36a`,
`0x42d92d–0x42d96a`); both first check the mode flags at `0x89e7e3` and
`0x89010c`.
Within the first reader, a nonzero row byte adds two object `+0xc` floats
to a previously computed temporary before the subsequent comparisons
(`0x41428f–0x4142c1`). When a candidate survives those comparisons, the
routine writes a value selected through `0x89e970` to its output pointer
and returns the row dword (`0x4143a8–0x4143e9`); its failure path returns
`-1`. This narrows the table's immediate effect without assigning names to
the compared quantities or inferring the selected candidate.
Another direct caller at `0x41cc40` treats a return greater than `-1` as
success and, when the returned output differs from object `+0x218`, passes
it to `0x41bc60` on the `+0x210` subobject; failure returns 1 from that
caller (`0x41cc40–0x41cc87`). This connects the selected output to one
subsequent consumer without establishing its runtime candidate.
That helper unlinks an existing subobject when its target is nonzero,
replaces the target pointer, and links it again when the new target is
nonzero (`0x41bc60–0x41bc9b`).
Across the counted descriptors in both inspected event leaves, each of the
three selectable `+8..+10` bytes is in 0–9 and every `+11` byte is 1. This
data inventory does not rule out other values in modified or restored data.

For descriptor mode 3, `0x5132e0` uses the current stage state at
`0x862018 + 0x104 * [0x862838]`. It counts nonzero entries in three arrays
of 35, 4 and 10 dwords at state offsets `+0`, `+0x8c` and `+0x9c`.
The state pointer at `+0x100` selects a `0x34a18` stage row: initialization
uses `0x500190` to find a row by its signed first byte, and save restoration
performs the same search (`0x500700–0x500787`, `0x5144c9–0x514515`).
The current stage index is career object `+0x7af8`. A segmented scan for
that displacement with any base register found a direct store during save
restoration at `0x52929f`; a search for absolute `0x862838` found reads.
That scan does not cover indirect, indexed-through-an-interior-pointer, or
bulk stores, so it is not a complete runtime writer inventory.
The shifted scan additionally finds `0x532984`, which clears career
`+0x7af8` after calling `0x500700` for eight `0x104`-byte stage records
(`0x532961–0x532984`). Its enclosing constructor `0x532740` is called with
career base `0x85ad40` by `0x77d370` (`0x77d370–0x77d375`). This establishes
an initial stage index of zero, not the current index after progression or
save restoration. `0x500700` clears the three counted arrays before resolving
the row (`0x500700–0x500732`), so the initialized state has count zero. The
original segmented scan missed the stage-index store.
Checking raw `f8 7a 00 00` occurrences by disassembling from two and three
bytes before each occurrence found another store missed by both segmented
scans: `0x528332`
increments career `+0x7af8` when the supplied stage equals its current value
(`0x528320–0x528362`). Both observed calls come from `0x532c60`, which first
checks the stage object's completion byte `+0xfc`. With a nonzero row `+0x28`
it requires `0x500b80` for that ID and `0x513490`; otherwise it requires
`0x5130a0` for the row's signed stage byte. A successful check sets `+0xfc`
and passes that stage byte to `0x528320` (`0x532c60–0x532cdb`).
The stage completion byte is initialized to zero by `0x500766` and is also
serialized and restored (`0x501076–0x501085`, `0x5144be–0x5144c7`), so
the check can retain a prior completion independently of the current event
arrays.
`0x513490` checks every `0x40`-byte table row whose stage at `+0x25` matches
and required byte at `+0x35` is nonzero, querying `0x500b80` for each ID at
`+0x20` (`0x513490–0x5134ff`). `0x5130a0` instead checks the ID of every
`0x88`-byte event row matching its stage (`0x5130a0–0x513101`). The shared
`0x500b80` query searches career completion entries and accepts only byte
`+6 == 1` (`0x500b80–0x500bc5`). The calls at `0x54150a–0x54150f` connect
event insertion to the stage check; other callers and the completion-entry
writers also matter. The port's existing stage-completion policy remains
inferred while those sources and mappings are followed.
`0x512f10` searches or appends the same eight-byte career completion entry
by ID (`0x512f10–0x512f62`). Event selection can mark its `+6` byte as 2,
whereas the event-result path writes 1 (`0x541176–0x541185`,
`0x541470–0x541481`). Two other routines derive a hash from an object's
string offset and write 1 through `0x512f10` (`0x54197f–0x541998`,
`0x5419d6–0x5419ef`); their object and presentation paths must be mapped
before equating every completion entry with a host race result. In the
inspected `0x34a16` award table, all ten rows with a nonzero required byte
are type 4; stages 2, 3, 4 and 5 have respectively 1, 2, 3 and 4 such rows.
This inventory does not constrain other files or establish the runtime
completion-entry contents.
The result path's success predicate `0x5287a0(1)` is not simply a stored
first-place bit: it has an immediate success override at object `+0` and
otherwise inspects per-heat and participant result fields
(`0x5287a0–0x528855`). The host's `CR_REC_WON` flag needs further mapping
before it can stand in for every retail completion entry.
For multiple heats, the predicate calls `0x528710`, which totals each
participant's points through `0x513eb0` and selects a higher score. On an
equal score it replaces the previous selection only when that participant's
ID field is zero (`0x528737–0x52875c`); this favors the player and otherwise
retains the first encountered participant. Event initialization fills that
list with opponent IDs `100 + i` in order and then player ID 0
(`0x532ff4–0x533067`). `rr_url_winner_ordered` applies the tie rule to a
caller-supplied traversal order, with the host's existing zero-points guard.
The port's series state is indexed by entrant ID and does not retain the
retail order, so the existing runtime call still leaves non-player ties
unresolved until the mapping and later mutations are established.
The host fills result slot 0 from the player and slot `k+1` from
`race_drivers[k]`; it prepares those drivers anew for each course
(`src/main.c`, `ai_race_prepare`). Equal array positions alone do not prove
that the same retail participant occupies the slot across a series.
In the inspected career leaf, the stage-row final-event ID is zero for stage
1 and nonzero for stages 0 and 2–5. The same leaf contains five stage-1
event rows, all category 3 with byte `+0xd` zero. These observations explain
the inputs to the two branches for this file, but do not prove the host's
saved win records reproduce every retail completion entry.
Another completion writer is `0x533728`: it searches the completion array
for the ID at its object's `+8`, then writes entry `+4 = 2` and `+6 = 1`
(`0x5336ee–0x533728`). In one award path, `0x532bd3` calls `0x5011c0`,
which stores award-row `+0x20` as that object's `+8`; `0x498eaa` then calls
`0x541930` and `0x498ebf` calls `0x533680` on the same object. The first
call can reach `0x541210`, `0x541090`, and the stage check before the second
call sets completion (`0x54193b–0x541941`, `0x5412a6–0x5412ba`,
`0x5410be–0x5410c8`). This ordering matters when considering immediate
advancement after the last required award.
The row lookup uses the table count and pointer at `0x838418/0x83841c` and
returns null when no matching row is loaded (`0x500190–0x5001cf`). The
constructor's call therefore does not by itself prove that a stage-row
pointer is available at that moment; restoration performs a separate lookup.
The stage-chunk loader `0x512a70` installs that table pointer and count and
resolves five references inside each `0x50`-byte row
(`0x512a70–0x512ad4`). Its observed body does not refresh the eight stage
objects' `+0x100` pointers.
Let N be the count, T the signed short at row `+0x42`, L the float at
`+0x44`, and H the float at `+0x48`. When N is nonzero and T <= N, the
routine returns `L + (H - L) * T / N`; otherwise it returns H
(`0x5132e0–0x51338e`). The inspected stage rows 0 through 5 have
`(T,L,H)` values `(1,0,0)`, `(5,0,1)`, `(16,0,3)`, `(28,3,4)`,
`(40,4,8)` and `(47,8,10)`, respectively. These are table values, not
evidence of the current runtime stage or count. In the 224-row career
event leaf at file offset `0x753d94`, the counted descriptor prefixes
contain 616 mode-3 and 63 mode-1 entries. This inventory excludes unused
descriptor slots. The separate eight-row event leaf at `0x76312c` contains
18 counted mode-1 descriptors and no mode-3 descriptors.
Across those 697 counted descriptors, 690 have the `RANDOM` preset key and
seven have another key; all seven named-key entries use mode 3. This is an
inventory of the inspected leaves, not evidence that every event or preset
is available in a particular session.
All seven named keys resolve in the inspected preset table: `S5_URL_4`
uses `NIKKI_MUSTANGGT` / `MUSTANGGT`; `S5_URL_9` uses `TOM_G35` / `G35`,
`AL_RX8` / `RX8`, `NIGEL_3000GT` / `3000GT`, `MARCUS_CELICA` / `CELICA`,
and `SCOTT_TT` / `TT`; `S5_CIRCUIT_36` uses `CALEB_GTO` / `GTO`. These
are base models from the named preset rows, before the later mode-3 package
and visual preparation.
The career reader exposes the three stage fields, and
`cr_stage_opponent_value` implements this calculation for a supplied count
of occupied entries. It does not derive that count from the port's career
records; its intermediate arithmetic uses host double precision.
For context, counting distinct nonzero event IDs in that inspected career
leaf by stage and the `0x513390` category filter gives the following
`(world, sponsor, URL)` counts for stages 0–5: `(3,0,0)`, `(5,0,0)`,
`(18,11,3)`, `(29,11,5)`, `(41,11,7)` and `(45,11,9)`. These are
matching data rows, not occupied entries: the corresponding arrays cap those
categories at 35, 4 and 10, and selection, completion and restoration
determine which IDs actually enter them.

One writer of the counted arrays, `0x513390`, inserts the event ID at
record `+8` into the first empty or matching entry. Event category `+0x34`
selects the array: category 3 uses the 35-entry array when byte `+0xd` is
not 1, category 1 uses the four-entry array, and category 2 uses the
ten-entry array (`0x513390–0x51342c`). The direct call at `0x54150a`
selects the state using the event's signed stage byte `+0x37`; another call
at `0x54cacc` is gated by a successful result check and a non-null event
pointer (`0x5414f8–0x54150a`, `0x54caa2–0x54cacc`). Other writers and
the precise progression state at participant construction still require
tracing. The restore routine also copies all three arrays directly from its
input buffer before resolving the stage-row pointer (`0x514400–0x51444f`),
so the insertion calls alone do not describe all possible runtime contents.
`CrStageEvents`, `cr_stage_event_record` and `cr_stage_event_count` model the
three arrays, their first-empty-or-match insertion, and the nonzero count.
An empty slot before an existing duplicate is filled first, as in the
executable. These helpers are not yet populated from host career state or
connected to participant construction; the other insertion and restoration
paths remain relevant.
The matching writer copies those arrays in the same order and serializes the
stage row's signed first byte rather than its pointer (`0x500fa0–0x500fef`,
`0x501087–0x5010ae`). Its caller iterates eight stage states
(`0x514530–0x514566`); the restore caller likewise iterates eight
(`0x529230–0x529266`).
On the result path at `0x54c98f`, a successful `0x5287a0(1)` check passes
the current event ID to `0x541420`; a failed check goes to `0x528500`
instead (`0x54c98f–0x54c9bc`). `0x541420` resolves that ID by searching
the loaded `0x88`-byte event rows, then passes the row to `0x513390`
(`0x541448–0x54145a`, `0x4ffc90–0x4ffce1`, `0x5414f8–0x54150a`).
This establishes a successful-result route into the counted arrays; the
other observed callers and restored state also affect their contents.
Two additional direct callers matter for reconstructing the count. At
`0x5416df`, a path chooses an index using `0x43c1c0` and the nonzero count
from a 64-entry pointer array, inserts that event into the state selected by
its signed stage byte, and then calls `0x541420` for the same ID
(`0x541680–0x5416ea`). Separately, `0x54caf0` checks whether a supplied
record's `+0x38` matches a type-4 entry in the current event's descriptor
list; on a match it inserts the current event in the *current* stage state
and then calls `0x541420` with the event ID
(`0x4ffde0–0x4ffe13`, `0x54cb3e–0x54cb8b`). The latter call can also
insert using the event's own stage. Thus counting only first-win records in
the port does not reproduce every observed insertion path.
The random insertion routine is called by `0x5417f0` when either global
flag `0x838448` or `0x83844c` is set; the latter path first calls
`0x5291e0` (`0x54180a–0x541835`). `0x500820` counts non-null entries in
the 64-pointer array, while the subsequent indexed read is at career object
`+0x71c8` (`0x500820–0x500875`, `0x541684–0x5416b2`). The other insertion
route is reached from `0x499640`: it obtains the active record from
`0x86344c` only when `0x863444` and that pointer are nonzero, and forwards
it through `0x499470` (`0x499640–0x499670`, `0x499470–0x499497`). These
callers add conditions but do not determine their runtime inputs.
The three flags checked by `0x5417f0` at `0x838444`, `0x838448` and
`0x83844c` lie in the loader-zeroed virtual tail of `.data`. A bytewise
search of the inspected file for each exact address finds only its check
and clear in that routine. They therefore start clear, while computed,
interior-pointer or bulk writes could still set them before the routine
runs; the initial values do not determine an event's eventual count.
The nearest earlier literal addresses found in the code are `0x838441`,
`0x838440` and `0x83843c`. Their observed uses are byte accesses at the
first two and dword accesses at the third, ending before `0x838444`
(`0x513110`, `0x53313a`, `0x53340c`, `0x551348–0x55135b`,
`0x500250`, `0x512db1`, `0x513c6c`, `0x513cda`). This narrows the
adjacent direct-access paths but does not cover computed or bulk writers.
Searching both disassembly scans for explicit move, x87 and common arithmetic
stores whose memory operand combines a register with an absolute displacement
in `0x838000–0x83849f` found none.
That search cannot rule out pointers formed elsewhere, different base ranges,
or instructions missed by the segmented disassemblies.

In the non-override random-car path, the float passed to `0x4feaf0` is
used as a candidate-rating threshold when it is nonnegative; a negative
value instead obtains the reference vehicle's value from `0x5b6990`.
Each candidate is constructed and queried with `0x5b6990(1, -1)`, and is
accepted when its value is no greater than the threshold plus a tolerance.
The tolerance starts at approximately 0.03 and is doubled before each pass
over the shuffled candidates (`0x4fec2b–0x4fece4`). This traces the use of
the descriptor's mode-3 float, but does not determine the selected candidate
without the current stage state, candidate list and random draws.
The score queried by `0x5b6990(1, -1)` is the rebuilt vehicle's raw
score at object `+8`, normalized using entries 10 and 11 of the loaded
`0x34a32` float table and multiplied by 10 (`0x5b69a5–0x5b6a17`,
`0x599484–0x599499`). For the ordinary branch of the rebuild,
`0x5b4dc0` constructs an acceleration curve, sums positive differences
between sampled acceleration and speed-squared drag, and stores the result
at `+8` (`0x5b4e24–0x5b4ec1`). The port uses the same score calculation
for stock catalog records in its picker, with a top-speed fallback when any
score is unavailable. The raw computed scores match the first package row
within rounding for all 31 inspected ordinary and SUV records. Matching
retail also requires the correctly rebuilt reference and candidate vehicles,
including their installed components and other setup state.
For the ordinary 26-car pool, `0x570a30` returns `0x864f24`: zero selects
the list at `0x7f6da4`, whose two region-specific car indices are 5 and 18;
nonzero selects `0x7f6dc0`, whose corresponding indices are 7 and 6
(`0x4feb93–0x4febad`). In the inspected car table these are Civic/RSX and
Corsa/Peugeot 106, respectively. The segmented scan finds direct reads but
no direct store to `0x864f24`; computed and bulk writes are not excluded.

After constructing a participant for mode 0 or 3, the loop uses that mode's
value again for package tuning. Mode 3 adds the float at `0x7992e4` to the
stage-derived value; mode 0 converts descriptor `+3` as a signed byte
(`0x52625a–0x526295`). `0x59a450` retrieves the first and last package-score
floats for the reference vehicle's index. The loop clamps the mode value to
`[0,10]`, scales it by `0.1`, interpolates between those scores, and passes
the result to `0x5b6ad0` on the new vehicle
(`0x526299–0x52630b`, `0x526376–0x526386`, `0x59a450–0x59a481`). It may
also pass a handling target through the intervening branch. When both
`0x89e7d8` and `0x890108` are zero, that target interpolates between the
floats at `0x86b440` and `0x86b444` using the same clamped 0–10 value;
otherwise the argument remains `-1` (`0x52630b–0x526376`). The loader
copies these floats from child `0x34a32` (`0x599484–0x599499`); in the
inspected GLOBALB they are approximately 0.03 and 0.92363745. The two
interpolations do not by themselves determine the resulting mask.
The inspected executable initializes `0x7992e4` to zero, and the segmented
scan finds no direct store to that address; indirect writes and scan gaps
remain possible.
The reference vehicle is the first participant retrieved at the start of
`0x5260b0` (`0x5260e0–0x5260f4`). Immediately before the descriptor loop,
`0x5322e0` constructs and inserts that participant from a vehicle populated
by `0x528600` (`0x5324a2–0x5324f2`). That helper first checks the current
event's preset key at `+0x2c`, then the alternate event pointer's same field;
if either is nonzero it calls `0x637270`. Otherwise it resolves a profile
record and invokes its slot `+0xc` to populate the vehicle
(`0x528600–0x528676`). The selected event, preset data and profile dispatch
therefore affect the reference score bounds and handling target.
The saved-car slot argument on this route is also determined by the event
type. `0x5322e0` reads signed event byte `+0xf` and dispatches through the
six-entry table at `0x5325a4`; types 0 through 5 choose saved slots
`0,0,3,0,1,2` respectively, and values outside that range leave slot 0
(`0x5323eb–0x532414`). The value is passed as the third argument of the
profile record's slot-`+0xc` call (`0x5324a2–0x5324b8`,
`0x52864a–0x52865f`); the saved-car method uses that argument as its
41-byte slot index (`0x516ca0–0x516cba`, `0x516ae0–0x516af9`). For
the inspected event leaf, the 24 category-2 URL rows all have type 0, so
this route passes slot 0 for them. The menu wrapper `0x5325e0` passes a
nonzero second argument to `0x5322e0`, satisfying its test for constructing
this reference participant (`0x5325e3–0x5325f3`, `0x53244a–0x5324b8`).
The slot result remains conditional on this path reaching a saved-car
record instead of a preset or another vtable.
One career selection route does point to a saved-car vtable. `0x541540`
stores the hash of `CAREER_SLOT_%d` in career object `+0x8740`, the source
used by `0x528600` when `0x850078 == 1` (`0x541540–0x54155d`,
`0x528626–0x52863f`). Profile initialization creates five objects at
`+0x5954` with stride `0x7f8`, assigns them hashes for indices 0–4, and
puts their pointers after the first 68 records (`0x52a625–0x52a642`,
`0x516480–0x5164f6`, `0x50373e–0x503774`). Their constructor installs
the saved-car vtable `0x79b12c` (`0x525cf0–0x525cfe`). In the inspected
data, the five generated hashes do not collide with any `STOCK_%s` ID
generated from the 46 car names or any `TUNED_CAR_%d` ID for indices 0–19,
which are the two preceding groups. This establishes that initialized route
for indices 0–4, subject to the selected ID remaining unchanged, profile
contents, and the no-preset condition; other writers and restored data can
still select a different record.
The port uses this mapping when it rebuilds the active owned car during a
non-preset career event, and uses slot 0 outside such an event. Career race
arming rebuilds the configured player drivetrain even when the model is
unchanged; returning to free roam rebuilds slot 0. The swap validates the
replacement before changing the current drive. Drag and drift still use the
port's legacy race-mode physics rather than this drivetrain.

The global pointer at `0x863470` is career object `0x85ad40 + 0x8730`.
Searching stores to `+0x8730` identifies `0x541160` as a writer: it stores
its event argument there (`0x541160–0x541176`). In the menu path, the same
non-null selected event is passed first to that writer and then to
`0x5325e0` (`0x4e1264–0x4e128a`). Thus the later global-pointer route can
refer to that selected event if the pointer remains unchanged until then;
this is not a guarantee of lifetime or of the later branch being taken.
Other observed stores clear the field, including `0x513952`, `0x513b83`,
`0x54ca00`, `0x54ca4a` and `0x54cc4e`. The direct callers of `0x541160`
also include `0x499b27` and `0x5416c1`, with different sources for the
event argument. At `0x5416c1`, the caller chooses an index using `0x43c1c0`
and the count returned by `0x500820`, then reads an event pointer from the
64-entry array at career `+0x71c8` (`0x541680–0x5416c1`). The array is
populated through `0x5007a0`, which appends its event argument to an empty
slot at state `+0x80`; its state begins at career `+0x7148`
(`0x5007a0–0x5007d9`, `0x527f27–0x527f32`). One population path retains
prior entries only when the event stage matches the current stage, its
class condition passes and its ID is not already marked by `0x500b80`
(`0x527ef0–0x527f32`). Other population paths and the runtime selection
still matter.

After the descriptor loop returns, `0x5322e0` calls `0x4fe9f0`, which may
append up to 16 additional participants when byte `0x89e7e4` is clear
(`0x5324f1–0x5324fa`, `0x4fea11–0x4feaac`). Depending on the event type,
it also calls `0x5264a0`, which assigns participant order bytes and can swap
those bytes via `0x4fed50` (`0x5324ff–0x53251e`,
`0x5264a0–0x5266a9`, `0x4fed50–0x4fedd9`). The final participant list and
order therefore need not consist solely of the descriptor loop's outputs.

The direct writer of the later branch selector `0x7faa08` is the event
handler at `0x60381e`: it stores the handler's event code and calls
`0x5819f0` (`0x6037c0–0x6037dc`, `0x60381e–0x60382e`). The handler's
dispatch tables route codes `0x09`, `0x0a` and `0x10` to that store. Accordingly,
the comparison at `0x58191e` distinguishes those observed handler entries;
the event's producer and scheduling still determine which one executes.
`0x5819f0` schedules `0x581820` by storing it at owner `+4`
(`0x5819f0–0x581a06`). The main update reads that field at `0x865484`,
clears it, and calls the saved pointer; it also drains the event queue and
checks the field again (`0x581202–0x58122a`, `0x58124c–0x58128c`). This
connects the handler's scheduling call to the function containing the
global event-pointer read, subject to intervening replacement or clearing.
`0x601020` enqueues a code and argument; `0x600fa0` removes queued entries
and dispatches each through the current state's function table
(`0x601020–0x601064`, `0x600fa0–0x601011`). One handler branch queues
code `0x10` at `0x6037f8`; another does so at `0x603888` only after the
checks at `0x603862–0x603877`. Since the state can change before a queued
code is dispatched, these producers alone do not establish that the store
at `0x60381e` will run.
The table entry at `0x80214c` for state 0 points to `0x6037c0`. Within that
handler, code 4 takes the branch at `0x6037ed`: it calls `0x603630(0)`
and then queues `0x10`. The former queues codes 2, 1 and 3, with zero as
the new state argument (`0x603630–0x603656`). `0x600fa0` installs the
argument on code 1 before dispatch and clears the state after code 2
(`0x600fc1–0x600ff0`). This identifies a concrete transition toward the
state-0 handler's `0x10` branch; intervening queued work and the source of
the original code 4 remain relevant.
`0x5f43b0` is one producer of that code: it stores its argument at the
queue owner's `+8` and enqueues code 4 with argument zero
(`0x5f43b0–0x5f43bb`). Its observed direct callers pass 3, 1 and 2 at
`0x4a4c6f`, `0x57f95f` and `0x5df85f`, respectively. The first two use the
owner at `0x8900d8`; the surrounding conditions and current state govern
which dispatch path ultimately processes the queued code. The `0x57f95f`
call is the step-6 branch of `0x57f2d0`, which increments its owner's step
counter on entry (`0x57f2d0–0x57f31d`, `0x57f93c–0x57f95f`). The
`0x581820` path resets that counter and enters the same step routine at
`0x581989–0x5819b5`; later scheduling still controls its progression.

For descriptor mode 1, `0x5b7570` takes the reference tune's raw float at
`+8` and passes it to `0x5b6ad0` with normalization disabled; depending on
its third argument, it also passes the reference handling value from
`0x5b5490` (`0x5b7570–0x5b75bc`). The loop enables that handling input
only when both `0x89e7d8` and `0x890108` are zero
(`0x526209–0x526238`). `0x5b6ad0` selects a nearby entry in a
per-car table, clears the group-enabled bytes, then sets bytes for 68 IDs
from bits in the selected entry (`0x5b6b30–0x5b6c35`). When a nonnegative
handling target is supplied, it performs a further adjusted selection pass
using `target_rating + (target_handling - selected_handling) * 150`; the
multiplier at `0x7a1a7c` is float `0x43160000`
(`0x5b6cb0–0x5b6cea`). The table loader handles
child chunks `0x34a31` in order, retaining each child's count and entries at
`0x86b0c8` and `0x86b0cc` (`0x599440–0x599482`). In the inspected GLOBALB container at
file offset `0x769000`, there are 46 such children; each has a count followed
by 16-byte entries, with a float at entry `+0` and the selection bits at
`+5`. The index used by `0x5b6ad0` comes from tune
object `+0`: vehicle initialization `0x610270` forwards its vehicle index
to `0x5a7890`, which stores it there (`0x610270–0x6102d9`,
`0x5a7890–0x5a78a7`). In the random-car path this is the chosen candidate
index (`0x4fec50–0x4fec77`), connecting the table to the car-record index
without assuming a particular candidate.
The inspected 46 tables have nondecreasing entry floats. For example,
index 22 corresponds to `350Z` in the inspected `0x34600` car table and
has 37 entries, from approximately 316.646 to 583.817; its first entry has
no enabled IDs. These data observations apply to that GLOBALB file only.
For a table with multiple entries, the selector walks adjacent values and
compares their absolute distances to the target; a tie selects the later
entry (`0x5b6b3e–0x5b6b8c`). A one-entry table uses that entry directly
(`0x5b6b96–0x5b6ba5`).
`crat_package_score_bounds` exposes the first and last scores, and
`crat_package_for_score` returns the selected row's bit mask.
`crat_apply_package_for_score` also applies the loaded groups' clearing
rules: in the inspected groups IDs 33 and 34 are absent, so the retail
clearing loop does not clear them, even though no inspected score row sets
those bits. The helpers do not apply the handling correction, category
reselection, or connect the result to race participant construction.
`crat_package_targets` implements the reference-score and handling-target
interpolations for a supplied mode value. The caller still supplies any
mode-3 offset and decides whether handling applies; intermediate rounding
uses the host's double precision rather than retail's x87 precision.
When `0x5b7570`'s second argument is nonzero, it additionally rounds the
reference tune's category-2 level at `+0x2e8`, passes that level and category
2 to `0x5a64a0`, and rebuilds the destination (`0x5b75c1–0x5b75f0`). The
mode-1 call in the participant loop passes 1 for that argument
(`0x526224–0x526238`).

`crat_apply_handling_correction` implements the optional second score
selection using a handling value supplied by the caller after the first
package has been rebuilt. A negative target skips that selection. Otherwise
the helper applies `score + (target_handling - selected_handling) * 150`,
rounds it to float, and selects again while preserving ungrouped components.
It uses host long-double intermediates and does not perform the event-specific
rebuild or obtain the first handling value itself; it is not connected to
participant construction.

`cr_stage_completion_step` models the stage completion check with explicit
completion entries, event rows and required award rows supplied by its caller.
A matching completion entry is accepted only when its status is 1; the first
matching entry determines the result. A nonzero final-event ID requires that
entry and every required award for the stage, while a zero final ID requires
all matching event rows. A newly completed stage advances the supplied current
stage only when their signed stage indices match. An already completed stage
is retained without advancing again. The helper is deliberately separate from
`cr_stage_complete`: the host's win records and award state have not been
shown to reproduce the retail completion array or its update timing.
The remainder of `0x5ed6b0` transfers explicit fields starting at object
`+0x10`, then traverses participant records through the pointer at `+0x70`
(`0x5ed6ff–0x5ed8e2`). Along the initialized global-object path that pointer
is `0x890160` (`0x5ed69c`), separate from flag byte `0x89e7ad` at object
`+0xd`. Thus the observed field transfers and participant traversal do not
write that flag, provided the participant pointer remains as initialized.
Other callers or pointer mutations require separate analysis.
The restore-selection helper `0x580880` immediately returns false unless
both `0x8650d0` and `0x864fec` are nonzero (`0x580880–0x58089d`); it then
performs further record checks. A segmented scan finds only that direct read
of `0x864fec`. An indexed store at `0x571134` could address it with index 27,
but the four raw relative-branch calls found to `0x571130` pass indices
0–3 (`0x5db027–0x5db03d`). This does not rule out indirect calls, other
adjusted bases or bulk writes to the field.
A raw relative-branch search for `0x4fef60`, `0x579190`, `0x57d190`,
`0x57c1d0` and `0x601c80` found the previously traced call sites, including
the conditional `0x580e35`, the restore check at `0x60a8b1`, and both
`0x601c80` callers. This broadens the direct-branch inventory beyond the
segmented listing; indirect calls and changed runtime state remain outside
that check.
is unresolved. The following trace identifies event-driven callers of the
virtual entry `0x79b138`; coverage of other race setup routes remains open.

The table containing `0x516ca0` starts at `0x79b12c`, making the wrapper
slot `+0x0c`; `0x516b30` installs that table (`0x516b50–0x516b6c`). Its
owner constructor builds 20 objects at profile `+0x544`, stride `0x434`,
and additional objects at `+0x5954` and `+0x8130`
(`0x52a602–0x52a664`). The accessor `0x5035c0` returns an object from the
first or second array after matching a key, while `0x503640` selects from the
third (`0x5035c0–0x50367b`). On the profile-derived preview paths at
`0x520489–0x5204b6` and `0x552d6f–0x552def`, the virtual `+0x0c` calls
pass zero as their third argument; for the table above that selects tuning
slot 0 in `0x516ac0` (`0x516ae0–0x516b09`). This traces concrete preview
callers but does not yet identify every race initialization caller or its
slot argument.

The `0x528600` wrapper forwards its second argument as the third argument
of the saved-car virtual slot when it reaches the profile lookup path
(`0x528626–0x52865f`). In `0x5322e0`, the event byte at `+0x0f` selects
that argument through jump table `0x5325a4`: values 0, 1, 2, 3, 4 and 5
select slots 0, 0, 3, 0, 1 and 2, respectively; values above 5 leave it
at 0 (`0x5323eb–0x532414`, `0x5324a2–0x5324b8`). This route reaches the
saved-car virtual call when the earlier special-car pointers do not supply a
car and the profile lookup succeeds (`0x528603–0x52865f`). In the inspected
career data, those event types correspond to circuit, sprint, Street X,
scripted, drag and drift, respectively. The special-car branches at
`0x528603–0x528624` bypass this saved-slot call, and other setup routes need
their own trace.

One caller enters `0x5322e0` when the game-mode global is 1 and the
current-event pointer `0x863470` is nonnull (`0x58190c–0x58192a`); another
wrapper forwards its event argument at `0x5325e0–0x5325f3`. The host's
career event parser maps the same type byte to circuit, sprint, Street X,
scripted, drag and drift. Applying this mapping to a host race also needs a
car-state rebuild at the transition: the current driving setup is built at
initialization or car reload, so changing only the selected slot in a later
lookup would not update an already constructed drivetrain.

The host maps a career event's type to this slot when it builds driving
parameters; free roam retains slot 0. When the selected slot changes, it
rebuilds the driving state before the game-flow transition advances. The
replacement is published only after all readers and driving stages succeed;
the host's contact provider, session inputs and nitrous state are retained.
Car reloads also record the slot they applied. `tools/career_test.c` covers
the table, `tools/career_host_check.c` checks event and return selection,
and `tools/drive_stage5_test.c` checks replacement and failure rollback.
The host switches away from the Stage 1 solver during drag and drift races.
For career drag, its existing provisional drag adapter now consumes the
composed car's mass, RPM limits, torque curve, gearbox, wheel radii and air
drag; its shift feedback and tachometer use that same source. The adapter
keeps its existing front final-drive and driven-wheel-radius conventions.
This carries those tuning effects into that host model, without establishing
retail drag-solver parity. Career drift's existing arcade acceleration policy
also receives the composed mass, curve and gearbox data; the model still uses
its established steering and geometry approximations and does not reproduce
the remaining tuned suspension, tire or brake behavior.

The saved-car setup is not the only selector use on this event route. After
`0x5322e0` constructs the player car and calls `0x601600`, it passes the
event to `0x5260b0` (`0x5324bd–0x5324f2`). That routine initializes a
separate temporary car and loops over the event's signed count at `+0x7c`
(`0x5260d8–0x526138`). On one loop path it calls `0x5a6880` with a
one-element category array containing 2, using the category-2 cached
fraction as the target; it then calls `0x6399d0` with first argument 1
(`0x52639e–0x5263e5`). The latter can select category 9 from the cached
performance fractions as described in `CRIB-DYNO.md`. This is a separate
event-car construction path, and does not by itself establish the player's
saved-car aero baseline or the values of the caches at that point.
The temporary car's constructor initially clears the ten cached category
dwords and the installed-component bytes (`0x5ac70f–0x5ac72e`). Before the
selector, `0x5260b0` calls `0x5b6ad0`; on its valid-car, selected-record
path that helper installs component bits and invokes `0x5b4dc0`
(`0x526376–0x526386`, `0x5b6c10–0x5b6ca7`). The latter refreshes the
category calculations, so the constructor's zeros alone do not establish
the selector's target on that path. The selected data and alternate paths
still need tracing.

The `0x5b6ad0` record list is populated by the chunk loader `0x599440`:
for each child chunk of type `0x34a31`, it stores the first payload dword
as a count and the following address as its record pointer in the indexed
array at `0x86b0c8` (`0x599440–0x599482`). Each record is 16 bytes:
its first dword is the value compared to the requested target, and nine
bytes beginning at `+5` supply 68 component flags in most-significant-bit
first order (`0x5b6b30–0x5b6b88`, `0x5b6c10–0x5b6c35`). Before setting
those flags the helper clears component bytes enumerated by the component
registry (`0x5b6bb4–0x5b6c09`). It can make a second selection after adjusting
the target using the handling calculation `0x5b5490` and its third argument
(`0x5b6cb0–0x5b6cea`). Thus the final installed bits depend on both the
selected car's record list and, on that branch, the recomputed target.

In the inspected `GLOBAL/GLOBALB.BUN`, the `0x80034a30` chunk at file
offset `0x769000` contains 46 `0x34a31` lists followed by `0x34a32` and
`0x34a33` chunks. Lists 0 through 30 contain 26–49 records each; lists 31
through 45 contain one zero-valued record each. The first floats of the
records in every list are nondecreasing in this file. `0x59a450` returns
the first and last of those values, and `0x5260b0` uses them to form the
input to `0x5b6ad0` on the event-car path (`0x59a450–0x59a481`,
`0x526299–0x526307`). These file observations do not establish which car
index or event inputs occur for a particular opponent, nor do they identify
the player's saved-car package selection.

For a nonempty, nondecreasing list with at least two records and finite
keys and target, `0x5b6ad0` walks adjacent records until the next key is
greater than the target or it reaches the end, then selects the closer of
the two. Equal distances choose the later record (`0x5b6b30–0x5b6b88`).
A one-record list selects its sole record (`0x5b6b96–0x5b6ba5`). The
later handling-based pass may select again, so this describes one pass
rather than the final result in every call.

On this event-car route, the list index passed to `0x59a450` comes from
the first `0x940`-byte slot of manager `0x89e7a0`: `0x5260b0` calls
`0x5ed900` with index 0, retains the returned address plus `0x10`, and
later passes the dword at that address (`0x5260e0–0x5260f8`,
`0x526299–0x5262aa`). `0x5ed900` computes its result from manager
`+0x70` plus `index * 0x940` (`0x5ed900–0x5ed90f`). This identifies
the source slot on that path; its dword's writers and the point at which
it is populated still determine the selected list.

Immediately before the event-car builder, `0x5322e0` passes a local car
record to `0x601600` (`0x5324bd–0x5324f2`). If manager `+0x74` is
below 22, that helper copies the record into slot number `+0x74` and
increments the count (`0x60163d–0x60166a`). The copy calls `0x413440`
on the source and destination embedded at slot `+0x10`, and that helper
copies the first dword (`0x5fc130–0x5fc15c`, `0x413440–0x41344b`).
When the count was zero and the copy succeeds, this supplies the list
index read from slot 0; a nonzero count or later mutation requires a
separate provenance trace.
The endpoint lookup and the final record search need not use the same car
index. On the non-special branch, the builder passes the entry dword at
event `+0x44 + 0x0c*i` to `0x637270` for its temporary car before
`0x5b6ad0` runs (`0x52618a–0x5261db`, `0x526376–0x526386`).
`0x61c460` matches that value against hashes of registered entry strings
at `+0x28` (`0x61c460–0x61c49f`); the subsequent lookup in `0x637270`
uses the chosen entry's string at `+8` to determine the temporary car's
index. `0x5b6ad0` uses that temporary car's first dword for its record
list (`0x5b6ad5–0x5b6ae5`, `0x5b6b30–0x5b6b45`), while the
interpolation endpoints above come from manager slot 0. Failed lookups,
the special branch and later mutation remain separate cases.
The manager initializer `0x5ed5f0` sets `+0x70` to the static slot array
`0x890160` and clears count `+0x74` (`0x5ed69c–0x5ed6a3`); startup
calls it on `0x89e7a0` (`0x57ff46–0x57ff4b`). If no append or count
mutation intervenes before `0x601600`, the first copied record is therefore
the slot read by `0x5260b0`. The initializer by itself does not establish
that ordering for every entry into the event path.
On the `0x5322e0` branch with a nonzero second argument, the code also
explicitly clears the same count at absolute address `0x89e814` before
building and appending the local car (`0x53244a–0x532452`,
`0x532493–0x5324ec`). The wrapper `0x5325e0` supplies 1 for that
argument (`0x5325e3–0x5325f3`). Calls between the clear and the append
still need examination for indirect mutations.
The linear scan finds only one direct call to `0x5260b0`, at `0x5324f2`.
When `0x5322e0` receives zero for its second argument, it branches to
`0x53254c` and returns without taking that call
(`0x53244a–0x532452`, `0x53254c–0x5325a3`). Thus the shown direct
event-builder invocation follows the explicit count clear; indirect calls
and changes during the intervening calls remain separate cases.
A literal-address scan finds five dword stores to `0x89e814`: the clear
above and stores at `0x526a22`, `0x54017f`, `0x5405bf` and `0x54089c`.
It also changes through receiver-relative access, including the append at
`0x60166a`, so this list does not cover all writers or establish the count
across the intervening calls.

The local record's embedded car configuration is copied from the local
configuration filled by `0x528600` (`0x532485–0x5324d2`,
`0x6373fb–0x637449`). On the branch where either selected source provides
a nonzero dword at `+0x2c`, `0x528600` passes that dword to `0x637270`
(`0x528603–0x528624`, `0x528667–0x528676`). The latter obtains an
entry through `0x61c460`, hashes the string at entry `+8`, and searches 46 car records at
stride `0x890`; on a match it takes the record's `+0x840` dword and, if
that differs from the configuration's first dword, passes it to
`0x610270`, which writes it there (`0x637270–0x6372cc`,
`0x637316–0x63731e`, `0x610270–0x61027a`). The fallback virtual call
and subsequent mutations remain separate paths.

For the fallback virtual call, `0x503510` searches 91 pointers at owner
`+0x9bd8` for an object whose `+8` matches the requested value
(`0x503510–0x503544`). The initializer `0x5036f0` fills that array with
addresses of the owner's embedded objects (`0x5036f0–0x5037e5`). The
corresponding constructors install tables `0x79aadc`, `0x79b12c` and
`0x79ad18` (`0x52a5e8–0x52a683`, `0x503a00–0x503a19`,
`0x516b47–0x516b66`, `0x525cf0–0x525cfe`, `0x5118e0–0x5118f3`).
Their slot `+0xc` entries are `0x503a80`, `0x516ca0` and `0x5039d0`,
respectively. On the shown paths, the first initializes the output with
the object's `+0x18`; the second reaches `0x503880`, which initializes
it with the `+0x840` dword of a resolved car record; and the third calls
the `0x637270` lookup described above (`0x503a80–0x503a95`,
`0x516ca0–0x516cba`, `0x516ac0–0x516ad2`,
`0x503880–0x5038a5`, `0x5039d0–0x5039e2`). Runtime table or pointer
changes and later calls still need separate consideration.

For `0x528600` on receiver `0x85ad40`, its source-pointer fields are
absolute `0x863470` and `0x863478`. The main-loop call at `0x58192a`
passes the value of `0x863470` as the event argument to `0x5322e0`
(`0x581915–0x58192a`). If that pointer and its `+0x2c` dword remain
unchanged through the intervening calls and the latter is nonzero,
`0x528600` selects that dword on its first source branch
(`0x528603–0x528613`). A full linear scan for dword stores at relative
`+0x8730` or `+0x8738` finds clears and assignments including
`0x513952`, `0x513b83`, `0x5293ee`, `0x5293ff`, `0x5410e7`,
`0x541170`, `0x54ca00`, `0x54ca4a`, `0x54cbaa` and `0x54cc4e`.
Their receiver and caller paths, adjusted bases, and writes to the pointed
objects remain material to the live value.
Another direct route supplies the same nonnull pointer to both operations:
`0x4e1274–0x4e128a` calls `0x541160` on `0x85ad40` with `esi`, then
passes `esi` to `0x5325e0`. The first helper stores that argument at
receiver `+0x8730` (`0x541160–0x541170`), and the wrapper calls
`0x5322e0` with a nonzero second argument. This connects the chosen event
to the first source field on that route, subject to the intervening calls
and the event's `+0x2c` being nonzero.
In the inspected GLOBALB `0x34a11` leaves, 223 of 224 records in the
first and seven of eight in the second have zero at `+0x2c`. The sole
nonzero record in each is `DDAY_EVENT_A` (event hash `0xdd60e402`), with
value `0xf7e19102`. For an unchanged record on the first-source route,
the other records therefore fall through to the alternate source or the
garage-object virtual lookup. Runtime writes and a different loaded file
can change this conclusion.
The existing preset-table inventory identifies `0xf7e19102` as
`DDAY_PLAYER_CAR`, whose car folder is `350Z` (see `M6-CAREER.md`).
When that unchanged event supplies the first source and the preset lookup
and slot-copy paths above succeed, it therefore provides a concrete path
to the 350Z list-22 endpoints. This does not establish that the scripted
drive itself carries the preset or that every race takes this route.
There is a concrete path from the `0x34a11` event leaf to the alternate
source pointer. The loader's `0x34a11` jump-table entry stores the leaf
payload at `0x8383e0` and its `0x88`-byte record count at `0x8383e4`
(`0x512c40–0x512c50`, table `0x512ddc`, `0x512c8c–0x512ca0`).
`0x4ffc90` searches those records by the dword at `+8` and returns a
matching record address (`0x4ffcb6–0x4ffce1`). At `0x54afb2`, that
result is passed to `0x5410e0` on `0x85ad40`, which stores it at
`+0x8738` (`0x54afb1–0x54afc0`, `0x5410e0–0x5410e7`). This connects
the host reader's matching driver-entry layout to a retail source path;
whether that alternate source is chosen still depends on the first source
and the pointed-to `+0x2c` values.
The first source can also be populated from that leaf on an event-selection
path. A loop beginning at `0x52804b` walks `0x8383e0` in `0x88`-byte
steps and, for an eligible record, stores its address in an owner array at
`+0x71c8` (`0x52804b–0x528070`, `0x5280f8–0x528186`,
`0x52818d–0x5281ac`). `0x541680` selects an entry from the same owner
array and passes it to `0x541160`, which writes owner `+0x8730`
(`0x541680–0x5416c1`, `0x54116d–0x541170`). This establishes the
loaded-record route for eligible entries when those operations use the same
owner; the active index and intervening state still determine the event.
One route uses receiver `0x85ad40` for both: `0x5663b0` calls
`0x551320`, which forwards that receiver to `0x5417f0`
(`0x551320–0x551322`, `0x551415–0x55141b`). On its second flagged
branch, `0x5417f0` calls `0x5291e0` and then `0x541680` with the same
receiver; `0x5291e0` calls `0x527d30`, containing the population loop
above (`0x54181f–0x541835`, `0x5291e0–0x5291e4`). Entry eligibility,
the selected index and any later pointer changes remain conditions.

In the inspected `GLOBAL/GLOBALB.BUN`, the `0x34600` chunk at file
offset `0x6c5d00` contains 46 car records, and each record's `+0x840`
dword equals its zero-based position. In particular, record 22 is named
`350Z` and has index 22. Thus, if the selected source resolves to that
record and the traced slot-copy path supplies it, the list lookup selects
list 22; the event and source-selection conditions still determine whether
that case occurs.
In that same file, list 22 is the `0x34a31` chunk at `0x76c800` and
contains 37 records. Its first and last key floats are approximately
`316.645813` and `583.816650`, respectively; those are the endpoints
read by `0x59a450` for the conditional 350Z path.
For finite values, `0x5262af–0x526307` forms the initial target as
`first + (last - first) * (clamp(input, 0, 10) * 0.1)`, using binary32
constants from `0x784560` and `0x784358`. The out-of-line branch at
`0x52647d` supplies zero when the input is nonpositive. The separate
calculation at `0x52630d–0x526374` supplies a handling target for the
optional second selection pass, rather than changing the initial target.
For loop entry `i`, the builder starts at event `+0x42 + 0x0c*i`.
When that entry's first byte is zero, the interpolation input is the
following signed byte; when it is 3, the input instead comes from
`0x5132e0` plus `0x7992e4` (`0x526133–0x526138`,
`0x526252–0x526295`, `0x52643b–0x52644b`). Entry types 1 and 2 branch
around this selection path (`0x526201–0x52625c`).
For mode 3, `0x5132e0` counts nonzero dwords in its receiver's contiguous
range `+0..+0xc0`: its inline checks cover four, and `0x500520` and
`0x5004d0` cover ten and 35 more. It reads a signed short `k` and floats
`low` and `high` at offsets `+0x42`, `+0x44` and `+0x48` of the object
pointed to by receiver `+0x100`. For finite inputs and count `n`, it returns
`low + (high - low) * k / n` when `n > 0` and `k <= n`, otherwise `high`
(`0x5132e0–0x51338e`, `0x5004d0–0x50051d`, `0x500520–0x500594`).
The file-backed float added by the caller at `0x7992e4` is zero. The
pointed-to object's fields and the count's writers still determine the
actual mode-3 input.
`0x500700` clears the profile's count arrays and sets `+0x100` to the
result of `0x500190`; the latter searches `0x50`-byte records by their
signed first byte (`0x500700–0x500787`, `0x500190–0x5001cf`). The
loader's `0x34a18` case passes the leaf to `0x512a70`, which installs
the record base and count (`0x512c40–0x512c50`, table `0x512df8`,
`0x512d0d–0x512d1a`, `0x512a70–0x512a8a`). The manager initialization
calls `0x500700` for indices 0 through 7 at `+0x72d8`, stride `0x104`
(`0x532961–0x532982`). In the inspected GLOBALB, the two `0x34a18`
leaves have six and two records, respectively; the loader's active leaf
and profile index determine which descriptor supplies the three fields.
The six-record leaf at file offset `0x760f64` has `(id, k, low, high)`
values `(0,1,0,0)`, `(1,5,0,1)`, `(2,16,0,3)`, `(3,28,3,4)`,
`(4,40,4,8)` and `(5,47,8,10)`. The two-record leaf at `0x767b88`
contains the first two of those entries. `0x512a70` rewrites five dwords
starting at each record's `+8`; it does not rewrite these values at
`+0x42..+0x4b` on that loader path.
The retail container loader sets `0x8641f4` on the first accepted
`0x80034a10` container and returns without processing a later one while
that flag is nonzero (`0x512c00–0x512c29`, `0x512dce–0x512dd4`).
The literal-reference scan finds no other direct write to the flag. Thus
the active descriptor leaf depends on loading order and any indirect flag
changes; the host reader's aggregation of both event containers does not
by itself reproduce this retail loader choice.
The count is not merely the initialized zero: `0x513390` inserts an
event's `+8` dword into the first 35 slots for event type 3 (unless
event `+0x0d` is 1), the next four for type 1, or the next ten for type 2,
avoiding duplicate values (`0x513390–0x51342c`). Calls at `0x54150a`
and `0x5416df` select the profile using the event's signed `+0x37` byte
and pass the event as the argument. Other writers, removals and the order
of events still determine the count at selection time.
Two additional direct calls also insert history. `0x54ca60` checks manager
`+0xd25`, manager `+0x8730` and the result of `0x5287a0`, then selects
the event's signed `+0x37` profile and inserts that event
(`0x54ca63–0x54cacc`). `0x551563` calls it with manager `0x85ad40`
when its own `+0x156a8` equals 1. In `0x54caf0`, a successful
`0x4ffde0` check inserts manager `+0x8738` into the profile selected
by manager `+0x7af8`, rather than the event's `+0x37`
(`0x54cb3e–0x54cb7a`). The direct call at `0x499497` also supplies
manager `0x85ad40`. These additional routes affect which slots contribute
to the count and must be included in any runtime reconstruction.
That `0x4ffde0` check scans a signed count at event `+0x35`, examining
eight-byte entries from event `+0x38`; it succeeds if an entry's first
byte is 4 and its dword at `+4` equals the supplied object's `+0x38`
(`0x4ffde0–0x4ffe13`). A nonpositive count fails the check. This gives
the second insertion route a concrete matching condition, although the
runtime event and supplied-object identities still determine the result.
In the inspected GLOBALB event payloads, only two of the 224 first-leaf
records have a positive `+0x35` count: event keys `0xdd60e402` and
`0xdd60e403` each have one type-4 entry, with comparison dwords
`0xec17e618` and `0x55446b8f`, respectively. In the eight-record second
leaf only `0xdd60e402` does, with the same comparison dword. Thus an
unchanged event from these leaves can satisfy this route's check only for
those pairs; the supplied object's `+0x38`, load choice and runtime
mutations remain necessary to decide whether it actually succeeds.
On the `0x499497` route, the compared object is obtained from
`0x86344c` when `0x863444` is nonzero. One writer copies it from
`0x863464` (`0x514ff4–0x515027`), which is manager `0x85ad40 +0x8724`.
`0x532b10` clears that field and, on its nonnull input `+8` branch,
sets it to that input pointer (`0x532b2c–0x532b8a`); the direct call
at `0x5eb01f` passes its caller's argument after `0x532a50` succeeds.
The field can also be cleared by `0x513050` and `0x541b1e`. This traces
one input-object route without identifying the runtime argument itself.
That input can be built by `0x527800`, which looks up its candidate's
`+0x30` through `0x4ffe60` and places the result at output `+8`
(`0x527830–0x527847`). The lookup compares that key with `+0x3c` in
the `0x34a12` records at `0x8383f0`, loaded at `0x512c6e–0x512c81`.
`0x5eb1a0–0x5eb1ec` passes the resulting output to `0x5eafb0` on the
shown transition path. In each inspected `0x34a12` leaf, the record with
comparison dword `0xec17e618` has lookup key `0xffcc6a4b`, and the one
with `0x55446b8f` has key `0xf98d0c92` (records at file offsets
`0x75badc`, `0x75bfdc`, `0x763bb4`, `0x7640b4`). This connects the
event match to concrete candidate keys when the lookup and later transfer
paths run with unchanged data; it does not establish which candidate is
selected at runtime.
The `0xec17e618` / `0xffcc6a4b` pair is the car-lot shop record
`CC_CAR_LOT_1`, and the documented shop-dialog route reaches `0x499470`
(see `M9-NIS.md`). Consequently the type-4 match for `DDAY_EVENT_A` is
compatible with that car-lot route when it supplies this unchanged shop
record and the manager still holds that event; the match alone does not
prove when that event becomes active.
For those three inspected records the event byte at `+0x34` is zero.
Consequently, if their bytes remain unchanged, a successful type-4 match
can reach `0x513390` but does not insert an ID: that helper only inserts
types 1, 2 or 3 (`0x513396–0x51342c`). This limits the effect of this
specific match route on the counted profile history; other insertion
routes and runtime mutations remain relevant.
The profile can also be restored from a supplied buffer. `0x514400`
copies 35, four and ten dwords into those three count ranges, then resolves
the saved descriptor ID against the `0x50`-byte table and writes `+0x100`
(`0x514415–0x51444f`, `0x5144c9–0x514515`). `0x529230` invokes it
for all eight embedded profiles (`0x52923e–0x529266`). This is another
writer of both the counted values and descriptor pointer; it prevents using
the initialization and insertion sequence alone as the full state history.
A linear scan of `mov`, `inc`, `dec`, `add`, `sub`, `and`, `or`, `xor`,
`xchg` and x87 store instructions with register-relative displacement `+0x100` produced 260
candidates across the executable. That inventory includes unrelated
objects and stack slots; tracing all receiver aliases, adjusted bases and
implicit writes is still necessary before treating the two shown descriptor
assignment paths as exhaustive.
Five candidates use a pointer held at another object's `+0x7a0`:
`0x41e745`, `0x42c810`, `0x42c823`, `0x42ca21` and `0x42ca35`.
The paired routes decrement the old pointed-to byte at `+0x100`, assign
a supplied pointer to `+0x7a0`, and increment the new pointed-to byte
when nonnull (`0x42c7f4–0x42c823`, `0x42ca0b–0x42ca35`). One constructor
for the destructor's table initializes its `+0x7a0` to null
(`0x4265ab`, `0x4265fa–0x426600`), but later pointer assignments and
caller-supplied aliases must be traced before excluding these stores.
Two dword candidates have concrete camera-related receiver paths. The
`0x448e97` store is in `0x448a40`, called with the receiver retained by
`0x454970` (`0x448a4b`, `0x454d71–0x454d81`); wrapper `0x455af0`
supplies fixed receiver `0x828770` (`0x455af0–0x455b04`). The
`0x44cd1d` store is in constructor `0x44cc30`; the call at `0x4eaec8`
uses a fresh `0x160`-byte allocation (`0x4eaea4–0x4eaec8`). These shown
paths do not identify a mode-3 profile as receiver; other calls and aliases
remain separate cases.
The `0x45c3b9` and `0x45c422` candidates are in methods `0x45c330`
and `0x45c3d0`, found at slots `+0x1c` and `+0x20` of table
`0x789f4c`. The registered ID-3 component factory requests `0x15c` bytes
and constructs that table-bearing object (`0x46f194–0x46f1a8`,
`0x45c490–0x45c498`). Those virtual methods therefore have a concrete
component-allocation route; the table alone does not exclude other receiver
aliases or indirect calls.
The `0x45cec1` candidate clears receiver `+0x100` during constructor
`0x45ce20` (`0x45ce39–0x45ce40`, `0x45cea5–0x45cec7`). Factory
`0x4700f0` requests `0x10c` bytes and tail-calls that constructor on a
successful allocation (`0x470114–0x470128`). This identifies one
allocation path; other calls or aliases are not excluded.
The `0x511a18` candidate belongs to a structure copy at `0x511900`:
it copies the source's `+0x100` dword to the receiver's `+0x100`.
One route calls that copy six times at `0x224`-byte strides from
`0x525d10` (`0x525d18–0x525d42`); `0x54ca96` supplies the latter with
receiver manager `+0x8730`'s pointee `+0x30` and source `0x85036c`
(`0x54ca88–0x54ca96`). The first copied `+0x100` field is therefore at
that pointee's `+0x130`, not at the manager's embedded profile base on
this route. Other callers and aliases are not excluded.
The indexed byte stores `0x5512de` and `0x551306` use the receiver of
`0x551270` plus `0x100` and its current position at `+0x200`.
The sole direct call in the linear scan supplies fixed receiver
`0x83a7b0` (`0x55dbd0–0x55dbed`), making the indexed base `0x83a8b0`
on that route. The position and limit are runtime fields, so this alone
does not prove an absolute address bound or exclude an indirect call.
The byte store `0x50293b` is taken only when the receiver's first dword
is 12; all three direct calls found pass fixed receiver `0x83aab4`
(`0x4b2c2a–0x4b2c47`, `0x4df2b0–0x4df2b7`), so that branch writes
`0x83abb4` on those paths. The alternate branch instead indexes from
receiver `+0x10` in 20-byte units (`0x502944–0x50294b`); its runtime
index and any indirect calls are separate cases.
The byte stores `0x46f24e` and `0x46f344` are in constructor
`0x46f1b0`, which installs table `0x789f70`. Factory `0x47bfd0` requests
`0x1f0` bytes and tail-calls that constructor after successful allocation
(`0x47bff4–0x47c008`); the file-backed registration record at
`0x7ed2d0` points to that factory. This provides a concrete separate
object-construction route for both stores, without excluding other
constructor calls or receiver aliases.
The `0x45ec2c` byte store belongs to `0x45ebc0`, slot `+0x1c` of
table `0x78ac10`. Constructor `0x472480` installs that table, and
`0x47ca70` constructs it on a fresh `0x1c0`-byte allocation
(`0x472498–0x4724c2`, `0x47ca94–0x47caa8`). This identifies a
concrete virtual receiver; other indirect calls and aliases are not ruled
out.
The one-argument callback `0x461560` writes its argument's `+0x100`.
`0x465c80` registers that callback with its own receiver as callback data
(`0x465e71–0x465e86`); `0x57b410` stores those two arguments and
`0x57b3d0` passes the stored data to the callback. `0x465c80` is slot
`+0x18` of table `0x78af30`, installed by `0x473d30`; factory
`0x47d6e0` constructs it on a fresh `0x110`-byte allocation
(`0x473d30–0x473d38`, `0x47d704–0x47d718`). This supplies a concrete
component route to `0x461564`, not an exclusion of other registrations
or aliases.
The dword store `0x460c53` uses an adjusted base: `0x460a70` sets
`esi = receiver + 12 * index`, then writes `esi +0x100` in a loop
bounded by receiver `+0xc4` (`0x460af3–0x460b1f`,
`0x460c53–0x460c62`). The routine is slot `+0x24` of table `0x78ae48`,
installed by `0x473a70`; factory `0x47d5d0` constructs it on a fresh
`0x144`-byte allocation (`0x473a70–0x473a97`, `0x47d5f4–0x47d608`).
This identifies one component route, while the loop bound and other
receiver aliases remain runtime concerns.
Constructor `0x472480` also clears `+0x100` at `0x47255a`. The two additional
stores `0x4728e6` and `0x472941` are in `0x472770`; its direct caller
`0x47cad0` retains the receiver and is slot `+0x24` of `0x78ac10`
(`0x47cad0–0x47cb2c`, `0x47cba2–0x47cbaf`). These paths therefore
connect three more scan matches to the same constructed component.
Stores `0x46a476` and `0x46a58f` are in `0x46a460`, whose direct call
at `0x481f32` retains its receiver. That caller is slot `+0x24` of
table `0x78a760`, installed by constructor `0x46a080`
(`0x481f10–0x481f32`, `0x46a0a4–0x46a0a7`). The same function address
also appears in other file-backed tables, so this is a concrete receiver
route rather than an exhaustive classification of its callers.
Stores `0x4978b5`, `0x497b37`, `0x497b88`, `0x497ba8` and
`0x497bc9` have another concrete virtual receiver. `0x497850` installs
table `0x78f824` and clears `+0x100`; its direct caller allocates
`0x104` bytes (`0x4b2256–0x4b227a`). The other four stores are in
slot `+8` handler `0x497b00`. This allocated object happens to have the
same size as a profile, but its installed table and shown construction
path differ; indirect calls and aliases are not excluded.
The `0x42e7c5`, `0x42e9c9` and `0x42e9dd` candidates use the same
`+0x7a0` pointer pattern: they decrement the old pointed-to byte and,
on the latter route, assign and increment a supplied replacement
(`0x42e7ac–0x42e7cb`, `0x42e9bb–0x42e9dd`). These are additional
call paths to trace, not proof about the pointed-to allocation.
The direct caller `0x42f800` obtains the replacement pointer from
`[0x8900b4 + 4*index] +4` and passes it as the second argument to
`0x42e790` (`0x42f812–0x42f86a`). On the replacement branch,
`0x42e9bb–0x42e9dd` stores that pointer at the first argument's
`+0x7a0` and increments its `+0x100` byte when nonnull. This traces a
concrete source for the pointer, but the array entry's `+4` value and
the first argument's provenance still depend on runtime state.
`0x5f1670` initially clears each player object's `+4` pointer at
`0x5f1a2e`. During `0x5f4250`, the loop at `0x5f4332–0x5f437b`
selects each `[0x8900b4 + 4*i]` object and passes a manager-array or
linked-list node to `0x5f3e10`; that helper writes the node to player
`+4` and sets its `+0x18` back-reference (`0x5f3e10–0x5f3e1a`).
Which node is chosen depends on `0x89e7ac`, the player index and the
manager state, so this narrows the replacement source without fixing its
runtime identity.
The direct caller of `0x42f800` selects that first argument from the
indexed array at `[0x890080] +0x1c` after `0x417bb0` accepts it
(`0x42fa70–0x42fa9d`). The manager pointer, its bounds fields and array
contents still require their own provenance and lifetime checks.
One construction path assigns `0x890080` to the receiver of `0x5ff490`,
after `0x60a714–0x60a733` allocates `0x1600` bytes. Its constructor
initializes the array counts at `+0x10`, `+0x14` and `+0x18` to zero
(`0x5ff537–0x5ff56b`). `0x5f0d20` later walks the manager's linked
list three times, populating the array at `+0x1c` in groups whose
node `+0x14` object has type 1, 2 or 3; calls at `0x6066b7` and
`0x60671b` pass `[0x890080]` (`0x5f0d20–0x5f0db8`). This identifies
the selected first argument as one of those runtime list nodes on the
shown build route; other mutations and the node's pointee still matter.
One node-creation branch goes through `0x42f7a0 → 0x42e4a0 →
0x42c670`. The latter allocates `0x9e0` bytes, constructs the object with
`0x604260`, and returns it (`0x42c787–0x42c7bf`,
`0x42c926–0x42c93c`, `0x60472a`). The caller can insert that returned
object into the manager list before rebuilding the array
(`0x6066ef–0x60671b`). This is one concrete origin for an array node,
not a classification of all nodes or of the pointer later stored at
their `+0x7a0`.
During that construction, `0x604260` allocates `0x54` bytes, calls
`0x5eb930` on the allocation, and stores its returned receiver at node
`+0x2c` (`0x604430–0x60446a`, `0x5eb999–0x5eb9ab`). The earlier
`0x42e7ac` branch follows first argument `+0x2c` and then reads its
`+0x7a0`. The allocation size alone does not establish that this branch
is reached for this node or that the field remains unchanged; those
conditions must be resolved before identifying the pointed-to object.
That child is replaced on the `0x42c670` construction route: the call
at `0x42c7d6` passes 4 to `0x5eba30`. Jump-table entry 4 selects
`0x5ebb11`, which allocates `0x7a8` bytes, calls `0x426580`, and stores
the result at node `+0x2c` (`0x5eba30–0x5eba63`,
`0x5ebb11–0x5ebb66`). The subsequent `0x42c7df–0x42c823` reads that
child and updates its `+0x7a0` pointer. This explains the larger child
on this path; successful allocation, intervening calls and later changes
still matter to the other reference-count branches.
On the `0x42e4a0` call to `0x42c670`, the fifth argument is zero
(`0x42e5f3–0x42e608`); `0x42c816–0x42c823` therefore stores zero as
the replacement at child `+0x7a0` and skips the new-pointer increment
on this call. The preceding old-pointer check and subsequent runtime
replacement remain separate.
The profile index used by the mode-3 caller is global `0x862838`, which
is manager `0x85ad40 +0x7af8`. The relative-offset store scan found an
initial clear at `0x532984`, a restored value at `0x52929f`, and an
increment at `0x528332`. The increment occurs only when its argument
equals the current index (`0x528323–0x528332`); both direct calls obtain
that argument from the selected profile descriptor's signed first byte
after a completion check (`0x532c60–0x532cd5`). Restored values and
other aliases still require separate bounds and provenance checks.
These two bytes have the same relative offsets as the raw `stats_multiplier`
field retained by `RaceAiSourceDriver`: the host reader takes it from each
12-byte driver entry at `+2` and `+3`. On the traced retail path the
low byte is a mode, not a scalar multiplier. The matching layout alone does
not establish that every host record reaches this retail call. In the inspected GLOBALB
event leaves at `0x753d8c` and `0x763124`, the 697 populated driver
entries have mode 1 or 3 (81 and 616 entries, respectively). This file
observation does not rule out mode 0 or other values in generated records.
The host reader exposes the two bytes as `setup_mode` and signed
`setup_parameter`, while retaining the original raw field. It does not yet
apply the retail opponent selection or the mode-3 runtime calculation.
That adjustment is skipped when byte `0x89e7d8` or dword `0x890108` is
nonzero (`0x5262ea–0x526318`). On the `0x5322e0` entry path,
`0x5323a0–0x5323ba` sets the byte to zero if event `+0x34` is 2 or
event `+0x0f` is 4, and to one otherwise. The intervening calls and the
other flag's writers still need tracing before selecting a branch for a
particular event.
For the inspected `DDAY_EVENT_A` and `DDAY_EVENT_B` records discussed
above, both leaves have `+0x34 == 0` and `+0x0f == 3`. If those bytes
are unchanged when passed to `0x5322e0`, that entry branch sets
`0x89e7d8` to 1; if the flag remains 1 until `0x5262ea`, the handling
adjustment is skipped. Intervening writes still determine the live value.
A literal-address store scan finds other direct writers of `0x89e7d8`:
`0x4feff7` and `0x53f6a8` set it to 1, `0x5269ab` and `0x5407f1`
clear it, and `0x540018` sets it according to whether the value read from
`0x864fc0` is nonzero (`0x53ff85–0x540018`). The main-loop route calls
`0x526970`, containing the `0x5269ab` clear, before calling
`0x5322e0` (`0x581902–0x58192a`), so the latter's event-dependent
assignment follows that clear on the shown route. Other intervening calls,
relative-address stores and indirect writes remain to be checked.
There are concrete relative and implicit writers too. `0x5ed5f0` clears
32 dwords from its receiver with `rep stosd` and explicitly clears its
`+0x38` byte (`0x5ed5f0–0x5ed64b`). `0x5ed6b0` passes receiver `+0x38`
to `0x571640`, whose read mode reaches the buffer-copy routine
`0x5715b0` (`0x5ed7b2–0x5ed7bd`, `0x571670–0x571685`,
`0x5715b0–0x5715eb`). At `0x5791cb–0x5791f6`, both helpers receive
`0x89e7a0`, and the stream's read-mode byte is set before the calls.
Thus this path can restore the handling flag from stream data after a
clear; its position relative to a particular event setup still matters.
The direct caller chain for that restore is `0x580e35 → 0x4fef60 →
0x579190`, conditional on `0x580880` returning nonzero
(`0x580e2c–0x580e35`, `0x4fef60–0x4fef65`). `0x580880` immediately
returns false if either `0x8650d0` or `0x864fec` is zero
(`0x580880–0x58089d`); satisfying those two checks alone does not prove
that it returns true.
On its success path `0x580880` allocates two stream records and names
one `REPLAY_RACE_SNAPSHOT` (`0x58092a–0x580977`); the restore helper
searches the stream list for that same name before reading the manager
(`0x579190–0x5791e9`). This identifies the shown restore as a replay
snapshot path. It does not by itself establish whether that path runs
between any particular pair of setup calls.
When that calculation runs, `0x599430` returns `0x86b3d0`; the loader
fills its 30 dwords from chunk `0x34a32` (`0x599430–0x599435`,
`0x599484–0x599499`). For finite input the handling target is
`range_min + (range_max - range_min) * (clamp(input, 0, 10) * 0.1)`,
where the two floats are at offsets `+0x70` and `+0x74`. In the inspected
file, chunk `0x34a32` at `0x76dcd0` gives approximately `0.03` and
`0.92363745`. The caller passes `-1` instead when the adjustment is
skipped; `0x5b6ad0` uses a nonnegative handling target to conditionally
perform its second pass (`0x5262f1–0x526301`, `0x526376–0x526386`,
`0x5b6cb0–0x5b6cea`).
On that second-pass route, the target becomes `initial +
150 * (handling_target - computed_handling)`: `0x5b5490` supplies the
computed value and the file-backed float at `0x7a1a7c` is 150. The
pass counter limits this correction to one repeat (`0x5b6cc1–0x5b6cea`).
The dword `0x890108` lies in the executable's zero-filled `.data`
virtual tail, so its load-time value is zero. A linear scan finds direct
reads but no literal store to that address; a byte scan finds no exact
file-backed pointer to it outside code. This does not exclude adjusted
addresses, indirect writes or subsequent changes before the event setup.

### Shared bounds and unavailable descriptors

The configuration snapshot is zero-initialized (`0x5b47c2–0x5b47e5`) and
captures an ID only when its descriptor is applicable (`0x5b47f0–0x5b4867`).
The shared baseline selector uses the maximum of IDs 0/4, 2/6 or 21/22,
and the minimum of IDs 3/7 (`0x5a7a17–0x5a7a59`,
`0x5a7a90–0x5a7b36`). Consequently an unavailable opposite axle contributes
zero to that selection, even if its effective physical field is nonzero.
The port now follows this rule for suspension and lowering as well as aero;
the actual edited field still uses its own captured baseline. This matters
when only one side has a descriptor; the shipped suspension descriptor rows
normally pair the front and rear IDs. Numeric bounds by car class remain
**TODO (`0x5aca50–0x5ace80`, `0x5b2980–0x5b2b89`)**: the cited selection
uses the individual car row and installed components, and does not establish
class-wide constants.

### Suspension load consumer

For wheel index `i`, `0x5b5eb9–0x5b5ee0` passes the axle block
`E+0x170+0x20*(i/2)` to `0x5a86c0`, which retains it at object
`+0x14` (`0x5a8714–0x5a871e`). In `0x5a8790`, the wheel travel is
clamped to the axle travel limits and its rate is updated when the time
step exceeds the threshold (`0x5a881e–0x5a8887`). When contact is active,
`0x5a8ab3–0x5a8aff` reads axle `+4` (stiffness), `+8/+0xc`
(damping selected by rate sign), and `+0x10` (anti-roll). It combines
these with travel, travel rate, and the difference from the paired wheel's
travel, then clamps the load nonnegative (`0x5a8b02–0x5a8b0f`). These are
the fields selected by tuning IDs 0/1/2 or 4/5/6. The corresponding port
consumer is `ct_spring` in `src/contact.c`; this trace does not establish
identical scheduling or all other forces.

Brake bias ID 18 follows the generic scalar dispatch at
`0x5b4127–0x5b413c` and descriptor interval selection at
`0x5b2980–0x5b2b89`. The shipped descriptors use rule 4, but the port
now also applies other valid rule types to this field; synthetic host tests
cover rule 1 and the resulting brake distribution.

### Tire sliding-grip read

The wheel constructor retains its axle tire-block pointer at wheel object
`+0x18` (`0x5a819d–0x5a81c9`); its caller supplies
`E+0xd0+0x20*(i/2)` (`0x5b5e30–0x5b5e76`). The wheel update reads
that block's `+0x10` at `0x5a849b–0x5a84c5` and multiplies it by
other per-wheel factors. Thus this read observes the sliding-grip field
written by ID 19 at `E+0xe0` or ID 20 at `E+0x100`. The corresponding
port fields also feed longitudinal sliding grip in `src/drivetrain.c`.
This read alone does not establish the entire retail tire-force formula or
equivalence of the two vehicle backends. **TODO (`0x5a8280–0x5a86b3`):**
resolve the remaining runtime factors and force path before claiming that
equivalence.

## Steering and rear grip after a bump

Rigid-body contact handling (`0x5b5246–0x5b52bb`) stamps the clock on each
driven car (body type 0, field `+0x140`) when the other body is a vehicle or a
large loose object: `0x592ed0` accepts types 0–2, and type 3 when bit 1 of its
record's `+0xa` is set. Walls (type 4) do not count. Every contact restamps it.
Two readers use the age of that stamp; the clock runs at 4000 ticks per second
(`0x784268`).

- **Steering limit**, pad and keyboard only (`0x405e8e–0x405f36`, inside
  `0x405dc0`; `0x41dfc0` sends wheels elsewhere). For one second the limit is
  multiplied by `c + (1-r)(1-c)`. `c` recovers with age (curve `0x7e9f58`,
  sampled by `0x576790`), `r = min(1, v / (0.7 * top speed))`. `0x5b5930` is
  the car's drag-limited top speed with its governor. So the cut is full from
  70 % of top speed and nothing at rest. The factor comes after the input
  history curve and before the countersteer and held-limit rules, which can
  still give a larger limit.
- **Rear grip in a slide** (`0x5ec790`, called at `0x5a506e`). The value goes to
  `0x5990c0`, where it scales the second bonus term of the player's car only.
  Without a recent bump that term is absent. It rises, holds and is gone two
  seconds after the last contact (curve `0x802570`).

Drift events skip both (`0x89e7d9`, `0x890104`); the port runs drift and drag on
other physics, so nothing is needed there.

Port: `src/contact_memory.h`, `stage1_contact_touch` and `crat_top_speed`. The
curves are read from the user's `speed2.exe`. Retail discs keep that section
protected; simple shapes of this project then stand in. Against a readable
executable they differ by at most 0.05 (steering) and 0.14 (grip).
`make contact-memory-test` covers the rule; pass an executable to
`build/contact_memory_test` to repeat the comparison.

Not modelled: loose objects do not touch the car's physics here, and retail also
stamps a car when it is created (`0x5aecc3`), which ends before a race starts.

## Rest and sleep (stationary car)

- The lateral tyre path has no low-speed logic (`0x5a8280`, `0x59d510`, `0x59d600`); its sign flips each
  substep near zero speed. Retail stops the car at body level instead: after each substep `0x5b04d0` calls
  `0x5a5e20`, which classifies the car with `0x5992b0`.
- Awake: throttle > 0.3 in gear with contacts, |v| > 0.7 m/s or |omega| > 0.7 rad/s, axis z > 0.15 with
  contacts, or the 2.0 s placement timer (`0x5fbda2`, `0x5fc00e`, `0x7a55c4`).
- Settle (above 0.25): both momenta and wheel spin × 0.95 per substep. Asleep: all zero, body gravity 0.
- Port: `body_rest_state`, `body_rest_apply`, `body_rest` in `drive_contact.c`. Not ported: hydraulics, the
  attached-wheel count, and which placements request the timer (the port always starts it).
- Host simulation, 60 s at rest: level-2 350Z +22.3 deg of heading before, 0 after; 10 km/h turn and 80 km/h
  steer step bit-identical.
