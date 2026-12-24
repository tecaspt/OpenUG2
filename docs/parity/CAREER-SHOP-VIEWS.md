# Part views in the shops and the garage

A category carousel shows the whole car. Opening a category moves the camera to
the view of that part; going back returns to the whole car.

- **Presets.** `0x7f4608–0x7f60e7` in `speed2.exe`: 49 rows of 60 bytes for each
  car class, the Hummer engine row (`0x7f5d00`), 7 vinyl rows for each class
  (`0x7f5d40`) and two whole-car records (`0x7f6088`). `src/shop_view.h` reads
  them from the user's own file at start-up. No value is stored in this repository.
- **Protected executables.** The disc release keeps this data protected on disk, so
  its rows do not parse. Such an install uses `shop_views.bin` from the data
  folder if there is one (`tools/shop_views_extract.py`, from the user's own
  unprotected executable), else our own views. Nobody needs that file.
- **Our own views** (`shop_view_fit`). A slot takes one of eleven sides of the car and
  one of four sizes, all round values of ours. The car keeps its apparent size
  from the whole-car view, times 1, 1.25, 1.5 or 2, and sits in the middle of what
  the menu bars leave free. At the two smaller sizes all of the car stays in that
  area at 4:3; at the larger ones the part does. The camera test checks this for
  every car. Against the retail table a slot's yaw is 8 degrees off on average and
  the car's size 7% (31 cars).
- **Trunk views** (`shop_view_fit`, `fe_showroom_open_box`). The lens looks down
  by a third of the shut lid's tilt from upright. An SUV's tailgate opens to a
  level roof that ends 0.56-0.72 m behind the car, and all of it must fit the
  free area. A boot lid or a hatch ends at most 0.34 m behind; it rises over the
  opening, only the opening must fit, and the lid's top may go behind the top bar
  as in the original. The limit is half a metre. The audio view's size is within
  10% of the retail table on 29 of 31 cars; the Hummer is 18% and the Corolla 15%
  too large.
- **Left decals.** The door is seen from behind (yaw 150) and the quarter panel
  from the front (yaw 210), as retail does with 149 and 210. The body vinyls take
  the quarter's side (retail 222).
- **Lookup.** `0x4a5510`: slots 34–46 share row 34, vinyls use the row of their
  design group, a Hummer uses its own engine row, a slot without a row leaves the
  camera alone. Decal slots map at `0x50e5a0`.
- **Entering** (`0x4c1d40`). Camera, car yaw and front steer share one time,
  capped at 0.3 s (`0x787118`). The camera eases, yaw and steer are linear
  (`0x4d8a85–0x4d8b09`) and the yaw takes the short way (`0x4c1dce–0x4c1ea4`).
- **Leaving** (`0x4c1fa0`). The camera returns within 2.5 s (`0x787114`). Yaw and
  steer stay as they are, and an unfinished turn stops.
- **Manual spin** is locked in a part view (`0x4d8a53`).
- **Panels.** Entering a view opens the hood for slot 68 alone (`0x4c1f3a`); the
  paint screen does the same for its engine colours (`0x55ccbe`) and shuts it when
  they close (`0x55ceb0`). No body shop list calls the panel code (`0x61f820`), so
  its hoods and carbon trunks stay shut.
- **Arrival** (`0x4d82d0`). Three places 120 degrees apart (`0x7f45ac`) turn about
  the room's origin by 120 degrees (`0x78af80`) in half a second. The three
  turntables make the same turn (`0x4a7494–0x4a75c4`), so an empty one leaves the
  spot as the car's comes in.
- **Room.** Backdrop, floor and mirrored base are drawn with an identity matrix
  (`0x4a73c1–0x4a7489`, `0x4a770f–0x4a778e`); the matrix in the solid's header is
  not used. The specialties backdrop has a scale of 0.46 across there, which put
  its right wall beside the turntable, in full light. Textures authored to blend
  or add are drawn that way after the solid pieces.
- **Floor reflection.** Floor and turntables carry the reflected world effect
  (solid flag 0x40, `0x5c58cf`): 2 x texture x vertex colour, plus the reflection
  times texture alpha times vertex alpha ([ROAD-REFLECTION.md](ROAD-REFLECTION.md)).
  For that picture (`0x5cab66`, `0x566425`) the menu draws the backdrop and the
  platform base mirrored at the floor (`0x4a7404`, `0x4a7746`) and the car mirrored
  at 0.15 m (`0x630efb`, `0x7f45a8`). The port draws the mirrored picture first and
  blends the floor over it, at full size instead of 320x240. It follows the road
  reflection level (2 and up), as the road does, so it is on where no level is
  saved. In the body shop the pass adds 280 draws to 1115 and 10 ms to a 102 ms
  frame on the slow test machine (medians of 240 frames, 1280x720); a city frame has
  4000 draws and more. Left out: the mirrored car's glass, neon and
  decals. The car lot has none, as in the capture of it, and the main menu's
  Showroom keeps its own look.

The mapping, the carousel behaviour and the pose tests come from upstream
`195410bb` and `05eb4ccc`; `src/shop_view.h` lists where the retail code differs.
